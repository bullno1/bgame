#include "internal.h"
#include <bgame/reloadable.h>
#include <bgame/allocator/frame.h>
#include <bgame/editor.h>
#include <bfmt_log.h>
#include <string.h>
BGAME_VAR(bgame_ui_id_t, ui_inspect_selected) = 0;
BGAME_VAR(bool, ui_inspect_picking) = false;
BGAME_VAR(uint32_t, ui_inspect_pick_flags) = 0;
/*! The selection a cancelled pick goes back to */
BGAME_VAR(bgame_ui_id_t, ui_inspect_pick_restore) = 0;
/*! A lock swallows its press and the release that follows */
BGAME_VAR(bool, ui_inspect_swallowing) = false;
// Plain statics on purpose: per frame
static bgame_ui_id_t ui_inspect_hovered = 0;
static bgame_ui_id_t ui_inspect_picked = 0;
/*! A renderer called @ref bgame_ui_inspect_hover this frame */
static bool ui_inspect_shown = false;


bgame_ui_id_t
bgame_ui_inspect_highlight(void) {
	bool shown = ui_inspect_shown;
	bgame_ui_id_t hovered = ui_inspect_hovered;
	ui_inspect_shown = false;
	ui_inspect_hovered = 0;
	if (shown && hovered != 0) { return hovered; }
	if (shown || ui_inspect_picking) { return ui_inspect_selected; }
	return 0;
}

bool
bgame_ui_inspect_active(void) {
	return ui_inspect_shown || ui_inspect_picking;
}

void
bgame_ui_inspect_hover(bgame_ui_id_t id) {
	ui_inspect_shown = true;
	if (id != 0) { ui_inspect_hovered = id; }
}

// Picking {{{

void
bgame_ui_inspect_pick_start(uint32_t flags) {
	if (!ui_inspect_picking) { ui_inspect_pick_restore = ui_inspect_selected; }
	ui_inspect_picking = true;
	ui_inspect_pick_flags = flags;
}

void
bgame_ui_inspect_pick_stop(void) {
	ui_inspect_picking = false;
}

bool
bgame_ui_inspect_picking(void) {
	return ui_inspect_picking;
}

bgame_ui_id_t
bgame_ui_inspect_picked(void) {
	return ui_inspect_picked;
}

/*! The innermost element under the pointer, or the innermost named one, or the composite that owns it */
static bgame_ui_id_t
pick_candidate(const bgame_ui_id_t* over, int num_over) {
	const bgame_ui_tree_t* tree = bgame_ui_previous_tree();
	if (tree == NULL) { return 0; }
	bool named = ui_inspect_pick_flags & BGAME_UI_PICK_NAMED;
	const bgame_ui_node_t* found = NULL;
	for (int i = num_over - 1; i >= 0 && found == NULL; --i) {
		bgame_ui_node_t* const* slot = bhamt_get(&tree->index, over[i]);
		if (slot != NULL && (!named || (*slot)->name != NULL)) { found = *slot; }
	}
	if (found == NULL) { return 0; }
	if (!(ui_inspect_pick_flags & BGAME_UI_PICK_DEEP)) {
		// Up to an element nobody owns: the composite's root, or an outer composite's
		while (found->owner != 0) {
			bgame_ui_node_t* const* owner = bhamt_get(&tree->index, found->owner);
			if (owner == NULL) { break; }
			found = *owner;
		}
	}
	return found->id;
}

bool
bgame_ui_inspect_frame(const bgame_ui_frame_t* input, const bgame_ui_id_t* over, int num_over) {
	ui_inspect_picked = 0;
	if (ui_inspect_swallowing) {
		// Until the button that locked is up again, so the release lands nowhere either
		ui_inspect_swallowing = input->pointer_down || input->pointer_released;
		if (ui_inspect_swallowing) { return true; }
	}
	if (!ui_inspect_picking) { return false; }
	bool blocks = !(ui_inspect_pick_flags & BGAME_UI_PICK_PASS_POINTER);

	ui_inspect_selected = pick_candidate(over, num_over);
	if ((ui_inspect_pick_flags & BGAME_UI_PICK_CANCEL_ON_ALT) && input->pointer_alt_pressed) {
		ui_inspect_selected = ui_inspect_pick_restore;
		ui_inspect_picking = false;
	} else if ((ui_inspect_pick_flags & BGAME_UI_PICK_LOCK_ON_CLICK) && input->pointer_pressed) {
		ui_inspect_picked = ui_inspect_selected;
		ui_inspect_picking = false;
		ui_inspect_swallowing = blocks;
		if ((ui_inspect_pick_flags & BGAME_UI_PICK_EDIT) && ui_inspect_picked != 0) {
			bgame_ui_inspect_edit(ui_inspect_picked);
		}
	}
	return blocks;
}

// }}}

// Selection {{{

bgame_ui_id_t
bgame_ui_inspect_selected(void) {
	return ui_inspect_selected;
}

void
bgame_ui_inspect_select(bgame_ui_id_t id) {
	ui_inspect_selected = id;
}

bool
bgame_ui_inspect_edit(bgame_ui_id_t id) {
	const bgame_ui_tree_t* tree = bgame_ui_previous_tree();
	if (tree == NULL || id == 0) { return false; }
	bgame_ui_node_t* const* slot = bhamt_get(&tree->index, id);
	if (slot == NULL) { return false; }
	return bgame_open_in_editor((*slot)->loc.file, (*slot)->loc.line);
}

// }}}


// Names {{{

const char*
bgame_ui_sizing_name(const bgame_ui_sizing_t* sizing) {
	if (sizing->grow == 1.f && sizing->basis == BGAME_UI_BASIS_ZERO) { return "grow"; }
	if (sizing->grow != 0.f) { return "flex"; }
	switch (sizing->basis) {
		case BGAME_UI_BASIS_FIT: return "fit";
		case BGAME_UI_BASIS_ZERO: return "flex";
		case BGAME_UI_BASIS_VALUE: return "fixed";
		case BGAME_UI_BASIS_PERCENT: return "percent";
	}
	return "?";
}

// }}}

// Nodes {{{

static void
fill_node(bgame_ui_inspect_node_t* out, const bgame_ui_node_t* node, int depth, int num_descendants) {
	*out = (bgame_ui_inspect_node_t){
		.id = node->id,
		.name = node->name,
		.index = node->index,
		.loc = node->loc,
		.def = node->def,
		.outlet = node->outlet,
		.owner = node->owner,
		.decl = &node->decl,
		.description = node->description,
		.depth = depth,
		.num_descendants = num_descendants,
		.first_child = num_descendants > 0 ? out + 1 : NULL,
		.bounds = node->bounds,
		.content = node->content,
		.clip = node->clip,
		.transition = node->transition != NULL ? &node->transition_state : NULL,
		.problems = node->problems != NULL ? &node->problems->info : NULL,
	};

	for (const bgame_ui_inspect_problem_t* problem = out->problems; problem != NULL; problem = problem->next) {
		++out->num_problems;
	}
	BGAME_UI_INSPECT_FOREACH_CHILD(child, out) {
		out->num_problems += child->num_problems;
	}
}

/*! The children of a node after it, pre-order; returns the number written */
static int
flatten(bgame_ui_inspect_node_t* out, const bgame_ui_node_t* node, int depth) {
	int count = 0;
	bgame_ui_inspect_node_t* prev = NULL;
	for (const bgame_ui_node_t* child = node->first_child; child != NULL; child = child->next_sibling) {
		bgame_ui_inspect_node_t* slot = &out[count++];
		int num_descendants = flatten(out + count, child, depth + 1);
		fill_node(slot, child, depth, num_descendants);
		if (prev != NULL) { prev->next_sibling = slot; }
		prev = slot;
		count += num_descendants;
	}
	return count;
}

const bgame_ui_inspect_node_t*
bgame_ui_inspect_tree(void) {
	const bgame_ui_tree_t* tree = bgame_ui_previous_tree();
	if (tree == NULL) { return NULL; }
	bgame_ui_inspect_node_t* nodes = bgame_alloc_for_frame(
		sizeof(bgame_ui_inspect_node_t) * (size_t)(tree->num_nodes + 1),
		_Alignof(bgame_ui_inspect_node_t)
	);
	int count = flatten(nodes + 1, &tree->root, 1);
	fill_node(nodes, &tree->root, 0, count);
	return nodes;
}

const bgame_ui_inspect_node_t*
bgame_ui_inspect_find(const bgame_ui_inspect_node_t* tree, bgame_ui_id_t id) {
	if (tree == NULL || id == 0) { return NULL; }
	for (int i = 0; i < tree->num_descendants; ++i) {
		if (tree[1 + i].id == id) { return &tree[1 + i]; }
	}
	return NULL;
}

// }}}
