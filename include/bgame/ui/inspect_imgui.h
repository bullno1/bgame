#ifndef BGAME_UI_INSPECT_IMGUI_H
#define BGAME_UI_INSPECT_IMGUI_H

#include "inspect.h"
#include "../allocator.h"

typedef struct {
	const bgame_ui_inspect_node_t* (*tree)(void* userdata);
	bgame_ui_id_t (*selected)(void* userdata);
	bool (*picking)(void* userdata);
	int (*num_commands)(void* userdata);
	void (*select)(void* userdata, bgame_ui_id_t id);
	void (*hover)(void* userdata, bgame_ui_id_t id);
	void (*open)(void* userdata, bgame_ui_loc_t loc);
	void (*pick_start)(void* userdata, uint32_t flags);
	void (*pick_stop)(void* userdata);
	void (*detach)(void* userdata);
	void* userdata;
} bgame_ui_inspect_target_t;

bgame_ui_inspect_target_t
bgame_ui_inspect_local_target(void);

typedef enum {
	BGAME_UI_INSPECT_REMOTE_NONE,
	BGAME_UI_INSPECT_REMOTE_STARTING,
	BGAME_UI_INSPECT_REMOTE_ATTACHED,
} bgame_ui_inspect_remote_state_t;

bool
bgame_ui_inspect_remote(void);

bgame_ui_inspect_remote_state_t
bgame_ui_inspect_remote_state(void);

typedef struct bgame_ui_imgui_inspector_s bgame_ui_imgui_inspector_t;

bgame_ui_imgui_inspector_t*
bgame_ui_imgui_inspector_init(bgame_ui_inspect_target_t target, bgame_allocator_t* allocator);

void
bgame_ui_imgui_inspector_render(bgame_ui_imgui_inspector_t* inspector);

void
bgame_ui_imgui_inspector_cleanup(bgame_ui_imgui_inspector_t* inspector);

#endif
