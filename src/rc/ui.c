#include <bgame/rc.h>
#include <bgame/entrypoint.h>
#include <bgame/ui/focus.h>
#include <bgame/ui/inspect.h>
#include <cute_app.h>
#include <cute_input.h>
#include <stdlib.h>
#include "input.h"

typedef struct {
	const char* text;
} rc_json_text_t;

static const char* const rc_focus_flag_names[] = {
	"disabled",
	"autofocus",
	"default",
	"modal",
	"enterable",
	"wrap_h",
	"wrap_v",
};

typedef struct {
	const bgame_ui_inspect_node_t* node;
	bgame_ui_id_t focused;
	bgame_ui_id_t hovered;
} rc_ui_node_t;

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
	rc_json_enum(json, "basis", sizing->basis, bgame_ui_basis_name(sizing->basis));
	rc_json_float(json, "value", sizing->value);
	rc_json_float(json, "min", sizing->min);
	rc_json_float(json, "max", sizing->max);
	rc_json_float(json, "grow", sizing->grow);
	rc_json_end(json);
}

static void
rc_json_align2(rc_json_t* json, const char* key, bgame_ui_align2_t align) {
	rc_json_begin(json, key);
	rc_json_enum(json, "x", align.x, bgame_ui_align_name(align.x));
	rc_json_enum(json, "y", align.y, bgame_ui_align_name(align.y));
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
	rc_json_enum(&json, "direction", layout->direction, "top_to_bottom");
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
	rc_json_enum(&json, "attach", floating->attach, bgame_ui_attach_name(floating->attach));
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
	rc_json_enum(&json, "kind", focus->kind, focus->kind == BGAME_UI_FOCUS_GROUP ? "group" : "target");
	if (focus->flags != 0) {
		rc_json_field(&json, "flags");
		bfmt_print(ctx, "[");
		bool first = true;
		for (size_t i = 0; i < sizeof(rc_focus_flag_names) / sizeof(rc_focus_flag_names[0]); ++i) {
			if ((focus->flags & (UINT32_C(1) << i)) == 0) { continue; }

			bfmt_print(ctx, first ? "" : ",", RC_JSON_TEXT(rc_focus_flag_names[i]));
			first = false;
		}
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
		bfmt_print(ctx, ",\"transition\":", RC_JSON_TEXT(bgame_ui_transition_phase_name(node->transition->phase)));
	}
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
		((rc_ui_node_t){ .node = (NODE), .focused = bgame_ui_focus_id(), .hovered = bgame_ui_hovered() }), \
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

	bgame_rc_print(call, "[");
	for (int i = 0; i <= tree->num_descendants; ++i) {
		bgame_rc_print(call, RC_UI_NODE(&tree[i]), i < tree->num_descendants ? "," : "");
	}
	bgame_rc_print(call, "]");
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(ui_tree,
	.help = "ui_tree: the last finished UI tree, an array with an element a line in declaration order: "
		"a parent comes before its descendants, boxes are [x, y, width, height] in UI units, "
		"config is the element's declaration whole, where a field left out is zero and a pointer is true when set",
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
