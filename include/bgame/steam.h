#ifndef BGAME_STEAM_H
#define BGAME_STEAM_H

#include <stdbool.h>
#include <cute_joypad.h>

#define BGAME_STEAM_DEFAULT_CONTROLLER_SLOT 0

typedef enum {
	BGAME_GAMEPAD_FACE_BUTTON_CONVENTIONAL = 0,
	BGAME_GAMEPAD_FACE_BUTTON_DIRECTIONAL,
} bgame_gamepad_face_button_mapping_t;

typedef struct {
	CF_JoypadButton monitor;
	CF_JoypadButton visual;
} bgame_gamepad_face_button_pair_t;

bool
bgame_steam_is_deck(void);

bool
bgame_steam_face_button_reversed(int slot);

CF_JoypadButton
bgame_gamepad_swap_face_button(CF_JoypadButton button);

bgame_gamepad_face_button_pair_t
bgame_gamepad_face_button_pair(
	CF_JoypadButton button,
	bgame_gamepad_face_button_mapping_t mapping,
	bool reversed
);

#endif
