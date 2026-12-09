#include <bgame/rc.h>
#include <bgame/reloadable.h>
#include <cute_app.h>
#include <cute_input.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <stdlib.h>
#include <string.h>
#include "input.h"

#define RC_CHORD_MAX 8

typedef struct {
	int count;
	int cf_keys[RC_CHORD_MAX];
	SDL_Scancode keys[RC_CHORD_MAX];
	SDL_Keymod mods[RC_CHORD_MAX];
	bool pressed[RC_CHORD_MAX];
} rc_chord_t;

typedef struct {
	uint64_t bits[CF_KEY_COUNT / 64];
} rc_key_set_t;

typedef struct {
	Uint8 button;
	int cf_button;
	bool pressed;
} rc_click_t;

typedef struct {
	int cf_button;
	bool held;
} rc_mouse_hold_t;

typedef struct {
	uint32_t cf_buttons;
} rc_mouse_release_t;

typedef struct {
	SDL_Keymod mods;
	float x;
	float y;
	SDL_MouseButtonFlags buttons;
	bool keys[SDL_SCANCODE_COUNT];
} rc_input_t;

#define CF_ENUM(K, V) { #K, CF_##K },
static const bgame_rc_input_name_t rc_key_names[] = { CF_KEY_BUTTON_DEFS };
static const bgame_rc_input_name_t rc_button_names[] = { CF_MOUSE_BUTTON_DEFS };
#undef CF_ENUM

static const char rc_key_prefix[] = "KEY_";
static const char rc_button_prefix[] = "MOUSE_BUTTON_";

BGAME_PRIVATE_VAR(bgame_rc_input, rc_input_t, rc_input)

static SDL_Keycode
rc_sdl_key(int key) {
	switch (key) {
		case CF_KEY_CAPSLOCK: return SDLK_CAPSLOCK;
		case CF_KEY_F1: return SDLK_F1;
		case CF_KEY_F2: return SDLK_F2;
		case CF_KEY_F3: return SDLK_F3;
		case CF_KEY_F4: return SDLK_F4;
		case CF_KEY_F5: return SDLK_F5;
		case CF_KEY_F6: return SDLK_F6;
		case CF_KEY_F7: return SDLK_F7;
		case CF_KEY_F8: return SDLK_F8;
		case CF_KEY_F9: return SDLK_F9;
		case CF_KEY_F10: return SDLK_F10;
		case CF_KEY_F11: return SDLK_F11;
		case CF_KEY_F12: return SDLK_F12;
		case CF_KEY_PRINTSCREEN: return SDLK_PRINTSCREEN;
		case CF_KEY_SCROLLLOCK: return SDLK_SCROLLLOCK;
		case CF_KEY_PAUSE: return SDLK_PAUSE;
		case CF_KEY_INSERT: return SDLK_INSERT;
		case CF_KEY_HOME: return SDLK_HOME;
		case CF_KEY_PAGEUP: return SDLK_PAGEUP;
		case CF_KEY_DELETE: return SDLK_DELETE;
		case CF_KEY_END: return SDLK_END;
		case CF_KEY_PAGEDOWN: return SDLK_PAGEDOWN;
		case CF_KEY_RIGHT: return SDLK_RIGHT;
		case CF_KEY_LEFT: return SDLK_LEFT;
		case CF_KEY_DOWN: return SDLK_DOWN;
		case CF_KEY_UP: return SDLK_UP;
		case CF_KEY_NUMLOCKCLEAR: return SDLK_NUMLOCKCLEAR;
		case CF_KEY_KP_DIVIDE: return SDLK_KP_DIVIDE;
		case CF_KEY_KP_MULTIPLY: return SDLK_KP_MULTIPLY;
		case CF_KEY_KP_MINUS: return SDLK_KP_MINUS;
		case CF_KEY_KP_PLUS: return SDLK_KP_PLUS;
		case CF_KEY_KP_ENTER: return SDLK_KP_ENTER;
		case CF_KEY_KP_1: return SDLK_KP_1;
		case CF_KEY_KP_2: return SDLK_KP_2;
		case CF_KEY_KP_3: return SDLK_KP_3;
		case CF_KEY_KP_4: return SDLK_KP_4;
		case CF_KEY_KP_5: return SDLK_KP_5;
		case CF_KEY_KP_6: return SDLK_KP_6;
		case CF_KEY_KP_7: return SDLK_KP_7;
		case CF_KEY_KP_8: return SDLK_KP_8;
		case CF_KEY_KP_9: return SDLK_KP_9;
		case CF_KEY_KP_0: return SDLK_KP_0;
		case CF_KEY_KP_PERIOD: return SDLK_KP_PERIOD;
		case CF_KEY_APPLICATION: return SDLK_APPLICATION;
		case CF_KEY_POWER: return SDLK_POWER;
		case CF_KEY_KP_EQUALS: return SDLK_KP_EQUALS;
		case CF_KEY_F13: return SDLK_F13;
		case CF_KEY_F14: return SDLK_F14;
		case CF_KEY_F15: return SDLK_F15;
		case CF_KEY_F16: return SDLK_F16;
		case CF_KEY_F17: return SDLK_F17;
		case CF_KEY_F18: return SDLK_F18;
		case CF_KEY_F19: return SDLK_F19;
		case CF_KEY_F20: return SDLK_F20;
		case CF_KEY_F21: return SDLK_F21;
		case CF_KEY_F22: return SDLK_F22;
		case CF_KEY_F23: return SDLK_F23;
		case CF_KEY_F24: return SDLK_F24;
		case CF_KEY_HELP: return SDLK_HELP;
		case CF_KEY_MENU: return SDLK_MENU;
		case CF_KEY_SELECT: return SDLK_SELECT;
		case CF_KEY_STOP: return SDLK_STOP;
		case CF_KEY_AGAIN: return SDLK_AGAIN;
		case CF_KEY_UNDO: return SDLK_UNDO;
		case CF_KEY_CUT: return SDLK_CUT;
		case CF_KEY_COPY: return SDLK_COPY;
		case CF_KEY_PASTE: return SDLK_PASTE;
		case CF_KEY_FIND: return SDLK_FIND;
		case CF_KEY_MUTE: return SDLK_MUTE;
		case CF_KEY_VOLUMEUP: return SDLK_VOLUMEUP;
		case CF_KEY_VOLUMEDOWN: return SDLK_VOLUMEDOWN;
		case CF_KEY_KP_COMMA: return SDLK_KP_COMMA;
		case CF_KEY_KP_EQUALSAS400: return SDLK_KP_EQUALSAS400;
		case CF_KEY_ALTERASE: return SDLK_ALTERASE;
		case CF_KEY_SYSREQ: return SDLK_SYSREQ;
		case CF_KEY_CANCEL: return SDLK_CANCEL;
		case CF_KEY_CLEAR: return SDLK_CLEAR;
		case CF_KEY_PRIOR: return SDLK_PRIOR;
		case CF_KEY_RETURN2: return SDLK_RETURN2;
		case CF_KEY_SEPARATOR: return SDLK_SEPARATOR;
		case CF_KEY_OUT: return SDLK_OUT;
		case CF_KEY_OPER: return SDLK_OPER;
		case CF_KEY_CLEARAGAIN: return SDLK_CLEARAGAIN;
		case CF_KEY_CRSEL: return SDLK_CRSEL;
		case CF_KEY_EXSEL: return SDLK_EXSEL;
		case CF_KEY_KP_00: return SDLK_KP_00;
		case CF_KEY_KP_000: return SDLK_KP_000;
		case CF_KEY_THOUSANDSSEPARATOR: return SDLK_THOUSANDSSEPARATOR;
		case CF_KEY_DECIMALSEPARATOR: return SDLK_DECIMALSEPARATOR;
		case CF_KEY_CURRENCYUNIT: return SDLK_CURRENCYUNIT;
		case CF_KEY_CURRENCYSUBUNIT: return SDLK_CURRENCYSUBUNIT;
		case CF_KEY_KP_LEFTPAREN: return SDLK_KP_LEFTPAREN;
		case CF_KEY_KP_RIGHTPAREN: return SDLK_KP_RIGHTPAREN;
		case CF_KEY_KP_LEFTBRACE: return SDLK_KP_LEFTBRACE;
		case CF_KEY_KP_RIGHTBRACE: return SDLK_KP_RIGHTBRACE;
		case CF_KEY_KP_TAB: return SDLK_KP_TAB;
		case CF_KEY_KP_BACKSPACE: return SDLK_KP_BACKSPACE;
		case CF_KEY_KP_A: return SDLK_KP_A;
		case CF_KEY_KP_B: return SDLK_KP_B;
		case CF_KEY_KP_C: return SDLK_KP_C;
		case CF_KEY_KP_D: return SDLK_KP_D;
		case CF_KEY_KP_E: return SDLK_KP_E;
		case CF_KEY_KP_F: return SDLK_KP_F;
		case CF_KEY_KP_XOR: return SDLK_KP_XOR;
		case CF_KEY_KP_POWER: return SDLK_KP_POWER;
		case CF_KEY_KP_PERCENT: return SDLK_KP_PERCENT;
		case CF_KEY_KP_LESS: return SDLK_KP_LESS;
		case CF_KEY_KP_GREATER: return SDLK_KP_GREATER;
		case CF_KEY_KP_AMPERSAND: return SDLK_KP_AMPERSAND;
		case CF_KEY_KP_DBLAMPERSAND: return SDLK_KP_DBLAMPERSAND;
		case CF_KEY_KP_VERTICALBAR: return SDLK_KP_VERTICALBAR;
		case CF_KEY_KP_DBLVERTICALBAR: return SDLK_KP_DBLVERTICALBAR;
		case CF_KEY_KP_COLON: return SDLK_KP_COLON;
		case CF_KEY_KP_HASH: return SDLK_KP_HASH;
		case CF_KEY_KP_SPACE: return SDLK_KP_SPACE;
		case CF_KEY_KP_AT: return SDLK_KP_AT;
		case CF_KEY_KP_EXCLAM: return SDLK_KP_EXCLAM;
		case CF_KEY_KP_MEMSTORE: return SDLK_KP_MEMSTORE;
		case CF_KEY_KP_MEMRECALL: return SDLK_KP_MEMRECALL;
		case CF_KEY_KP_MEMCLEAR: return SDLK_KP_MEMCLEAR;
		case CF_KEY_KP_MEMADD: return SDLK_KP_MEMADD;
		case CF_KEY_KP_MEMSUBTRACT: return SDLK_KP_MEMSUBTRACT;
		case CF_KEY_KP_MEMMULTIPLY: return SDLK_KP_MEMMULTIPLY;
		case CF_KEY_KP_MEMDIVIDE: return SDLK_KP_MEMDIVIDE;
		case CF_KEY_KP_PLUSMINUS: return SDLK_KP_PLUSMINUS;
		case CF_KEY_KP_CLEAR: return SDLK_KP_CLEAR;
		case CF_KEY_KP_CLEARENTRY: return SDLK_KP_CLEARENTRY;
		case CF_KEY_KP_BINARY: return SDLK_KP_BINARY;
		case CF_KEY_KP_OCTAL: return SDLK_KP_OCTAL;
		case CF_KEY_KP_DECIMAL: return SDLK_KP_DECIMAL;
		case CF_KEY_KP_HEXADECIMAL: return SDLK_KP_HEXADECIMAL;
		case CF_KEY_LCTRL: return SDLK_LCTRL;
		case CF_KEY_LSHIFT: return SDLK_LSHIFT;
		case CF_KEY_LALT: return SDLK_LALT;
		case CF_KEY_LGUI: return SDLK_LGUI;
		case CF_KEY_RCTRL: return SDLK_RCTRL;
		case CF_KEY_RSHIFT: return SDLK_RSHIFT;
		case CF_KEY_RALT: return SDLK_RALT;
		case CF_KEY_RGUI: return SDLK_RGUI;
		case CF_KEY_MODE: return SDLK_MODE;
		case CF_KEY_AUDIONEXT: return SDLK_MEDIA_NEXT_TRACK;
		case CF_KEY_AUDIOPREV: return SDLK_MEDIA_PREVIOUS_TRACK;
		case CF_KEY_AUDIOSTOP: return SDLK_MEDIA_STOP;
		case CF_KEY_AUDIOPLAY: return SDLK_MEDIA_PLAY;
		case CF_KEY_MEDIASELECT: return SDLK_MEDIA_SELECT;
		case CF_KEY_AC_SEARCH: return SDLK_AC_SEARCH;
		case CF_KEY_AC_HOME: return SDLK_AC_HOME;
		case CF_KEY_AC_BACK: return SDLK_AC_BACK;
		case CF_KEY_AC_FORWARD: return SDLK_AC_FORWARD;
		case CF_KEY_AC_STOP: return SDLK_AC_STOP;
		case CF_KEY_AC_REFRESH: return SDLK_AC_REFRESH;
		case CF_KEY_AC_BOOKMARKS: return SDLK_AC_BOOKMARKS;
		case CF_KEY_EJECT: return SDLK_MEDIA_EJECT;
		case CF_KEY_SLEEP: return SDLK_SLEEP;
	}
	if (key < 127) { return (SDL_Keycode)key; }
	return SDLK_UNKNOWN;
}

static Uint8
rc_sdl_button(int button) {
	switch (button) {
		case CF_MOUSE_BUTTON_LEFT: return SDL_BUTTON_LEFT;
		case CF_MOUSE_BUTTON_RIGHT: return SDL_BUTTON_RIGHT;
		case CF_MOUSE_BUTTON_MIDDLE: return SDL_BUTTON_MIDDLE;
		case CF_MOUSE_BUTTON_X1: return SDL_BUTTON_X1;
		case CF_MOUSE_BUTTON_X2: return SDL_BUTTON_X2;
	}
	return 0;
}

static SDL_Keymod
rc_mod_of(SDL_Scancode scancode) {
	switch (scancode) {
		case SDL_SCANCODE_LCTRL: return SDL_KMOD_LCTRL;
		case SDL_SCANCODE_RCTRL: return SDL_KMOD_RCTRL;
		case SDL_SCANCODE_LSHIFT: return SDL_KMOD_LSHIFT;
		case SDL_SCANCODE_RSHIFT: return SDL_KMOD_RSHIFT;
		case SDL_SCANCODE_LALT: return SDL_KMOD_LALT;
		case SDL_SCANCODE_RALT: return SDL_KMOD_RALT;
		case SDL_SCANCODE_LGUI: return SDL_KMOD_LGUI;
		case SDL_SCANCODE_RGUI: return SDL_KMOD_RGUI;
		default: return SDL_KMOD_NONE;
	}
}

static SDL_WindowID
rc_window_id(void) {
	SDL_Window* window = cf_app_get_window();
	return window != NULL ? SDL_GetWindowID(window) : 0;
}

bool
bgame_rc_input_find_name(
	const bgame_rc_input_name_t* names, size_t num_names, size_t prefix_len,
	const char* text, size_t len,
	int* value
) {
	for (size_t i = 0; i < num_names; ++i) {
		const char* name = names[i].name + prefix_len;
		if (strlen(name) == len && SDL_strncasecmp(name, text, len) == 0) {
			*value = names[i].value;
			return true;
		}
	}

	return false;
}

const char*
bgame_rc_input_name_of(
	const bgame_rc_input_name_t* names, size_t num_names, size_t prefix_len,
	int value
) {
	size_t index = 0;
	while (names[index].value != value) {
		++index;
		CF_ASSERT(index < num_names);
	}

	return names[index].name + prefix_len;
}

void
bgame_rc_input_next_name(const char** chord, char name[BGAME_RC_INPUT_NAME_MAX]) {
	const char* text = *chord;
	while (*text == ' ' || *text == '\t') { ++text; }
	size_t len = strcspn(text, "+");
	const char* next = text + len;
	while (len > 0 && (text[len - 1] == ' ' || text[len - 1] == '\t')) { --len; }

	if (len > BGAME_RC_INPUT_NAME_MAX - 1) { len = BGAME_RC_INPUT_NAME_MAX - 1; }
	memcpy(name, text, len);
	name[len] = '\0';
	*chord = *next == '\0' ? NULL : next + 1;
}

static void
rc_push_key(SDL_Scancode scancode, SDL_Keymod extra_mods, bool down) {
	SDL_Keymod own_mod = rc_mod_of(scancode);
	if (down) {
		rc_input.mods |= own_mod;
	} else {
		rc_input.mods &= (SDL_Keymod)~own_mod;
	}
	rc_input.keys[scancode] = down;

	SDL_Keymod mods = rc_input.mods | extra_mods;
	SDL_Event event = {
		.key = {
			.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP,
			.windowID = rc_window_id(),
			.scancode = scancode,
			.key = SDL_GetKeyFromScancode(scancode, mods, true),
			.mod = mods,
			.down = down,
		},
	};
	SDL_PushEvent(&event);
}

static void
rc_push_button(Uint8 button, bool down) {
	if (down) {
		rc_input.buttons |= SDL_BUTTON_MASK(button);
	} else {
		rc_input.buttons &= ~SDL_BUTTON_MASK(button);
	}
	SDL_Event event = {
		.button = {
			.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP,
			.windowID = rc_window_id(),
			.button = button,
			.down = down,
			.clicks = 1,
			.x = rc_input.x,
			.y = rc_input.y,
		},
	};
	SDL_PushEvent(&event);
}

static bool
rc_parse_chord(bgame_rc_call_t* call, const char* usage, rc_chord_t* chord) {
	const char* text = bgame_rc_args(call);
	if (text[0] == '\0') {
		bgame_rc_err(call, "usage: ", usage);
		return false;
	}

	while (text != NULL) {
		char name[BGAME_RC_INPUT_NAME_MAX];
		bgame_rc_input_next_name(&text, name);

		int key;
		bool known = bgame_rc_input_find_name(
			rc_key_names, sizeof(rc_key_names) / sizeof(rc_key_names[0]), sizeof(rc_key_prefix) - 1,
			name, strlen(name),
			&key
		);
		if (!known) {
			bgame_rc_err(call, "unknown key: ", (const char*)name);
			return false;
		}

		SDL_Keymod mods = SDL_KMOD_NONE;
		SDL_Scancode scancode = SDL_GetScancodeFromKey(rc_sdl_key(key), &mods);
		if (scancode == SDL_SCANCODE_UNKNOWN) {
			bgame_rc_err(call, "no key of this keyboard is ", (const char*)name);
			return false;
		}

		if (chord->count == RC_CHORD_MAX) {
			bgame_rc_err(call, "more than ", RC_CHORD_MAX, " keys");
			return false;
		}
		chord->cf_keys[chord->count] = key;
		chord->keys[chord->count] = scancode;
		chord->mods[chord->count] = mods;
		++chord->count;
	}

	return true;
}

static void
rc_press_key(rc_chord_t* chord, int index) {
	if (rc_input.keys[chord->keys[index]]) { return; }

	rc_push_key(chord->keys[index], chord->mods[index], true);
	chord->pressed[index] = true;
}

static void
rc_release_chord(rc_chord_t* chord, bool only_pressed) {
	for (int i = chord->count - 1; i >= 0; --i) {
		if (only_pressed && !chord->pressed[i]) { continue; }
		if (!rc_input.keys[chord->keys[i]]) { continue; }

		rc_push_key(chord->keys[i], chord->mods[i], false);
	}
}

static rc_chord_t*
rc_chord_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_chord_t));
}

static bool
rc_chord_key_down(const rc_chord_t* chord, int index) {
	return cf_key_down((CF_KeyButton)chord->cf_keys[index]);
}

static bool
rc_chord_released(const rc_chord_t* chord) {
	for (int i = 0; i < chord->count; ++i) {
		if (chord->pressed[i] && rc_chord_key_down(chord, i)) { return false; }
	}

	return true;
}

static const char*
rc_key_name(int key) {
	return bgame_rc_input_name_of(
		rc_key_names, sizeof(rc_key_names) / sizeof(rc_key_names[0]), sizeof(rc_key_prefix) - 1,
		key
	);
}

bco_static(void, rc_tap_keys, bgame_rc_call_t* call) {
	bco_vars(
		int next;
		double deadline;
	)
	bco_yield_points(DOWN, UP)
	bco_begin

	for (bco_var(next) = 0; bco_var(next) < rc_chord_of(bco_arg(call))->count; ++bco_var(next)) {
		rc_press_key(rc_chord_of(bco_arg(call)), bco_var(next));
		bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
		bco_at(DOWN) bco_wait_until(
			rc_chord_key_down(rc_chord_of(bco_arg(call)), bco_var(next))
			|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
		);
		if (!rc_chord_key_down(rc_chord_of(bco_arg(call)), bco_var(next))) {
			bgame_rc_err(
				bco_arg(call),
				"the app never saw ",
				rc_key_name(rc_chord_of(bco_arg(call))->cf_keys[bco_var(next)]),
				" down"
			);
			bco_return();
		}
	}

	rc_release_chord(rc_chord_of(bco_arg(call)), true);
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(UP) bco_wait_until(
		rc_chord_released(rc_chord_of(bco_arg(call)))
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (!rc_chord_released(rc_chord_of(bco_arg(call)))) {
		bgame_rc_err(bco_arg(call), "the app never saw the keys released");
	}

	bco_end

	rc_release_chord(rc_chord_of(bco_arg(call)), true);
}

static bgame_rc_status_t
rc_key(bgame_rc_call_t* call) {
	if (!rc_parse_chord(call, "key <key>[+<key>...]", rc_chord_of(call))) { return BGAME_RC_ERR; }

	bgame_rc_spawn(call, rc_tap_keys);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(key,
	.help = "key <key>[+<key>...]: press the keys in order, each once the app has seen the one before "
		"down, release them together and answer once it has seen them up. A key is the <name> of "
		"CF_KEY_<name> in any case: w, space, lctrl+w",
	.run = rc_key,
);

static int
rc_chord_first_up(const rc_chord_t* chord) {
	for (int i = 0; i < chord->count; ++i) {
		if (!rc_chord_key_down(chord, i)) { return i; }
	}

	return chord->count;
}

bco_static(void, rc_hold_keys, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
		bool held;
	)
	bco_yield_points(DOWN)
	bco_begin

	for (int i = 0; i < rc_chord_of(bco_arg(call))->count; ++i) {
		rc_press_key(rc_chord_of(bco_arg(call)), i);
	}
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(DOWN) bco_wait_until(
		rc_chord_first_up(rc_chord_of(bco_arg(call))) == rc_chord_of(bco_arg(call))->count
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	bco_var(held) = rc_chord_first_up(rc_chord_of(bco_arg(call))) == rc_chord_of(bco_arg(call))->count;
	if (!bco_var(held)) {
		bgame_rc_err(
			bco_arg(call),
			"the app never saw ",
			rc_key_name(rc_chord_of(bco_arg(call))->cf_keys[rc_chord_first_up(rc_chord_of(bco_arg(call)))]),
			" down"
		);
	}

	bco_end

	if (!bco_var(held)) { rc_release_chord(rc_chord_of(bco_arg(call)), true); }
}

static bgame_rc_status_t
rc_hold(bgame_rc_call_t* call) {
	if (!rc_parse_chord(call, "hold <key>[+<key>...]", rc_chord_of(call))) { return BGAME_RC_ERR; }

	bgame_rc_spawn(call, rc_hold_keys);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(hold,
	.help = "hold <key>[+<key>...]: press the keys, all on this frame, keep them down until a release "
		"and answer once the app has seen them down",
	.run = rc_hold,
);

static rc_key_set_t*
rc_key_set_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_key_set_t));
}

static void
rc_key_set_add(rc_key_set_t* set, int key) {
	set->bits[key / 64] |= UINT64_C(1) << (key % 64);
}

static int
rc_key_set_first_down(const rc_key_set_t* set) {
	for (int key = 0; key < CF_KEY_COUNT; ++key) {
		bool in_set = (set->bits[key / 64] >> (key % 64) & 1) != 0;
		if (in_set && cf_key_down((CF_KeyButton)key)) { return key; }
	}

	return CF_KEY_COUNT;
}

bco_static(void, rc_await_release, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(UP)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(UP) bco_wait_until(
		rc_key_set_first_down(rc_key_set_of(bco_arg(call))) == CF_KEY_COUNT
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_key_set_first_down(rc_key_set_of(bco_arg(call))) != CF_KEY_COUNT) {
		bgame_rc_err(
			bco_arg(call),
			"the app never saw ",
			rc_key_name(rc_key_set_first_down(rc_key_set_of(bco_arg(call)))),
			" released"
		);
	}

	bco_end
}

static bgame_rc_status_t
rc_release(bgame_rc_call_t* call) {
	rc_key_set_t* released = rc_key_set_of(call);
	if (bgame_rc_args(call)[0] == '\0') {
		for (size_t i = 0; i < sizeof(rc_key_names) / sizeof(rc_key_names[0]); ++i) {
			int key = rc_key_names[i].value;
			if (key <= CF_KEY_UNKNOWN || key >= CF_KEY_ANY) { continue; }

			SDL_Scancode scancode = SDL_GetScancodeFromKey(rc_sdl_key(key), NULL);
			if (rc_input.keys[scancode]) { rc_key_set_add(released, key); }
		}
		for (int scancode = SDL_SCANCODE_COUNT - 1; scancode > 0; --scancode) {
			if (rc_input.keys[scancode]) { rc_push_key((SDL_Scancode)scancode, SDL_KMOD_NONE, false); }
		}
	} else {
		rc_chord_t chord = { 0 };
		if (!rc_parse_chord(call, "release [<key>[+<key>...]]", &chord)) { return BGAME_RC_ERR; }

		for (int i = 0; i < chord.count; ++i) {
			if (rc_input.keys[chord.keys[i]]) { rc_key_set_add(released, chord.cf_keys[i]); }
		}
		rc_release_chord(&chord, false);
	}

	bgame_rc_spawn(call, rc_await_release);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(release,
	.help = "release [<key>[+<key>...]]: release held keys, every held key without an argument, and "
		"answer once the app has seen them up",
	.run = rc_release,
);

typedef struct {
	const char* text;
	bool remove;
	bool found;
} rc_text_scan_t;

static bool SDLCALL
rc_scan_text(void* userdata, SDL_Event* event) {
	rc_text_scan_t* scan = userdata;
	if (event->type != SDL_EVENT_TEXT_INPUT || event->text.text != scan->text) { return true; }

	scan->found = true;
	return !scan->remove;
}

static bool
rc_text_queued(const char* text, bool remove) {
	rc_text_scan_t scan = { .text = text, .remove = remove };
	SDL_FilterEvents(rc_scan_text, &scan);
	return scan.found;
}

static bool
rc_push_text(const char* text) {
	SDL_Event event = {
		.text = {
			.type = SDL_EVENT_TEXT_INPUT,
			.windowID = rc_window_id(),
			.text = text,
		},
	};
	return SDL_PushEvent(&event);
}

bco_static(void, rc_type_text, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(TAKEN)
	bco_begin

	if (!rc_push_text(bgame_rc_args(bco_arg(call)))) {
		const char* error = SDL_GetError();
		bgame_rc_err(
			bco_arg(call),
			"SDL did not queue the text: ",
			error[0] != '\0' ? error : "an event filter dropped it"
		);
		bco_return();
	}
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(TAKEN) bco_wait_until(
		!rc_text_queued(bgame_rc_args(bco_arg(call)), false)
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_text_queued(bgame_rc_args(bco_arg(call)), false)) {
		bgame_rc_err(bco_arg(call), "the app never took the text");
	}

	bco_end

	rc_text_queued(bgame_rc_args(bco_arg(call)), true);
}

static bgame_rc_status_t
rc_text_input(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] == '\0') { return bgame_rc_err(call, "usage: text_input <text>"); }

	bgame_rc_spawn(call, rc_type_text);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(text_input,
	.help = "text_input <text>: type the rest of the line as text into whatever takes text, a field of "
		"dear imgui or CF's input text, and answer once the app has taken it. A key that is not text "
		"(return, backspace, a shortcut) is a key",
	.run = rc_text_input,
);

void
bgame_rc_input_move_pointer(float x, float y) {
	SDL_Event event = {
		.motion = {
			.type = SDL_EVENT_MOUSE_MOTION,
			.windowID = rc_window_id(),
			.state = rc_input.buttons,
			.x = x,
			.y = y,
			.xrel = x - rc_input.x,
			.yrel = y - rc_input.y,
		},
	};
	SDL_PushEvent(&event);

	rc_input.x = x;
	rc_input.y = y;
}

static bgame_rc_status_t
rc_pointer(bgame_rc_call_t* call) {
	const char* text = bgame_rc_args(call);
	char* end;
	float x = strtof(text, &end);
	bool valid = end != text;
	text = end;
	float y = strtof(text, &end);
	valid = valid && end != text && *end == '\0';
	if (!valid) { return bgame_rc_err(call, "usage: pointer <x> <y>"); }

	bgame_rc_input_move_pointer(x, y);
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(pointer,
	.help = "pointer <x> <y>: move the mouse to a position in window pixels, from the top left",
	.run = rc_pointer,
);

static rc_click_t*
rc_click_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_click_t));
}

static bool
rc_click_down(const rc_click_t* click) {
	return cf_mouse_down((CF_MouseButton)click->cf_button);
}

bco_static(void, rc_click_button, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(DOWN, UP)
	bco_begin

	rc_push_button(rc_click_of(bco_arg(call))->button, true);
	rc_click_of(bco_arg(call))->pressed = true;
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(DOWN) bco_wait_until(
		rc_click_down(rc_click_of(bco_arg(call)))
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (!rc_click_down(rc_click_of(bco_arg(call)))) {
		bgame_rc_err(bco_arg(call), "the app never saw the button down");
		bco_return();
	}

	rc_push_button(rc_click_of(bco_arg(call))->button, false);
	rc_click_of(bco_arg(call))->pressed = false;
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(UP) bco_wait_until(
		!rc_click_down(rc_click_of(bco_arg(call)))
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_click_down(rc_click_of(bco_arg(call)))) {
		bgame_rc_err(bco_arg(call), "the app never saw the button released");
	}

	bco_end

	if (rc_click_of(bco_arg(call))->pressed) {
		rc_push_button(rc_click_of(bco_arg(call))->button, false);
	}
}

bgame_rc_status_t
bgame_rc_input_click(bgame_rc_call_t* call, CF_MouseButton button) {
	Uint8 sdl_button = rc_sdl_button(button);
	CF_ASSERT(sdl_button != 0);

	*rc_click_of(call) = (rc_click_t){ .button = sdl_button, .cf_button = button };
	bgame_rc_spawn(call, rc_click_button);
	return BGAME_RC_PENDING;
}

static bgame_rc_status_t
rc_click(bgame_rc_call_t* call) {
	const char* name = bgame_rc_args(call);
	int button = CF_MOUSE_BUTTON_LEFT;
	bool known = name[0] == '\0' || bgame_rc_input_find_name(
		rc_button_names, sizeof(rc_button_names) / sizeof(rc_button_names[0]), sizeof(rc_button_prefix) - 1,
		name, strlen(name),
		&button
	);
	if (!known || rc_sdl_button(button) == 0) { return bgame_rc_err(call, "unknown button: ", name); }

	return bgame_rc_input_click(call, (CF_MouseButton)button);
}

BGAME_RC_COMMAND(click,
	.help = "click [<button>]: press a mouse button at the pointer, release it once the app has seen it "
		"down and answer once it has seen it up. A button is the <name> of CF_MOUSE_BUTTON_<name> in "
		"any case, left without one",
	.run = rc_click,
);

static bool
rc_parse_button(bgame_rc_call_t* call, int* button) {
	const char* name = bgame_rc_args(call);
	*button = CF_MOUSE_BUTTON_LEFT;
	bool known = name[0] == '\0' || bgame_rc_input_find_name(
		rc_button_names, sizeof(rc_button_names) / sizeof(rc_button_names[0]), sizeof(rc_button_prefix) - 1,
		name, strlen(name),
		button
	);
	if (!known || rc_sdl_button(*button) == 0) {
		bgame_rc_err(call, "unknown button: ", name);
		return false;
	}
	return true;
}

static rc_mouse_hold_t*
rc_mouse_hold_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_mouse_hold_t));
}

bco_static(void, rc_hold_button, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(DOWN)
	bco_begin

	rc_push_button(rc_sdl_button(rc_mouse_hold_of(bco_arg(call))->cf_button), true);
	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(DOWN) bco_wait_until(
		cf_mouse_down((CF_MouseButton)rc_mouse_hold_of(bco_arg(call))->cf_button)
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	rc_mouse_hold_of(bco_arg(call))->held = cf_mouse_down((CF_MouseButton)rc_mouse_hold_of(bco_arg(call))->cf_button);
	if (!rc_mouse_hold_of(bco_arg(call))->held) {
		bgame_rc_err(bco_arg(call), "the app never saw the button down");
	}

	bco_end

	if (!rc_mouse_hold_of(bco_arg(call))->held) {
		rc_push_button(rc_sdl_button(rc_mouse_hold_of(bco_arg(call))->cf_button), false);
	}
}

static bgame_rc_status_t
rc_mouse_hold(bgame_rc_call_t* call) {
	int button;
	if (!rc_parse_button(call, &button)) { return BGAME_RC_ERR; }

	*rc_mouse_hold_of(call) = (rc_mouse_hold_t){ .cf_button = button };
	bgame_rc_spawn(call, rc_hold_button);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(mouse_hold,
	.help = "mouse_hold [<button>]: press a mouse button at the pointer and keep it down until a "
		"mouse_release, so that a pointer moved meanwhile drags; answer once the app has seen it down. A "
		"button is as click takes one",
	.run = rc_mouse_hold,
);

static rc_mouse_release_t*
rc_mouse_release_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_mouse_release_t));
}

static int
rc_first_released_down(const rc_mouse_release_t* release) {
	for (int button = 0; button < 32; ++button) {
		if ((release->cf_buttons >> button & 1) != 0 && cf_mouse_down((CF_MouseButton)button)) { return button; }
	}
	return -1;
}

bco_static(void, rc_await_button_release, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(UP)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(UP) bco_wait_until(
		rc_first_released_down(rc_mouse_release_of(bco_arg(call))) < 0
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_first_released_down(rc_mouse_release_of(bco_arg(call))) >= 0) {
		bgame_rc_err(bco_arg(call), "the app never saw the button released");
	}

	bco_end
}

static bgame_rc_status_t
rc_mouse_release(bgame_rc_call_t* call) {
	rc_mouse_release_t* release = rc_mouse_release_of(call);
	if (bgame_rc_args(call)[0] == '\0') {
		for (size_t i = 0; i < sizeof(rc_button_names) / sizeof(rc_button_names[0]); ++i) {
			int button = rc_button_names[i].value;
			Uint8 sdl_button = rc_sdl_button(button);
			if (sdl_button == 0 || (rc_input.buttons & SDL_BUTTON_MASK(sdl_button)) == 0) { continue; }

			release->cf_buttons |= UINT32_C(1) << button;
			rc_push_button(sdl_button, false);
		}
	} else {
		int button;
		if (!rc_parse_button(call, &button)) { return BGAME_RC_ERR; }

		Uint8 sdl_button = rc_sdl_button(button);
		if ((rc_input.buttons & SDL_BUTTON_MASK(sdl_button)) != 0) {
			release->cf_buttons |= UINT32_C(1) << button;
			rc_push_button(sdl_button, false);
		}
	}

	bgame_rc_spawn(call, rc_await_button_release);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(mouse_release,
	.help = "mouse_release [<button>]: release a mouse button mouse_hold pressed, every held one without "
		"an argument, and answer once the app has seen them up",
	.run = rc_mouse_release,
);

static bool SDLCALL
rc_scan_wheel(void* userdata, SDL_Event* event) {
	bool* found = userdata;
	if (event->type == SDL_EVENT_MOUSE_WHEEL && event->wheel.windowID == rc_window_id()) { *found = true; }
	return true;
}

static bool
rc_wheel_queued(void) {
	bool found = false;
	SDL_FilterEvents(rc_scan_wheel, &found);
	return found;
}

bco_static(void, rc_turn_wheel, bgame_rc_call_t* call) {
	bco_vars(
		double deadline;
	)
	bco_yield_points(TAKEN)
	bco_begin

	bco_var(deadline) = bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) + BGAME_RC_INPUT_ACK_SECONDS;
	bco_at(TAKEN) bco_wait_until(
		!rc_wheel_queued()
		|| bgame_rc_clock(bco_arg(call), BGAME_RC_CLOCK_SECONDS) >= bco_var(deadline)
	);
	if (rc_wheel_queued()) {
		bgame_rc_err(bco_arg(call), "the app never took the wheel event");
	}

	bco_end
}

static bgame_rc_status_t
rc_wheel(bgame_rc_call_t* call) {
	const char* text = bgame_rc_args(call);
	char* end;
	float y = strtof(text, &end);
	bool valid = end != text;
	text = end;
	float x = 0.f;
	while (*text == ' ' || *text == '\t') { ++text; }
	if (valid && *text != '\0') {
		x = strtof(text, &end);
		valid = end != text;
		text = end;
	}
	valid = valid && *text == '\0';
	if (!valid) { return bgame_rc_err(call, "usage: wheel <y> [<x>]"); }

	SDL_Event event = {
		.wheel = {
			.type = SDL_EVENT_MOUSE_WHEEL,
			.windowID = rc_window_id(),
			.x = x,
			.y = y,
			.direction = SDL_MOUSEWHEEL_NORMAL,
			.mouse_x = rc_input.x,
			.mouse_y = rc_input.y,
		},
	};
	if (!SDL_PushEvent(&event)) {
		const char* error = SDL_GetError();
		return bgame_rc_err(call, "SDL did not queue the wheel: ", error[0] != '\0' ? error : "an event filter dropped it");
	}

	bgame_rc_spawn(call, rc_turn_wheel);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(wheel,
	.help = "wheel <y> [<x>]: turn the mouse wheel at the pointer, y positive away from the user and x "
		"positive to the right, and answer once the app has taken the event",
	.run = rc_wheel,
);
