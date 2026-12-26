#include <bgame/steam.h>
#include <bfmt_log.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include "internal.h"

#define BGAME_STEAM_DECK_HINT "SteamDeck"
#define BGAME_STEAM_PAD_INFO_ENV "SteamVirtualGamepadInfo"
#define BGAME_STEAM_PAD_CONFIGS "steamapps/common/Steam Controller Configs"
#define BGAME_STEAM_PAD_REVERSED "\"reverse_button_diamond_layout_v2\""
#define BGAME_STEAM_PATH_MAX 1024

static bool bgame__steam_is_deck;

static void
bgame_check_steam_deck(void) {
	if ((bgame__steam_is_deck = SDL_GetHintBoolean(BGAME_STEAM_DECK_HINT, false))) {
		BFMT_DEBUG("SteamDeck detected");
	}
}

BGAME_ON_LOAD(bgame_check_steam_deck) {
	bgame_check_steam_deck();
}

BGAME_AFTER_RELOAD(bgame_check_steam_deck) {
	bgame_check_steam_deck();
}

static const char*
bgame_steam_slot_value(const char* slot, const char* key) {
	const char* next_slot = SDL_strstr(slot + 1, "[slot ");
	const char* found = SDL_strstr(slot, key);
	if (found == NULL || (next_slot != NULL && found > next_slot)) { return NULL; }
	return found + SDL_strlen(key);
}

static bool
bgame_steam_swapped_by_sdl(const char* type) {
	return type != NULL
		&& (SDL_strncmp(type, "switch", 6) == 0 || SDL_strncmp(type, "joycon", 6) == 0);
}

static int
bgame_steam_root_length(const char* info_path) {
	int num_separators = 0;
	for (int i = (int)SDL_strlen(info_path) - 1; i >= 0; --i) {
		if (info_path[i] == '/' && ++num_separators == 2) { return i; }
	}
	return -1;
}

static bool
bgame_steam_find_preferences(const char* info_path, Uint64 handle, char* path, size_t path_size) {
	int root_length = bgame_steam_root_length(info_path);
	if (root_length < 0) { return false; }

	char configs[BGAME_STEAM_PATH_MAX];
	SDL_snprintf(configs, sizeof(configs), "%.*s/" BGAME_STEAM_PAD_CONFIGS, root_length, info_path);
	char pattern[64];
	SDL_snprintf(
		pattern, sizeof(pattern),
		"*/config/preferences_*%08X.vdf", (unsigned int)(handle & 0xffffffff)
	);

	int num_found = 0;
	char** found = SDL_GlobDirectory(configs, pattern, SDL_GLOB_CASEINSENSITIVE, &num_found);
	bool has_preferences = found != NULL && num_found > 0;
	if (has_preferences) {
		SDL_snprintf(path, path_size, "%s/%s", configs, found[0]);
	} else {
		BFMT_WARN("No Steam controller preferences match ", (const char*)pattern, " in ", (const char*)configs);
	}
	SDL_free(found);
	return has_preferences;
}

static bool
bgame_steam_preferences_reversed(const char* path) {
	char* preferences = SDL_LoadFile(path, NULL);
	if (preferences == NULL) {
		BFMT_WARN("Could not read ", path);
		return false;
	}

	const char* key = SDL_strstr(preferences, BGAME_STEAM_PAD_REVERSED);
	const char* value = key != NULL ? SDL_strchr(key + sizeof(BGAME_STEAM_PAD_REVERSED) - 1, '"') : NULL;
	bool reversed = value != NULL && SDL_strncmp(value, "\"1\"", 3) == 0;
	SDL_free(preferences);
	return reversed;
}

bool
bgame_steam_is_deck(void) {
	return bgame__steam_is_deck;
}

bool
bgame_steam_face_button_reversed(int slot) {
	const char* info_path = SDL_getenv(BGAME_STEAM_PAD_INFO_ENV);
	if (info_path == NULL) { return false; }

	char* info = SDL_LoadFile(info_path, NULL);
	if (info == NULL) {
		BFMT_WARN("Could not read ", info_path);
		return false;
	}

	char slot_header[32];
	SDL_snprintf(slot_header, sizeof(slot_header), "[slot %d]", slot);

	bool reversed = false;
	const char* slot_info = SDL_strstr(info, slot_header);
	const char* handle = slot_info != NULL ? bgame_steam_slot_value(slot_info, "\nhandle=") : NULL;
	if (handle != NULL && !bgame_steam_swapped_by_sdl(bgame_steam_slot_value(slot_info, "\ntype="))) {
		char path[BGAME_STEAM_PATH_MAX];
		if (bgame_steam_find_preferences(info_path, SDL_strtoull(handle, NULL, 0), path, sizeof(path))) {
			reversed = bgame_steam_preferences_reversed(path);
			BFMT_INFO(
				"Face buttons ", reversed ? "reversed" : "not reversed",
				" by ", (const char*)path
			);
		}
	}
	SDL_free(info);
	return reversed;
}

CF_JoypadButton
bgame_gamepad_swap_face_button(CF_JoypadButton button) {
	switch (button) {
		case CF_JOYPAD_BUTTON_A: return CF_JOYPAD_BUTTON_B;
		case CF_JOYPAD_BUTTON_B: return CF_JOYPAD_BUTTON_A;
		case CF_JOYPAD_BUTTON_X: return CF_JOYPAD_BUTTON_Y;
		case CF_JOYPAD_BUTTON_Y: return CF_JOYPAD_BUTTON_X;
		default: return button;
	}
}

bgame_gamepad_face_button_pair_t
bgame_gamepad_face_button_pair(
	CF_JoypadButton button,
	bgame_gamepad_face_button_mapping_t mapping,
	bool reversed
) {
	bgame_gamepad_face_button_pair_t pair = { .monitor = button, .visual = button };
	if (!reversed) { return pair; }

	switch (mapping) {
		case BGAME_GAMEPAD_FACE_BUTTON_DIRECTIONAL:
			pair.monitor = bgame_gamepad_swap_face_button(button);
			break;
		case BGAME_GAMEPAD_FACE_BUTTON_CONVENTIONAL:
			pair.visual = bgame_gamepad_swap_face_button(button);
			break;
	}
	return pair;
}
