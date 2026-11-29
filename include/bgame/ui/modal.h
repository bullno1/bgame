#ifndef BGAME_UI_MODAL_H
#define BGAME_UI_MODAL_H

#include "../ui.h"

/**
 * A modal element
 *
 * Example:
 *
 *     // Set `should_open_modal` somewhere else in the code to request a modal
 *
 *     // Then later, in a code block that is called every frame
 *     if (should_open_modal) {
 *         if (bgame_ui_modal_begin("Confirm", { ... })) {
 *             ...
 *             bgame_ui_modal_end();
 *         } else {
 *             // Hide the modal until further requests
 *             should_open_modal = false;
 *         }
 *     }
 *
 * Or with a coroutine:
 *
 *     // Enter the coroutine to render and handle a modal
 *     while (bgame_ui_modal_begin("Confirm", { ... })) {
 *         ...
 *         bgame_ui_modal_end();
 *
 *         // Wait for the next frame
 *         bco_at(WAIT_FOR_DISMISS) bco_yield();
 *     }
 *     // The coroutine naturally exits after the loop above ends
 *
 * The element floats over the root, with an auto focus group.
 * The code between @ref bgame_ui_modal_begin and @ref bgame_ui_modal_end
 * determines the content of the modal.
 * Calling @ref bgame_ui_modal_close inside the code block starts the exit
 * transition.
 *
 * @ref bgame_ui_modal_begin is true while the modal is open or leaving.
 * It returns false for one frame when the modal has finished exiting.
 * Thus, either use a coroutine to drive the modal (the preferred way) or a
 * boolean to track its open state as shown in the code snippet above.
 *
 * There can only be one modal at a time.
 */

bool
bgame_ui_modal_active(void);

/**
 * Open the named modal's element
 *
 * Returns true when the modal is open or leaving
 */
bool
bgame_ui_modal_begin_at(bgame_ui_loc_t loc, const char* name, const bgame_ui_element_t* element);

/*! End the modal declaration */
void
bgame_ui_modal_end(void);

/*! Start closing the modal between begin and end, or the open one outside of any */
void
bgame_ui_modal_close(void);

/*! Check whether the current modal is doing its exit transition */
bool
bgame_ui_modal_closing(void);

/*! `bgame_ui_modal_begin("Name", { .content = ..., .transition = ... })`: @ref bgame_ui_modal_begin_at from here */
#define bgame_ui_modal_begin bgame_ui__modal_begin_line(__LINE__)
#define bgame_ui__modal_begin_line(LINE) \
	bgame_ui_modal_begin_at((bgame_ui_loc_t){ __FILE__, LINE }, bgame_ui__modal_begin_args
#define bgame_ui__modal_begin_args(NAME, ...) (NAME), BUI__ELEM(__VA_ARGS__))

#endif
