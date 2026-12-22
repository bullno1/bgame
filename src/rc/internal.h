#ifndef BGAME_RC_INTERNAL_H
#define BGAME_RC_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

struct bgame_scene_s;
struct bgame_rc_call_s;

typedef uintptr_t bgame_rc_handle_t;

typedef enum {
	BGAME_RC_LISTEN_OK,
	BGAME_RC_LISTEN_IN_USE,
	BGAME_RC_LISTEN_FAILED,
} bgame_rc_listen_result_t;

#define BGAME_RC_IO_CLOSED (-1)
#define BGAME_RC_IO_EOF (-2)

#if defined(__linux__)
#	define BGAME_RC_SUPPORTED 1
#else
#	define BGAME_RC_SUPPORTED 0
#endif

#if defined(__EMSCRIPTEN__)
#	define BGAME_RC_VIDEO_SUPPORTED 0
#else
#	define BGAME_RC_VIDEO_SUPPORTED 1
#endif

void
bgame_rc_cancel_scene_calls(const struct bgame_scene_s* scene, const char* reason);

int*
bgame_rc_gamepad_selection(struct bgame_rc_call_s* call);

void
bgame_rc_gamepad_stop(void);

void
bgame_rc_ui_update(void);

void
bgame_rc_ui_stop(void);

#if BGAME_RC_VIDEO_SUPPORTED

void
bgame_rc_video_update(void);

void
bgame_rc_video_stop(void);

#else

static inline void
bgame_rc_video_update(void) {
}

static inline void
bgame_rc_video_stop(void) {
}

#endif

#if BGAME_RC_SUPPORTED

bgame_rc_listen_result_t
bgame_rc_platform_listen(const char* endpoint, bool is_path, bgame_rc_handle_t* listener);

void
bgame_rc_platform_close_listener(bgame_rc_handle_t listener);

bool
bgame_rc_platform_accept(bgame_rc_handle_t listener, bgame_rc_handle_t* connection);

bool
bgame_rc_platform_connect(const char* endpoint, bool is_path, bgame_rc_handle_t* connection);

int
bgame_rc_platform_read(bgame_rc_handle_t connection, void* data, int size);

int
bgame_rc_platform_write(bgame_rc_handle_t connection, const void* data, int size);

void
bgame_rc_platform_close(bgame_rc_handle_t connection);

#else

static inline bgame_rc_listen_result_t
bgame_rc_platform_listen(const char* endpoint, bool is_path, bgame_rc_handle_t* listener) {
	(void)endpoint;
	(void)is_path;
	(void)listener;
	return BGAME_RC_LISTEN_FAILED;
}

static inline void
bgame_rc_platform_close_listener(bgame_rc_handle_t listener) {
	(void)listener;
}

static inline bool
bgame_rc_platform_accept(bgame_rc_handle_t listener, bgame_rc_handle_t* connection) {
	(void)listener;
	(void)connection;
	return false;
}

static inline bool
bgame_rc_platform_connect(const char* endpoint, bool is_path, bgame_rc_handle_t* connection) {
	(void)endpoint;
	(void)is_path;
	(void)connection;
	return false;
}

static inline int
bgame_rc_platform_read(bgame_rc_handle_t connection, void* data, int size) {
	(void)connection;
	(void)data;
	(void)size;
	return BGAME_RC_IO_CLOSED;
}

static inline int
bgame_rc_platform_write(bgame_rc_handle_t connection, const void* data, int size) {
	(void)connection;
	(void)data;
	(void)size;
	return BGAME_RC_IO_CLOSED;
}

static inline void
bgame_rc_platform_close(bgame_rc_handle_t connection) {
	(void)connection;
}

#endif

#endif
