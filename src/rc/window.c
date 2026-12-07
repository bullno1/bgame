#include <bgame/rc.h>
#include <cute_app.h>
#include <stdlib.h>
#include "input.h"

typedef struct {
	bool asked;
	int width;
	int height;
} rc_window_size_t;

static bgame_rc_status_t
rc_window_size(bgame_rc_call_t* call) {
	rc_window_size_t* size = bgame_rc_state(call, sizeof(rc_window_size_t));
	if (!size->asked) {
		const char* text = bgame_rc_args(call);
		char* end;
		long width = strtol(text, &end, 10);
		bool valid = end != text;
		text = end;
		long height = strtol(text, &end, 10);
		valid = valid && end != text && *end == '\0' && width > 0 && height > 0;
		if (!valid) { return bgame_rc_err(call, "usage: window_size <width> <height>"); }

		size->asked = true;
		size->width = (int)width;
		size->height = (int)height;
		cf_app_set_size(size->width, size->height);
		return BGAME_RC_PENDING;
	}

	int width, height;
	cf_app_get_size(&width, &height);
	if (width == size->width && height == size->height) {
		return bgame_rc_ok(call, width, "x", height);
	}
	if (bgame_rc_clock(call, BGAME_RC_CLOCK_SECONDS) >= BGAME_RC_INPUT_ACK_SECONDS) {
		return bgame_rc_err(call, "the window is ", width, "x", height);
	}

	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(window_size,
	.help = "window_size <width> <height>: resize the window, in points, and answer with its size once it has that size, or with an err that says the size it has when the window system gives it another",
	.run = rc_window_size,
);
