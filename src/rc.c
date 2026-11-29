#include <bgame/rc.h>
#include <bgame/app.h>
#include <bgame/allocator.h>
#include <bgame/reloadable.h>
#include <bfmt_log.h>
#include <barray.h>
#include <cute_defines.h>
#include <cute_c_runtime.h>
#include <stdio.h>
#include <string.h>
#include "rc/internal.h"

AUTOLIST_DEFINE(bgame__rc_command_list)

#define RC_MAX_CONNECTIONS 4
#define RC_MAX_INSTANCES 16
#define RC_LINE_MAX 1024
#define RC_STATE_MAX 128
#define RC_CORO_STACK 1024
#define RC_OUTPUT_MAX (16 * 1024 * 1024)
#define RC_ENDPOINT_MAX 256

typedef struct rc_connection_s rc_connection_t;

struct bgame_rc_call_s {
	rc_connection_t* connection;
	bool active;
	bool spawned;
	bool has_result;
	bgame_rc_status_t result;
	int frame;
	int args;
	char line[RC_LINE_MAX];
	_Alignas(bgame_max_align_t) char state[RC_STATE_MAX];
};

struct rc_connection_s {
	bgame_rc_handle_t handle;
	bool eof;
	bool skipping;
	int in_len;
	char in[RC_LINE_MAX];
	barray(char) out;
	size_t out_sent;
	barray(char) result;
	bco_t* coro;
	bgame_rc_call_t call;
};

typedef struct {
	bgame_rc_handle_t listener;
	int instance;
	char identity[RC_ENDPOINT_MAX];
	rc_connection_t connections[RC_MAX_CONNECTIONS];
} rc_state_t;

typedef struct {
	rc_connection_t* connection;
	bool line_start;
	bool wrote;
} rc_output_t;

BGAME_PRIVATE_VAR(bgame_rc, rc_state_t*, rc)

static rc_output_t rc_output;
static bfmt_stream_t rc_stream;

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

bfmt_stream_t*
bgame_rc__begin_output(bgame_rc_call_t* call) {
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

const char*
bgame_rc_args(const bgame_rc_call_t* call) {
	return call->line + call->args;
}

int
bgame_rc_frame(const bgame_rc_call_t* call) {
	return call->frame;
}

void*
bgame_rc_state(bgame_rc_call_t* call, size_t size) {
	CF_ASSERT(size <= RC_STATE_MAX);
	return call->state;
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
	call->frame = 0;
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
rc_step_call(rc_connection_t* connection) {
	bgame_rc_call_t* call = &connection->call;

	if (!call->spawned) {
		const bgame_rc_command_t* command = rc_find_command(call->line);
		if (command == NULL) {
			rc_end_call(connection, bgame_rc_err(call, "unknown command: ", (const char*)call->line));
			return;
		}

		CF_ASSERT(command->run != NULL);
		bgame_rc_status_t status = command->run(call);
		if (!call->spawned) {
			if (status == BGAME_RC_PENDING) {
				++call->frame;
			} else {
				rc_end_call(connection, status);
			}
			return;
		}
	}

	if (bco_resume(connection->coro) == BCO_TERMINATED) {
		rc_end_call(connection, call->has_result ? call->result : BGAME_RC_OK);
	} else {
		++call->frame;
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
	bgame_rc_platform_close(connection->handle);
	connection->handle = 0;
	connection->eof = false;
	connection->skipping = false;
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
	rc->listener = listener;
	rc->instance = instance;
	memcpy(rc->identity, identity, sizeof(identity));
	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc->connections[i].coro = bgame_zalloc(bco_mem_size(RC_CORO_STACK), bgame_default_allocator);
	}

	BFMT_INFO("Remote control listening at ", (const char*)endpoint);
	return true;
#endif
}

void
bgame_rc_stop(void) {
	if (rc == NULL) { return; }

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { rc_close_connection(connection); }
		barray_free(connection->out, bgame_default_allocator);
		barray_free(connection->result, bgame_default_allocator);
		bgame_free(connection->coro, bgame_default_allocator);
	}

	bgame_rc_platform_close_listener(rc->listener);
	bgame_free(rc, bgame_default_allocator);
	rc = NULL;
}

void
bgame_rc_update(void) {
	if (rc == NULL) { return; }

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { continue; }

		bgame_rc_handle_t handle;
		if (!bgame_rc_platform_accept(rc->listener, &handle)) { break; }
		rc_open_connection(connection, handle);
	}

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
		if (connection->handle != 0) { rc_update_connection(connection); }
	}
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

	for (int i = 0; i < RC_MAX_CONNECTIONS; ++i) {
		rc_connection_t* connection = &rc->connections[i];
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
}

static bgame_rc_status_t
rc_help(bgame_rc_call_t* call) {
	AUTOLIST_FOREACH(entry, bgame__rc_command_list) {
		const bgame_rc_command_t* command = entry->value_addr;
		bgame_rc_print(
			call,
			command->name,
			command->output == BGAME_RC_JSON ? " (json)" : "",
			command->help != NULL ? " - " : "",
			command->help != NULL ? command->help : ""
		);
	}

	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(help,
	.help = "List the commands",
	.run = rc_help,
);
