#include <bgame/rc.h>
#include <bgame/reloadable.h>
#include <bmacro.h>
#include <cute_defines.h>
#include <cute_joypad.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_stdinc.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "input.h"
#include "internal.h"

#define RC_MAX_GAMEPADS 4
#define RC_GAMEPAD_CHORD_MAX 8
#define RC_GAMEPAD_NAME_MAX 32
#define RC_GAMEPAD_AXIS_MAX 32767

static_assert(CF_JOYPAD_BUTTON_COUNT <= 32, "A button is a bit in a gamepad's held buttons");

typedef struct {
	SDL_JoystickID id;
	uint32_t buttons;
} rc_gamepad_t;

typedef struct {
	rc_gamepad_t pads[RC_MAX_GAMEPADS];
} rc_gamepads_t;

typedef struct {
	int pad;
	int count;
	int buttons[RC_GAMEPAD_CHORD_MAX];
	bool pressed[RC_GAMEPAD_CHORD_MAX];
} rc_gamepad_chord_t;

typedef struct {
	int pad;
	int count;
	int axes[CF_JOYPAD_AXIS_COUNT];
	int values[CF_JOYPAD_AXIS_COUNT];
} rc_gamepad_axes_t;

typedef struct {
	int pad;
	int player;
} rc_gamepad_plug_t;

typedef struct {
	int pad;
	uint32_t buttons;
	rc_gamepad_axes_t axes;
} rc_gamepad_released_t;

#define CF_ENUM(K, V) { #K, CF_##K },
static const bgame_rc_input_name_t rc_gamepad_button_names[] = { CF_JOYPAD_BUTTON_DEFS };
static const bgame_rc_input_name_t rc_gamepad_axis_names[] = { CF_JOYPAD_AXIS_DEFS };
#undef CF_ENUM

static const char rc_gamepad_button_prefix[] = "JOYPAD_BUTTON_";
static const char rc_gamepad_axis_prefix[] = "JOYPAD_AXIS_";

BGAME_PRIVATE_VAR(bgame_rc_gamepad, rc_gamepads_t, rc_gamepads)

static const char*
rc_gamepad_button_name(int button) {
	return bgame_rc_input_name_of(
		rc_gamepad_button_names, BCOUNT_OF(rc_gamepad_button_names), sizeof(rc_gamepad_button_prefix) - 1,
		button
	);
}

static const char*
rc_gamepad_axis_name(int axis) {
	return bgame_rc_input_name_of(
		rc_gamepad_axis_names, BCOUNT_OF(rc_gamepad_axis_names), sizeof(rc_gamepad_axis_prefix) - 1,
		axis
	);
}

static int
rc_gamepad_player(int index) {
	SDL_JoystickID id = rc_gamepads.pads[index].id;
	if (id == 0 || SDL_GetGamepadFromID(id) == NULL) { return -1; }

	int player = SDL_GetGamepadPlayerIndexForID(id);
	if (player < 0 || player >= CF_MAX_JOYPADS) { return -1; }

	return cf_joypad_is_connected(player) ? player : -1;
}

static bool
rc_gamepad_lingers(int player) {
	return cf_joypad_is_connected(player) && SDL_GetGamepadFromPlayerIndex(player) == NULL;
}

static bool
rc_gamepad_attach(int index) {
	char name[RC_GAMEPAD_NAME_MAX];
	SDL_snprintf(name, sizeof(name), "rc%d bgame gamepad", index);
	SDL_VirtualJoystickDesc desc = {
		.version = sizeof(desc),
		.type = SDL_JOYSTICK_TYPE_GAMEPAD,
		.naxes = SDL_GAMEPAD_AXIS_COUNT,
		.nbuttons = SDL_GAMEPAD_BUTTON_COUNT,
		.name = name,
	};
	SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
	if (id == 0) { return false; }

	rc_gamepads.pads[index] = (rc_gamepad_t){ .id = id };
	return true;
}

static void
rc_gamepad_detach(int index) {
	SDL_DetachVirtualJoystick(rc_gamepads.pads[index].id);
	rc_gamepads.pads[index] = (rc_gamepad_t){ 0 };
}

void
bgame_rc_gamepad_stop(void) {
	for (int i = 0; i < RC_MAX_GAMEPADS; ++i) {
		if (rc_gamepads.pads[i].id != 0) { rc_gamepad_detach(i); }
	}
}

static void
rc_gamepad_push_button(int index, int button, bool down) {
	rc_gamepad_t* pad = &rc_gamepads.pads[index];
	uint32_t bit = UINT32_C(1) << button;
	pad->buttons = down ? pad->buttons | bit : pad->buttons & ~bit;

	SDL_Event event = {
		.gbutton = {
			.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP,
			.which = pad->id,
			.button = (Uint8)button,
			.down = down,
		},
	};
	SDL_PushEvent(&event);
}

static void
rc_gamepad_push_axis(int index, int axis, int value) {
	SDL_Event event = {
		.gaxis = {
			.type = SDL_EVENT_GAMEPAD_AXIS_MOTION,
			.which = rc_gamepads.pads[index].id,
			.axis = (Uint8)axis,
			.value = (Sint16)value,
		},
	};
	SDL_PushEvent(&event);
}

static bool
rc_gamepad_held(int index, int button) {
	return (rc_gamepads.pads[index].buttons & (UINT32_C(1) << button)) != 0;
}

static bool
rc_gamepad_selected(bgame_rc_call_t* call, int* index) {
	*index = *bgame_rc_gamepad_selection(call);
	if (rc_gamepads.pads[*index].id != 0) { return true; }

	bgame_rc_err(call, "gamepad ", *index, " is not plugged");
	return false;
}

static bgame_rc_status_t
rc_gamepad_select(bgame_rc_call_t* call) {
	int* selection = bgame_rc_gamepad_selection(call);
	const char* text = bgame_rc_args(call);
	if (text[0] != '\0') {
		char* end;
		long index = strtol(text, &end, 10);
		if (end == text || *end != '\0' || index < 0 || index >= RC_MAX_GAMEPADS) {
			return bgame_rc_err(
				call, "usage: gamepad_select [<index>], an index below ", RC_MAX_GAMEPADS
			);
		}

		*selection = (int)index;
	}

	return bgame_rc_ok(call, *selection);
}

BGAME_RC_COMMAND(gamepad_select,
	.help = "gamepad_select [<index>]: make the gamepad of that index, below "
		BSTRINGIFY(RC_MAX_GAMEPADS) ", the one the gamepad commands of this connection act on, "
		"and answer with the index, which is 0 until one is selected",
	.run = rc_gamepad_select,
);

static rc_gamepad_plug_t*
rc_gamepad_plug_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_gamepad_plug_t));
}

bco_static(void, rc_gamepad_wait_plugged, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(TAKEN)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(TAKEN) bco_wait_until(
		rc_gamepad_player(rc_gamepad_plug_of(bco_arg(call))->pad) >= 0
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_gamepad_player(rc_gamepad_plug_of(bco_arg(call))->pad) >= 0) {
		bgame_rc_ok(bco_arg(call), rc_gamepad_player(rc_gamepad_plug_of(bco_arg(call))->pad));
	} else {
		if (rc_gamepads.pads[rc_gamepad_plug_of(bco_arg(call))->pad].id != 0) {
			rc_gamepad_detach(rc_gamepad_plug_of(bco_arg(call))->pad);
		}
		bgame_rc_err(bco_arg(call), "the app never took the gamepad");
	}

	bco_end
}

static bgame_rc_status_t
rc_gamepad_plug(bgame_rc_call_t* call) {
	if (!SDL_WasInit(SDL_INIT_GAMEPAD)) { return bgame_rc_err(call, "the app has no gamepads: SDL's are off"); }

	int index = *bgame_rc_gamepad_selection(call);
	if (rc_gamepads.pads[index].id == 0 && !rc_gamepad_attach(index)) {
		return bgame_rc_err(call, "no gamepad could be attached: ", SDL_GetError());
	}

	*rc_gamepad_plug_of(call) = (rc_gamepad_plug_t){ .pad = index };
	bgame_rc_spawn(call, rc_gamepad_wait_plugged);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(gamepad_plug,
	.help = "gamepad_plug: plug the selected gamepad in, a virtual one of this channel, and answer "
		"with the player the app made it once it has one, at once when it is plugged in already",
	.run = rc_gamepad_plug,
);

bco_static(void, rc_gamepad_wait_unplugged, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(GONE)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(GONE) bco_wait_until(
		!rc_gamepad_lingers(rc_gamepad_plug_of(bco_arg(call))->player)
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_gamepad_lingers(rc_gamepad_plug_of(bco_arg(call))->player)) {
		bgame_rc_err(bco_arg(call), "the app never let go of the gamepad");
	}

	bco_end
}

static bgame_rc_status_t
rc_gamepad_unplug(bgame_rc_call_t* call) {
	int index = *bgame_rc_gamepad_selection(call);
	if (rc_gamepads.pads[index].id == 0) { return BGAME_RC_OK; }

	int player = rc_gamepad_player(index);
	rc_gamepad_detach(index);
	if (player < 0) { return BGAME_RC_OK; }

	*rc_gamepad_plug_of(call) = (rc_gamepad_plug_t){ .pad = index, .player = player };
	bgame_rc_spawn(call, rc_gamepad_wait_unplugged);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(gamepad_unplug,
	.help = "gamepad_unplug: unplug the selected gamepad, whatever it holds, and answer once the app "
		"has let go of it, at once when it is not plugged in",
	.run = rc_gamepad_unplug,
);

static rc_gamepad_chord_t*
rc_gamepad_chord_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_gamepad_chord_t));
}

static bool
rc_gamepad_parse_chord(bgame_rc_call_t* call, const char* usage, rc_gamepad_chord_t* chord) {
	if (!rc_gamepad_selected(call, &chord->pad)) { return false; }

	const char* text = bgame_rc_args(call);
	if (text[0] == '\0') {
		bgame_rc_err(call, "usage: ", usage);
		return false;
	}

	while (text != NULL) {
		char name[BGAME_RC_INPUT_NAME_MAX];
		bgame_rc_input_next_name(&text, name);

		int button;
		bool known = bgame_rc_input_find_name(
			rc_gamepad_button_names, BCOUNT_OF(rc_gamepad_button_names), sizeof(rc_gamepad_button_prefix) - 1,
			name, strlen(name),
			&button
		);
		if (!known || button < 0 || button >= CF_JOYPAD_BUTTON_COUNT) {
			bgame_rc_err(call, "unknown button: ", (const char*)name);
			return false;
		}

		if (chord->count == RC_GAMEPAD_CHORD_MAX) {
			bgame_rc_err(call, "more than ", RC_GAMEPAD_CHORD_MAX, " buttons");
			return false;
		}
		chord->buttons[chord->count] = button;
		++chord->count;
	}

	return true;
}

static void
rc_gamepad_press(rc_gamepad_chord_t* chord, int index) {
	if (rc_gamepads.pads[chord->pad].id == 0) { return; }
	if (rc_gamepad_held(chord->pad, chord->buttons[index])) { return; }

	rc_gamepad_push_button(chord->pad, chord->buttons[index], true);
	chord->pressed[index] = true;
}

static void
rc_gamepad_release_chord(rc_gamepad_chord_t* chord, bool only_pressed) {
	for (int i = chord->count - 1; i >= 0; --i) {
		if (only_pressed && !chord->pressed[i]) { continue; }
		if (!rc_gamepad_held(chord->pad, chord->buttons[i])) { continue; }

		rc_gamepad_push_button(chord->pad, chord->buttons[i], false);
	}
}

static bool
rc_gamepad_button_down(const rc_gamepad_chord_t* chord, int index) {
	int player = rc_gamepad_player(chord->pad);
	return player >= 0 && cf_joypad_button_down(player, (CF_JoypadButton)chord->buttons[index]);
}

static bool
rc_gamepad_chord_released(const rc_gamepad_chord_t* chord) {
	for (int i = 0; i < chord->count; ++i) {
		if (chord->pressed[i] && rc_gamepad_button_down(chord, i)) { return false; }
	}

	return true;
}

bco_static(void, rc_gamepad_tap, bgame_rc_call_t* call) {
	bco_vars(
		int next;
		double deadline;
	)
	bco_yield_points(DOWN, UP)
	bco_begin

	for (bco_var(next) = 0; bco_var(next) < rc_gamepad_chord_of(bco_arg(call))->count; ++bco_var(next)) {
		rc_gamepad_press(rc_gamepad_chord_of(bco_arg(call)), bco_var(next));
		bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
		bco_at(DOWN) bco_wait_until(
			rc_gamepad_button_down(rc_gamepad_chord_of(bco_arg(call)), bco_var(next))
			|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
		);
		if (!rc_gamepad_button_down(rc_gamepad_chord_of(bco_arg(call)), bco_var(next))) {
			bgame_rc_err(
				bco_arg(call),
				"the app never saw ",
				rc_gamepad_button_name(rc_gamepad_chord_of(bco_arg(call))->buttons[bco_var(next)]),
				" down"
			);
			bco_return();
		}
	}

	rc_gamepad_release_chord(rc_gamepad_chord_of(bco_arg(call)), true);
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(UP) bco_wait_until(
		rc_gamepad_chord_released(rc_gamepad_chord_of(bco_arg(call)))
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (!rc_gamepad_chord_released(rc_gamepad_chord_of(bco_arg(call)))) {
		bgame_rc_err(bco_arg(call), "the app never saw the buttons released");
	}

	bco_end

	rc_gamepad_release_chord(rc_gamepad_chord_of(bco_arg(call)), true);
}

static bgame_rc_status_t
rc_gamepad_button(bgame_rc_call_t* call) {
	if (!rc_gamepad_parse_chord(call, "gamepad_button <button>[+<button>...]", rc_gamepad_chord_of(call))) {
		return BGAME_RC_ERR;
	}

	bgame_rc_spawn(call, rc_gamepad_tap);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(gamepad_button,
	.help = "gamepad_button <button>[+<button>...]: press the buttons of the selected gamepad in "
		"order, each once the app has seen the one before down, release them together and answer "
		"once it has seen them up. A button is the <name> of CF_JOYPAD_BUTTON_<name> in any case: "
		"a, dpad_up, leftshoulder+a",
	.run = rc_gamepad_button,
);

static int
rc_gamepad_first_up(const rc_gamepad_chord_t* chord) {
	for (int i = 0; i < chord->count; ++i) {
		if (!rc_gamepad_button_down(chord, i)) { return i; }
	}

	return chord->count;
}

bco_static(void, rc_gamepad_hold_buttons, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
		bool held;
	)
	bco_yield_points(DOWN)
	bco_begin

	for (int i = 0; i < rc_gamepad_chord_of(bco_arg(call))->count; ++i) {
		rc_gamepad_press(rc_gamepad_chord_of(bco_arg(call)), i);
	}
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(DOWN) bco_wait_until(
		rc_gamepad_first_up(rc_gamepad_chord_of(bco_arg(call))) == rc_gamepad_chord_of(bco_arg(call))->count
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	bco_var(held) =
		rc_gamepad_first_up(rc_gamepad_chord_of(bco_arg(call))) == rc_gamepad_chord_of(bco_arg(call))->count;
	if (!bco_var(held)) {
		bgame_rc_err(
			bco_arg(call),
			"the app never saw ",
			rc_gamepad_button_name(
				rc_gamepad_chord_of(bco_arg(call))->buttons[rc_gamepad_first_up(rc_gamepad_chord_of(bco_arg(call)))]
			),
			" down"
		);
	}

	bco_end

	if (!bco_var(held)) { rc_gamepad_release_chord(rc_gamepad_chord_of(bco_arg(call)), true); }
}

static bgame_rc_status_t
rc_gamepad_hold(bgame_rc_call_t* call) {
	if (!rc_gamepad_parse_chord(call, "gamepad_hold <button>[+<button>...]", rc_gamepad_chord_of(call))) {
		return BGAME_RC_ERR;
	}

	bgame_rc_spawn(call, rc_gamepad_hold_buttons);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(gamepad_hold,
	.help = "gamepad_hold <button>[+<button>...]: press the buttons of the selected gamepad, all on "
		"this frame, keep them down until a gamepad_release and answer once the app has seen them "
		"down",
	.run = rc_gamepad_hold,
);

static rc_gamepad_axes_t*
rc_gamepad_axes_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_gamepad_axes_t));
}

static int
rc_gamepad_unread_axis(const rc_gamepad_axes_t* axes) {
	int player = rc_gamepad_player(axes->pad);
	for (int i = 0; i < axes->count; ++i) {
		bool read = player >= 0 && cf_joypad_axis(player, (CF_JoypadAxis)axes->axes[i]) == axes->values[i];
		if (!read) { return i; }
	}

	return -1;
}

static rc_gamepad_released_t*
rc_gamepad_released_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_gamepad_released_t));
}

static int
rc_gamepad_first_down(const rc_gamepad_released_t* released) {
	int player = rc_gamepad_player(released->pad);
	if (player < 0) { return CF_JOYPAD_BUTTON_COUNT; }

	for (int button = 0; button < CF_JOYPAD_BUTTON_COUNT; ++button) {
		bool in_set = (released->buttons >> button & 1) != 0;
		if (in_set && cf_joypad_button_down(player, (CF_JoypadButton)button)) { return button; }
	}

	return CF_JOYPAD_BUTTON_COUNT;
}

bco_static(void, rc_gamepad_await_release, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(UP)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(UP) bco_wait_until(
		(
			rc_gamepad_first_down(rc_gamepad_released_of(bco_arg(call))) == CF_JOYPAD_BUTTON_COUNT
			&& rc_gamepad_unread_axis(&rc_gamepad_released_of(bco_arg(call))->axes) < 0
		)
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_gamepad_first_down(rc_gamepad_released_of(bco_arg(call))) != CF_JOYPAD_BUTTON_COUNT) {
		bgame_rc_err(
			bco_arg(call),
			"the app never saw ",
			rc_gamepad_button_name(rc_gamepad_first_down(rc_gamepad_released_of(bco_arg(call)))),
			" released"
		);
	} else if (rc_gamepad_unread_axis(&rc_gamepad_released_of(bco_arg(call))->axes) >= 0) {
		bgame_rc_err(
			bco_arg(call),
			"the app never read ",
			rc_gamepad_axis_name(
				rc_gamepad_released_of(bco_arg(call))->axes.axes[
					rc_gamepad_unread_axis(&rc_gamepad_released_of(bco_arg(call))->axes)
				]
			),
			" back at 0"
		);
	}

	bco_end
}

static bgame_rc_status_t
rc_gamepad_release(bgame_rc_call_t* call) {
	rc_gamepad_released_t* released = rc_gamepad_released_of(call);
	if (bgame_rc_args(call)[0] == '\0') {
		if (!rc_gamepad_selected(call, &released->pad)) { return BGAME_RC_ERR; }

		released->buttons = rc_gamepads.pads[released->pad].buttons;
		for (int button = CF_JOYPAD_BUTTON_COUNT - 1; button >= 0; --button) {
			if (rc_gamepad_held(released->pad, button)) { rc_gamepad_push_button(released->pad, button, false); }
		}

		released->axes.pad = released->pad;
		released->axes.count = CF_JOYPAD_AXIS_COUNT;
		for (int axis = 0; axis < CF_JOYPAD_AXIS_COUNT; ++axis) {
			released->axes.axes[axis] = axis;
			rc_gamepad_push_axis(released->pad, axis, 0);
		}
	} else {
		rc_gamepad_chord_t chord = { 0 };
		if (!rc_gamepad_parse_chord(call, "gamepad_release [<button>[+<button>...]]", &chord)) {
			return BGAME_RC_ERR;
		}

		released->pad = chord.pad;
		for (int i = 0; i < chord.count; ++i) {
			if (rc_gamepad_held(chord.pad, chord.buttons[i])) { released->buttons |= UINT32_C(1) << chord.buttons[i]; }
		}
		rc_gamepad_release_chord(&chord, false);
	}

	bgame_rc_spawn(call, rc_gamepad_await_release);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(gamepad_release,
	.help = "gamepad_release [<button>[+<button>...]]: release held buttons of the selected gamepad and "
		"answer once the app has seen them up; without an argument every held button, and every "
		"axis goes back to 0, which the app has read by the answer",
	.run = rc_gamepad_release,
);

bco_static(void, rc_gamepad_wait_axes, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(READ)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(READ) bco_wait_until(
		rc_gamepad_unread_axis(rc_gamepad_axes_of(bco_arg(call))) < 0
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_gamepad_unread_axis(rc_gamepad_axes_of(bco_arg(call))) >= 0) {
		bgame_rc_err(
			bco_arg(call),
			"the app never read ",
			rc_gamepad_axis_name(
				rc_gamepad_axes_of(bco_arg(call))->axes[rc_gamepad_unread_axis(rc_gamepad_axes_of(bco_arg(call)))]
			),
			" at its value"
		);
	}

	bco_end
}

static bgame_rc_status_t
rc_gamepad_axis(bgame_rc_call_t* call) {
	static const char usage[] = "usage: gamepad_axis <axis> <value> [<axis> <value>...]";

	rc_gamepad_axes_t* axes = rc_gamepad_axes_of(call);
	if (!rc_gamepad_selected(call, &axes->pad)) { return BGAME_RC_ERR; }

	const char* text = bgame_rc_args(call);
	while (true) {
		while (*text == ' ' || *text == '\t') { ++text; }
		if (*text == '\0') { break; }

		size_t len = strcspn(text, " \t");
		int axis;
		bool known = bgame_rc_input_find_name(
			rc_gamepad_axis_names, BCOUNT_OF(rc_gamepad_axis_names), sizeof(rc_gamepad_axis_prefix) - 1,
			text, len,
			&axis
		);
		if (!known || axis < 0 || axis >= CF_JOYPAD_AXIS_COUNT) {
			char name[BGAME_RC_INPUT_NAME_MAX];
			SDL_snprintf(name, sizeof(name), "%.*s", (int)len, text);
			return bgame_rc_err(call, "unknown axis: ", (const char*)name);
		}
		text += len;

		char* end;
		float value = strtof(text, &end);
		if (end == text || (*end != '\0' && *end != ' ' && *end != '\t')) { return bgame_rc_err(call, usage); }
		text = end;

		bool trigger = axis == CF_JOYPAD_AXIS_TRIGGERLEFT || axis == CF_JOYPAD_AXIS_TRIGGERRIGHT;
		if (!(value >= (trigger ? 0.f : -1.f) && value <= 1.f)) {
			return bgame_rc_err(call, rc_gamepad_axis_name(axis), trigger ? " takes 0 to 1" : " takes -1 to 1");
		}

		for (int i = 0; i < axes->count; ++i) {
			if (axes->axes[i] == axis) { return bgame_rc_err(call, rc_gamepad_axis_name(axis), " is set twice"); }
		}
		axes->axes[axes->count] = axis;
		axes->values[axes->count] = (int)lroundf(value * RC_GAMEPAD_AXIS_MAX);
		++axes->count;
	}
	if (axes->count == 0) { return bgame_rc_err(call, usage); }

	for (int i = 0; i < axes->count; ++i) {
		rc_gamepad_push_axis(axes->pad, axes->axes[i], axes->values[i]);
	}
	bgame_rc_spawn(call, rc_gamepad_wait_axes);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(gamepad_axis,
	.help = "gamepad_axis <axis> <value> [<axis> <value>...]: set axes of the selected gamepad, all on "
		"this frame, and answer once the app reads them; they stay until set again. An axis is the "
		"<name> of CF_JOYPAD_AXIS_<name> in any case, a stick's from -1 to 1 with y down, a trigger's "
		"from 0 to 1: leftx -1 lefty 0.5, triggerright 1",
	.run = rc_gamepad_axis,
);
