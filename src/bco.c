#include <bgame/bco.h>

BGAME_VAR(bco_group_t, bgame_coros) = { 0 };

void
bgame_bco_check_reload(void) {
	bco_loc_t blocker;
	if (!bco_group_reloadable(&bgame_coros, &blocker)) {
		bgame_veto_reload_at(blocker.file, blocker.line);
	}
}

void
bgame_bco_before_reload(void) {
	bco_group_reload_begin(&bgame_coros);
}

void
bgame_bco_after_reload(void) {
	bco_group_reload_end(&bgame_coros);
}
