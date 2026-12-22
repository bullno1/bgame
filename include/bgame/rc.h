#ifndef BGAME_RC_H
#define BGAME_RC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <autolist.h>
#include <bmacro.h>
#include <bfmt.h>
#include <bgame/bco.h>
#include <bgame/scene.h>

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

typedef enum {
	BGAME_RC_CLOCK_UPDATE,
	BGAME_RC_CLOCK_RENDER,
	BGAME_RC_CLOCK_SECONDS,
} bgame_rc_clock_t;

typedef struct bgame_rc_call_s bgame_rc_call_t;

typedef struct {
	const char* chars;
	int len;
} bgame_rc_word_t;

typedef struct {
	const char* pos;
	bool failed;
} bgame_rc_reader_t;

typedef enum {
	BGAME_RC_ARGS_MORE,
	BGAME_RC_ARGS_DONE,
	BGAME_RC_ARGS_ERR,
} bgame_rc_args_state_t;

typedef struct bgame_rc_command_s {
	const char* name;
	const char* help;
	const char* file;
	int line;
	bgame_rc_output_t output;
	bgame_scene_reg_t scene;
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
		.file = __FILE__, \
		.line = __LINE__, \
		__VA_ARGS__ \
	}

#define BGAME_RC_SCENE_COMMAND(SCENE, NAME, ...) \
	BGAME_RC_COMMAND( \
		NAME, \
		.scene = { .name = BSTRINGIFY(SCENE), .def = &BCONCAT(bgame_scene_, SCENE) }, \
		__VA_ARGS__ \
	)

typedef struct bgame_rc_event_s {
	const char* name;
	const char* help;
	const char* file;
	int line;
	bgame_rc_output_t output;
	bool retained;
	int index;
} bgame_rc_event_t;

#define BGAME_RC_EVENT(NAME, ...) \
	AUTOLIST_ENTRY_EX( \
		bgame__rc_event_list, \
		bgame_rc_event_t, \
		NAME, \
		BCONCAT(bgame_rc_event_, NAME) \
	) = { \
		.name = BSTRINGIFY(NAME), \
		.file = __FILE__, \
		.line = __LINE__, \
		.index = -1, \
		__VA_ARGS__ \
	}

#define BGAME_RC_DECLARE_EVENT(NAME) \
	extern bgame_rc_event_t BCONCAT(bgame_rc_event_, NAME)

bool
bgame_rc_start(bgame_rc_options_t options);

const char*
bgame_rc_endpoint(void);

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

bgame_rc_reader_t
bgame_rc_make_reader(const bgame_rc_call_t* call);

bgame_rc_args_state_t
bgame_rc_args_state(const bgame_rc_reader_t* args);

bgame_rc_word_t
bgame_rc_read_word(bgame_rc_reader_t* args);

int
bgame_rc_read_int(bgame_rc_reader_t* args, int min, int max);

uint64_t
bgame_rc_read_uint(bgame_rc_reader_t* args, int base);

double
bgame_rc_read_number(bgame_rc_reader_t* args);

double
bgame_rc_clock(const bgame_rc_call_t* call, bgame_rc_clock_t clock);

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

#define bgame_rc_subscribed(NAME) \
	bgame_rc__subscribed(&BCONCAT(bgame_rc_event_, NAME))

#define bgame_rc_emit(NAME, ...) \
	((void)(bgame_rc__begin_event(&BCONCAT(bgame_rc_event_, NAME)) && ( \
		__VA_OPT__(bfmt_print(bgame_rc__event_stream(), __VA_ARGS__),) \
		bgame_rc__end_event(&BCONCAT(bgame_rc_event_, NAME)), \
		true \
	)))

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

bool
bgame_rc__subscribed(const bgame_rc_event_t* event);

bool
bgame_rc__begin_event(const bgame_rc_event_t* event);

bfmt_stream_t*
bgame_rc__event_stream(void);

void
bgame_rc__end_event(const bgame_rc_event_t* event);

#endif
