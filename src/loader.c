#if defined(__linux__) && !defined(_GNU_SOURCE)
#	define _GNU_SOURCE 1
#endif

#define REMODULE_HOST_IMPLEMENTATION
#include <bgame/reloadable.h>
#include <stdio.h>
#include "loader_interface.h"

#ifdef _WIN32
#	define WIN32_LEAN_AND_MEAN
#	include <windows.h>
#endif

void
bgame_loader_attach_console(void) {
#ifdef _WIN32
	bool stdout_connected = _fileno(stdout) >= 0;
	bool stderr_connected = _fileno(stderr) >= 0;
	if (stdout_connected && stderr_connected) { return; }

	if (!AttachConsole(ATTACH_PARENT_PROCESS) && GetLastError() != ERROR_ACCESS_DENIED) { return; }

	if (!stdout_connected) { freopen("CONOUT$", "w", stdout); }
	if (!stderr_connected) { freopen("CONOUT$", "w", stderr); }
#endif
}

#if BGAME_RELOADABLE

#include <string.h>
#include <bresmon.h>
#include <stdlib.h>
#include <cute_app.h>
#include <cute_alloc.h>
#include <SDL3/SDL_init.h>
#define BRESMON_IMPLEMENTATION
#include <bresmon.h>

#ifdef _WIN32
    #define PATH_SEPARATOR '\\'
#else
    #define PATH_SEPARATOR '/'
#endif

#if defined(_WIN32)
#	define DYNLIB_EXT ".dll"
#elif defined(__APPLE__)
#	define DYNLIB_EXT ".dylib"
#elif defined(__linux__)
#	define DYNLIB_EXT ".so"
#endif

static void
reload_module(const char* path, void* module) {
	(void)path;
	remodule_reload(module);
}

// CF's static destructors run at exit, after the module and its allocator are gone.
// Whatever they still hold is leaked to the OS instead.
static void*
post_exit_alloc(size_t size, void* udata) {
	(void)udata;
	return malloc(size);
}

static void
post_exit_free(void* ptr, void* udata) {
	(void)ptr;
	(void)udata;
}

static void*
post_exit_calloc(size_t size, size_t count, void* udata) {
	(void)udata;
	return calloc(size, count);
}

static void*
post_exit_realloc(void* ptr, size_t size, void* udata) {
	(void)ptr;
	(void)udata;
	// Nothing grows a block after the app is destroyed
	return malloc(size);
}

static const CF_Allocator post_exit_allocator = {
	.alloc_fn = post_exit_alloc,
	.free_fn = post_exit_free,
	.calloc_fn = post_exit_calloc,
	.realloc_fn = post_exit_realloc,
};

static bool
is_reload_blocked(bgame_loader_interface_t* loader_interface) {
	return loader_interface->is_reload_blocked != NULL
		&& loader_interface->is_reload_blocked(loader_interface);
}

static struct {
	bgame_loader_interface_t interface;
	remodule_t* module;
	bresmon_t* monitor;
	bool reload_needed;
} bgame_loader = { 0 };

SDL_AppResult SDLCALL
SDL_AppInit(void** appstate, int argc, char* argv[]) {
	(void)appstate;

	bgame_loader_attach_console();

    const char* last_separator = strrchr(argv[0], PATH_SEPARATOR);
    const char* exe_name = last_separator != NULL ? last_separator + 1 : argv[0];
	const char* dot = strrchr(exe_name, '.');
	size_t basename_len = dot != NULL ? dot - exe_name: strlen(exe_name);

	char module_name[128];
	if (basename_len + sizeof(DYNLIB_EXT) > sizeof(module_name)) {
		fprintf(stderr, "Executable name is too long: %s\n", exe_name);
		return SDL_APP_FAILURE;
	}

	memcpy(module_name, exe_name, basename_len);
	memcpy(&module_name[basename_len], DYNLIB_EXT, sizeof(DYNLIB_EXT));

	bgame_loader.interface = (bgame_loader_interface_t){
		.argc = argc,
		.argv = (const char**)argv,
	};

	bgame_loader.module = remodule_load(module_name, &bgame_loader.interface);
	bgame_loader.monitor = bresmon_create(NULL);
	bresmon_watch(bgame_loader.monitor, remodule_path(bgame_loader.module), reload_module, bgame_loader.module);

	bgame_loader.interface.init(&bgame_loader.interface);

	return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL
SDL_AppIterate(void* appstate) {
	(void)appstate;
	bgame_loader_interface_t* loader_interface = &bgame_loader.interface;

	if (!cf_app_is_running()) { return SDL_APP_SUCCESS; }

	loader_interface->update(loader_interface);

	if (bresmon_should_reload(bgame_loader.monitor, false)) {
		bgame_loader.reload_needed = true;

		if (
			is_reload_blocked(loader_interface)
			&&
			loader_interface->explain_reload_blocked != NULL
		) {
			loader_interface->explain_reload_blocked(loader_interface);
		}
	}

	if (bgame_loader.reload_needed && !is_reload_blocked(loader_interface)) {
		bresmon_reload(bgame_loader.monitor);
		bgame_loader.reload_needed = false;
	}

	return cf_app_is_running() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
}

void SDLCALL
SDL_AppQuit(void* appstate, SDL_AppResult result) {
	(void)appstate;
	(void)result;

	// SDL_AppInit failed before loading the module
	if (bgame_loader.module == NULL) { return; }

	bgame_loader.interface.cleanup(&bgame_loader.interface);

	bresmon_destroy(bgame_loader.monitor);
	remodule_unload(bgame_loader.module);
	cf_allocator_override(post_exit_allocator);
}

#endif
