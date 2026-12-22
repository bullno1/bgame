#include <bgame/rc.h>
#include <bgame/app.h>
#include <bgame/entrypoint.h>
#include <bgame/allocator.h>
#include <bgame/reloadable.h>
#include <bfmt_log.h>
#include <barray.h>
#include <cute_app.h>
#include <cute_defines.h>
#include <cute_c_runtime.h>
#include <cute_multithreading.h>
#include <cute_time.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"
#include "rc/internal.h"

AUTOLIST_DEFINE(bgame__rc_command_list)
AUTOLIST_DEFINE(bgame__rc_event_list)

#define RC_MAX_CONNECTIONS 4
#define RC_MAX_INSTANCES 16
#define RC_LINE_MAX 1024
#define RC_STATE_MAX 128
#define RC_CORO_STACK 1024
#define RC_OUTPUT_MAX (16 * 1024 * 1024)
#define RC_ENDPOINT_MAX 256
#define RC_EVENT_NAME_MAX 48
#define RC_LOG_TEXT_MAX (BLOG_LINE_BUF_SIZE + 512)
#define RC_LOG_QUEUE_MAX (16 * 1024)
#define RC_UPDATE_SECONDS_MAX 1.

static_assert(RC_MAX_CONNECTIONS <= 32, "A connection is a bit in a row's subscribers");

typedef struct rc_connection_s rc_connection_t;

#define RC_CLOCK_COUNT (BGAME_RC_CLOCK_SECONDS + 1)
#define RC_SECONDS_WHOLE_MAX 0x1p53
#define RC_SECONDS(VALUE) bfmt_with(rc_format_seconds, (VALUE), { 0 })

static const char* const rc_clock_units[RC_CLOCK_COUNT] = {
	[BGAME_RC_CLOCK_UPDATE] = "updates",
	[BGAME_RC_CLOCK_RENDER] = "renders",
	[BGAME_RC_CLOCK_SECONDS] = "seconds",
};

static bfmt_formatter(double, rc_format_seconds, bfmt_no_options_t) {
	(void)options;
	if (value < RC_SECONDS_WHOLE_MAX && value == floor(value)) {
		bfmt_print(ctx, (long long)value);
	} else {
		bfmt_print(ctx, bfmt(value, { .style = BFMT_FLOAT_GENERAL }));
	}
}
bfmt_register_formatter(double, rc_format_seconds, bfmt_no_options_t)

struct bgame_rc_call_s {
	rc_connection_t* connection;
	bool active;
	bool spawned;
	bool has_result;
	bgame_rc_status_t result;
	double began_at[RC_CLOCK_COUNT];
	int args;
	char line[RC_LINE_MAX];
	_Alignas(bgame_max_align_t) char state[RC_STATE_MAX];
};

struct rc_connection_s {
	bgame_rc_handle_t handle;
	bool eof;
	bool skipping;
	double timeout;
	int in_len;
	char in[RC_LINE_MAX];
	int gamepad;
	barray(char) out;
	size_t out_sent;
	barray(char) result;
	bco_t* coro;
	bgame_rc_call_t call;
};

typedef struct {
	char name[RC_EVENT_NAME_MAX];
	uint32_t subscribers;
	barray(char) retained;
} rc_event_row_t;

typedef struct {
	bgame_rc_handle_t listener;
	int instance;
	char identity[RC_ENDPOINT_MAX];
	char endpoint[RC_ENDPOINT_MAX + 1];
	int reloads;
	uint64_t update_ticks;
	uint64_t real_ticks;
	double clocks[RC_CLOCK_COUNT];
	rc_connection_t connections[RC_MAX_CONNECTIONS];
	barray(rc_event_row_t) events;
	barray(char) event_line;
} rc_state_t;

typedef struct {
	rc_connection_t* connection;
	bool line_start;
	bool wrote;
} rc_output_t;

typedef struct {
	int len;
	int dropped;
	char text[RC_LOG_QUEUE_MAX];
} rc_log_queue_t;

BGAME_PRIVATE_VAR(bgame_rc, rc_state_t*, rc)
BGAME_PRIVATE_VAR(bgame_rc, size_t, rc_state_size)

static rc_output_t rc_output;
static bfmt_stream_t rc_stream;
static bool rc_writing;
static bool rc_event_has_text;
static bool rc_log_sink_added;
static CF_ThreadId rc_main_thread;
static atomic_bool rc_log_enabled;
static atomic_flag rc_log_lock = ATOMIC_FLAG_INIT;
static rc_log_queue_t rc_log_queue;

BGAME_RC_EVENT(log,
	.help = "A line of the log: <level> <file>:<line> <text>",
);

BGAME_RC_EVENT(reload,
	.help = "A hot reload of the code: begin <count>, then end <count>, the count wait_reload waits for",
);

static void
rc_append(barray(char)* buffer, const char* text, size_t len) {
	if (len == 0) { return; }

	size_t old_len = barray_len(*buffer);
	barray_resize(*buffer, old_len + len, bgame_default_allocator);
	memcpy(*buffer + old_len, text, len);
}

static void
rc_write_raw(void* userdata, const char* string, int len) {
	rc_connection_t* connection = userdata;
	rc_append(&connection->out, string, (size_t)len);
}

static void
rc_write_output(void* userdata, const char* string, int len) {
	rc_output_t* output = userdata;
	rc_connection_t* connection = output->connection;

	int start = 0;
	for (int i = 0; i <= len; ++i) {
		bool newline = i < len && string[i] == '\n';
		if (i < len && !newline) { continue; }

		int segment_len = i - start + (newline ? 1 : 0);
		if (segment_len > 0) {
			if (output->line_start) { rc_append(&connection->out, "| ", 2); }
			rc_append(&connection->out, string + start, (size_t)segment_len);
			output->line_start = newline;
			output->wrote = true;
		}
		start = i + 1;
	}
}

static void
rc_write_result(void* userdata, const char* string, int len) {
	rc_connection_t* connection = userdata;

	size_t old_len = barray_len(connection->result);
	rc_append(&connection->result, string, (size_t)len);
	for (size_t i = old_len; i < barray_len(connection->result); ++i) {
		char c = connection->result[i];
		if (c == '\n' || c == '\r') { connection->result[i] = ' '; }
	}
}

static void
rc_write_event(void* userdata, const char* string, int len) {
	(void)userdata;
	if (len <= 0) { return; }

	if (!rc_event_has_text) {
		rc_event_has_text = true;
		rc_append(&rc->event_line, " ", 1);
	}

	size_t old_len = barray_len(rc->event_line);
	rc_append(&rc->event_line, string, (size_t)len);
	for (size_t i = old_len; i < barray_len(rc->event_line); ++i) {
		char c = rc->event_line[i];
		if (c == '\n' || c == '\r') { rc->event_line[i] = ' '; }
	}
}

static bfmt_stream_t rc_event_stream = { .write = rc_write_event };

bfmt_stream_t*
bgame_rc__begin_output(bgame_rc_call_t* call) {
	rc_writing = true;
	rc_output = (rc_output_t){ .connection = call->connection, .line_start = true };
	rc_stream = (bfmt_stream_t){ .write = rc_write_output, .userdata = &rc_output };
	return &rc_stream;
}

void
bgame_rc__end_output(bgame_rc_call_t* call) {
	rc_connection_t* connection = call->connection;
	if (!rc_output.wrote) {
		rc_append(&connection->out, "| \n", 3);
	} else if (!rc_output.line_start) {
		rc_append(&connection->out, "\n", 1);
	}
	rc_writing = false;
}

bfmt_stream_t*
bgame_rc__begin_result(bgame_rc_call_t* call) {
	barray_clear(call->connection->result);
	rc_stream = (bfmt_stream_t){ .write = rc_write_result, .userdata = call->connection };
	return &rc_stream;
}

bgame_rc_status_t
bgame_rc__finish(bgame_rc_call_t* call, bgame_rc_status_t status) {
	call->has_result = true;
	call->result = status;
	return status;
}

bco_t*
bgame_rc__coro(bgame_rc_call_t* call) {
	CF_ASSERT(call->active && !call->spawned);
	call->spawned = true;
	return call->connection->coro;
}

bool
bgame_rc__subscribed(const bgame_rc_event_t* event) {
	if (rc == NULL) { return false; }

	CF_ASSERT(event->index >= 0 && event->index < (int)barray_len(rc->events));
	return rc->events[event->index].subscribers != 0;
}

bool
bgame_rc__begin_event(const bgame_rc_event_t* event) {
	if (rc == NULL) { return false; }

	CF_ASSERT(event->index >= 0 && event->index < (int)barray_len(rc->events));
	if (!event->retained && rc->events[event->index].subscribers == 0) { return false; }

	CF_ASSERT(!rc_writing);
	rc_writing = true;
	rc_event_has_text = false;
	barray_clear(rc->event_line);
	rc_append(&rc->event_line, "! ", 2);
	rc_append(&rc->event_line, event->name, strlen(event->name));
	return true;
}

bfmt_stream_t*
bgame_rc__event_stream(void) {
	return &rc_event_stream;
}

void
bgame_rc__end_event(const bgame_rc_event_t* event) {
	rc_event_row_t* row = &rc->events[event->index];
	rc_append(&rc->event_line, "\n", 1);

	size_t len = barray_len(rc->event_line);
	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		if ((row->subscribers & (UINT32_C(1) << i)) == 0) { continue; }
		rc_append(&rc->connections[i].out, rc->event_line, len);
	}

	if (event->retained) {
		barray_clear(row->retained);
		rc_append(&row->retained, rc->event_line, len);
	}

	rc_writing = false;
}

static void
rc_resolve_events(void) {
	AUTOLIST_FOREACH(entry, bgame__rc_event_list) {
		bgame_rc_event_t* event = entry->value_addr;
		CF_ASSERT(strlen(event->name) < RC_EVENT_NAME_MAX);

		int num_rows = (int)barray_len(rc->events);
		int index = 0;
		while (index < num_rows && strcmp(rc->events[index].name, event->name) != 0) { ++index; }
		if (index == num_rows) {
			rc_event_row_t row = { 0 };
			snprintf(row.name, sizeof(row.name), "%s", event->name);
			barray_push(rc->events, row, bgame_default_allocator);
		}
		event->index = index;
	}
}

static const bgame_rc_event_t*
rc_find_event(const char* name) {
	AUTOLIST_FOREACH(entry, bgame__rc_event_list) {
		const bgame_rc_event_t* event = entry->value_addr;
		if (strcmp(event->name, name) == 0) { return event; }
	}

	return NULL;
}

static void
rc_lock_log_queue(void) {
	while (atomic_flag_test_and_set_explicit(&rc_log_lock, memory_order_acquire)) { }
}

static void
rc_unlock_log_queue(void) {
	atomic_flag_clear_explicit(&rc_log_lock, memory_order_release);
}

static void
rc_emit_log(const char* text, int len) {
	if (!bgame_rc__begin_event(&bgame_rc_event_log)) { return; }

	rc_write_event(NULL, text, len);
	bgame_rc__end_event(&bgame_rc_event_log);
}

static void
rc_log_sink(const blog_ctx_t* ctx, blog_str_t msg, void* userdata) {
	(void)userdata;
	static const char* const level_names[] = {
		[BLOG_LEVEL_TRACE] = "trace",
		[BLOG_LEVEL_DEBUG] = "debug",
		[BLOG_LEVEL_INFO] = "info",
		[BLOG_LEVEL_WARN] = "warn",
		[BLOG_LEVEL_ERROR] = "error",
		[BLOG_LEVEL_FATAL] = "fatal",
	};

	if (!atomic_load(&rc_log_enabled)) { return; }

	bool main_thread = cf_thread_id() == rc_main_thread;
	if (main_thread && !bgame_rc__subscribed(&bgame_rc_event_log)) { return; }

	char text[RC_LOG_TEXT_MAX];
	int len = snprintf(
		text, sizeof(text),
		"%s %.*s:%d %.*s",
		level_names[ctx->level],
		ctx->file.len, ctx->file.data,
		ctx->line,
		msg.len, msg.data
	);
	if (len >= (int)sizeof(text)) { len = (int)sizeof(text) - 1; }

	if (main_thread && !rc_writing) {
		rc_emit_log(text, len);
		return;
	}

	for (int i = 0; i < len; ++i) {
		if (text[i] == '\n') { text[i] = ' '; }
	}
	text[len++] = '\n';

	rc_lock_log_queue();
	if (rc_log_queue.len + len <= RC_LOG_QUEUE_MAX) {
		memcpy(rc_log_queue.text + rc_log_queue.len, text, (size_t)len);
		rc_log_queue.len += len;
	} else {
		++rc_log_queue.dropped;
	}
	rc_unlock_log_queue();
}

static void
rc_flush_log_queue(void) {
	static char lines[RC_LOG_QUEUE_MAX];

	rc_lock_log_queue();
	int len = rc_log_queue.len;
	int dropped = rc_log_queue.dropped;
	memcpy(lines, rc_log_queue.text, (size_t)len);
	rc_log_queue.len = 0;
	rc_log_queue.dropped = 0;
	rc_unlock_log_queue();

	int start = 0;
	for (int i = 0; i < len; ++i) {
		if (lines[i] != '\n') { continue; }

		rc_emit_log(lines + start, i - start);
		start = i + 1;
	}

	if (dropped > 0 && bgame_rc__subscribed(&bgame_rc_event_log)) {
		BFMT_WARN(dropped, " log lines were dropped before they reached remote control");
	}
}

static void
rc_add_log_sink(void) {
	atomic_store(&rc_log_enabled, true);
	if (rc_log_sink_added) { return; }

	rc_log_sink_added = true;
	rc_main_thread = cf_thread_id();
	if (blog_add_logger(BLOG_LEVEL_TRACE, rc_log_sink, NULL) < 0) {
		BFMT_WARN("No logger is left for remote control: the log event is never sent");
	}
}

static void
rc_stop_log_sink(void) {
	atomic_store(&rc_log_enabled, false);

	rc_lock_log_queue();
	rc_log_queue.len = 0;
	rc_log_queue.dropped = 0;
	rc_unlock_log_queue();
}

BGAME_AFTER_RELOAD(bgame_rc_events) {
	if (rc == NULL) { return; }

	if (rc_state_size != sizeof(rc_state_t)) {
		BFMT_ERROR("The reload changed the layout of remote control's state: it is off until a restart");
		rc = NULL;
		return;
	}

	rc_resolve_events();
	rc_add_log_sink();
}

const char*
bgame_rc_args(const bgame_rc_call_t* call) {
	return call->line + call->args;
}

bgame_rc_reader_t
bgame_rc_make_reader(const bgame_rc_call_t* call) {
	return (bgame_rc_reader_t){ .pos = bgame_rc_args(call) };
}

bgame_rc_args_state_t
bgame_rc_args_state(const bgame_rc_reader_t* args) {
	if (args->failed) { return BGAME_RC_ARGS_ERR; }

	return args->pos[strspn(args->pos, " \t")] != '\0' ? BGAME_RC_ARGS_MORE : BGAME_RC_ARGS_DONE;
}

bgame_rc_word_t
bgame_rc_read_word(bgame_rc_reader_t* args) {
	if (bgame_rc_args_state(args) != BGAME_RC_ARGS_MORE) {
		args->failed = true;
		return (bgame_rc_word_t){ .chars = args->pos };
	}

	args->pos += strspn(args->pos, " \t");
	bgame_rc_word_t word = { .chars = args->pos, .len = (int)strcspn(args->pos, " \t") };
	args->pos += word.len;
	return word;
}

int
bgame_rc_read_int(bgame_rc_reader_t* args, int min, int max) {
	bgame_rc_word_t word = bgame_rc_read_word(args);
	if (args->failed) { return 0; }

	char* end;
	long long value = strtoll(word.chars, &end, 10);
	args->failed = end != args->pos || value < min || value > max;
	return args->failed ? 0 : (int)value;
}

uint64_t
bgame_rc_read_uint(bgame_rc_reader_t* args, int base) {
	bgame_rc_word_t word = bgame_rc_read_word(args);
	if (args->failed) { return 0; }

	char* end;
	errno = 0;
	uint64_t value = strtoull(word.chars, &end, base);
	args->failed = !isalnum((unsigned char)word.chars[0]) || end != args->pos || errno == ERANGE;
	return args->failed ? 0 : value;
}

double
bgame_rc_read_number(bgame_rc_reader_t* args) {
	bgame_rc_word_t word = bgame_rc_read_word(args);
	if (args->failed) { return 0.; }

	char* end;
	double value = strtod(word.chars, &end);
	args->failed = end != args->pos || !isfinite(value);
	return args->failed ? 0. : value;
}

double
bgame_rc_clock(const bgame_rc_call_t* call, bgame_rc_clock_t clock) {
	return rc->clocks[clock] - call->began_at[clock];
}

void*
bgame_rc_state(bgame_rc_call_t* call, size_t size) {
	CF_ASSERT(size <= RC_STATE_MAX);
	return call->state;
}

int*
bgame_rc_gamepad_selection(bgame_rc_call_t* call) {
	return &call->connection->gamepad;
}

static const bgame_rc_command_t*
rc_find_command(const char* name) {
	AUTOLIST_FOREACH(entry, bgame__rc_command_list) {
		const bgame_rc_command_t* command = entry->value_addr;
		if (strcmp(command->name, name) == 0) { return command; }
	}

	return NULL;
}

static void
rc_reply(rc_connection_t* connection, bgame_rc_status_t status) {
	const char* word = status == BGAME_RC_OK ? "ok" : "err";
	rc_append(&connection->out, word, strlen(word));
	if (barray_len(connection->result) > 0) {
		rc_append(&connection->out, " ", 1);
		rc_append(&connection->out, connection->result, barray_len(connection->result));
	}
	rc_append(&connection->out, "\n", 1);
	barray_clear(connection->result);
}

static void
rc_end_call(rc_connection_t* connection, bgame_rc_status_t status) {
	rc_reply(connection, status);
	connection->call.active = false;
}

static void
rc_cancel_call(rc_connection_t* connection) {
	bgame_rc_call_t* call = &connection->call;
	if (!call->active) { return; }

	if (call->spawned) { bco_terminate(connection->coro); }
	call->active = false;
}

static void
rc_begin_call(rc_connection_t* connection) {
	bgame_rc_call_t* call = &connection->call;
	call->connection = connection;
	call->active = true;
	call->spawned = false;
	call->has_result = false;
	for (int i = 0; i < RC_CLOCK_COUNT; ++i) { call->began_at[i] = rc->clocks[i]; }
	memset(call->state, 0, sizeof(call->state));
	barray_clear(connection->result);

	char* name_end = call->line;
	while (*name_end != '\0' && *name_end != ' ' && *name_end != '\t') { ++name_end; }
	char* args = name_end;
	if (*args != '\0') {
		*args++ = '\0';
		while (*args == ' ' || *args == '\t') { ++args; }
	}
	call->args = (int)(args - call->line);
}

static void
rc_check_timeout(rc_connection_t* connection) {
	bgame_rc_call_t* call = &connection->call;
	if (connection->timeout <= 0. || bgame_rc_clock(call, BGAME_RC_CLOCK_SECONDS) < connection->timeout) {
		return;
	}

	rc_cancel_call(connection);
	if (!call->has_result) {
		bgame_rc_err(call, "timed out after ", RC_SECONDS(connection->timeout), " seconds");
	}
	rc_end_call(connection, call->result);
}

static void
rc_step_call(rc_connection_t* connection) {
	bgame_rc_call_t* call = &connection->call;

	if (!call->spawned) {
		const bgame_rc_command_t* command = rc_find_command(call->line);
		if (command == NULL) {
			rc_end_call(connection, bgame_rc_err(call, "unknown command: ", (const char*)call->line));
			return;
		}

		if (command->scene.def != NULL) {
			bgame_scene_reg_t current = bgame_current_scene();
			if (current.def != command->scene.def) {
				rc_end_call(
					connection,
					bgame_rc_err(call, "not in scene ", command->scene.name, ": ", current.name)
				);
				return;
			}
		}

		CF_ASSERT(command->run != NULL);
		bgame_rc_status_t status = command->run(call);
		if (!call->spawned) {
			if (status == BGAME_RC_PENDING) {
				rc_check_timeout(connection);
			} else {
				rc_end_call(connection, status);
			}
			return;
		}
	}

	if (bco_resume(connection->coro) == BCO_TERMINATED) {
		rc_end_call(connection, call->has_result ? call->result : BGAME_RC_OK);
	} else {
		rc_check_timeout(connection);
	}
}

void
bgame_rc_cancel_scene_calls(const bgame_scene_def_t* scene, const char* reason) {
	if (rc == NULL) { return; }

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		bgame_rc_call_t* call = &connection->call;
		if (!call->active) { continue; }

		const bgame_rc_command_t* command = rc_find_command(call->line);
		if (command == NULL || command->scene.def != scene) { continue; }

		rc_cancel_call(connection);
		if (!call->has_result) {
			bgame_rc_err(call, "scene ", command->scene.name, " ", reason);
		}
		rc_end_call(connection, call->result);
	}
}

static bool
rc_next_line(rc_connection_t* connection) {
	while (true) {
		char* newline = memchr(connection->in, '\n', (size_t)connection->in_len);
		if (newline == NULL) {
			if (connection->in_len == RC_LINE_MAX) {
				if (!connection->skipping) {
					connection->skipping = true;
					bgame_rc_err(&connection->call, "line too long");
					rc_reply(connection, BGAME_RC_ERR);
				}
				connection->in_len = 0;
			}
			return false;
		}

		int len = (int)(newline - connection->in);
		int consumed = len + 1;
		bool skipped = connection->skipping;
		connection->skipping = false;

		if (!skipped) {
			const char* begin = connection->in;
			while (len > 0 && (*begin == ' ' || *begin == '\t')) {
				++begin;
				--len;
			}
			while (len > 0 && (begin[len - 1] == '\r' || begin[len - 1] == ' ' || begin[len - 1] == '\t')) {
				--len;
			}
			memcpy(connection->call.line, begin, (size_t)len);
			connection->call.line[len] = '\0';
		}

		connection->in_len -= consumed;
		memmove(connection->in, connection->in + consumed, (size_t)connection->in_len);

		if (!skipped && len > 0) { return true; }
	}
}

static bool
rc_flush(rc_connection_t* connection) {
	size_t len = barray_len(connection->out);
	while (connection->out_sent < len) {
		size_t remaining = len - connection->out_sent;
		int chunk = remaining > (size_t)(1 << 20) ? (1 << 20) : (int)remaining;
		int num_bytes = bgame_rc_platform_write(
			connection->handle, connection->out + connection->out_sent, chunk
		);
		if (num_bytes < 0) { return false; }
		if (num_bytes == 0) { break; }
		connection->out_sent += (size_t)num_bytes;
	}

	if (connection->out_sent == len) {
		barray_clear(connection->out);
		connection->out_sent = 0;
	}

	return barray_len(connection->out) - connection->out_sent <= RC_OUTPUT_MAX;
}

static void
rc_close_connection(rc_connection_t* connection) {
	rc_cancel_call(connection);

	uint32_t bit = UINT32_C(1) << (connection - rc->connections);
	for (size_t i = 0; i < barray_len(rc->events); ++i) {
		rc->events[i].subscribers &= ~bit;
	}

	bgame_rc_platform_close(connection->handle);
	connection->handle = 0;
	connection->eof = false;
	connection->skipping = false;
	connection->timeout = 0.;
	connection->gamepad = 0;
	connection->in_len = 0;
	connection->out_sent = 0;
	barray_clear(connection->out);
	barray_clear(connection->result);
}

static void
rc_open_connection(rc_connection_t* connection, bgame_rc_handle_t handle) {
	connection->handle = handle;
	connection->call.connection = connection;

	bfmt_stream_t greeting = { .write = rc_write_raw, .userdata = connection };
	bfmt_print(
		&greeting,
		"! hello ", (const char*)rc->identity,
		" instance=", rc->instance,
		" protocol=", BGAME_RC_PROTOCOL,
		"\n"
	);
}

static void
rc_update_connection(rc_connection_t* connection) {
	bool closed = false;
	while (true) {
		int room = RC_LINE_MAX - connection->in_len;
		if (room == 0 && !connection->eof) { break; }

		char discarded;
		int num_bytes = bgame_rc_platform_read(
			connection->handle,
			room > 0 ? connection->in + connection->in_len : &discarded,
			room > 0 ? room : 1
		);
		if (num_bytes == BGAME_RC_IO_CLOSED) {
			closed = true;
			break;
		}
		if (num_bytes == BGAME_RC_IO_EOF) {
			connection->eof = true;
			break;
		}
		if (num_bytes == 0) { break; }
		if (room > 0) { connection->in_len += num_bytes; }
	}

	if (closed) {
		rc_close_connection(connection);
		return;
	}

	bool idle = false;
	while (true) {
		if (!connection->call.active) {
			if (!rc_next_line(connection)) {
				idle = true;
				break;
			}
			rc_begin_call(connection);
		}

		rc_step_call(connection);
		if (connection->call.active) { break; }
	}

	bool flushed = rc_flush(connection);
	bool done = connection->eof && idle && barray_len(connection->out) == 0;
	if (!flushed || done) { rc_close_connection(connection); }
}

bool
bgame_rc_start(bgame_rc_options_t options) {
	if (rc != NULL) { return true; }

#if !BGAME_RC_SUPPORTED
	(void)options;
	BFMT_WARN("Remote control is not supported on this platform");
	return false;
#else
	const bgame_app_t* app = bgame_app_info();
	bool named = app != NULL && app->company != NULL && app->name != NULL;

	char identity[RC_ENDPOINT_MAX];
	if (named) {
		snprintf(identity, sizeof(identity), "%s/%s", app->company, app->name);
	} else {
		snprintf(identity, sizeof(identity), "unknown");
	}

	bgame_rc_handle_t listener = 0;
	int instance = -1;
	char endpoint[RC_ENDPOINT_MAX];
	if (options.endpoint != NULL) {
		snprintf(endpoint, sizeof(endpoint), "%s", options.endpoint);
		if (bgame_rc_platform_listen(endpoint, true, &listener) != BGAME_RC_LISTEN_OK) {
			BFMT_ERROR("Could not listen for remote control at ", (const char*)endpoint);
			return false;
		}
	} else {
		if (!named) {
			BFMT_ERROR("The app has no company or no name: no remote control endpoint");
			return false;
		}

		for (int i = 0; i < RC_MAX_INSTANCES; ++i) {
			snprintf(endpoint, sizeof(endpoint), "%s/%d", identity, i);
			bgame_rc_listen_result_t result = bgame_rc_platform_listen(endpoint, false, &listener);
			if (result == BGAME_RC_LISTEN_OK) {
				instance = i;
				break;
			}
			if (result == BGAME_RC_LISTEN_FAILED) { break; }
		}

		if (instance < 0) {
			BFMT_ERROR("Could not listen for remote control as ", (const char*)identity);
			return false;
		}
	}

	rc = bgame_zalloc(sizeof(rc_state_t), bgame_default_allocator);
	rc_state_size = sizeof(rc_state_t);
	rc->update_ticks = CF_TICKS;
	rc->real_ticks = cf_get_ticks();
	rc->listener = listener;
	rc->instance = instance;
	memcpy(rc->identity, identity, sizeof(identity));
	snprintf(rc->endpoint, sizeof(rc->endpoint), "%s%s", options.endpoint != NULL ? "" : "@", endpoint);
	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc->connections[i].coro = bgame_zalloc(bco_mem_size(RC_CORO_STACK), bgame_default_allocator);
	}
	rc_resolve_events();
	rc_add_log_sink();

	BFMT_INFO("Remote control listening at ", (const char*)endpoint);
	return true;
#endif
}

void
bgame_rc_stop(void) {
	if (rc == NULL) { return; }

	rc_stop_log_sink();
	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { rc_close_connection(connection); }
		barray_free(connection->out, bgame_default_allocator);
		barray_free(connection->result, bgame_default_allocator);
		bgame_free(connection->coro, bgame_default_allocator);
	}
	bgame_rc_gamepad_stop();
	bgame_rc_video_stop();
	bgame_rc_ui_stop();

	for (size_t i = 0; i < barray_len(rc->events); ++i) {
		barray_free(rc->events[i].retained, bgame_default_allocator);
	}
	barray_free(rc->events, bgame_default_allocator);
	barray_free(rc->event_line, bgame_default_allocator);

	bgame_rc_platform_close_listener(rc->listener);
	bgame_free(rc, bgame_default_allocator);
	rc = NULL;
}

static int
rc_count_updates(uint64_t ticks) {
	if (CF_DELTA_TIME_FIXED <= 0.f) { return ticks != 0; }

	double ticks_per_update = (double)CF_DELTA_TIME_FIXED * (double)cf_get_tick_frequency();
	return (int)llround((double)ticks / ticks_per_update);
}

void
bgame_rc_update(void) {
	if (rc == NULL) { return; }

	uint64_t real_ticks = cf_get_ticks();
	double seconds = (double)(real_ticks - rc->real_ticks) / (double)cf_get_tick_frequency();
	rc->clocks[BGAME_RC_CLOCK_UPDATE] += (double)rc_count_updates(CF_TICKS - rc->update_ticks);
	rc->clocks[BGAME_RC_CLOCK_RENDER] += 1.;
	rc->clocks[BGAME_RC_CLOCK_SECONDS] += seconds < RC_UPDATE_SECONDS_MAX ? seconds : RC_UPDATE_SECONDS_MAX;
	rc->update_ticks = CF_TICKS;
	rc->real_ticks = real_ticks;

	rc_flush_log_queue();

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { continue; }

		bgame_rc_handle_t handle;
		if (!bgame_rc_platform_accept(rc->listener, &handle)) { break; }
		rc_open_connection(connection, handle);
	}

	bgame_rc_video_update();

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { rc_update_connection(connection); }
	}

	bgame_rc_ui_update();
}

const char*
bgame_rc_endpoint(void) {
	return rc != NULL ? rc->endpoint : NULL;
}

void
bgame_rc_check_reload(void) {
	if (rc == NULL) { return; }

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (!connection->call.active || !connection->call.spawned) { continue; }

		bco_loc_t blocker;
		if (!bco_reloadable(connection->coro, &blocker)) {
			bgame_veto_reload_at(blocker.file, blocker.line);
		}
	}
}

void
bgame_rc_before_reload(void) {
	if (rc == NULL) { return; }

	rc_flush_log_queue();
	bgame_rc_emit(reload, "begin ", rc->reloads + 1);

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { rc_flush(connection); }
		if (!connection->call.active || !connection->call.spawned) { continue; }

		bco_reload_begin(connection->coro);
	}
}

void
bgame_rc_after_reload(void) {
	if (rc == NULL) { return; }

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		bgame_rc_call_t* call = &connection->call;
		if (!call->active || !call->spawned) { continue; }

		if (!bco_reload_end(connection->coro) && !call->has_result) {
			bgame_rc_err(call, "interrupted by a reload");
		}
	}

	++rc->reloads;
	bgame_rc_emit(reload, "end ", rc->reloads);
}

static void
rc_describe_command(bgame_rc_call_t* call, const bgame_rc_command_t* command) {
	bgame_rc_print(
		call,
		command->name,
		command->scene.def != NULL ? " (scene " : "",
		command->scene.def != NULL ? command->scene.name : "",
		command->scene.def != NULL ? ")" : "",
		command->output == BGAME_RC_JSON ? " (json)" : "",
		command->help != NULL ? " - " : "",
		command->help != NULL ? command->help : ""
	);
}

static void
rc_describe_event(bgame_rc_call_t* call, const bgame_rc_event_t* event) {
	bgame_rc_print(
		call,
		"! ", event->name,
		event->output == BGAME_RC_JSON ? " (json)" : "",
		event->retained ? " (retained)" : "",
		event->help != NULL ? " - " : "",
		event->help != NULL ? event->help : ""
	);
}

static bgame_rc_status_t
rc_help(bgame_rc_call_t* call) {
	const char* name = bgame_rc_args(call);
	if (name[0] != '\0') {
		const bgame_rc_command_t* command = rc_find_command(name);
		const bgame_rc_event_t* event = rc_find_event(name);
		if (command == NULL && event == NULL) {
			return bgame_rc_err(call, "unknown command or event: ", name);
		}

		if (command != NULL) {
			rc_describe_command(call, command);
			bgame_rc_print(call, "defined at ", bgame_project_file(command->file), ":", command->line);
		}
		if (event != NULL) {
			rc_describe_event(call, event);
			bgame_rc_print(call, "defined at ", bgame_project_file(event->file), ":", event->line);
		}
		return BGAME_RC_OK;
	}

	AUTOLIST_FOREACH(entry, bgame__rc_command_list) {
		rc_describe_command(call, entry->value_addr);
	}

	AUTOLIST_FOREACH(entry, bgame__rc_event_list) {
		rc_describe_event(call, entry->value_addr);
	}

	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(help,
	.help = "help [<name>]: list the commands, then the events, which start with !, or say where one is defined",
	.run = rc_help,
);

static bool
rc_read_amount(bgame_rc_reader_t* args, double* amount, bgame_rc_clock_t* clock) {
	*amount = bgame_rc_read_number(args);
	bgame_rc_word_t unit = bgame_rc_read_word(args);
	if (bgame_rc_args_state(args) != BGAME_RC_ARGS_DONE || *amount < 0.) { return false; }

	for (int i = 0; i < RC_CLOCK_COUNT; ++i) {
		if (strlen(rc_clock_units[i]) == (size_t)unit.len && memcmp(rc_clock_units[i], unit.chars, unit.len) == 0) {
			*clock = (bgame_rc_clock_t)i;
			return true;
		}
	}

	return false;
}

static bgame_rc_status_t
rc_wait(bgame_rc_call_t* call) {
	bgame_rc_reader_t args = bgame_rc_make_reader(call);
	double amount;
	bgame_rc_clock_t clock;
	if (!rc_read_amount(&args, &amount, &clock)) {
		return bgame_rc_err(call, "usage: wait <amount> updates|renders|seconds");
	}

	return bgame_rc_clock(call, clock) < amount ? BGAME_RC_PENDING : BGAME_RC_OK;
}

BGAME_RC_COMMAND(wait,
	.help = "wait <amount> updates|renders|seconds: answer once that much has passed on the clock named. "
		"An update is one the app ran: each step of a fixed timestep, in which it reads its input, so "
		"that a render holds none, one or several, and without a fixed timestep each render that "
		"updates. A render is a frame the app drew. Seconds are real ones, looked at once a render, "
		"of which a render that took longer than one, the app having stood still, counts as one: "
		"the answer comes no sooner than asked",
	.run = rc_wait,
);

static bgame_rc_status_t
rc_wait_reload(bgame_rc_call_t* call) {
	bgame_rc_reader_t args = bgame_rc_make_reader(call);
	int count = bgame_rc_read_int(&args, 0, INT_MAX);
	if (bgame_rc_args_state(&args) != BGAME_RC_ARGS_DONE) { return bgame_rc_err(call, "usage: wait_reload <count>"); }

	return rc->reloads < count ? BGAME_RC_PENDING : bgame_rc_ok(call, rc->reloads);
}

BGAME_RC_COMMAND(wait_reload,
	.help = "wait_reload <count>: answer with the count of hot reloads once it is at least <count>, "
		"so 0 asks for it now",
	.run = rc_wait_reload,
);

static bgame_rc_status_t
rc_timeout(bgame_rc_call_t* call) {
	rc_connection_t* connection = call->connection;
	bgame_rc_reader_t args = bgame_rc_make_reader(call);
	if (bgame_rc_args_state(&args) == BGAME_RC_ARGS_MORE) {
		double seconds = bgame_rc_read_number(&args);
		if (bgame_rc_args_state(&args) != BGAME_RC_ARGS_DONE || seconds < 0.) {
			return bgame_rc_err(call, "usage: timeout [<seconds>]");
		}

		connection->timeout = seconds;
	}

	return bgame_rc_ok(call, RC_SECONDS(connection->timeout));
}

BGAME_RC_COMMAND(timeout,
	.help = "timeout [<seconds>]: end every later command of this connection that is still pending "
		"that many seconds after it began, as wait counts them, with an err; 0 for no limit; and "
		"answer with the limit",
	.run = rc_timeout,
);

static bgame_rc_status_t
rc_subscribe(bgame_rc_call_t* call) {
	const bgame_rc_event_t* event = rc_find_event(bgame_rc_args(call));
	if (event == NULL) { return bgame_rc_err(call, "unknown event: ", bgame_rc_args(call)); }

	rc_connection_t* connection = call->connection;
	rc_event_row_t* row = &rc->events[event->index];
	row->subscribers |= UINT32_C(1) << (connection - rc->connections);
	if (event->retained) {
		rc_append(&connection->out, row->retained, barray_len(row->retained));
	}

	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(subscribe,
	.help = "subscribe <event>: send the event's lines to this connection",
	.run = rc_subscribe,
);

static bgame_rc_status_t
rc_unsubscribe(bgame_rc_call_t* call) {
	const bgame_rc_event_t* event = rc_find_event(bgame_rc_args(call));
	if (event == NULL) { return bgame_rc_err(call, "unknown event: ", bgame_rc_args(call)); }

	rc->events[event->index].subscribers &= ~(UINT32_C(1) << (call->connection - rc->connections));
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(unsubscribe,
	.help = "unsubscribe <event>: stop sending the event's lines to this connection",
	.run = rc_unsubscribe,
);

static bgame_rc_status_t
rc_quit(bgame_rc_call_t* call) {
	cf_app_signal_shutdown();
	return bgame_rc_ok(call);
}

BGAME_RC_COMMAND(quit,
	.help = "quit: end the app as closing its window does; the connection closes once it has stopped",
	.run = rc_quit,
);
