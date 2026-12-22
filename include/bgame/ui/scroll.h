#ifndef BGAME_UI_SCROLL_H
#define BGAME_UI_SCROLL_H

#include "../ui.h"

typedef struct {
	bgame_ui_element_config_t element;
	int first;
	int end;
	bool follow_end;
	int overscan;
	float settle_rate;
} bgame_ui_scroll_config_t;

typedef struct {
	int step;
	int page;
	float slide;
} bgame_ui_scroll_control_t;

typedef struct {
	float begin;
	float end;
} bgame_ui_scroll_range_t;

bgame_ui_id_t
bgame_ui_scroll_open(bgame_ui_loc_t loc, bgame_ui_key_t key);

void
bgame_ui_scroll_configure(bgame_ui_scroll_config_t config);

void
bgame_ui_scroll_close(void);

bgame_ui_key_t
bgame_ui_scroll_item_key(int index);

float
bgame_ui_scroll_displacement(void);

bgame_ui_scroll_range_t
bgame_ui_scroll_visible_range(void);

void
bgame_ui_scroll_focus(bgame_ui_id_t scroll, int index);

void
bgame_ui_scroll_control(bgame_ui_id_t scroll, bgame_ui_scroll_control_t control);

int
bgame_ui_scroll_items_begin(void);

bool
bgame_ui_scroll_items_next(int* index);

#define BUI_SCROLL_CONFIG(...) (((bgame_ui_scroll_config_t[1]){ __VA_OPT__([0] =) __VA_ARGS__ })[0])

#define bgame_ui_scroll_begin(KEY, ...) \
	(bgame_ui_scroll_open(BUI_HERE(), BUI_KEY_OF(KEY)), bgame_ui_scroll_configure(BUI_SCROLL_CONFIG(__VA_ARGS__)))

#define bgame_ui_scroll_begin_at(LOC, KEY, ...) \
	(bgame_ui_scroll_open((LOC), BUI_KEY_OF(KEY)), bgame_ui_scroll_configure(BUI_SCROLL_CONFIG(__VA_ARGS__)))

#define bgame_ui_scroll_end bgame_ui_scroll_close

#define BUI_SCROLL(KEY, ...) \
	BGAME_SCOPE(bgame_ui_scroll_begin(KEY, __VA_ARGS__), bgame_ui_scroll_end())

#define BUI_SCROLL_FOREACH(INDEX) \
	for (int INDEX = bgame_ui_scroll_items_begin(); bgame_ui_scroll_items_next(&INDEX);)

#endif
