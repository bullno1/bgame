#ifndef BGAME_LOADER_INTERFACE_H
#define BGAME_LOADER_INTERFACE_H

#include <bgame/app.h>
#include <stdbool.h>
#include <bsfn.h>

typedef struct bgame_loader_interface_s {
	int argc;
	const char** argv;

	bool (*is_reload_blocked)(struct bgame_loader_interface_s* interface);
	void (*explain_reload_blocked)(struct bgame_loader_interface_s* interface);

	bgame_app_t app;
	void (*init)(struct bgame_loader_interface_s* interface);
	void (*update)(struct bgame_loader_interface_s* interface);
	void (*cleanup)(struct bgame_loader_interface_s* interface);
	bsfn_ctx_t* bsfn;
} bgame_loader_interface_t;

void
bgame_loader_attach_console(void);

#endif
