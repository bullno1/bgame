#include <bgame/editor.h>
#include <bgame/reloadable.h>
#include <bgame/entrypoint.h>
#include <bgame/allocator/frame.h>
#include <bgame/rc.h>
#include <bfmt_log.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL_stdinc.h>
// The web has no processes to spawn: the page asks the server that serves it
#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#else
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_error.h>
#endif

/*! The editor command, with `{file}` and `{line}` */
#ifndef BGAME_EDITOR_ENV
#define BGAME_EDITOR_ENV "BGAME_EDITOR"
#endif

#define MAX_EDITOR_ARGS 32

#ifndef __EMSCRIPTEN__

/*! Whitespace separates arguments, double quotes group them */
static int
split_command(char* text, size_t size, const char* file, int line, const char** args) {
	int count = 0;
	size_t i = 0;
	while (i < size && count < MAX_EDITOR_ARGS - 1) {
		while (i < size && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) { ++i; }
		if (i >= size) { break; }
		size_t start;
		if (text[i] == '"') {
			start = ++i;
			while (i < size && text[i] != '"') { ++i; }
		} else {
			start = i;
			while (i < size && text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n') { ++i; }
		}
		text[i++] = '\0';
		args[count++] = bgame_template(
			text + start,
			bfmt_named(file, file),
			bfmt_named(line, line)
		).chars;
	}
	args[count] = NULL;
	return count;
}

#else

/*! The dev server (`cmd/web/run`) runs the editor command for the page */
EM_JS(void, bgame__request_editor, (const char* file, int line), {
	var url = '/__open-in-editor?file=' + encodeURIComponent(UTF8ToString(file)) + '&line=' + line;
	fetch(url, { method: 'POST' }).then(function (response) {
		if (!response.ok) {
			response.text().then(function (text) { console.warn('Could not open the editor: ' + text); });
		}
	}).catch(function (error) {
		console.warn('Could not open the editor: ' + error);
	});
})

#endif

bool
bgame_open_in_editor(const char* file, int line) {
	if (file == NULL) { return false; }

	const char* path = bgame_project_path(file);
	BFMT_INFO(path, ":", line);

#ifdef __EMSCRIPTEN__
	bgame__request_editor(path, line);
#else
	const char* command = SDL_getenv(BGAME_EDITOR_ENV);
	if (command == NULL) { return true; }
	size_t size = strlen(command);
	char* text = bgame_alloc_for_frame(size + 1, _Alignof(char));
	memcpy(text, command, size + 1);
	const char* args[MAX_EDITOR_ARGS];
	int count = split_command(text, size, path, line, args);
	if (count == 0) { return true; }

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args);
	SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	SDL_Process* process = SDL_CreateProcessWithProperties(props);
	SDL_DestroyProperties(props);
	if (process == NULL) {
		BFMT_ERROR("Could not run ", args[0], ": ", SDL_GetError());
		return true;
	}
	SDL_DestroyProcess(process);
#endif
	return true;
}

static bgame_rc_status_t
rc_open_in_editor(bgame_rc_call_t* call) {
	const char* args = bgame_rc_args(call);
	const char* colon = strrchr(args, ':');
	if (colon == NULL || colon == args) { return bgame_rc_err(call, "usage: open_in_editor <file>:<line>"); }

	char* end;
	long line = strtol(colon + 1, &end, 10);
	if (end == colon + 1 || *end != '\0' || line <= 0) { return bgame_rc_err(call, "usage: open_in_editor <file>:<line>"); }

	bgame_open_in_editor(bgame_print(bfmt(args, { .precision = bfmt_precision((int)(colon - args)) })).chars, (int)line);
	return BGAME_RC_OK;
}

BGAME_RC_COMMAND(open_in_editor,
	.help = "open_in_editor <file>:<line>: open a location with the editor command as bgame_open_in_editor does, "
		"the file absolute or under the project root, as ui_tree writes a location's",
	.run = rc_open_in_editor,
);
