#ifndef BGAME_UI_LAYERS_H
#define BGAME_UI_LAYERS_H

#include "../ui.h"

bgame_ui_content_t
bgame_ui_layers(int num_layers, const bgame_ui_content_t* layers);

#define BUI_LAYERS(...) \
	bgame_ui_layers( \
		(int)(sizeof((bgame_ui_content_t[]){ __VA_ARGS__ }) / sizeof(bgame_ui_content_t)), \
		(bgame_ui_content_t[]){ __VA_ARGS__ } \
	)

#endif
