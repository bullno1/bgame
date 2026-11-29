#include <bgame/rc.h>
#include <bgame/entrypoint.h>
#include <bgame/ui/focus.h>
#include <bgame/ui/inspect.h>

typedef struct {
	const char* text;
} rc_json_text_t;

typedef struct {
	const bgame_ui_inspect_node_t* node;
	bgame_ui_id_t focused;
	bgame_ui_id_t hovered;
} rc_ui_node_t;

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
		"a parent comes before its descendants, boxes are [x, y, width, height] in UI units",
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
