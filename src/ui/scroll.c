#include <bgame/ui/scroll.h>
#include <bgame/ui/focus.h>
#include <bminmax.h>
#include <math.h>

#define SCROLL_OVERSCAN 4
#define SCROLL_SETTLE_RATE 18.f
#define SCROLL_RANGE_SNAP 0.5f

typedef struct {
	int last;
	int requested;
	int step;
	int page;
	int page_anchor;
	int page_unsettled;
	float pending;
	float displacement;
	float item_height;
	bool started;
	bool has_request;
	bool follows_pointer;
	bgame_ui_scroll_range_t visible_range;
} scroll_state_t;

typedef struct {
	bgame_ui_id_t id;
	scroll_state_t* state;
	bgame_ui_layout_t group;
	int first;
	int end;
	int overscan;
	float gap;
	float view_top;
	float view_height;
	int begin_declared;
	int end_declared;
} scroll_t;

static BUI_STATE_TAG(scroll_state_t) scroll_state = BUI_STATE_TAG_INIT(scroll_state);
static BUI_CTX_TAG(scroll_t) scroll_ctx;

static bgame_ui_key_t
item_key(bgame_ui_id_t scroll, int index) {
	return BUI_KEY_UNDER(scroll, "Item", (uint64_t)index);
}

static bgame_ui_id_t
item_id(const scroll_t* scroll, int index) {
	return bgame_ui_id_of(item_key(scroll->id, index));
}

static bool
item_measured(const scroll_t* scroll, int index) {
	bgame_ui_rect_t bounds;
	return bgame_ui_bounds(item_id(scroll, index), &bounds);
}

static float
item_height(const scroll_t* scroll, int index) {
	bgame_ui_rect_t bounds = { .height = scroll->state->item_height };
	bgame_ui_bounds(item_id(scroll, index), &bounds);
	return bounds.height;
}

static float
item_advance(const scroll_t* scroll, int index) {
	bgame_ui_rect_t before, bounds;
	if (
		index > scroll->first
		&& bgame_ui_bounds(item_id(scroll, index - 1), &before)
		&& bgame_ui_bounds(item_id(scroll, index), &bounds)
	) {
		return bounds.y + bounds.height - before.y - before.height;
	}
	return item_height(scroll, index) + scroll->gap;
}

static float
items_height(const scroll_t* scroll, int first, int last) {
	float height = item_height(scroll, first);
	for (int index = first + 1; index <= last; ++index) { height += item_advance(scroll, index); }
	return height;
}

static int
first_declared(const scroll_t* scroll) {
	int index = scroll->state->last;
	if (index < scroll->first) { return scroll->first; }
	if (scroll->state->item_height == 0.f) { return BMAX(index - scroll->overscan, scroll->first); }

	float height = item_height(scroll, index);
	while (index > scroll->first && height < scroll->view_height) {
		height += item_advance(scroll, index);
		--index;
	}
	return BMAX(index - scroll->overscan, scroll->first);
}

static int
end_declared(const scroll_t* scroll) {
	return BMIN(scroll->state->last + 1 + scroll->overscan, scroll->end);
}

static int
index_of(const scroll_t* scroll, bgame_ui_id_t id) {
	int begin = first_declared(scroll);
	int end = end_declared(scroll);
	for (; id != 0 && id != scroll->id; id = bgame_ui_parent(id)) {
		for (int index = begin; index < end; ++index) {
			if (item_id(scroll, index) == id) { return index; }
		}
	}
	return -1;
}

static void
measure_items(const scroll_t* scroll) {
	float shortest = 0.f;
	for (int index = end_declared(scroll) - 1; index >= scroll->first; --index) {
		bgame_ui_rect_t bounds;
		if (bgame_ui_bounds(item_id(scroll, index), &bounds)) {
			shortest = shortest > 0.f ? cf_min(shortest, bounds.height) : bounds.height;
		} else if (index <= scroll->state->last) {
			break;
		}
	}
	if (shortest > 0.f) { scroll->state->item_height = shortest; }
}

static void
jump_to(scroll_state_t* state, int last) {
	state->last = last;
	state->displacement = 0.f;
}

static void
move_to(const scroll_t* scroll, int last) {
	scroll_state_t* state = scroll->state;
	while (state->last < last) {
		++state->last;
		state->displacement += item_advance(scroll, state->last);
	}
	while (state->last > last) {
		state->displacement -= item_advance(scroll, state->last);
		--state->last;
	}
}

static void
show_item(const scroll_t* scroll, int index) {
	int last = BMAX(scroll->state->last, index);
	while (last > index && items_height(scroll, index, last) > scroll->view_height) { --last; }
	move_to(scroll, last);
}

static int
show_page(const scroll_t* scroll, int anchor, int direction) {
	int bound = direction < 0 ? scroll->first : scroll->end - 1;
	int index = anchor;
	while (index != bound) {
		int next = index + direction;
		float height = items_height(scroll, BMIN(anchor, next), BMAX(anchor, next));
		if (index != anchor && height > scroll->view_height) { break; }
		index = next;
	}
	move_to(scroll, BMAX(anchor, index));
	return index;
}

static void
follow_end(const scroll_t* scroll) {
	scroll_state_t* state = scroll->state;
	int newest = scroll->end - 1;
	if (newest - state->last > scroll->overscan) { jump_to(state, newest); }
	while (state->last < newest && item_measured(scroll, state->last + 1)) {
		move_to(scroll, state->last + 1);
	}
}

static void
scroll_view(const scroll_t* scroll) {
	scroll_state_t* state = scroll->state;
	if (state->pending <= -1.f) {
		bool at_first = first_declared(scroll) == scroll->first
			&& items_height(scroll, scroll->first, state->last) <= scroll->view_height;
		if (at_first) {
			state->pending = 0.f;
		} else {
			state->pending += 1.f;
			move_to(scroll, state->last - 1);
		}
	} else if (state->pending >= 1.f) {
		if (state->last == scroll->end - 1) {
			state->pending = 0.f;
		} else {
			state->pending -= 1.f;
			move_to(scroll, state->last + 1);
		}
	}
}

static void
fill_view(const scroll_t* scroll) {
	const scroll_state_t* state = scroll->state;
	while (
		state->last < scroll->end - 1
		&& item_measured(scroll, state->last + 1)
		&& first_declared(scroll) == scroll->first
		&& items_height(scroll, scroll->first, state->last + 1) <= scroll->view_height
	) {
		move_to(scroll, state->last + 1);
	}
}

static void
refuse(int motion) {
	if (motion < 0) {
		bgame_ui_focus_refuse(BGAME_UI_FOCUS_UP, cf_v2(0.f, -1.f));
	} else {
		bgame_ui_focus_refuse(BGAME_UI_FOCUS_DOWN, cf_v2(0.f, 1.f));
	}
}

static void
update_scroll(const scroll_t* scroll, const bgame_ui_scroll_config_t* config) {
	scroll_state_t* state = scroll->state;
	int newest = scroll->end - 1;
	if (!state->started || state->last > newest) {
		state->started = true;
		jump_to(state, newest);
	}

	int step = state->step;
	int page = state->page;
	int unsettled = state->page_unsettled;
	float pending = state->pending;
	bool has_request = state->has_request;
	state->step = 0;
	state->page = 0;
	state->page_unsettled = 0;
	state->has_request = false;
	if (newest < scroll->first) {
		state->pending = 0.f;
		return;
	}
	measure_items(scroll);
	if (state->last < scroll->first && !config->follow_end) { jump_to(state, scroll->first); }

	int focused = index_of(scroll, bgame_ui_focus_id());
	bool navigating = focused >= 0 && bgame_ui_input_mode() == BGAME_UI_INPUT_NAVIGATION;

	if (has_request) {
		focused = BMIN(BMAX(state->requested, scroll->first), newest);
		if (focused < first_declared(scroll) || focused >= end_declared(scroll)) { jump_to(state, focused); }
		bgame_ui_focus_set(item_id(scroll, focused));
		navigating = true;
	} else if (step != 0 && focused >= 0) {
		int target = BMIN(BMAX(focused + step, scroll->first), newest);
		if (target == focused) { refuse(step); }
		focused = target;
		bgame_ui_focus_set_as(item_id(scroll, focused), BGAME_UI_FOCUS_CAUSE_NAVIGATION);
		navigating = true;
	} else if ((page != 0 || unsettled != 0) && focused >= 0) {
		if (unsettled != 0) {
			focused = show_page(scroll, BMAX(state->page_anchor, scroll->first), unsettled);
		}
		if (page != 0) {
			int direction = page < 0 ? -1 : 1;
			state->page = page - direction;
			state->page_anchor = focused;
			state->page_unsettled = direction;
			int target = show_page(scroll, focused, direction);
			if (target == focused) { refuse(direction); }
			focused = target;
		}
		bgame_ui_focus_set_as(item_id(scroll, focused), BGAME_UI_FOCUS_CAUSE_NAVIGATION);
		navigating = true;
	}

	if (pending != 0.f) { state->follows_pointer = true; }
	if (navigating || config->follow_end) { state->pending = 0.f; }
	if (navigating || focused < 0) { state->follows_pointer = false; }

	if (state->follows_pointer && index_of(scroll, bgame_ui_hovered()) >= 0) {
		bgame_ui_focus_set_as(bgame_ui_hovered(), BGAME_UI_FOCUS_CAUSE_POINTER);
	}

	if (navigating) {
		show_item(scroll, focused);
	} else if (config->follow_end) {
		follow_end(scroll);
	} else {
		scroll_view(scroll);
	}
	fill_view(scroll);
}

static void
settle_scroll(const scroll_t* scroll, float rate) {
	scroll_state_t* state = scroll->state;
	float limit = scroll->overscan * (state->item_height + scroll->gap);
	state->displacement = cf_clamp(state->displacement, -limit, limit) * expf(-rate * bgame_ui_dt());
	if (fabsf(state->displacement) < 0.5f) { state->displacement = 0.f; }
}

bgame_ui_id_t
bgame_ui_scroll_open(bgame_ui_loc_t loc, bgame_ui_key_t key) {
	return bgame_ui_composite_open(BUI_HERE(), loc, key);
}

void
bgame_ui_scroll_configure(bgame_ui_scroll_config_t config) {
	scroll_t scroll = {
		.id = bgame_ui_open_id(),
		.state = bgame_ui_state(scroll_state),
		.group = {
			.sizing = { BUI_GROW(), BUI_GROW() },
			.direction = BGAME_UI_TOP_TO_BOTTOM,
			.child_align = { config.element.layout.child_align.x, BGAME_UI_ALIGN_END },
			.child_gap = config.element.layout.child_gap,
		},
		.first = config.first,
		.end = config.end,
		.overscan = config.overscan > 0 ? config.overscan : SCROLL_OVERSCAN,
		.gap = config.element.layout.child_gap,
	};

	config.element.layout.direction = BGAME_UI_TOP_TO_BOTTOM;
	config.element.focus.kind = BGAME_UI_FOCUS_GROUP;
	bgame_ui_configure(config.element);

	bgame_ui_key_t view_key = BUI_KEY_UNDER(scroll.id, "View", 0);
	bgame_ui_rect_t view = { 0 };
	bgame_ui_bounds(bgame_ui_id_of(view_key), &view);
	scroll.view_top = view.y;
	scroll.view_height = view.height;

	update_scroll(&scroll, &config);
	settle_scroll(&scroll, config.settle_rate > 0.f ? config.settle_rate : SCROLL_SETTLE_RATE);
	scroll.begin_declared = first_declared(&scroll);
	scroll.end_declared = end_declared(&scroll);

	bgame_ui_begin(view_key, {
		.layout = {
			.sizing = { BUI_GROW(), BUI_GROW() },
			.direction = BGAME_UI_TOP_TO_BOTTOM,
		},
		.clip = {
			.vertical = true,
			.offset.y = scroll.state->displacement,
		},
	});
	*bgame_ui_push_ctx(scroll_ctx) = scroll;
}

void
bgame_ui_scroll_close(void) {
	bgame_ui_pop_ctx(scroll_ctx);
	bgame_ui_end();
	bgame_ui_composite_end();
}

static void
capture_visible_range(const scroll_t* scroll, int index) {
	bgame_ui_rect_t before, bounds;
	if (!bgame_ui_bounds(item_id(scroll, index), &bounds)) { return; }

	float top = bounds.y;
	if (index > scroll->first && bgame_ui_bounds(item_id(scroll, index - 1), &before)) {
		top = before.y + before.height;
	}
	float bottom = bounds.y + bounds.height;
	if (bottom <= top) { return; }

	bgame_ui_scroll_range_t* range = &scroll->state->visible_range;
	float view_top = scroll->view_top;
	float view_bottom = scroll->view_top + scroll->view_height;
	if (view_top < bottom && (view_top >= top || index == scroll->first)) {
		range->begin = index + (view_top - top < SCROLL_RANGE_SNAP ? 0.f : (view_top - top) / (bottom - top));
	}
	if (view_bottom > top && (view_bottom <= bottom || index == scroll->end - 1)) {
		range->end = index + (bottom - view_bottom < SCROLL_RANGE_SNAP ? 1.f : (view_bottom - top) / (bottom - top));
	}
}

bgame_ui_key_t
bgame_ui_scroll_item_key(int index) {
	return item_key(bgame_ui_peek_ctx(scroll_ctx)->id, index);
}

float
bgame_ui_scroll_displacement(void) {
	return bgame_ui_peek_ctx(scroll_ctx)->state->displacement;
}

bgame_ui_scroll_range_t
bgame_ui_scroll_visible_range(void) {
	const scroll_t* scroll = bgame_ui_peek_ctx(scroll_ctx);
	bgame_ui_scroll_range_t range = scroll->state->visible_range;
	return (bgame_ui_scroll_range_t){
		.begin = cf_clamp(range.begin, (float)scroll->first, (float)scroll->end),
		.end = cf_clamp(range.end, (float)scroll->first, (float)scroll->end),
	};
}

void
bgame_ui_scroll_focus(bgame_ui_id_t scroll, int index) {
	scroll_state_t* state = bgame_ui_state_of_ex(scroll, scroll_state, BGAME_UI_STATE_LATEST);
	if (state == NULL) { return; }
	state->requested = index;
	state->has_request = true;
}

void
bgame_ui_scroll_control(bgame_ui_id_t scroll, bgame_ui_scroll_control_t control) {
	scroll_state_t* state = bgame_ui_state_of_ex(scroll, scroll_state, BGAME_UI_STATE_LATEST);
	if (state == NULL) { return; }
	state->step += control.step;
	state->page += control.page;
	state->pending += control.slide;
}

int
bgame_ui_scroll_items_begin(void) {
	const scroll_t* scroll = bgame_ui_peek_ctx(scroll_ctx);
	bgame_ui_begin("InView", { .layout = scroll->group });
	bgame_ui_outlet_open("items");
	return scroll->begin_declared - 1;
}

bool
bgame_ui_scroll_items_next(int* index) {
	const scroll_t* scroll = bgame_ui_peek_ctx(scroll_ctx);
	++*index;
	if (*index == scroll->end_declared) {
		bgame_ui_outlet_close();
		bgame_ui_end();
		return false;
	}
	if (*index == scroll->state->last + 1) {
		bgame_ui_outlet_close();
		bgame_ui_end();
		bgame_ui_begin("BelowView", {
			.layout = {
				.sizing = { BUI_GROW(), BUI_FIXED(0.f) },
				.direction = BGAME_UI_TOP_TO_BOTTOM,
				.child_align.x = scroll->group.child_align.x,
				.child_gap = scroll->gap,
				.padding.top = scroll->gap,
			},
		});
		bgame_ui_outlet_open("items");
	}
	capture_visible_range(scroll, *index);
	return true;
}
