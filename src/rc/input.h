#ifndef BGAME_RC_INPUT_H
#define BGAME_RC_INPUT_H

#include <bgame/rc.h>
#include <cute_input.h>

#define BGAME_RC_INPUT_ACK_FRAMES 120

void
bgame_rc_input_move_pointer(float x, float y);

bgame_rc_status_t
bgame_rc_input_click(bgame_rc_call_t* call, CF_MouseButton button);

#endif
