#include "internal.h"
#include <bgame/reloadable.h>
#include <bgame/allocator.h>
#include <bgame/allocator/frame.h>
#include <string.h>
#include <bmacro.h>
#include <barray.h>
#include <blog.h>
#include "loader_interface.h"

typedef struct {
	const char* file;
	int line;
} bgame_reload_blocker_t;

extern void
bgame_frame_allocator_next_frame(void);

const char* bgame_entry_file = __FILE__;

// Never persisted: every call that matters sets it first
static bgame_app_state_t bgame_app_state_value = BGAME_APP_INITIALIZING;

bgame_app_state_t
bgame_app_state(void) {
	return bgame_app_state_value;
}

static void
bgame_app_init(bgame_app_t* app, bgame_app_state_t state, int argc, const char** argv) {
	bgame_app_state_value = state;
	app->init(argc, argv);
	bgame_app_state_value = BGAME_APP_RUNNING;
}

static void
bgame_app_cleanup(bgame_app_t* app) {
	bgame_app_state_value = BGAME_APP_CLEANING_UP;
	app->cleanup();
}

/*! The length of the project root's prefix in the entry file, 0 when it is not that deep; the same walk as blog's */
static size_t
project_prefix_len(const char* entry) {
	int depth = BGAME_ENTRY_DEPTH_IN_PROJECT + 1;
	int i = (int)strlen(entry) - 1;
	for (; i >= 0; --i) {
		if (entry[i] == '/' || entry[i] == '\\') { --depth; }
		if (depth == 0) { break; }
	}
	return depth == 0 && i >= 0 ? (size_t)i + 1 : 0;
}

static size_t
bgame_project_prefix(void) {
	// The entry file changes with the module, so the prefix is kept per pointer
	static const char* entry = NULL;
	static size_t prefix_len = 0;
	if (entry != bgame_entry_file) {
		entry = bgame_entry_file;
		prefix_len = project_prefix_len(entry);
	}
	return prefix_len;
}

const char*
bgame_project_file(const char* file) {
	size_t prefix_len = bgame_project_prefix();
	if (file == NULL) { return NULL; }
	if (prefix_len > 0 && strncmp(file, bgame_entry_file, prefix_len) == 0) { return file + prefix_len; }
	return file;
}

static bool
is_absolute_path(const char* file) {
	bool drive = ((file[0] >= 'A' && file[0] <= 'Z') || (file[0] >= 'a' && file[0] <= 'z')) && file[1] == ':';
	return file[0] == '/' || file[0] == '\\' || drive;
}

const char*
bgame_project_path(const char* file) {
	size_t prefix_len = bgame_project_prefix();
	if (file == NULL) { return NULL; }
	if (prefix_len == 0 || is_absolute_path(file)) { return file; }
	return bgame_print(bfmt(bgame_entry_file, { .precision = bfmt_precision((int)prefix_len) }), file).chars;
}

#if BGAME_RELOADABLE

#ifndef BGAME_MAX_RELOAD_VETOES
#	define BGAME_MAX_RELOAD_VETOES 16
#endif

static int bgame_num_reload_vetoes = 0;
static bgame_loader_interface_t* bgame_loader_interface = NULL;
static bhandle_map_t bgame_reload_blocker_handles = { 0 };
static barray(bgame_reload_blocker_t) bgame_reload_blockers = NULL;
static bgame_reload_blocker_t bgame_reload_vetoes[BGAME_MAX_RELOAD_VETOES];

static void
bgame_init(bgame_loader_interface_t* interface) {
	bgame_app_init(&interface->app, BGAME_APP_INITIALIZING, interface->argc, interface->argv);
}

static void
bgame_update(bgame_loader_interface_t* interface) {
	bgame_frame_allocator_next_frame();
	interface->app.update();
}

static void
bgame_cleanup(bgame_loader_interface_t* interface) {
	bgame_app_cleanup(&interface->app);
}

static bool
bgame_is_reload_blocked(bgame_loader_interface_t* interface) {
	if (interface->app.check_reload) {
		bgame_num_reload_vetoes = 0;
		interface->app.check_reload();
	}

	return bhandle_count(&bgame_reload_blocker_handles) > 0 || bgame_num_reload_vetoes > 0;
}

static void
bgame_explain_reload_blocked(bgame_loader_interface_t* interface) {
	BHANDLE_FOREACH_PTR(handle, blocker, &bgame_reload_blocker_handles, bgame_reload_blockers) {
		blog_write(
			BLOG_LEVEL_DEBUG, blocker->file, blocker->line,
			"<-- Reload blocked"
		);
	}

	for (int i = 0; i < bgame_num_reload_vetoes; ++i) {
		blog_write(
			BLOG_LEVEL_DEBUG, bgame_reload_vetoes[i].file, bgame_reload_vetoes[i].line,
			"<-- Reload vetoed"
		);
	}
}

static void
bgame_cleanup_reload_blockers(void) {
	bhandle_free(&bgame_reload_blocker_handles, bgame_default_allocator);
	barray_free(bgame_reload_blockers, bgame_default_allocator);
}

bgame_reload_block_t
bgame_block_reload_at(const char* file, int line) {
	bhandle_t handle = bhandle_new(&bgame_reload_blocker_handles, bgame_default_allocator);

	// Keep the blocker storage in sync with the handle map's capacity
	bhandle_index_t capacity = bhandle_capacity(&bgame_reload_blocker_handles);
	if (barray_len(bgame_reload_blockers) < capacity) {
		barray_resize(bgame_reload_blockers, capacity, bgame_default_allocator);
	}

	bgame_reload_blockers[handle.index] = (bgame_reload_blocker_t){
		.file = file,
		.line = line,
	};

	blog_write(
		BLOG_LEVEL_DEBUG, file, line,
		"<-- Reload block added (num blockers: %u)",
		(unsigned int)bhandle_count(&bgame_reload_blocker_handles)
	);

	return (bgame_reload_block_t){ handle };
}

void
bgame_veto_reload_at(const char* file, int line) {
	if (bgame_num_reload_vetoes < (int)BCOUNT_OF(bgame_reload_vetoes)) {
		bgame_reload_vetoes[bgame_num_reload_vetoes++] = (bgame_reload_blocker_t){
			.file = file,
			.line = line,
		};
	}
}

void
bgame_unblock_reload(bgame_reload_block_t block) {
	bgame_reload_blocker_t* blocker = bhandle_at(
		bgame_reload_blockers,
		bhandle_destroy(&bgame_reload_blocker_handles, block.internal)
	);
	if (blocker == NULL) { return; }

	blog_write(
		BLOG_LEVEL_DEBUG, blocker->file, blocker->line,
		"<-- Reload block removed (num blockers: %u)",
		(unsigned int)bhandle_count(&bgame_reload_blocker_handles)
	);
}

void
bgame_remodule(bgame_app_t app, remodule_op_t op, void* userdata) {
	bgame_loader_interface_t* loader_interface = bgame_loader_interface = userdata;

	switch (op) {
		case REMODULE_OP_LOAD:
			bgame_on_load();

			loader_interface->app = app;
			loader_interface->init = bgame_init;
			loader_interface->update = bgame_update;
			loader_interface->cleanup = bgame_cleanup;
			loader_interface->is_reload_blocked = bgame_is_reload_blocked;
			loader_interface->explain_reload_blocked = bgame_explain_reload_blocked;

			loader_interface->bsfn = bsfn_ctx_create(bgame_default_allocator);
			bsfn_bind(loader_interface->bsfn);

			BLOG_INFO("App loaded");
			break;
		case REMODULE_OP_UNLOAD:
			BLOG_INFO("Unloading app");

			bgame_cleanup_reload_blockers();

			bsfn_unbind(loader_interface->bsfn);
			bsfn_ctx_destroy(loader_interface->bsfn);

			bgame_on_unload();
			break;
		case REMODULE_OP_BEFORE_RELOAD:
			BLOG_INFO("Reloading app");

			bgame_before_reload();
			if (app.before_reload != NULL) {
				app.before_reload();
			}

			bgame_cleanup_reload_blockers();
			break;
		case REMODULE_OP_AFTER_RELOAD:
			bgame_after_reload();

			loader_interface->app = app;
			loader_interface->init = bgame_init;
			loader_interface->update = bgame_update;
			loader_interface->cleanup = bgame_cleanup;
			loader_interface->is_reload_blocked = bgame_is_reload_blocked;
			loader_interface->explain_reload_blocked = bgame_explain_reload_blocked;

			bsfn_bind(loader_interface->bsfn);

			if (app.after_reload != NULL) {
				app.after_reload();
			}
			BLOG_INFO("App reloaded");

			BLOG_INFO("Reinitializing");
			bgame_app_init(&app, BGAME_APP_REINITIALIZING, loader_interface->argc, loader_interface->argv);
			BLOG_INFO("Reinitialized");
			break;
	}
}

#else

#include <cute_app.h>
#include <SDL3/SDL_init.h>

SDL_AppResult
bgame_static(bgame_app_t* app, int argc, const char** argv) {
	bgame_loader_attach_console();
	bgame_on_load();

	bgame_app_init(app, BGAME_APP_INITIALIZING, argc, argv);
	return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL
SDL_AppIterate(bgame_app_t* app) {
	if (!cf_app_is_running()) { return SDL_APP_SUCCESS; }

	bgame_frame_allocator_next_frame();
	app->update();

	return cf_app_is_running() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
}

void SDLCALL
SDL_AppQuit(bgame_app_t* app, SDL_AppResult result) {
	(void)result;
	bgame_app_cleanup(app);

	bgame_on_unload();
}

bgame_reload_block_t
bgame_block_reload_at(const char* file, int line) {
	return (bgame_reload_block_t){ 0 };
}

void
bgame_unblock_reload(bgame_reload_block_t block) {
}

void
bgame_veto_reload_at(const char* file, int line) {
}

#endif
