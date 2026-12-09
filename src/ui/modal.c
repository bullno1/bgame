#include <bgame/ui/modal.h>
#include <bgame/ui/presence.h>
#include <bgame/ui/focus.h>
#include <bgame/reloadable.h>
#include <bfmt_log.h>

typedef struct {
	bgame_ui_id_t current;
	bool being_dismissed;
} modal_state_t;

BGAME_VAR(modal_state_t, bgame_ui_modal_state) = { 0 };

// The modal whose block is running
static BUI_CTX_TAG(bgame_ui_id_t) modal_ctx;

bool
bgame_ui_modal_active(void) {
	const modal_state_t* state = &bgame_ui_modal_state;
	return state->current != 0 && bgame_ui_declared(state->current);
}

void
bgame_ui_modal_dismiss(void) {
	modal_state_t* state = &bgame_ui_modal_state;
	bgame_ui_id_t open = *bgame_ui_peek_ctx(modal_ctx);
	bgame_ui_id_t id = open != 0 ? open : state->current;
	if (id == 0) {
		bgame_ui_report(BUI_AT_ELEMENT, "No modal to dismiss");
		return;
	}
	if (id != state->current) {
		bgame_ui_report(BUI_AT_ELEMENT, "Dismissing a modal that is not the open one");
		return;
	}
	state->being_dismissed = true;
	if (open != 0) { bgame_ui_start_exit(open); }
}

bool
bgame_ui_modal_is_being_dismissed(void) {
	if (*bgame_ui_peek_ctx(modal_ctx) == 0) {
		bgame_ui_report(BUI_AT_ELEMENT, "Not inside a modal");
		return false;
	}
	return bgame_ui_modal_state.being_dismissed;
}

bool
bgame_ui_modal_open(bgame_ui_loc_t loc, bgame_ui_key_t key) {
	modal_state_t* state = &bgame_ui_modal_state;
	bgame_ui_id_t id = bgame_ui_id_of(key);
	if (!bgame_ui_modal_active()) {
		state->current = id;
		state->being_dismissed = false;
	}
	if (state->current != id) {
		bgame_ui_report(loc, "Another modal is open");
		return false;
	}

	if (!bgame_ui_presence_open(loc, key, !state->being_dismissed)) {
		// The exit has run
		state->current = 0;
		state->being_dismissed = false;
		return false;
	}
	*bgame_ui_push_ctx(modal_ctx) = id;
	return true;
}

bool
bgame_ui_modal_configure(bgame_ui_element_config_t config) {
	config.floating.attach = BGAME_UI_ATTACH_ROOT;
	config.focus.kind = BGAME_UI_FOCUS_GROUP;
	config.focus.flags |= BGAME_UI_FOCUS_MODAL | BGAME_UI_FOCUS_AUTOFOCUS;
	return bgame_ui_presence_configure(config);
}

void
bgame_ui_modal_close(void) {
	bgame_ui_pop_ctx(modal_ctx);
	bgame_ui_presence_close();
}
