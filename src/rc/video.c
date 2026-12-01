#include <bgame/rc.h>
#include <bgame/allocator.h>
#include <bgame/reloadable.h>
#include <cute_app.h>
#include <cute_graphics.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

#define RC_VIDEO_DEFAULT_FPS 60
#define RC_VIDEO_MAX_FPS 240
#define RC_VIDEO_GRABS 8
#define RC_VIDEO_PATH_MAX 1024
#define RC_VIDEO_LOG_MAX 256
#define RC_VIDEO_STALL_NS (2 * SDL_NS_PER_SECOND)
#define RC_VIDEO_RETRY_NS (50 * SDL_NS_PER_US)

typedef enum {
	RC_VIDEO_IDLE,
	RC_VIDEO_RECORDING,
	RC_VIDEO_ENDING,
	RC_VIDEO_FINISHED,
} rc_video_phase_t;

typedef enum {
	RC_VIDEO_WHOLE,
	RC_VIDEO_RESIZED,
	RC_VIDEO_UNREADABLE,
	RC_VIDEO_BROKEN,
	RC_VIDEO_STALLED,
} rc_video_cut_t;

typedef struct {
	rc_video_phase_t phase;
	rc_video_cut_t cut;
	SDL_Process* process;
	SDL_IOStream* input;
	SDL_IOStream* errors;
	CF_Readback grabs[RC_VIDEO_GRABS];
	int first_grab;
	int num_grabs;
	uint8_t* frame;
	int frame_size;
	int width;
	int height;
	int fps;
	int frames;
	int exit_code;
	int log_len;
	char log[RC_VIDEO_LOG_MAX];
	char path[RC_VIDEO_PATH_MAX];
} rc_video_t;

BGAME_PRIVATE_VAR(bgame_rc_video, rc_video_t, rc_video)

static void
rc_video_read_log(void) {
	char chunk[RC_VIDEO_LOG_MAX];
	size_t size;
	while ((size = SDL_ReadIO(rc_video.errors, chunk, sizeof(chunk))) > 0) {
		size_t room = sizeof(rc_video.log) - 1 - (size_t)rc_video.log_len;
		size_t kept = size < room ? size : room;
		memcpy(rc_video.log + rc_video.log_len, chunk, kept);
		rc_video.log_len += (int)kept;
	}
}

static bool
rc_video_write(const uint8_t* data, size_t size) {
	Uint64 progress = SDL_GetTicksNS();
	while (size > 0) {
		size_t written = SDL_WriteIO(rc_video.input, data, size);
		if (written > 0) {
			data += written;
			size -= written;
			progress = SDL_GetTicksNS();
			continue;
		}

		if (SDL_GetIOStatus(rc_video.input) != SDL_IO_STATUS_NOT_READY) {
			rc_video.cut = RC_VIDEO_BROKEN;
			return false;
		}

		if (SDL_GetTicksNS() - progress > RC_VIDEO_STALL_NS) {
			rc_video.cut = RC_VIDEO_STALLED;
			SDL_KillProcess(rc_video.process, true);
			return false;
		}

		rc_video_read_log();
		SDL_DelayNS(RC_VIDEO_RETRY_NS);
	}

	return true;
}

static void
rc_video_take_grab(void) {
	CF_Readback grab = rc_video.grabs[rc_video.first_grab];
	if (rc_video.cut == RC_VIDEO_WHOLE) {
		bool read = cf_readback_size(grab) == rc_video.frame_size
			&& cf_readback_data(grab, rc_video.frame, rc_video.frame_size) == rc_video.frame_size;
		if (!read) {
			rc_video.cut = RC_VIDEO_UNREADABLE;
		} else if (rc_video_write(rc_video.frame, (size_t)rc_video.frame_size)) {
			++rc_video.frames;
		}
	}

	cf_destroy_readback(grab);
	rc_video.first_grab = (rc_video.first_grab + 1) % RC_VIDEO_GRABS;
	--rc_video.num_grabs;
}

static void
rc_video_harvest(void) {
	while (rc_video.num_grabs > 0) {
		bool ready = cf_readback_ready(rc_video.grabs[rc_video.first_grab]);
		if (!ready && rc_video.cut == RC_VIDEO_WHOLE) { break; }

		rc_video_take_grab();
	}
}

static void
rc_video_wait_for_grab(void) {
	Uint64 start = SDL_GetTicksNS();
	while (!cf_readback_ready(rc_video.grabs[rc_video.first_grab])) {
		if (SDL_GetTicksNS() - start > RC_VIDEO_STALL_NS) {
			rc_video.cut = RC_VIDEO_UNREADABLE;
			break;
		}

		SDL_DelayNS(RC_VIDEO_RETRY_NS);
	}

	rc_video_take_grab();
}

static void
rc_video_grab(void) {
	if (cf_app_get_canvas_width() != rc_video.width || cf_app_get_canvas_height() != rc_video.height) {
		rc_video.cut = RC_VIDEO_RESIZED;
		return;
	}

	if (rc_video.num_grabs == RC_VIDEO_GRABS) { rc_video_wait_for_grab(); }
	if (rc_video.cut != RC_VIDEO_WHOLE) { return; }

	CF_Readback grab = cf_canvas_readback(cf_app_get_canvas());
	if (grab.id == 0) {
		rc_video.cut = RC_VIDEO_UNREADABLE;
		return;
	}

	rc_video.grabs[(rc_video.first_grab + rc_video.num_grabs) % RC_VIDEO_GRABS] = grab;
	++rc_video.num_grabs;
}

void
bgame_rc_video_update(void) {
	if (rc_video.phase != RC_VIDEO_RECORDING && rc_video.phase != RC_VIDEO_ENDING) { return; }

	rc_video_read_log();
	rc_video_harvest();
	if (rc_video.phase == RC_VIDEO_RECORDING && rc_video.cut == RC_VIDEO_WHOLE) { rc_video_grab(); }
	if (rc_video.phase != RC_VIDEO_ENDING || rc_video.num_grabs > 0) { return; }

	if (rc_video.input != NULL) {
		SDL_CloseIO(rc_video.input);
		rc_video.input = NULL;
	}
	if (!SDL_WaitProcess(rc_video.process, false, &rc_video.exit_code)) { return; }

	rc_video_read_log();
	SDL_DestroyProcess(rc_video.process);
	bgame_free(rc_video.frame, bgame_default_allocator);
	rc_video.process = NULL;
	rc_video.errors = NULL;
	rc_video.frame = NULL;
	rc_video.phase = RC_VIDEO_FINISHED;
}

void
bgame_rc_video_stop(void) {
	if (rc_video.process != NULL) {
		if (rc_video.input != NULL) { SDL_CloseIO(rc_video.input); }

		Uint64 start = SDL_GetTicksNS();
		while (!SDL_WaitProcess(rc_video.process, false, NULL)) {
			if (SDL_GetTicksNS() - start > RC_VIDEO_STALL_NS) {
				SDL_KillProcess(rc_video.process, true);
				SDL_WaitProcess(rc_video.process, true, NULL);
				break;
			}

			rc_video_read_log();
			SDL_DelayNS(RC_VIDEO_RETRY_NS);
		}

		SDL_DestroyProcess(rc_video.process);
		bgame_free(rc_video.frame, bgame_default_allocator);
	}

	for (int i = 0; i < rc_video.num_grabs; ++i) {
		cf_destroy_readback(rc_video.grabs[(rc_video.first_grab + i) % RC_VIDEO_GRABS]);
	}
	rc_video = (rc_video_t){ 0 };
}

static bgame_rc_status_t
rc_video_start(bgame_rc_call_t* call) {
	static const char usage[] = "usage: video_start <path> [<fps>]";

	const char* text = bgame_rc_args(call);
	size_t path_len = strlen(text);
	long fps = RC_VIDEO_DEFAULT_FPS;
	const char* space = strrchr(text, ' ');
	if (space != NULL && space[1] >= '0' && space[1] <= '9') {
		char* end;
		long value = strtol(space + 1, &end, 10);
		if (*end == '\0') {
			fps = value;
			path_len = (size_t)(space - text);
		}
	}
	if (path_len == 0 || path_len >= RC_VIDEO_PATH_MAX || fps < 1 || fps > RC_VIDEO_MAX_FPS) {
		return bgame_rc_err(call, usage);
	}

	char path[RC_VIDEO_PATH_MAX];
	memcpy(path, text, path_len);
	path[path_len] = '\0';

	if (rc_video.phase == RC_VIDEO_RECORDING || rc_video.phase == RC_VIDEO_ENDING) {
		return bgame_rc_err(call, "a video is already being recorded");
	}

	int width = cf_app_get_canvas_width();
	int height = cf_app_get_canvas_height();
	char size[32];
	char rate[16];
	SDL_snprintf(size, sizeof(size), "%dx%d", width, height);
	SDL_snprintf(rate, sizeof(rate), "%ld", fps);
	const char* args[] = {
		"ffmpeg", "-loglevel", "error", "-y",
		"-f", "rawvideo", "-pixel_format", "rgb0", "-video_size", size, "-framerate", rate, "-i", "pipe:0",
		"-pix_fmt", "yuv420p", path,
		NULL,
	};

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args);
	SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
	SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_Process* process = SDL_CreateProcessWithProperties(props);
	SDL_DestroyProperties(props);
	if (process == NULL) { return bgame_rc_err(call, "could not start ffmpeg: ", SDL_GetError()); }

	int frame_size = width * height * (int)sizeof(CF_Pixel);
	rc_video = (rc_video_t){
		.phase = RC_VIDEO_RECORDING,
		.process = process,
		.input = SDL_GetProcessInput(process),
		.errors = SDL_GetPointerProperty(SDL_GetProcessProperties(process), SDL_PROP_PROCESS_STDERR_POINTER, NULL),
		.frame = bgame_malloc((size_t)frame_size, bgame_default_allocator),
		.frame_size = frame_size,
		.width = width,
		.height = height,
		.fps = (int)fps,
	};
	memcpy(rc_video.path, path, path_len + 1);
	return bgame_rc_ok(call, width, "x", height, " ", (int)fps, " fps");
}

BGAME_RC_COMMAND(video_start,
	.help = "video_start <path> [<fps>]: record every frame from this one on as a frame of a video, without "
		"dear imgui, until video_end, by piping the frames to ffmpeg, which must be installed. The path's "
		"extension chooses the format as ffmpeg does: .mp4 for H.264, a pattern like frames/%04d.png for a "
		"numbered PNG of every frame, exact where a video is not. <fps> is the rate the file plays at, 60 "
		"unless given: a frame of the game is a frame of the video whatever the display's rate, and the "
		"game waits when ffmpeg is slower than it. One recording at a time, any connection's. A relative "
		"path is from the game's working directory. Answers with the size and the rate",
	.run = rc_video_start,
);

static bgame_rc_status_t
rc_video_end(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] != '\0') { return bgame_rc_err(call, "usage: video_end"); }

	switch (rc_video.phase) {
		case RC_VIDEO_IDLE:
			return bgame_rc_err(call, "no video is being recorded");
		case RC_VIDEO_RECORDING:
			rc_video.phase = RC_VIDEO_ENDING;
			return BGAME_RC_PENDING;
		case RC_VIDEO_ENDING:
			return BGAME_RC_PENDING;
		case RC_VIDEO_FINISHED:
			break;
	}

	rc_video_t video = rc_video;
	rc_video = (rc_video_t){ 0 };

	char* line_end = strchr(video.log, '\n');
	if (line_end != NULL) { *line_end = '\0'; }
	const char* log = video.log[0] != '\0' ? video.log : "it said nothing";

	if (video.cut == RC_VIDEO_STALLED) {
		return bgame_rc_err(call, "ffmpeg stopped reading after ", video.frames, " frames and was killed: ", log);
	}
	if (video.exit_code != 0 || video.cut == RC_VIDEO_BROKEN) {
		return bgame_rc_err(
			call,
			"ffmpeg failed with exit code ", video.exit_code, " after ", video.frames, " frames: ", log
		);
	}

	return bgame_rc_ok(
		call,
		(const char*)video.path, " ", video.width, "x", video.height, " ",
		video.frames, " frames at ", video.fps, " fps",
		video.cut == RC_VIDEO_RESIZED ? ", cut short by a resize" : "",
		video.cut == RC_VIDEO_UNREADABLE ? ", cut short by a frame that could not be read back" : ""
	);
}

BGAME_RC_COMMAND(video_end,
	.help = "video_end: end the recording of video_start with the last finished frame, wait for ffmpeg to "
		"finish the file with the game going on, and answer with the path, the size, the count of frames "
		"and the rate, or with what ffmpeg said when it failed. The file is finished even when this "
		"command is not there to see it; calling it again then gets the answer",
	.run = rc_video_end,
);
