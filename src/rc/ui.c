#include <bgame/rc.h>
#include <bgame/entrypoint.h>
#include <bgame/reloadable.h>
#include <bgame/allocator/frame.h>
#include <bgame/ui/focus.h>
#include <bgame/ui/inspect.h>
#include <bfmt_log.h>
#include <cute_app.h>
#include <cute_input.h>
#include <cute_time.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_error.h>
#include "input.h"
#include "internal.h"

typedef struct {
	const char* text;
} rc_json_text_t;

typedef struct {
	const bgame_ui_inspect_node_t* node;
	bgame_ui_id_t focused;
	bgame_ui_id_t hovered;
	int num_commands;
} rc_ui_node_t;

typedef struct {
	bool emitted;
	bgame_ui_id_t selected;
	bool picking;
	bgame_ui_id_t hovered;
	uint64_t launched_at;
} rc_ui_t;

#define RC_UI_LAUNCH_GUARD_SECONDS 3.

BGAME_PRIVATE_VAR(bgame_rc_ui, rc_ui_t, rc_ui)

typedef struct {
	bool aimed;
	float x;
	float y;
} rc_ui_aim_t;

#define RC_JSON_MAX_DEPTH 5

#define RC_HEX_ID(ID) bfmt((uint64_t)(ID), { .base = BFMT_BASE_HEX, .zero_pad = true, .layout.min_width = 16 })

static void
rc_write_json_chars(bfmt_ctx_t* ctx, const char* text) {
	for (const char* c = text; *c != '\0'; ++c) {
		if (*c == '"' || *c == '\\') {
			bfmt_write(ctx, "\\", 1);
			bfmt_write(ctx, c, 1);
		} else if ((unsigned char)*c < 0x20) {
			bfmt_print(ctx, "\\u", bfmt((int)*c, { .base = BFMT_BASE_HEX, .zero_pad = true, .layout.min_width = 4 }));
		} else {
			bfmt_write(ctx, c, 1);
		}
	}
}

static bfmt_formatter(rc_json_text_t, rc_format_json_text, bfmt_no_options_t) {
	(void)options;
	bfmt_write(ctx, "\"", 1);
	rc_write_json_chars(ctx, value.text);
	bfmt_write(ctx, "\"", 1);
}
bfmt_register_formatter(rc_json_text_t, rc_format_json_text, bfmt_no_options_t)

static bfmt_formatter(bgame_ui_id_t, rc_format_id, bfmt_no_options_t) {
	(void)options;
	bfmt_print(ctx, "\"", bfmt(value, { .base = BFMT_BASE_HEX, .zero_pad = true, .layout.min_width = 16 }), "\"");
}
bfmt_register_formatter(bgame_ui_id_t, rc_format_id, bfmt_no_options_t)

static bfmt_formatter(bgame_ui_loc_t, rc_format_loc, bfmt_no_options_t) {
	(void)options;
	bfmt_write(ctx, "\"", 1);
	rc_write_json_chars(ctx, bgame_project_file(value.file));
	bfmt_print(ctx, ":", value.line, "\"");
}
bfmt_register_formatter(bgame_ui_loc_t, rc_format_loc, bfmt_no_options_t)

static bfmt_formatter(bgame_ui_rect_t, rc_format_rect, bfmt_no_options_t) {
	(void)options;
	bfmt_print(
		ctx,
		"[", bfmt(value.x, { .style = BFMT_FLOAT_GENERAL }),
		",", bfmt(value.y, { .style = BFMT_FLOAT_GENERAL }),
		",", bfmt(value.width, { .style = BFMT_FLOAT_GENERAL }),
		",", bfmt(value.height, { .style = BFMT_FLOAT_GENERAL }),
		"]"
	);
}
bfmt_register_formatter(bgame_ui_rect_t, rc_format_rect, bfmt_no_options_t)

#define RC_JSON_TEXT(TEXT) bfmt_with(rc_format_json_text, ((rc_json_text_t){ TEXT }), { 0 })
#define RC_JSON_ID(ID) bfmt_with(rc_format_id, (ID), { 0 })
#define RC_JSON_LOC(LOC) bfmt_with(rc_format_loc, (LOC), { 0 })
#define RC_JSON_RECT(RECT) bfmt_with(rc_format_rect, (RECT), { 0 })

typedef struct {
	bfmt_ctx_t* ctx;
	const char* keys[RC_JSON_MAX_DEPTH];
	bool has_field[RC_JSON_MAX_DEPTH];
	int depth;
	int num_open;
} rc_json_t;

static void
rc_json_begin(rc_json_t* json, const char* key) {
	++json->depth;
	json->keys[json->depth] = key;
	json->has_field[json->depth] = false;
}

static void
rc_json_key(rc_json_t* json, int depth, const char* key) {
	bfmt_print(json->ctx, json->has_field[depth] ? "," : "", "\"", key, "\":");
	json->has_field[depth] = true;
}

static void
rc_json_field(rc_json_t* json, const char* key) {
	for (; json->num_open < json->depth; ++json->num_open) {
		rc_json_key(json, json->num_open, json->keys[json->num_open + 1]);
		bfmt_print(json->ctx, "{");
	}
	rc_json_key(json, json->depth, key);
}

static void
rc_json_end(rc_json_t* json) {
	if (json->num_open == json->depth) {
		bfmt_print(json->ctx, "}");
		--json->num_open;
	}
	--json->depth;
}

static void
rc_json_float(rc_json_t* json, const char* key, float value) {
	if (value == 0.f) { return; }

	rc_json_field(json, key);
	bfmt_print(json->ctx, bfmt(value, { .style = BFMT_FLOAT_GENERAL }));
}

static void
rc_json_v2(rc_json_t* json, const char* key, CF_V2 value) {
	if (value.x == 0.f && value.y == 0.f) { return; }

	rc_json_field(json, key);
	bfmt_print(
		json->ctx,
		"[", bfmt(value.x, { .style = BFMT_FLOAT_GENERAL }),
		",", bfmt(value.y, { .style = BFMT_FLOAT_GENERAL }),
		"]"
	);
}

static void
rc_json_flag(rc_json_t* json, const char* key, bool value) {
	if (!value) { return; }

	rc_json_field(json, key);
	bfmt_print(json->ctx, "true");
}

static void
rc_json_enum(rc_json_t* json, const char* key, int value, const char* name) {
	if (value == 0) { return; }

	rc_json_field(json, key);
	bfmt_print(json->ctx, RC_JSON_TEXT(name));
}

static void
rc_json_sizing(rc_json_t* json, const char* key, const bgame_ui_sizing_t* sizing) {
	rc_json_begin(json, key);
	rc_json_enum(json, "basis", sizing->basis, BGAME_UI_ENUM_NAME(BGAME_UI_BASIS, bgame_ui_basis_to_str(sizing->basis)));
	rc_json_float(json, "value", sizing->value);
	rc_json_float(json, "min", sizing->min);
	rc_json_float(json, "max", sizing->max);
	rc_json_float(json, "grow", sizing->grow);
	rc_json_end(json);
}

static void
rc_json_align2(rc_json_t* json, const char* key, bgame_ui_align2_t align) {
	rc_json_begin(json, key);
	rc_json_enum(json, "x", align.x, BGAME_UI_ENUM_NAME(BGAME_UI_ALIGN, bgame_ui_align_to_str(align.x)));
	rc_json_enum(json, "y", align.y, BGAME_UI_ENUM_NAME(BGAME_UI_ALIGN, bgame_ui_align_to_str(align.y)));
	rc_json_end(json);
}

static void
rc_json_transform(rc_json_t* json, const char* key, const bgame_ui_transform_t* transform) {
	rc_json_begin(json, key);
	rc_json_v2(json, "offset", transform->offset);
	rc_json_v2(json, "shrink", transform->shrink);
	rc_json_float(json, "rotation", transform->rotation);
	rc_json_float(json, "fade", transform->fade);
	rc_json_v2(json, "pivot", transform->pivot);
	rc_json_end(json);
}

#define RC_UI_WRITE_FOCUS_FLAG(FLAG) \
	if (focus->flags & FLAG) { \
		bfmt_print(ctx, first ? "" : ",", RC_JSON_TEXT(BGAME_UI_ENUM_NAME(BGAME_UI_FOCUS, #FLAG))); \
		first = false; \
	}

static void
rc_write_config(bfmt_ctx_t* ctx, const bgame_ui_element_config_t* config) {
	rc_json_t json = { .ctx = ctx, .has_field = { true } };
	rc_json_begin(&json, "config");

	const bgame_ui_layout_t* layout = &config->layout;
	rc_json_begin(&json, "layout");
	rc_json_begin(&json, "sizing");
	rc_json_sizing(&json, "width", &layout->sizing.width);
	rc_json_sizing(&json, "height", &layout->sizing.height);
	rc_json_end(&json);
	rc_json_enum(&json, "direction", layout->direction, BGAME_UI_ENUM_NAME(BGAME_UI, bgame_ui_direction_to_str(layout->direction)));
	rc_json_begin(&json, "padding");
	rc_json_float(&json, "left", layout->padding.left);
	rc_json_float(&json, "right", layout->padding.right);
	rc_json_float(&json, "top", layout->padding.top);
	rc_json_float(&json, "bottom", layout->padding.bottom);
	rc_json_end(&json);
	rc_json_float(&json, "child_gap", layout->child_gap);
	rc_json_align2(&json, "child_align", layout->child_align);
	rc_json_float(&json, "aspect_ratio", layout->aspect_ratio);
	rc_json_end(&json);

	const bgame_ui_clip_t* clip = &config->clip;
	rc_json_begin(&json, "clip");
	rc_json_flag(&json, "horizontal", clip->horizontal);
	rc_json_flag(&json, "vertical", clip->vertical);
	rc_json_v2(&json, "offset", clip->offset);
	rc_json_end(&json);

	const bgame_ui_floating_t* floating = &config->floating;
	rc_json_begin(&json, "floating");
	rc_json_enum(&json, "attach", floating->attach, BGAME_UI_ENUM_NAME(BGAME_UI_ATTACH, bgame_ui_attach_to_str(floating->attach)));
	if (floating->target != 0) {
		rc_json_field(&json, "target");
		bfmt_print(ctx, RC_JSON_ID(floating->target));
	}
	rc_json_begin(&json, "attach_points");
	rc_json_align2(&json, "element", floating->attach_points.element);
	rc_json_align2(&json, "target", floating->attach_points.target);
	rc_json_end(&json);
	rc_json_v2(&json, "offset", floating->offset);
	if (floating->z != 0) {
		rc_json_field(&json, "z");
		bfmt_print(ctx, (int)floating->z);
	}
	rc_json_flag(&json, "passthrough", floating->passthrough);
	rc_json_end(&json);

	const bgame_ui_content_t* content = &config->content;
	rc_json_begin(&json, "content");
	rc_json_flag(&json, "draw", content->draw != NULL);
	rc_json_flag(&json, "measure", content->measure != NULL);
	rc_json_flag(&json, "userdata", content->userdata != NULL);
	if (content->debug_name != NULL) {
		rc_json_field(&json, "debug_name");
		bfmt_print(ctx, RC_JSON_TEXT(content->debug_name));
	}
	rc_json_flag(&json, "describe", content->describe != NULL);
	rc_json_end(&json);

	const bgame_ui_focus_t* focus = &config->focus;
	rc_json_begin(&json, "focus");
	rc_json_enum(&json, "kind", focus->kind, BGAME_UI_ENUM_NAME(BGAME_UI_FOCUS, bgame_ui_focus_kind_to_str(focus->kind)));
	if (focus->flags != 0) {
		rc_json_field(&json, "flags");
		bfmt_print(ctx, "[");
		bool first = true;
		BGAME_UI_FOCUS_FLAGS(RC_UI_WRITE_FOCUS_FLAG)
		bfmt_print(ctx, "]");
	}
	if (focus->claims != 0) {
		rc_json_field(&json, "claims");
		bfmt_print(ctx, focus->claims);
	}
	rc_json_end(&json);

	const bgame_ui_transition_t* transition = &config->transition;
	rc_json_begin(&json, "transition");
	rc_json_float(&json, "duration", transition->duration);
	rc_json_flag(&json, "curve", transition->curve != NULL);
	rc_json_transform(&json, "enter", &transition->enter);
	rc_json_transform(&json, "exit", &transition->exit);
	rc_json_flag(&json, "exiting", transition->exiting);
	rc_json_end(&json);

	rc_json_begin(&json, "transform");
	rc_json_transform(&json, "value", &config->transform.value);
	rc_json_flag(&json, "snap", config->transform.snap);
	rc_json_end(&json);

	rc_json_end(&json);
}

static bfmt_formatter(rc_ui_node_t, rc_format_node, bfmt_no_options_t) {
	(void)options;
	const bgame_ui_inspect_node_t* node = value.node;

	bfmt_print(ctx, "{\"id\":", RC_JSON_ID(node->id));
	if (node->name != NULL) { bfmt_print(ctx, ",\"name\":", RC_JSON_TEXT(node->name)); }
	bfmt_print(ctx, ",\"index\":", node->index, ",\"depth\":", node->depth, ",\"descendants\":", node->num_descendants);
	if (node->loc.file != NULL) { bfmt_print(ctx, ",\"loc\":", RC_JSON_LOC(node->loc)); }
	if (node->def.file != NULL) { bfmt_print(ctx, ",\"def\":", RC_JSON_LOC(node->def)); }
	if (node->outlet != NULL) { bfmt_print(ctx, ",\"outlet\":", RC_JSON_TEXT(node->outlet)); }
	if (node->owner != 0) { bfmt_print(ctx, ",\"owner\":", RC_JSON_ID(node->owner)); }
	bfmt_print(
		ctx,
		",\"bounds\":", RC_JSON_RECT(node->bounds),
		",\"content\":", RC_JSON_RECT(node->content),
		",\"clip\":", RC_JSON_RECT(node->clip)
	);
	rc_write_config(ctx, node->decl);
	if (node->transition != NULL && node->transition->phase != BGAME_UI_TRANSITION_IDLE) {
		bfmt_print(
			ctx,
			",\"transition\":", RC_JSON_TEXT(BGAME_UI_ENUM_NAME(BGAME_UI_TRANSITION, bgame_ui_transition_phase_to_str(node->transition->phase))),
			",\"transition_progress\":", bfmt(node->transition->progress, { .style = BFMT_FLOAT_GENERAL })
		);
	}
	if (value.num_commands >= 0) { bfmt_print(ctx, ",\"commands\":", value.num_commands); }
	if (node->description != NULL) { bfmt_print(ctx, ",\"description\":", RC_JSON_TEXT(node->description)); }
	if (node->id != 0 && node->id == value.focused) { bfmt_print(ctx, ",\"focused\":true"); }
	if (node->id != 0 && node->id == value.hovered) { bfmt_print(ctx, ",\"hovered\":true"); }
	if (node->problems != NULL) {
		bfmt_print(ctx, ",\"problems\":[");
		for (const bgame_ui_inspect_problem_t* problem = node->problems; problem != NULL; problem = problem->next) {
			bfmt_print(ctx, problem != node->problems ? "," : "", "{\"message\":", RC_JSON_TEXT(problem->message));
			if (problem->loc.file != NULL) { bfmt_print(ctx, ",\"loc\":", RC_JSON_LOC(problem->loc)); }
			bfmt_print(ctx, "}");
		}
		bfmt_print(ctx, "]");
	}
	bfmt_print(ctx, "}");
}
bfmt_register_formatter(rc_ui_node_t, rc_format_node, bfmt_no_options_t)

#define RC_UI_NODE(NODE) \
	bfmt_with( \
		rc_format_node, \
		((rc_ui_node_t){ .node = (NODE), .focused = bgame_ui_focus_id(), .hovered = bgame_ui_hovered(), .num_commands = -1 }), \
		{ 0 } \
	)

static bgame_rc_status_t
rc_ui_tree(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] != '\0') { return bgame_rc_err(call, "usage: ui_tree"); }

	const bgame_ui_inspect_node_t* tree = bgame_ui_inspect_tree();
	if (tree == NULL) {
		bgame_rc_print(call, "[]");
		return BGAME_RC_OK;
	}

	int num_commands;
	bgame_ui_commands(&num_commands);
	bgame_rc_print(call, "[");
	bgame_rc_print(
		call,
		bfmt_with(
			rc_format_node,
			((rc_ui_node_t){ .node = tree, .focused = bgame_ui_focus_id(), .hovered = bgame_ui_hovered(), .num_commands = num_commands }),
			{ 0 }
		),
		tree->num_descendants > 0 ? "," : ""
	);
	for (int i = 1; i <= tree->num_descendants; ++i) {
		bgame_rc_print(call, RC_UI_NODE(&tree[i]), i < tree->num_descendants ? "," : "");
	}
	bgame_rc_print(call, "]");
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_tree,
	.help = "ui_tree: the last finished UI tree, an array with an element a line in declaration order: "
		"a parent comes before its descendants, boxes are [x, y, width, height] in UI units, "
		"config is the element's declaration whole, where a field left out is zero and a pointer is true when set; "
		"transition_progress goes from 0 to 1 through the phase; the root has commands, the count of draw commands of "
		"the last rendered frame",
	.output = BGAME_RC_JSON,
	.run = rc_ui_tree,
);

static bgame_rc_status_t
rc_ui_focus(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] != '\0') { return bgame_rc_err(call, "usage: ui_focus"); }

	bgame_ui_id_t id = bgame_ui_focus_id();
	if (id == 0) {
		bgame_rc_print(call, "null");
		return BGAME_RC_OK;
	}

	const bgame_ui_inspect_node_t* node = bgame_ui_inspect_find(bgame_ui_inspect_tree(), id);
	if (node != NULL) {
		bgame_rc_print(call, RC_UI_NODE(node));
	} else {
		bgame_rc_print(call, "{\"id\":", RC_JSON_ID(id), ",\"bounds\":", RC_JSON_RECT(bgame_ui_focus_bounds()), "}");
	}
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_focus,
	.help = "ui_focus: the focused element as ui_tree writes one, null without a focus",
	.output = BGAME_RC_JSON,
	.run = rc_ui_focus,
);

static bool
rc_parse_id(const char* text, bgame_ui_id_t* id) {
	char* end;
	*id = (bgame_ui_id_t)strtoull(text, &end, 16);
	return end != text && *end == '\0' && *id != 0;
}

static bool
rc_ui_in_transition(const bgame_ui_inspect_node_t* node) {
	if (node->decl->transition.exiting) { return true; }
	if (node->transition == NULL) { return false; }

	return node->transition->phase == BGAME_UI_TRANSITION_ENTERING
		|| node->transition->phase == BGAME_UI_TRANSITION_EXITING;
}

static bool
rc_ui_modal_leaving(const bgame_ui_inspect_node_t* tree) {
	int exiting_depth = -1;
	for (int i = 0; i <= tree->num_descendants; ++i) {
		const bgame_ui_inspect_node_t* node = &tree[i];
		if (node->depth <= exiting_depth) { exiting_depth = -1; }
		if (exiting_depth < 0 && node->decl->transition.exiting) { exiting_depth = node->depth; }
		if (exiting_depth < 0 || node->decl->focus.kind == BGAME_UI_FOCUS_NONE) { continue; }

		if (node->decl->focus.flags & BGAME_UI_FOCUS_MODAL) { return true; }
	}

	return false;
}

static bool
rc_ui_ready(const bgame_ui_inspect_node_t* tree, const bgame_ui_inspect_node_t* node) {
	if (rc_ui_modal_leaving(tree)) { return false; }

	int depth = node->depth;
	for (const bgame_ui_inspect_node_t* itr = node; itr >= tree; --itr) {
		if (itr->depth != depth) { continue; }

		if (rc_ui_in_transition(itr)) { return false; }
		--depth;
	}

	return true;
}

static bgame_rc_status_t
rc_ui_wait_ready(bgame_rc_call_t* call) {
	bgame_ui_id_t id;
	if (!rc_parse_id(bgame_rc_args(call), &id)) { return bgame_rc_err(call, "usage: ui_wait_ready <id>"); }

	const bgame_ui_inspect_node_t* tree = bgame_ui_inspect_tree();
	const bgame_ui_inspect_node_t* node = bgame_ui_inspect_find(tree, id);
	return node != NULL && rc_ui_ready(tree, node) ? BGAME_RC_OK : BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(ui_wait_ready,
	.help = "ui_wait_ready <id>: answer once the element is in the UI tree and takes input: neither it nor an "
		"element around it is entering or leaving, and no modal is leaving. An id is as ui_tree writes it",
	.run = rc_ui_wait_ready,
);

static bgame_rc_status_t
rc_ui_wait_gone(bgame_rc_call_t* call) {
	bgame_ui_id_t id;
	if (!rc_parse_id(bgame_rc_args(call), &id)) { return bgame_rc_err(call, "usage: ui_wait_gone <id>"); }

	return bgame_ui_declared(id) ? BGAME_RC_PENDING : BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_wait_gone,
	.help = "ui_wait_gone <id>: answer once the element is no longer in the UI tree. An id is as ui_tree writes it",
	.run = rc_ui_wait_gone,
);

static bool
rc_ui_aim(rc_ui_aim_t* aim, const bgame_ui_inspect_node_t* tree, const bgame_ui_inspect_node_t* node) {
	bgame_ui_rect_t clip = node->clip;
	if (clip.width <= 0.f || clip.height <= 0.f) { return false; }

	int width, height;
	cf_app_get_size(&width, &height);
	float scale_x = (float)width / tree->bounds.width;
	float scale_y = (float)height / tree->bounds.height;
	float x = aim->x / scale_x;
	float y = aim->y / scale_y;
	bool inside = x >= clip.x && x < clip.x + clip.width && y >= clip.y && y < clip.y + clip.height;
	if (!aim->aimed || !inside) {
		aim->aimed = true;
		aim->x = (clip.x + clip.width * 0.5f) * scale_x;
		aim->y = (clip.y + clip.height * 0.5f) * scale_y;
		bgame_rc_input_move_pointer(aim->x, aim->y);
		return false;
	}
	if (cf_mouse_x() != aim->x || cf_mouse_y() != aim->y) { return false; }

	int num_over;
	const bgame_ui_id_t* over = bgame_ui_over(&num_over);
	bool under = false;
	for (int i = 0; i < num_over; ++i) { under = under || over[i] == node->id; }
	if (!under) { return false; }

	bgame_ui_id_t target = 0;
	int depth = node->depth;
	for (const bgame_ui_inspect_node_t* itr = node; itr > tree && target == 0; --itr) {
		if (itr->depth != depth) { continue; }

		if (itr->decl->focus.kind == BGAME_UI_FOCUS_TARGET) { target = itr->id; }
		--depth;
	}

	return target != 0 ? bgame_ui_hovered() == target : !rc_ui_modal_leaving(tree);
}

static bgame_rc_status_t
rc_ui_click(bgame_rc_call_t* call) {
	bgame_ui_id_t id;
	if (!rc_parse_id(bgame_rc_args(call), &id)) { return bgame_rc_err(call, "usage: ui_click <id>"); }

	const bgame_ui_inspect_node_t* tree = bgame_ui_inspect_tree();
	const bgame_ui_inspect_node_t* node = bgame_ui_inspect_find(tree, id);
	if (node == NULL) { return bgame_rc_err(call, "no element ", RC_HEX_ID(id)); }

	rc_ui_aim_t* aim = bgame_rc_state(call, sizeof(rc_ui_aim_t));
	if (rc_ui_aim(aim, tree, node)) { return bgame_rc_input_click(call, CF_MOUSE_BUTTON_LEFT); }
	if (bgame_rc_clock(call, BGAME_RC_CLOCK_SECONDS) < BGAME_RC_INPUT_ACK_SECONDS) { return BGAME_RC_PENDING; }

	int num_over;
	const bgame_ui_id_t* over = bgame_ui_over(&num_over);
	return bgame_rc_err(
		call,
		"the pointer never landed on ", RC_HEX_ID(id),
		": over ", RC_HEX_ID(num_over > 0 ? over[num_over - 1] : 0),
		", hovered ", RC_HEX_ID(bgame_ui_hovered())
	);
}

BGAME_RC_COMMAND(ui_click,
	.help = "ui_click <id>: move the pointer onto the element, an id as ui_tree writes it, wait until the UI "
		"has the pointer on it, then click the left button as click does. An err says what the pointer "
		"is over and what is hovered instead, 0 for nothing",
	.run = rc_ui_click,
);

BGAME_RC_EVENT(ui_inspect,
	.help = "ui_inspect: the inspector's state, {\"selected\": an id as ui_tree writes it, 0 for none, \"picking\": a pick is on}. "
		"While a connection subscribes, the selection is highlighted and the element ui_hover names is too",
	.output = BGAME_RC_JSON,
	.retained = true,
);

void
bgame_rc_ui_update(void) {
	if (bgame_rc_subscribed(ui_inspect)) {
		bgame_ui_inspect_hover(rc_ui.hovered);
	} else {
		rc_ui.hovered = 0;
	}

	bgame_ui_id_t selected = bgame_ui_inspect_selected();
	bool picking = bgame_ui_inspect_picking();
	if (rc_ui.emitted && selected == rc_ui.selected && picking == rc_ui.picking) { return; }

	rc_ui.emitted = true;
	rc_ui.selected = selected;
	rc_ui.picking = picking;
	bgame_rc_emit(ui_inspect, "{\"selected\":", RC_JSON_ID(selected), ",\"picking\":", picking ? "true" : "false", "}");
}

void
bgame_rc_ui_stop(void) {
	rc_ui = (rc_ui_t){ 0 };
}

static bool
rc_parse_id_or_none(const char* text, bgame_ui_id_t* id) {
	char* end;
	*id = (bgame_ui_id_t)strtoull(text, &end, 16);
	return end != text && *end == '\0';
}

static bgame_rc_status_t
rc_ui_select(bgame_rc_call_t* call) {
	bgame_ui_id_t id;
	if (!rc_parse_id_or_none(bgame_rc_args(call), &id)) { return bgame_rc_err(call, "usage: ui_select <id>"); }

	bgame_ui_inspect_select(id);
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_select,
	.help = "ui_select <id>: make an element the inspector's selection, an id as ui_tree writes it, 0 for none",
	.run = rc_ui_select,
);

static bgame_rc_status_t
rc_ui_hover(bgame_rc_call_t* call) {
	bgame_ui_id_t id;
	if (!rc_parse_id_or_none(bgame_rc_args(call), &id)) { return bgame_rc_err(call, "usage: ui_hover <id>"); }

	rc_ui.hovered = id;
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_hover,
	.help = "ui_hover <id>: highlight an element as the inspector's row under the pointer, an id as ui_tree writes it, "
		"0 for none. It lasts while any connection subscribes to ui_inspect",
	.run = rc_ui_hover,
);

#define RC_UI_MATCH_PICK_FLAG(FLAG) \
	if ( \
		strlen(BGAME_UI_ENUM_NAME(BGAME_UI_PICK, #FLAG)) == len \
		&& SDL_strncasecmp(BGAME_UI_ENUM_NAME(BGAME_UI_PICK, #FLAG), word, len) == 0 \
	) { \
		flag = FLAG; \
	}

#define RC_UI_PICK_USAGE "ui_pick [lock_on_click] [cancel_on_alt] [named] [pass_pointer] [edit] [deep]"

static bgame_rc_status_t
rc_ui_pick(bgame_rc_call_t* call) {
	uint32_t flags = 0;
	const char* itr = bgame_rc_args(call);
	while (*itr != '\0') {
		while (*itr == ' ') { ++itr; }
		const char* word = itr;
		while (*itr != ' ' && *itr != '\0') { ++itr; }
		size_t len = (size_t)(itr - word);
		if (len == 0) { break; }

		uint32_t flag = 0;
		BGAME_UI_PICK_FLAGS(RC_UI_MATCH_PICK_FLAG)
		if (flag == 0) {
			return bgame_rc_err(call, "unknown flag ", bfmt(word, { .precision = bfmt_precision((int)len) }), ": usage: " RC_UI_PICK_USAGE);
		}
		flags |= flag;
	}

	bgame_ui_inspect_pick_start(flags);
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_pick,
	.help = RC_UI_PICK_USAGE ": start the inspector's pick as the Pick button does, with the flags of "
		"BGAME_UI_PICK_<flag> in any case: lock on a left press, cancel on a right press, skip anonymous elements, "
		"let the UI see the pointer, open the locked element in the editor, pick into composites",
	.run = rc_ui_pick,
);

static bgame_rc_status_t
rc_ui_pick_stop(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] != '\0') { return bgame_rc_err(call, "usage: ui_pick_stop"); }

	bgame_ui_inspect_pick_stop();
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_pick_stop,
	.help = "ui_pick_stop: stop the inspector's pick, keeping the selection it has",
	.run = rc_ui_pick_stop,
);

bool
bgame_ui_inspect_remote(void) {
#ifndef BGAME_INSPECTOR_PATH
	BFMT_WARN("The remote inspector is not built for this platform");
	return false;
#else
	if (!bgame_rc_start((bgame_rc_options_t){ 0 })) { return false; }
	if (bgame_rc_subscribed(ui_inspect)) { return true; }

	uint64_t now = cf_get_ticks();
	double since = (double)(now - rc_ui.launched_at) / (double)cf_get_tick_frequency();
	if (rc_ui.launched_at != 0 && since < RC_UI_LAUNCH_GUARD_SECONDS) { return true; }

	const char* path = BGAME_INSPECTOR_PATH;
	bgame_str_t connect = bgame_print("--connect=", bgame_rc_endpoint());
	const char* args[] = { path, connect.chars, NULL };
	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args);
	SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	SDL_Process* process = SDL_CreateProcessWithProperties(props);
	SDL_DestroyProperties(props);
	if (process == NULL) {
		BFMT_ERROR("Could not run the remote inspector ", path, ": ", SDL_GetError());
		return false;
	}

	SDL_DestroyProcess(process);
	rc_ui.launched_at = now;
	BFMT_INFO("Remote inspector started for ", bgame_rc_endpoint());
	return true;
#endif
}

static bgame_rc_status_t
rc_ui_inspect_remote(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] != '\0') { return bgame_rc_err(call, "usage: ui_inspect_remote"); }

	return bgame_ui_inspect_remote() ? BGAME_RC_OK : bgame_rc_err(call, "the remote inspector could not start, the log says why");
}

BGAME_RC_COMMAND(ui_inspect_remote,
	.help = "ui_inspect_remote: start bgame-inspector against this channel as bgame_ui_inspect_remote does; "
		"ok when one is already attached",
	.run = rc_ui_inspect_remote,
);
