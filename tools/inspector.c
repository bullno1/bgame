#include <bgame/entrypoint.h>
#include <bgame/reloadable.h>
#include <bgame/allocator.h>
#include <bgame/allocator/frame.h>
#include <bgame/pref.h>
#include <bgame/rc.h>
#include <bgame/ui/focus.h>
#include <bgame/ui/inspect_imgui.h>
#include <barena.h>
#include <barray.h>
#include <bfmt_log.h>
#include <cute.h>
#include <dcimgui.h>
#include <stdlib.h>
#include <string.h>
#include "../src/rc/internal.h"

#define DEFAULT_WIDTH 520
#define DEFAULT_HEIGHT 860
#define RETRY_SECONDS 1.
#define READ_CHUNK 4096
#define MAX_IN_FLIGHT 64
#define ENDPOINT_MAX 258
#define ARENA_CHUNK (64 * 1024)
#define REFUSAL_MAX 256

#define HEX_ID(ID) bfmt((uint64_t)(ID), { .base = BFMT_BASE_HEX, .zero_pad = true, .layout.min_width = 16 })

typedef enum {
	REPLY_OTHER,
	REPLY_TREE,
} reply_kind_t;

typedef struct {
	char endpoint[ENDPOINT_MAX];
	bgame_rc_handle_t handle;
	uint64_t retry_at;
	barray(char) in;
	barray(char) out;
	barray(char) reply;
	reply_kind_t pending[MAX_IN_FLIGHT];
	int first_pending;
	int num_pending;
	bool tree_pending;
	barena_pool_t pool;
	barena_t arena;
	const bgame_ui_inspect_node_t* tree;
	int num_commands;
	bgame_ui_id_t selected;
	bool picking;
	bgame_ui_id_t hovered_sent;
	char refusal[REFUSAL_MAX];
	bgame_ui_imgui_inspector_t* view;
} inspector_t;

BGAME_PRIVATE_VAR(bgame_inspector, inspector_t*, inspector)
BGAME_PRIVATE_VAR(bgame_inspector, size_t, inspector_size)

BGAME_DEFINE_PREF_SECTION(inspector,
	BGAME_PREF_VAR(int, width, 0),
	BGAME_PREF_VAR(int, height, 0),
	BGAME_PREF_VAR(bool, placed, false),
	BGAME_PREF_VAR(int, x, 0),
	BGAME_PREF_VAR(int, y, 0),
);

static void
write_out(void* userdata, const char* string, int len) {
	inspector_t* self = userdata;
	size_t old_len = barray_len(self->out);
	barray_resize(self->out, old_len + (size_t)len, bgame_default_allocator);
	memcpy(self->out + old_len, string, (size_t)len);
}

static bool
begin_command(inspector_t* self, reply_kind_t kind) {
	if (self->handle == 0) { return false; }
	if (self->num_pending == MAX_IN_FLIGHT) {
		BFMT_WARN("The game answers nothing: a command is dropped");
		return false;
	}

	self->pending[(self->first_pending + self->num_pending) % MAX_IN_FLIGHT] = kind;
	++self->num_pending;
	if (kind == REPLY_TREE) { self->tree_pending = true; }
	return true;
}

#define SEND(SELF, KIND, ...) \
	do { \
		if (begin_command((SELF), (KIND))) { \
			bfmt_stream_t stream = { .write = write_out, .userdata = (SELF) }; \
			bfmt_print(&stream, __VA_ARGS__, "\n"); \
		} \
	} while (0)

static uint64_t
ticks_after(double seconds) {
	return cf_get_ticks() + (uint64_t)(seconds * (double)cf_get_tick_frequency());
}

static void
disconnect(inspector_t* self) {
	bgame_rc_platform_close(self->handle);
	self->handle = 0;
	self->retry_at = ticks_after(RETRY_SECONDS);
	barray_resize(self->in, 0, bgame_default_allocator);
	barray_resize(self->out, 0, bgame_default_allocator);
	barray_resize(self->reply, 0, bgame_default_allocator);
	self->num_pending = 0;
	self->tree_pending = false;
	self->picking = false;
	self->hovered_sent = 0;
	BFMT_INFO("Disconnected from ", (const char*)self->endpoint);
}

static void
try_connect(inspector_t* self) {
	bool is_path = self->endpoint[0] != '@';
	const char* name = is_path ? self->endpoint : self->endpoint + 1;
	if (!bgame_rc_platform_connect(name, is_path, &self->handle)) {
		self->handle = 0;
		self->retry_at = ticks_after(RETRY_SECONDS);
		return;
	}

	BFMT_INFO("Connected to ", (const char*)self->endpoint);
	SEND(self, REPLY_OTHER, "subscribe ui_inspect");
}

static void
flush(inspector_t* self) {
	size_t len = barray_len(self->out);
	if (len == 0) { return; }

	int written = bgame_rc_platform_write(self->handle, self->out, (int)len);
	if (written < 0) {
		disconnect(self);
		return;
	}

	memmove(self->out, self->out + written, len - (size_t)written);
	barray_resize(self->out, len - (size_t)written, bgame_default_allocator);
}

static const char*
copy_text(barena_t* arena, const char* text, size_t len) {
	char* copy = barena_malloc(arena, len + 1);
	memcpy(copy, text, len);
	copy[len] = '\0';
	return copy;
}

static const char*
copy_string(barena_t* arena, CF_JVal value) {
	const char* text = cf_json_get_string(value);
	return text != NULL ? copy_text(arena, text, strlen(text)) : NULL;
}

static bgame_ui_id_t
parse_id(CF_JVal value) {
	const char* text = cf_json_get_string(value);
	return text != NULL ? (bgame_ui_id_t)strtoull(text, NULL, 16) : 0;
}

static bgame_ui_loc_t
parse_loc(barena_t* arena, CF_JVal value) {
	const char* text = cf_json_get_string(value);
	const char* colon = text != NULL ? strrchr(text, ':') : NULL;
	if (colon == NULL) { return (bgame_ui_loc_t){ 0 }; }

	return (bgame_ui_loc_t){
		.file = copy_text(arena, text, (size_t)(colon - text)),
		.line = atoi(colon + 1),
	};
}

static bgame_ui_rect_t
parse_rect(CF_JVal value) {
	return (bgame_ui_rect_t){
		.x = cf_json_get_float(cf_json_array_at(value, 0)),
		.y = cf_json_get_float(cf_json_array_at(value, 1)),
		.width = cf_json_get_float(cf_json_array_at(value, 2)),
		.height = cf_json_get_float(cf_json_array_at(value, 3)),
	};
}

static bool
str_equal(const char* lhs, const char* rhs) {
	return lhs != NULL && rhs != NULL && strcmp(lhs, rhs) == 0;
}

#define PARSE_ENUM_MEMBER(MEMBER) if (str_equal(name, (#MEMBER) + prefix_size)) { return MEMBER; }

#define DEFINE_ENUM_PARSER(NAME, LIST, PREFIX) \
	static BCONCAT(NAME, _t) \
	BCONCAT(parse_, NAME)(CF_JVal value) { \
		const char* name = cf_json_get_string(value); \
		size_t prefix_size = sizeof(#PREFIX); \
		LIST(PARSE_ENUM_MEMBER) \
		return (BCONCAT(NAME, _t))0; \
	}

DEFINE_ENUM_PARSER(bgame_ui_basis, BGAME_UI_BASES, BGAME_UI_BASIS)
DEFINE_ENUM_PARSER(bgame_ui_direction, BGAME_UI_DIRECTIONS, BGAME_UI)
DEFINE_ENUM_PARSER(bgame_ui_align, BGAME_UI_ALIGNS, BGAME_UI_ALIGN)
DEFINE_ENUM_PARSER(bgame_ui_attach, BGAME_UI_ATTACHES, BGAME_UI_ATTACH)
DEFINE_ENUM_PARSER(bgame_ui_transition_phase, BGAME_UI_TRANSITION_PHASES, BGAME_UI_TRANSITION)
DEFINE_ENUM_PARSER(bgame_ui_focus_kind, BGAME_UI_FOCUS_KINDS, BGAME_UI_FOCUS)

#define PARSE_FOCUS_FLAG(FLAG) if (str_equal(name, BGAME_UI_ENUM_NAME(BGAME_UI_FOCUS, #FLAG))) { flags |= FLAG; }

static uint32_t
parse_focus_flags(CF_JVal value) {
	uint32_t flags = 0;
	for (CF_JIter itr = cf_json_iter(value); !cf_json_iter_done(itr); itr = cf_json_iter_next(itr)) {
		const char* name = cf_json_get_string(cf_json_iter_val(itr));
		BGAME_UI_FOCUS_FLAGS(PARSE_FOCUS_FLAG)
	}
	return flags;
}

static bgame_ui_sizing_t
parse_sizing(CF_JVal value) {
	return (bgame_ui_sizing_t){
		.basis = parse_bgame_ui_basis(cf_json_get(value, "basis")),
		.value = cf_json_get_float(cf_json_get(value, "value")),
		.min = cf_json_get_float(cf_json_get(value, "min")),
		.max = cf_json_get_float(cf_json_get(value, "max")),
		.grow = cf_json_get_float(cf_json_get(value, "grow")),
	};
}

static void
remote_draw(const bgame_ui_box_t* box, void* userdata) {
	(void)box;
	(void)userdata;
}

static bgame_ui_size_t
remote_measure(float width, void* userdata) {
	(void)width;
	(void)userdata;
	return (bgame_ui_size_t){ 0 };
}

static bgame_ui_element_config_t
parse_config(barena_t* arena, CF_JVal config) {
	CF_JVal layout = cf_json_get(config, "layout");
	CF_JVal sizing = cf_json_get(layout, "sizing");
	CF_JVal padding = cf_json_get(layout, "padding");
	CF_JVal child_align = cf_json_get(layout, "child_align");
	CF_JVal clip = cf_json_get(config, "clip");
	CF_JVal clip_offset = cf_json_get(clip, "offset");
	CF_JVal floating = cf_json_get(config, "floating");
	CF_JVal content = cf_json_get(config, "content");
	CF_JVal focus = cf_json_get(config, "focus");

	return (bgame_ui_element_config_t){
		.layout = {
			.sizing = {
				.width = parse_sizing(cf_json_get(sizing, "width")),
				.height = parse_sizing(cf_json_get(sizing, "height")),
			},
			.direction = parse_bgame_ui_direction(cf_json_get(layout, "direction")),
			.padding = {
				.left = cf_json_get_float(cf_json_get(padding, "left")),
				.right = cf_json_get_float(cf_json_get(padding, "right")),
				.top = cf_json_get_float(cf_json_get(padding, "top")),
				.bottom = cf_json_get_float(cf_json_get(padding, "bottom")),
			},
			.child_gap = cf_json_get_float(cf_json_get(layout, "child_gap")),
			.child_align = {
				.x = parse_bgame_ui_align(cf_json_get(child_align, "x")),
				.y = parse_bgame_ui_align(cf_json_get(child_align, "y")),
			},
			.aspect_ratio = cf_json_get_float(cf_json_get(layout, "aspect_ratio")),
		},
		.clip = {
			.horizontal = cf_json_get_bool(cf_json_get(clip, "horizontal")),
			.vertical = cf_json_get_bool(cf_json_get(clip, "vertical")),
			.offset = {
				cf_json_get_float(cf_json_array_at(clip_offset, 0)),
				cf_json_get_float(cf_json_array_at(clip_offset, 1)),
			},
		},
		.floating = {
			.attach = parse_bgame_ui_attach(cf_json_get(floating, "attach")),
			.z = (int16_t)cf_json_get_int(cf_json_get(floating, "z")),
			.passthrough = cf_json_get_bool(cf_json_get(floating, "passthrough")),
		},
		.content = {
			.draw = cf_json_get_bool(cf_json_get(content, "draw")) ? remote_draw : NULL,
			.measure = cf_json_get_bool(cf_json_get(content, "measure")) ? remote_measure : NULL,
			.debug_name = copy_string(arena, cf_json_get(content, "debug_name")),
		},
		.focus = {
			.kind = parse_bgame_ui_focus_kind(cf_json_get(focus, "kind")),
			.flags = parse_focus_flags(cf_json_get(focus, "flags")),
			.claims = (uint32_t)cf_json_get_u64(cf_json_get(focus, "claims")),
		},
	};
}

static const bgame_ui_inspect_problem_t*
parse_problems(barena_t* arena, CF_JVal problems) {
	const bgame_ui_inspect_problem_t* first = NULL;
	bgame_ui_inspect_problem_t* last = NULL;
	for (CF_JIter itr = cf_json_iter(problems); !cf_json_iter_done(itr); itr = cf_json_iter_next(itr)) {
		CF_JVal value = cf_json_iter_val(itr);
		bgame_ui_inspect_problem_t* problem = barena_memalign(arena, sizeof(*problem), _Alignof(bgame_ui_inspect_problem_t));
		*problem = (bgame_ui_inspect_problem_t){
			.message = copy_string(arena, cf_json_get(value, "message")),
			.loc = parse_loc(arena, cf_json_get(value, "loc")),
		};
		if (last != NULL) {
			last->next = problem;
		} else {
			first = problem;
		}
		last = problem;
	}
	return first;
}

static void
parse_node(barena_t* arena, bgame_ui_inspect_node_t* node, CF_JVal value) {
	bgame_ui_element_config_t* decl = barena_memalign(arena, sizeof(*decl), _Alignof(bgame_ui_element_config_t));
	*decl = parse_config(arena, cf_json_get(value, "config"));

	CF_JVal phase = cf_json_get(value, "transition");
	bgame_ui_transition_state_t* transition = NULL;
	if (cf_json_is_string(phase)) {
		transition = barena_memalign(arena, sizeof(*transition), _Alignof(bgame_ui_transition_state_t));
		*transition = (bgame_ui_transition_state_t){
			.phase = parse_bgame_ui_transition_phase(phase),
			.progress = cf_json_get_float(cf_json_get(value, "transition_progress")),
		};
	}

	*node = (bgame_ui_inspect_node_t){
		.id = parse_id(cf_json_get(value, "id")),
		.name = copy_string(arena, cf_json_get(value, "name")),
		.index = cf_json_get_u64(cf_json_get(value, "index")),
		.loc = parse_loc(arena, cf_json_get(value, "loc")),
		.def = parse_loc(arena, cf_json_get(value, "def")),
		.outlet = copy_string(arena, cf_json_get(value, "outlet")),
		.owner = parse_id(cf_json_get(value, "owner")),
		.decl = decl,
		.description = copy_string(arena, cf_json_get(value, "description")),
		.depth = cf_json_get_int(cf_json_get(value, "depth")),
		.num_descendants = cf_json_get_int(cf_json_get(value, "descendants")),
		.bounds = parse_rect(cf_json_get(value, "bounds")),
		.content = parse_rect(cf_json_get(value, "content")),
		.clip = parse_rect(cf_json_get(value, "clip")),
		.transition = transition,
		.problems = parse_problems(arena, cf_json_get(value, "problems")),
	};
}

static bool
link_nodes(bgame_ui_inspect_node_t* nodes, int num_nodes) {
	for (int i = 0; i < num_nodes; ++i) {
		bgame_ui_inspect_node_t* node = &nodes[i];
		int next = i + 1 + node->num_descendants;
		if (node->num_descendants < 0 || next > num_nodes) { return false; }

		node->first_child = node->num_descendants > 0 ? node + 1 : NULL;
		node->next_sibling = next < num_nodes && nodes[next].depth == node->depth ? &nodes[next] : NULL;
	}

	for (int i = num_nodes - 1; i >= 0; --i) {
		bgame_ui_inspect_node_t* node = &nodes[i];
		for (const bgame_ui_inspect_problem_t* problem = node->problems; problem != NULL; problem = problem->next) {
			++node->num_problems;
		}
		BGAME_UI_INSPECT_FOREACH_CHILD(child, node) {
			node->num_problems += child->num_problems;
		}
	}
	return nodes[0].num_descendants == num_nodes - 1;
}

static void
parse_tree(inspector_t* self) {
	CF_JDoc doc = cf_make_json(self->reply, barray_len(self->reply));
	CF_JVal root = doc.id != 0 ? cf_json_get_root(doc) : (CF_JVal){ 0 };
	if (!cf_json_is_array(root)) {
		BFMT_WARN("The game's ui_tree is not a JSON array");
		if (doc.id != 0) { cf_destroy_json(doc); }
		return;
	}

	barena_reset(&self->arena);
	self->tree = NULL;
	int num_nodes = cf_json_get_len(root);
	if (num_nodes == 0) {
		cf_destroy_json(doc);
		return;
	}

	bgame_ui_inspect_node_t* nodes = barena_memalign(
		&self->arena,
		sizeof(bgame_ui_inspect_node_t) * (size_t)num_nodes,
		_Alignof(bgame_ui_inspect_node_t)
	);
	int i = 0;
	for (CF_JIter itr = cf_json_iter(root); !cf_json_iter_done(itr); itr = cf_json_iter_next(itr)) {
		parse_node(&self->arena, &nodes[i++], cf_json_iter_val(itr));
	}
	self->num_commands = cf_json_get_int(cf_json_get(cf_json_array_at(root, 0), "commands"));
	cf_destroy_json(doc);

	if (!link_nodes(nodes, num_nodes)) {
		BFMT_WARN("The game's ui_tree does not nest");
		return;
	}
	self->tree = nodes;
}

static void
parse_inspect_event(inspector_t* self, const char* text, size_t len) {
	CF_JDoc doc = cf_make_json(text, len);
	if (doc.id == 0) {
		BFMT_WARN("The game's ui_inspect event is not JSON");
		return;
	}

	CF_JVal root = cf_json_get_root(doc);
	self->selected = parse_id(cf_json_get(root, "selected"));
	self->picking = cf_json_get_bool(cf_json_get(root, "picking"));
	cf_destroy_json(doc);
}

static bool
starts_with(const char* line, size_t len, const char* prefix) {
	size_t prefix_len = strlen(prefix);
	return len >= prefix_len && memcmp(line, prefix, prefix_len) == 0;
}

static void
handle_line(inspector_t* self, const char* line, size_t len) {
	if (starts_with(line, len, "| ")) {
		if (self->num_pending > 0 && self->pending[self->first_pending] == REPLY_TREE) {
			size_t old_len = barray_len(self->reply);
			barray_resize(self->reply, old_len + len - 1, bgame_default_allocator);
			memcpy(self->reply + old_len, line + 2, len - 2);
			self->reply[old_len + len - 2] = '\n';
		}
		return;
	}

	if (starts_with(line, len, "! ")) {
		if (starts_with(line, len, "! ui_inspect ")) {
			size_t prefix_len = strlen("! ui_inspect ");
			parse_inspect_event(self, line + prefix_len, len - prefix_len);
		}
		return;
	}

	if (self->num_pending == 0) { return; }

	reply_kind_t kind = self->pending[self->first_pending];
	self->first_pending = (self->first_pending + 1) % MAX_IN_FLIGHT;
	--self->num_pending;

	bool ok = starts_with(line, len, "ok");
	if (!ok) {
		snprintf(self->refusal, sizeof(self->refusal), "%.*s", (int)len, line);
		BFMT_WARN("The game refused a command: ", (const char*)self->refusal);
	}
	if (kind == REPLY_TREE) {
		self->tree_pending = false;
		if (ok) { parse_tree(self); }
		barray_resize(self->reply, 0, bgame_default_allocator);
	}
}

static void
read_lines(inspector_t* self) {
	char chunk[READ_CHUNK];
	while (true) {
		int num_bytes = bgame_rc_platform_read(self->handle, chunk, sizeof(chunk));
		if (num_bytes < 0) {
			disconnect(self);
			return;
		}
		if (num_bytes == 0) { break; }

		size_t old_len = barray_len(self->in);
		barray_resize(self->in, old_len + (size_t)num_bytes, bgame_default_allocator);
		memcpy(self->in + old_len, chunk, (size_t)num_bytes);
	}

	size_t len = barray_len(self->in);
	size_t start = 0;
	for (size_t i = 0; i < len && self->handle != 0; ++i) {
		if (self->in[i] != '\n') { continue; }

		handle_line(self, self->in + start, i - start);
		start = i + 1;
	}
	if (self->handle == 0) { return; }

	memmove(self->in, self->in + start, len - start);
	barray_resize(self->in, len - start, bgame_default_allocator);
}

static void
pump(inspector_t* self) {
	if (self->endpoint[0] == '\0') { return; }

	if (self->handle == 0) {
		if (cf_get_ticks() < self->retry_at) { return; }
		try_connect(self);
		if (self->handle == 0) { return; }
	}

	read_lines(self);
	if (self->handle == 0) { return; }

	if (!self->tree_pending) { SEND(self, REPLY_TREE, "ui_tree"); }
	flush(self);
}

static const bgame_ui_inspect_node_t*
target_tree(void* userdata) {
	inspector_t* self = userdata;
	return self->tree;
}

static bgame_ui_id_t
target_selected(void* userdata) {
	inspector_t* self = userdata;
	return self->selected;
}

static bool
target_picking(void* userdata) {
	inspector_t* self = userdata;
	return self->picking;
}

static int
target_num_commands(void* userdata) {
	inspector_t* self = userdata;
	return self->num_commands;
}

static void
target_select(void* userdata, bgame_ui_id_t id) {
	inspector_t* self = userdata;
	self->selected = id;
	SEND(self, REPLY_OTHER, "ui_select ", HEX_ID(id));
}

static void
target_hover(void* userdata, bgame_ui_id_t id) {
	inspector_t* self = userdata;
	if (id == self->hovered_sent) { return; }

	self->hovered_sent = id;
	SEND(self, REPLY_OTHER, "ui_hover ", HEX_ID(id));
}

static void
target_open(void* userdata, bgame_ui_loc_t loc) {
	inspector_t* self = userdata;
	SEND(self, REPLY_OTHER, "open_in_editor ", loc.file, ":", loc.line);
}

#define WRITE_PICK_FLAG(FLAG) if (flags & FLAG) { bfmt_print(&stream, " ", BGAME_UI_ENUM_NAME(BGAME_UI_PICK, #FLAG)); }

static void
target_pick_start(void* userdata, uint32_t flags) {
	inspector_t* self = userdata;
	if (!begin_command(self, REPLY_OTHER)) { return; }

	bfmt_stream_t stream = { .write = write_out, .userdata = self };
	bfmt_print(&stream, "ui_pick");
	BGAME_UI_PICK_FLAGS(WRITE_PICK_FLAG)
	bfmt_print(&stream, "\n");
}

static void
target_pick_stop(void* userdata) {
	inspector_t* self = userdata;
	SEND(self, REPLY_OTHER, "ui_pick_stop");
}

static void
draw(void) {
	ImGuiViewport* viewport = ImGui_GetMainViewport();
	ImGui_SetNextWindowPos(viewport->WorkPos, 0);
	ImGui_SetNextWindowSize(viewport->WorkSize, 0);
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration
		| ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoBringToFrontOnFocus;
	if (ImGui_Begin("Inspector", NULL, flags)) {
		if (inspector == NULL) {
			ImGui_TextWrapped("A reload changed the inspector's state: restart it");
		} else if (inspector->endpoint[0] == '\0') {
			ImGui_TextWrapped("No game: start with --connect=<endpoint>, as bgame_ui_inspect_remote does");
		} else {
			bool connected = inspector->handle != 0;
			if (connected) {
				ImGui_Text("%s", inspector->endpoint);
			} else {
				ImGui_TextDisabled("Waiting for %s", inspector->endpoint);
			}

			if (inspector->refusal[0] != '\0') {
				ImGui_TextColored((ImVec4){ 1.f, 0.35f, 0.35f, 1.f }, "%s", inspector->refusal);
				ImGui_SameLine();
				if (ImGui_SmallButton("Dismiss")) { inspector->refusal[0] = '\0'; }
			}

			ImGui_BeginDisabled(!connected);
			bgame_ui_imgui_inspector_render(inspector->view);
			ImGui_EndDisabled();
			if (connected) { flush(inspector); }
		}
	}
	ImGui_End();
}

static void
restore_window(void) {
	if (bgame_pref(inspector).width > 0 && bgame_pref(inspector).height > 0) {
		cf_app_set_size(bgame_pref(inspector).width, bgame_pref(inspector).height);
	}
	if (bgame_pref(inspector).placed) {
		cf_app_set_position(bgame_pref(inspector).x, bgame_pref(inspector).y);
	}
}

static void
save_window(void) {
	struct bgame_pref_inspector* prefs = &bgame_pref_edit(inspector);
	cf_app_get_size(&prefs->width, &prefs->height);
	cf_app_get_position(&prefs->x, &prefs->y);
	prefs->placed = true;
	bgame_pref_commit(inspector);
}

static void
start(int argc, const char** argv) {
	static const char connect_arg[] = "--connect=";
	static const char rc_arg[] = "--rc=";

	inspector = bgame_zalloc(sizeof(inspector_t), bgame_default_allocator);
	inspector_size = sizeof(inspector_t);
	barena_pool_init(&inspector->pool, ARENA_CHUNK);
	barena_init(&inspector->arena, &inspector->pool);
	inspector->view = bgame_ui_imgui_inspector_init((bgame_ui_inspect_target_t){
		.tree = BGAME_FN_WRAPPER(target_tree),
		.selected = BGAME_FN_WRAPPER(target_selected),
		.picking = BGAME_FN_WRAPPER(target_picking),
		.num_commands = BGAME_FN_WRAPPER(target_num_commands),
		.select = BGAME_FN_WRAPPER(target_select),
		.hover = BGAME_FN_WRAPPER(target_hover),
		.open = BGAME_FN_WRAPPER(target_open),
		.pick_start = BGAME_FN_WRAPPER(target_pick_start),
		.pick_stop = BGAME_FN_WRAPPER(target_pick_stop),
		.userdata = inspector,
	}, bgame_default_allocator);

	for (int i = 1; i < argc; ++i) {
		if (strncmp(argv[i], connect_arg, sizeof(connect_arg) - 1) == 0) {
			snprintf(inspector->endpoint, sizeof(inspector->endpoint), "%s", argv[i] + sizeof(connect_arg) - 1);
		} else if (strcmp(argv[i], "--rc") == 0) {
			bgame_rc_start((bgame_rc_options_t){ 0 });
		} else if (strncmp(argv[i], rc_arg, sizeof(rc_arg) - 1) == 0) {
			bgame_rc_start((bgame_rc_options_t){ .endpoint = argv[i] + sizeof(rc_arg) - 1 });
		}
	}
}

static void
init(int argc, const char** argv) {
	if (bgame_app_state() == BGAME_APP_INITIALIZING) {
		bgame_app_make(DEFAULT_WIDTH, DEFAULT_HEIGHT, CF_APP_OPTIONS_RESIZABLE_BIT, argv[0]);
		bgame_app_mount_user_dir();
		bgame_pref_open("/prefs.json");
		bgame_app_init_imgui();
		restore_window();
		start(argc, argv);
	}

	cf_app_set_present_mode(CF_PRESENT_MODE_VSYNC);
}

static void
update(void) {
	bgame_rc_update();
	cf_app_update(NULL);
	if (inspector != NULL) { pump(inspector); }
	draw();
	cf_app_draw_onto_screen(true);
}

static void
cleanup(void) {
	save_window();
	bgame_rc_stop();
	if (inspector != NULL) {
		if (inspector->handle != 0) { bgame_rc_platform_close(inspector->handle); }
		barray_free(inspector->in, bgame_default_allocator);
		barray_free(inspector->out, bgame_default_allocator);
		barray_free(inspector->reply, bgame_default_allocator);
		barena_reset(&inspector->arena);
		barena_pool_cleanup(&inspector->pool);
		bgame_ui_imgui_inspector_cleanup(inspector->view);
		bgame_free(inspector, bgame_default_allocator);
		inspector = NULL;
	}
	bgame_pref_close();
	bgame_app_destroy();
}

static void
check_reload(void) {
	bgame_rc_check_reload();
}

static void
before_reload(void) {
	bgame_rc_before_reload();
}

static void
after_reload(void) {
	bgame_rc_after_reload();
	if (inspector == NULL) { return; }

	if (inspector_size != sizeof(inspector_t)) {
		BFMT_ERROR("The inspector's state changed its size with the reload: restart the inspector");
		inspector = NULL;
		return;
	}
	inspector->tree = NULL;
}

BGAME_APP {
	.company = "bgame",
	.name = "bgame-inspector",
	.title = "UI inspector",
	.init = init,
	.update = update,
	.cleanup = cleanup,
	.check_reload = check_reload,
	.before_reload = before_reload,
	.after_reload = after_reload,
};

