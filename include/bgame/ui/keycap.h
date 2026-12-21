#ifndef BGAME_UI_KEYCAP_H
#define BGAME_UI_KEYCAP_H

#include "../ui.h"
#include "rich_text.h"
#include <cute_color.h>
#include <cute_input.h>
#include <cute_math.h>

typedef struct {
	bgame_ui_text_style_t label;
	CF_Color face;
	CF_Color border;
	float border_thickness;
	float radius;
	CF_V2 padding;
} bgame_ui_keycap_style_t;

typedef BUI_CTX_TAG(bgame_ui_keycap_style_t) bgame_ui_keycap_style_tag_t;

extern bgame_ui_keycap_style_tag_t bgame_ui_keycap_style;

typedef struct {
	CF_KeyButton key;
	bgame_str_t label;
	const bgame_ui_keycap_style_t* style;
	bool pixel_snap;
} bgame_ui_keycap_t;

bgame_ui_content_t
bgame_ui_keycap(bgame_ui_keycap_t keycap);

#define BUI_KEYCAP(...) bgame_ui_keycap((bgame_ui_keycap_t){ __VA_ARGS__ })

#endif
