#ifndef BGAME_UI_LIST_H
#define BGAME_UI_LIST_H

#include "../ui.h"

/**
 * A list whose items enter, leave and reorder through their transitions.
 *
 * An item is named by a key, its identity on the application's side, never its
 * position. Every frame the application declares the whole key set, in the order
 * it wants, and the list works out which items are new, which are gone and where
 * each one sits, keeping a gone item declared while its exit runs:
 *
 *     bgame_ui_list_begin("Inventory", { .element.layout.direction = BGAME_UI_TOP_TO_BOTTOM });
 *     bgame_ui_list_keys_begin();
 *     for (...) { bgame_ui_list_key(item->id); }
 *     bgame_ui_list_keys_end();
 *     BUI_LIST_FOREACH({ .transition = { .duration = 0.15f, .exit.fade = 1.f } }) {
 *         if (BUI_ITEM.exiting) { ... draw from a copy ... } else { ... draw item(BUI_ITEM.key) ... }
 *     }
 *     bgame_ui_list_end();
 *
 * A key seen for the first time enters. A key no longer declared leaves: its item is
 * still handed out, marked exiting, until its exit has run, and the application must
 * not look its data up by then, since it is usually gone; a copy kept in
 * @ref bgame_ui_state while the item was live stands in. A key that moves glides to
 * its new place. Items are keyed `BUI_KEY("item", key)` under the list, so the
 * application never computes an id.
 *
 * The item's declaration is the application's, with `exiting` set by the list; a
 * transition is what gives the item an enter and an exit at all.
 */

typedef struct {
	/*! The container's declaration */
	bgame_ui_element_t element;
	/*! Shrink a leaving item along the flow as its exit runs, so the gap closes with it */
	bool collapse;
} bgame_ui_list_config_t;

/*! Open the list, declared at @p loc, returning its id */
bgame_ui_id_t
bgame_ui_list_begin_at(bgame_ui_loc_t loc, bgame_ui_key_t key, const bgame_ui_list_config_t* config);

void
bgame_ui_list_end(void);

/*! Begin declaring the keys of the open list, once per frame, before its items */
void
bgame_ui_list_keys_begin(void);

/*! Declare a key, in display order; one declared twice in a frame is an error */
void
bgame_ui_list_key(uint64_t key);

/*! End the keys: from here the list knows its items, leaving ones included */
void
bgame_ui_list_keys_end(void);

/*! One item of the open list, as @ref bgame_ui_list_next hands it out */
typedef struct {
	uint64_t key;
	/*! Leaving; its data may be gone */
	bool exiting;
	/*! Where the items are declared, for the inspector */
	bgame_ui_loc_t loc;
	int bgame_ui__index;
} bgame_ui_list_iter_t;

/*! Start iterating the open list's items in display order, declared at @p loc */
bgame_ui_list_iter_t
bgame_ui_list_iter(bgame_ui_loc_t loc);

/*! Step to the next item; false after the last */
bool
bgame_ui_list_next(bgame_ui_list_iter_t* iter);

/*! Open an item's element, declared at @p loc: true when the body is to run and @ref bgame_ui_list_item_end to be called; false skips it this frame */
bool
bgame_ui_list_item_begin_at(bgame_ui_loc_t loc, uint64_t key, const bgame_ui_element_t* element);

void
bgame_ui_list_item_end(void);

/*! Whether the item between begin and end is leaving */
bool
bgame_ui_list_item_exiting(void);

/*! `bgame_ui_list_begin("Name", { .element = ..., .collapse = true })`: @ref bgame_ui_list_begin_at from here */
#define bgame_ui_list_begin bgame_ui__list_begin_line(__LINE__)
#define bgame_ui__list_begin_line(LINE) \
	bgame_ui_list_begin_at((bgame_ui_loc_t){ __FILE__, LINE }, bgame_ui__list_begin_args
#define bgame_ui__list_begin_args(KEY, ...) \
	BUI__KEY_OF(KEY), ((bgame_ui_list_config_t[1]){ __VA_OPT__([0] =) __VA_ARGS__ }))

/*! `bgame_ui_list_item_begin(key, { .content = ... })`: @ref bgame_ui_list_item_begin_at from here */
#define bgame_ui_list_item_begin bgame_ui__list_item_begin_line(__LINE__)
#define bgame_ui__list_item_begin_line(LINE) \
	bgame_ui_list_item_begin_at((bgame_ui_loc_t){ __FILE__, LINE }, bgame_ui__list_item_begin_args
#define bgame_ui__list_item_begin_args(KEY, ...) (KEY), BUI__ELEM(__VA_ARGS__))

/**
 * `BUI_LIST_FOREACH({ item declaration }) { body }`: every item of the open list, opened
 * and ended around the body, placed at the line of `BUI_LIST_FOREACH`
 *
 * The item is `BUI_ITEM` in the declaration and the body. `continue` moves on to the
 * next item; `break` leaves the item open, as it does a `BUI` block.
 */
#define BUI_LIST_FOREACH BUI__LIST_FOREACH_LINE(__LINE__)
#define BUI__LIST_FOREACH_LINE(LINE) \
	for ( \
		bgame_ui_list_iter_t BUI_ITEM = bgame_ui_list_iter((bgame_ui_loc_t){ __FILE__, LINE }); \
		bgame_ui_list_next(&BUI_ITEM); \
	) \
		for (bool bgame_ui__item = bgame_ui_list_item_begin_at(BUI_ITEM.loc, BUI_ITEM.key, BUI__LIST_FOREACH_ARGS
#define BUI__LIST_FOREACH_ARGS(...) \
	BUI__ELEM(__VA_ARGS__)); bgame_ui__item; bgame_ui_list_item_end(), bgame_ui__item = false)

#endif
