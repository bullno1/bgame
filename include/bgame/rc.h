#ifndef BGAME_RC_H
#define BGAME_RC_H

#include <stdbool.h>
#include <stddef.h>
#include <autolist.h>
#include <bmacro.h>
#include <bfmt.h>
#include <bgame/bco.h>

#define BGAME_RC_PROTOCOL 1

typedef struct {
	const char* endpoint;
} bgame_rc_options_t;

typedef enum {
	BGAME_RC_PENDING,
	BGAME_RC_OK,
	BGAME_RC_ERR,
} bgame_rc_status_t;

typedef enum {
	BGAME_RC_TEXT,
	BGAME_RC_JSON,
} bgame_rc_output_t;

typedef struct bgame_rc_call_s bgame_rc_call_t;

typedef struct bgame_rc_command_s {
	const char* name;
	const char* help;
	bgame_rc_output_t output;
	bgame_rc_status_t (*run)(bgame_rc_call_t* call);
} bgame_rc_command_t;

#define BGAME_RC_COMMAND(NAME, ...) \
	AUTOLIST_ENTRY_EX( \
		bgame__rc_command_list, \
		bgame_rc_command_t, \
		NAME, \
		BCONCAT(bgame_rc_command_, NAME) \
	) = { \
		.name = BSTRINGIFY(NAME), \
		__VA_ARGS__ \
	}

bool
bgame_rc_start(bgame_rc_options_t options);

void
bgame_rc_update(void);

void
bgame_rc_stop(void);

void
bgame_rc_check_reload(void);

void
bgame_rc_before_reload(void);

void
bgame_rc_after_reload(void);

const char*
bgame_rc_args(const bgame_rc_call_t* call);

int
bgame_rc_frame(const bgame_rc_call_t* call);

void*
bgame_rc_state(bgame_rc_call_t* call, size_t size);

#define bgame_rc_print(CALL, ...) \
	(bfmt_print(bgame_rc__begin_output(CALL), __VA_ARGS__), bgame_rc__end_output(CALL))

#define bgame_rc_ok(CALL, ...) \
	( \
		__VA_OPT__(bfmt_print)(bgame_rc__begin_result(CALL) __VA_OPT__(, __VA_ARGS__)), \
		bgame_rc__finish(CALL, BGAME_RC_OK) \
	)

#define bgame_rc_err(CALL, ...) \
	( \
		__VA_OPT__(bfmt_print)(bgame_rc__begin_result(CALL) __VA_OPT__(, __VA_ARGS__)), \
		bgame_rc__finish(CALL, BGAME_RC_ERR) \
	)

#define bgame_rc_spawn(CALL, CORO, ...) \
	bco_spawn(bgame_rc__coro(CALL), CORO, (CALL) __VA_OPT__(,) __VA_ARGS__)

bfmt_stream_t*
bgame_rc__begin_output(bgame_rc_call_t* call);

void
bgame_rc__end_output(bgame_rc_call_t* call);

bfmt_stream_t*
bgame_rc__begin_result(bgame_rc_call_t* call);

bgame_rc_status_t
bgame_rc__finish(bgame_rc_call_t* call, bgame_rc_status_t status);

bco_t*
bgame_rc__coro(bgame_rc_call_t* call);

#endif
