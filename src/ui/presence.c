#include <bgame/ui/presence.h>

bool
bgame_ui_presence_open(bgame_ui_loc_t loc, bgame_ui_key_t key, bool present) {
	if (!key.rooted && key.name == NULL) {
		bgame_ui_report(loc, "An anonymous element cannot be a presence");
		return false;
	}
	bgame_ui_id_t id = bgame_ui_id_of(key);

	// Gone when never there, when it has no transition, or when its exit has run
	if (!present && (bgame_ui_transition_state(id) == NULL || bgame_ui_exited(id))) {
		return false;
	}

	bgame_ui_id_t open = bgame_ui_open(loc, key);
	if (!present) { bgame_ui_start_exit(open); }
	return true;
}

bool
bgame_ui_presence_configure(bgame_ui_element_config_t config) {
	bgame_ui_configure(config);
	return true;
}

void
bgame_ui_presence_close(void) {
	bgame_ui_close();
}
