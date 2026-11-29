#include <bgame/rc.h>
#include <bgame/allocator.h>
#include <cute_alloc.h>
#include <cute_app.h>
#include <cute_graphics.h>
#include <cute_image.h>
#include <cute_result.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	CF_Readback readback;
	int width;
	int height;
} rc_screenshot_t;

static rc_screenshot_t*
rc_screenshot_of(bgame_rc_call_t* call) {
	return bgame_rc_state(call, sizeof(rc_screenshot_t));
}

static bool
rc_begin_screenshot(bgame_rc_call_t* call) {
	rc_screenshot_t* shot = rc_screenshot_of(call);
	shot->width = cf_app_get_canvas_width();
	shot->height = cf_app_get_canvas_height();
	shot->readback = cf_canvas_readback(cf_app_get_canvas());
	if (shot->readback.id == 0) {
		bgame_rc_err(call, "the canvas cannot be read back");
		return false;
	}

	return true;
}

static void
rc_save_screenshot(bgame_rc_call_t* call) {
	rc_screenshot_t* shot = rc_screenshot_of(call);
	const char* path = bgame_rc_args(call);

	int size = shot->width * shot->height * (int)sizeof(CF_Pixel);
	if (cf_readback_size(shot->readback) != size) {
		bgame_rc_err(call, "the canvas is not 4 bytes a pixel");
		return;
	}

	CF_Pixel* pixels = bgame_malloc((size_t)size, bgame_default_allocator);
	if (cf_readback_data(shot->readback, pixels, size) != size) {
		bgame_free(pixels, bgame_default_allocator);
		bgame_rc_err(call, "the capture could not be read");
		return;
	}

	for (int i = 0; i < shot->width * shot->height; ++i) { pixels[i].colors.a = 255; }

	CF_Image image = { .w = shot->width, .h = shot->height, .pix = pixels };
	void* png = NULL;
	int png_size = 0;
	CF_Result result = cf_image_save_png_to_memory(&image, &png, &png_size);
	bgame_free(pixels, bgame_default_allocator);
	if (cf_is_error(result)) {
		bgame_rc_err(call, "the image could not be encoded: ", result.details);
		return;
	}

	FILE* file = fopen(path, "wb");
	bool written = file != NULL && fwrite(png, 1, (size_t)png_size, file) == (size_t)png_size;
	int error = errno;
	if (file != NULL && fclose(file) != 0 && written) {
		written = false;
		error = errno;
	}
	cf_free(png);
	if (!written) {
		bgame_rc_err(call, "could not write ", path, ": ", (const char*)strerror(error));
		return;
	}

	bgame_rc_ok(call, path, " ", shot->width, "x", shot->height);
}

bco_static(void, rc_take_screenshot, bgame_rc_call_t* call) {
	bco_yield_points(PENDING)
	bco_begin

	if (rc_begin_screenshot(bco_arg(call))) {
		bco_at(PENDING) bco_wait_until(cf_readback_ready(rc_screenshot_of(bco_arg(call))->readback));
		rc_save_screenshot(bco_arg(call));
	}

	bco_end

	cf_destroy_readback(rc_screenshot_of(bco_arg(call))->readback);
}

static bgame_rc_status_t
rc_screenshot(bgame_rc_call_t* call) {
	if (bgame_rc_args(call)[0] == '\0') { return bgame_rc_err(call, "usage: screenshot <path>"); }

	bgame_rc_spawn(call, rc_take_screenshot);
	return BGAME_RC_PENDING;
}

BGAME_RC_COMMAND(screenshot,
	.help = "screenshot <path>: write the last finished frame as a PNG, without dear imgui, and answer "
		"with the path and the size. A relative path is from the game's working directory",
	.run = rc_screenshot,
);
