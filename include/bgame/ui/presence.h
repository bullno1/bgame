#ifndef BGAME_UI_PRESENCE_H
#define BGAME_UI_PRESENCE_H

#include "../ui.h"

/**
 * An element that is present while a condition holds and leaves through its
 * transition once it stops
 *
 *     BUI_PRESENCE("Tools", show_tools, {
 *         .transition = { .duration = 0.2f, .enter.offset = { -40.f, 0.f }, .exit.offset = { -40.f, 0.f } },
 *         ...
 *     }) {
 *         ...
 *     }
 *
 * The block runs while the condition holds and, once it stops, until the exit has
 * run, with `exiting` set by the block; the caller keeps nothing but the condition.
 * A condition that holds again during the exit brings the element back. The
 * transition is what gives the element an enter and an exit: without one the block
 * is a plain conditional. Leaving, the element is unhoverable and takes no input,
 * as any exiting element.
 *
 * The key is a name, a @ref BUI_KEY or a @ref BUI_KEY_UNDER, never
 * @ref BUI_GEN_KEY: the element has to be found before it is declared.
 */

/*! Open the element, declared at @p loc, when present or still leaving: true when the body is to run and @ref bgame_ui_presence_end to be called */
bool
bgame_ui_presence_open(bgame_ui_loc_t loc, bgame_ui_key_t key, bool present);

bool
bgame_ui_presence_configure(bgame_ui_element_config_t config);

void
bgame_ui_presence_close(void);

/*! `bgame_ui_presence_begin("Name", present, { .transition = ... })`: @ref bgame_ui_presence_begin_at from here */
#define bgame_ui_presence_begin(KEY, PRESENT, ...) \
	(bgame_ui_presence_open(BUI_HERE(), BUI_KEY_OF(KEY), (PRESENT)) && bgame_ui_presence_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__)))

#define bgame_ui_presence_begin_at(LOC, KEY, PRESENT, ...) \
	(bgame_ui_presence_open((LOC), BUI_KEY_OF(KEY), (PRESENT)) && bgame_ui_presence_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__)))

#define bgame_ui_presence_end bgame_ui_presence_close

/*! `BUI_PRESENCE("Name", present, { declaration }) { children }` */
#define BUI_PRESENCE(KEY, PRESENT, ...) \
	for ( \
		bool BGAME_UNIQUE_VAR(bgame_ui__presence_) = \
			bgame_ui_presence_open(BUI_HERE(), BUI_KEY_OF(KEY), (PRESENT)) && bgame_ui_presence_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__)); \
		BGAME_UNIQUE_VAR(bgame_ui__presence_); \
		bgame_ui_presence_end(), BGAME_UNIQUE_VAR(bgame_ui__presence_) = false \
	)

#endif
