#ifndef BGAME_RC_INPUT_H
#define BGAME_RC_INPUT_H

#include <bgame/rc.h>
#include <cute_input.h>

#define BGAME_RC_INPUT_ACK_FRAMES 120
#define BGAME_RC_INPUT_NAME_MAX 32

typedef struct {
	const char* name;
	int value;
} bgame_rc_input_name_t;

bool
bgame_rc_input_find_name(
	const bgame_rc_input_name_t* names, size_t num_names, size_t prefix_len,
	const char* text, size_t len,
	int* value
);

const char*
bgame_rc_input_name_of(
	const bgame_rc_input_name_t* names, size_t num_names, size_t prefix_len,
	int value
);

void
bgame_rc_input_next_name(const char** chord, char name[BGAME_RC_INPUT_NAME_MAX]);

void
bgame_rc_input_move_pointer(float x, float y);

bgame_rc_status_t
bgame_rc_input_click(bgame_rc_call_t* call, CF_MouseButton button);

#endif
