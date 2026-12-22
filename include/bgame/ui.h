#ifndef BGAME_UI_H
#define BGAME_UI_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <cute_math.h>
#include <bfmt.h>
#include <bgame/scope.h>
#include <bgame/asset/translation.h>
#include <bmacro.h>

#define BGAME_UI_ENUM_NAME(PREFIX, NAME) ((NAME) + sizeof(#PREFIX))

/*! The language the source text is written in, for its plural rules */
#ifndef BGAME_UI_SOURCE_LANGUAGE
#define BGAME_UI_SOURCE_LANGUAGE "en"
#endif

/*! Identity of an element across frames, 0 for none */
typedef uint64_t bgame_ui_id_t;

/*! A box in UI space: top-left origin, y down */
typedef struct {
	float x, y, width, height;
} bgame_ui_rect_t;

typedef struct {
	float width, height;
} bgame_ui_size_t;

/*! A place in the code, for the inspector to show and jump to */
typedef struct {
	const char* file;
	int line;
} bgame_ui_loc_t;

/*! Expands into the current source location */
#define BUI_HERE() ((bgame_ui_loc_t){ __FILE__, __LINE__ })

/**
 * Expands into a zero'd @ref bgame_ui_loc_t
 *
 * For @ref bgame_ui_report, this anchors the error to the source location at
 * which the current element is declared.
 */
#define BUI_AT_ELEMENT ((bgame_ui_loc_t){ 0 })

// Layout {{{

/**
 * How the initial size of an element is calculated.
 *
 * In short, to layout an element, the library first initializes it to a certain size.
 * Then the element can be inflated or shrunk based on several factors: parent's
 * spare space, size bounds, grow factor...
 *
 * This type determines how this initial size is calculated.
 */
#define BGAME_UI_BASES(X) \
	/*! Start with a size big enough to fit the element's own content (with padding) and its children */ \
	X(BGAME_UI_BASIS_FIT) \
	/*! Start from 0 */ \
	X(BGAME_UI_BASIS_ZERO) \
	/*! Start with @ref bgame_ui_sizing_t::value as an absolute size */ \
	X(BGAME_UI_BASIS_VALUE) \
	/*! Start with @ref bgame_ui_sizing_t::value as a portion of the parent's size */ \
	X(BGAME_UI_BASIS_PERCENT)

BENUM(bgame_ui_basis, BGAME_UI_BASES)

/**
 * How an element is sized
 */
typedef struct {
	/*! Refer to @ref bgame_ui_basis_t */
	bgame_ui_basis_t basis;
	/*! The meaning is dependent on @ref bgame_ui_sizing_t::basis */
	float value;
	/*! 0 for no bound */
	float min, max;
	/**
	 * How much the element can grow.
	 *
	 * The value is unitless and interpreted as a weight:
	 *
	 * - `0.0f` means no growth.
	 * - An element with `grow = 2.0f` will claim twice as much free space
	 *   compared to an element with `grow = 1.0f`.
	 */
	float grow;
} bgame_ui_sizing_t;

#define BUI_FLEX(...)  ((bgame_ui_sizing_t){ __VA_ARGS__ })
#define BUI_FIT(...)   BUI_FLEX(.basis = BGAME_UI_BASIS_FIT, .grow = 0.f, __VA_ARGS__)
#define BUI_GROW(...)  BUI_FLEX(.basis = BGAME_UI_BASIS_ZERO, .grow = 1.f, __VA_ARGS__)
#define BUI_FIXED(V)   BUI_FLEX(.basis = BGAME_UI_BASIS_VALUE, .value = (V), .grow = 0.f)
#define BUI_PERCENT(V) BUI_FLEX(.basis = BGAME_UI_BASIS_PERCENT, .value = (V), .grow = 0.f)

#define BGAME_UI_DIRECTIONS(X) \
	X(BGAME_UI_LEFT_TO_RIGHT) \
	X(BGAME_UI_TOP_TO_BOTTOM)

BENUM(bgame_ui_direction, BGAME_UI_DIRECTIONS)

#define BGAME_UI_ALIGNS(X) \
	X(BGAME_UI_ALIGN_START) \
	X(BGAME_UI_ALIGN_CENTER) \
	X(BGAME_UI_ALIGN_END)

BENUM(bgame_ui_align, BGAME_UI_ALIGNS)

typedef struct {
	bgame_ui_align_t x, y;
} bgame_ui_align2_t;

typedef struct {
	float left, right, top, bottom;
} bgame_ui_padding_t;

typedef struct {
	struct { bgame_ui_sizing_t width, height; } sizing;
	bgame_ui_direction_t direction;
	bgame_ui_padding_t padding;
	float child_gap;
	bgame_ui_align2_t child_align;
	/*! Width over height the box is shrunk to once sized, 0 for none */
	float aspect_ratio;
} bgame_ui_layout_t;

/*! Children are cut at the box on the chosen axes; the offset scrolls them */
typedef struct {
	bool horizontal, vertical;
	CF_V2 offset;
} bgame_ui_clip_t;

#define BGAME_UI_ATTACHES(X) \
	/*! Laid out in the flow */ \
	X(BGAME_UI_ATTACH_NONE) \
	/*! Over the parent */ \
	X(BGAME_UI_ATTACH_PARENT) \
	/*! Over @ref bgame_ui_floating_t::target */ \
	X(BGAME_UI_ATTACH_ELEMENT) \
	/*! Over the whole UI */ \
	X(BGAME_UI_ATTACH_ROOT)

BENUM(bgame_ui_attach, BGAME_UI_ATTACHES)

/*! Taken out of the flow and placed over something, drawn after it */
typedef struct {
	bgame_ui_attach_t attach;
	bgame_ui_id_t target;
	/*! How to attach the element to its target */
	struct {
		bgame_ui_align2_t element;
		bgame_ui_align2_t target;
	} attach_points;
	CF_V2 offset;
	/*! Higher draws later, ties in declaration order */
	int16_t z;
	/*! The pointer sees through to what is below */
	bool passthrough;
} bgame_ui_floating_t;

// }}}

// Transition {{{

/*! A departure from the laid-out box. Zero is none. */
typedef struct {
	/*! Pixels in UI space */
	CF_V2 offset;
	/*! Fraction of each dimension lost: { 1, 1 } is down to nothing */
	CF_V2 shrink;
	/*! Radians, counter-clockwise on screen */
	float rotation;
	/*! Fraction of opacity lost: 1 is invisible */
	float fade;
	/*! What shrink and rotation anchor to, as fractions of the box from its center: { 0, -0.5 } is the top edge */
	CF_V2 pivot;
} bgame_ui_transform_t;

/**
 * Transform settings for a UI element.
 *
 * This only affects the element's rendering, not its actual bounds for hit and focus.
 */
typedef struct {
	/*! The extent of the transform */
	bgame_ui_transform_t value;
	/**
	 * Whether this snaps
	 *
	 * By default, if the element has a transition, the transform will also be
	 * animated.
	 */
	bool snap;
} bgame_ui_element_transform_t;

typedef float (*bgame_ui_curve_fn_t)(float progress);

/**
 * How the element arrives, moves and leaves
 */
typedef struct {
	/*! Seconds, 0 for none */
	float duration;
	/*! NULL for smoothstep. Shapes motion only; progress is reported raw. */
	bgame_ui_curve_fn_t curve;
	bgame_ui_transform_t enter;
	bgame_ui_transform_t exit;
	/*! Leaving: declared on the one that leaves, inherited by every transition under it */
	bool exiting;
} bgame_ui_transition_t;

#define BGAME_UI_TRANSITION_PHASES(X) \
	X(BGAME_UI_TRANSITION_IDLE) \
	X(BGAME_UI_TRANSITION_ENTERING) \
	X(BGAME_UI_TRANSITION_MOVING) \
	X(BGAME_UI_TRANSITION_EXITING)

BENUM(bgame_ui_transition_phase, BGAME_UI_TRANSITION_PHASES)

typedef struct {
	bgame_ui_transition_phase_t phase;
	/*! 0 to 1 through the phase, linear */
	float progress;
} bgame_ui_transition_state_t;

// }}}

// Content {{{

/*! Where an element ended up, as a draw sees it */
typedef struct {
	bgame_ui_id_t id;
	bgame_ui_rect_t bounds;
	/*! @ref bounds inside the padding: where measured content and children go */
	bgame_ui_rect_t content;
	/*! The part of @ref bounds left visible by clipping */
	bgame_ui_rect_t clip;
	/*! NULL for an element without a transition */
	const bgame_ui_transition_state_t* transition;
	void* userdata;
} bgame_ui_box_t;

typedef void (*bgame_ui_draw_fn_t)(const bgame_ui_box_t* box, void* userdata);

/*! The content's size when given this much width, inside the padding */
typedef bgame_ui_size_t (*bgame_ui_measure_fn_t)(float width, void* userdata);

/*! Print a string describing the element for the UI inspector */
typedef void (*bgame_ui_describe_fn_t)(bfmt_stream_t* out, void* userdata);

/*! What the element draws of its own, under its children */
typedef struct {
	bgame_ui_draw_fn_t draw;
	/*! NULL for content with no size of its own */
	bgame_ui_measure_fn_t measure;
	/*! Must live until the frame is rendered, see bgame_make_frame_copy */
	void* userdata;
	/*! For the inspector, NULL for none */
	const char* debug_name;
	/*! For the inspector, NULL for none */
	bgame_ui_describe_fn_t describe;
} bgame_ui_content_t;

// }}}

// Focus {{{

#define BGAME_UI_FOCUS_KINDS(X) \
	X(BGAME_UI_FOCUS_NONE) \
	/*! Where focus can land */ \
	X(BGAME_UI_FOCUS_TARGET) \
	/*! Scopes its children and remembers which was focused last */ \
	X(BGAME_UI_FOCUS_GROUP)

BENUM(bgame_ui_focus_kind, BGAME_UI_FOCUS_KINDS)

/*! Flags and actions as in bgame/ui/focus.h */
typedef struct {
	bgame_ui_focus_kind_t kind;
	uint32_t flags;
	uint32_t claims;
} bgame_ui_focus_t;

// }}}

/*! An element config. */
typedef struct {
	bgame_ui_layout_t layout;
	bgame_ui_clip_t clip;
	bgame_ui_floating_t floating;
	bgame_ui_content_t content;
	bgame_ui_focus_t focus;
	bgame_ui_transition_t transition;
	bgame_ui_element_transform_t transform;
} bgame_ui_element_config_t;

// Building {{{

/*! The UI's input for a frame */
typedef struct {
	bgame_ui_size_t size;
	float dt;
	CF_V2 pointer;
	bool pointer_down;
	bool pointer_pressed;
	bool pointer_released;
	/*! The secondary button, which cancels a pick */
	bool pointer_alt_pressed;
	float wheel;
} bgame_ui_frame_t;

/*! The app's window and mouse as a frame */
bgame_ui_frame_t
bgame_ui_app_frame(void);

/*!
 * Begin a frame, NULL for the app's window and mouse. Hover is decided against last frame's layout.
 * The frame's size is the UI's space; bgame_ui_render stretches it over the window.
 */
void
bgame_ui_layout_begin(const bgame_ui_frame_t* frame);

/*! Lay out what was declared and play the transitions */
void
bgame_ui_layout_end(void);

/**
 * How to generate an element's id.
 *
 * The id is derived from @ref bgame_ui_key_t::name and @ref bgame_ui_key_t::index
 * where the key is used: the currently open element, or the current @ref bgame_ui_outlet_open "outlet".
 *
 * For a rooted key (@ref BUI_KEY_UNDER), the id is derived under @ref bgame_ui_key_t::base
 * instead. A base of 0 is the top of the tree.
 *
 * A NULL name is an anonymous element (@ref BUI_GEN_KEY): its index is its
 * order among the anonymous elements declared in the same place.
 *
 * @see bgame_ui_id_of
 */
typedef struct {
	const char* name;
	uint64_t index;
	bgame_ui_id_t base;
	bool rooted;
} bgame_ui_key_t;

#define BUI_KEY(NAME, INDEX) ((bgame_ui_key_t){ .name = (NAME), .index = (INDEX) })

#define BUI_KEY_UNDER(BASE, NAME, INDEX) \
	((bgame_ui_key_t){ .name = (NAME), .index = (INDEX), .base = (BASE), .rooted = true })

/*! The key of an anonymous element */
#define BUI_GEN_KEY() ((const char*)NULL)

static inline bgame_ui_key_t
bgame_ui__key_of_key(bgame_ui_key_t key) {
	return key;
}

static inline bgame_ui_key_t
bgame_ui__key_of_name(const char* name) {
	return (bgame_ui_key_t){ .name = name };
}

/**
 * Create an element key
 *
 * Accepts either:
 *
 * - A string (`char*`): In this case, a key with the string and index 0 is created
 * - A key (created with @ref BUI_KEY, @ref BUI_KEY_UNDER or @ref BUI_GEN_KEY):
 *   The key is returned as-is.
 *
 * This is typically used in declaration macro (e.g: @ref BUI) so that it allows
 * passing a plain string instead of a key.
 */
#define BUI_KEY_OF(KEY) \
	_Generic((KEY), bgame_ui_key_t: bgame_ui__key_of_key, default: bgame_ui__key_of_name)(KEY)

bgame_ui_id_t
bgame_ui__id_of(bgame_ui_key_t key);

/*! Resolve a key into a unique id */
#define bgame_ui_id_of(KEY) bgame_ui__id_of(BUI_KEY_OF(KEY))

/**
 * Open a new element.
 */
bgame_ui_id_t
bgame_ui_open(bgame_ui_loc_t loc, bgame_ui_key_t key);

/**
 * @ref bgame_ui_open for a composite's root
 *
 * The root owns what the composite declares under it, up to an outlet.
 */
bgame_ui_id_t
bgame_ui_composite_open(bgame_ui_loc_t def, bgame_ui_loc_t loc, bgame_ui_key_t key);

/*! Configure the currently opened element */
bgame_ui_id_t
bgame_ui_configure(bgame_ui_element_config_t config);

void
bgame_ui_close(void);

/**
 * Open a composite's root, returning its id
 *
 * @p loc is the location the caller gave, see @ref BUI_HERE: the inspector reports this
 * line as where the element is defined.
 */
#define bgame_ui_composite_begin(LOC, KEY, ...) \
	(bgame_ui_composite_open(BUI_HERE(), (LOC), BUI_KEY_OF(KEY)), bgame_ui_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__)))

#define bgame_ui_composite_end bgame_ui_close

#define bgame_ui_end bgame_ui_close

/**
 * Call a function taking a @ref bgame_ui_loc_t first with the location of the call
 *
 * `#define my_composite(...) BUI_CALL_WITH_LOC(my_composite_at, __VA_ARGS__)` expands `my_composite(x, y)`
 * into `my_composite_at(BUI_HERE(), x, y)` and `my_composite()` into `my_composite_at(BUI_HERE())`.
 */
#define BUI_CALL_WITH_LOC(FN, ...) FN(BUI_HERE() __VA_OPT__(,) __VA_ARGS__)

/**
 * @ref BUI_CALL_WITH_LOC for a function taking a config struct, as a braced list or a variable
 *
 * `#define my_composite(...) BUI_CALL_WITH_LOC_AND_CONFIG(my_composite_at, my_composite_config_t, __VA_ARGS__)`
 * expands `my_composite({ .a = 1 })` and `my_composite(config)` into
 * `my_composite_at(BUI_HERE(), ...)`, the way @ref BUI takes its declaration.
 */
#define BUI_CALL_WITH_LOC_AND_CONFIG(FN, TYPE, ...) FN(BUI_HERE(), ((TYPE[1]){ __VA_OPT__([0] =) __VA_ARGS__ })[0])

#define bgame_ui_begin(KEY, ...) \
	(bgame_ui_open(BUI_HERE(), BUI_KEY_OF(KEY)), bgame_ui_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__)))

#define BUI_ELEMENT_CONFIG(...) (((bgame_ui_element_config_t[1]){ __VA_OPT__([0] =) __VA_ARGS__ })[0])

#define BUI_COMPOSITE(LOC, KEY, ...) \
	BGAME_SCOPE( \
		(bgame_ui_composite_open(BUI_HERE(), (LOC), BUI_KEY_OF(KEY)), bgame_ui_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__))), \
		bgame_ui_close() \
	)

/*! `BUI("X", { .layout = ... }) { children }` */
#define BUI(KEY, ...) \
	BGAME_SCOPE( \
		(bgame_ui_open(BUI_HERE(), BUI_KEY_OF(KEY)), bgame_ui_configure(BUI_ELEMENT_CONFIG(__VA_ARGS__))), \
		bgame_ui_close() \
	)

/**
 * Open an outlet: where a composite puts the content its caller provides
 *
 * The ids of what is declared in an outlet are made under the outlet's name,
 * so the caller's names cannot collide with the composite's own.
 * Elements inside an outlet are attributed to the caller.
 */
void
bgame_ui_outlet_open(const char* name);

void
bgame_ui_outlet_close(void);

/*! `BUI_OUTLET("body") { config.body(config.ctx); }` */
#define BUI_OUTLET(NAME) BGAME_SCOPE(bgame_ui_outlet_open(NAME), bgame_ui_outlet_close())

/*! Get the id of the currently open element */
bgame_ui_id_t
bgame_ui_open_id(void);

/*! Where an element was last frame, false if it was not there */
bool
bgame_ui_bounds(bgame_ui_id_t id, bgame_ui_rect_t* bounds);

bool
bgame_ui_content_bounds(bgame_ui_id_t id, bgame_ui_rect_t* content);

float
bgame_ui_wheel(bgame_ui_id_t id);

bgame_ui_id_t
bgame_ui_parent(bgame_ui_id_t id);

/*! Last frame's transition of an element, NULL if it had none */
const bgame_ui_transition_state_t*
bgame_ui_transition_state(bgame_ui_id_t id);

/*! Whether the element's exit ran to its end last frame, so it can stop being declared */
bool
bgame_ui_exited(bgame_ui_id_t id);

/*! Check whether the element with the given id was declared in either this frame or the previous */
bool
bgame_ui_declared(bgame_ui_id_t id);

/**
 * Mark a currently open element as exiting.
 *
 * This is typically used in a modal, where the decision to close a modal is
 * written in an inline handler after the modal's header is already declared.
 *
 * For example:
 *
 *     BUI("Modal", {
 *         .transition = { ... },  // Zero-initialize .exiting to false
 *     }) {
 *         bgame_ui_id_t modal_id = bgame_ui_open_id();
 *
 *         BUI("Close", {  // Close button
 *         }) {
 *             if (bgame_ui_focus_action(UI_ACTION_ACCEPT)) {
 *                 // By this point, the modal is already declared so the only
 *                 // way to change it is through this function
 *                 bgame_ui_start_exit(modal_id);
 *             }
 *         }
 *     }
 *
 * Without this function, there is one frame of lag when the library only
 * discover the closing state of a modal when it is declared in the next frame.
 */
void
bgame_ui_start_exit(bgame_ui_id_t id);

/**
 * Report an issue with the current UI code
 *
 * This function allows a UI widget or helper library to report misuse or
 * misconfiguration.
 * The errors will be logged once and shown in the UI inspector.
 * Moreover, elements with errors will be highlighted when the inspector is
 * open.
 *
 * Since the UI is in immediate mode, this function should be called on every
 * frame that the error persists.
 *
 * @param loc The source location where the error occurs.
 * @param message The error message.
 *
 * @see @ref BUI_AT_ELEMENT
 * @see @ref BUI_HERE
 */
void
bgame_ui_report(bgame_ui_loc_t loc, const char* message);

/*! The elements under the pointer last frame, outermost first */
const bgame_ui_id_t*
bgame_ui_over(int* count);

/*! The delta time of the frame begun, as given to @ref bgame_ui_layout_begin */
float
bgame_ui_dt(void);

/*! Pixels, y down, from a UI rectangle to CF's y-up drawing space */
static inline CF_Aabb
bgame_ui_aabb(bgame_ui_rect_t rect) {
	return (CF_Aabb){
		.min = { rect.x, -(rect.y + rect.height) },
		.max = { rect.x + rect.width, -rect.y },
	};
}

#define BUI_PADDING_ALL(X) ((bgame_ui_padding_t){ X, X, X, X })

// }}}

// Rendering {{{

typedef enum {
	/*! @ref bgame_ui_command_t::draw with @ref bgame_ui_command_t::box */
	BGAME_UI_CMD_DRAW,
	/*! Cut everything until the matching end at the box */
	BGAME_UI_CMD_CLIP_BEGIN,
	BGAME_UI_CMD_CLIP_END,
	/*! Transform everything until the matching end */
	BGAME_UI_CMD_POSE_BEGIN,
	BGAME_UI_CMD_POSE_END,
	/*! The inspector's selection, over everything */
	BGAME_UI_CMD_HIGHLIGHT,
	BGAME_UI_CMD_REPORT_PROBLEM,
} bgame_ui_command_type_t;

typedef struct {
	/*! In UI space */
	CF_M3x2 transform;
	float opacity;
} bgame_ui_pose_t;

typedef struct {
	bgame_ui_command_type_t type;
	bgame_ui_box_t box;
	bgame_ui_draw_fn_t draw;
	bgame_ui_pose_t pose;
} bgame_ui_command_t;

/*! This frame's layout in paint order, frame-lived */
const bgame_ui_command_t*
bgame_ui_commands(int* count);

/*! Draw the commands with cute_framework */
void
bgame_ui_render(void);

// }}}

// Text {{{

/**
 * The language UI text is translated to, NULL for the source text.
 *
 * The translation is referenced, not copied: unload it only after setting
 * another.
 */
void
bgame_ui_set_translation(bgame_translation_t* translation);

bgame_translation_t*
bgame_ui_translation(void);

/*! The current locale, for one use */
bfmt_locale_t*
bgame_ui_locale(void);

// }}}

// State and context {{{

typedef struct {
	const char* file;
	const char* scope;
	const char* name;
	int line;
	uint64_t hash;
} bgame_ui__tag_t;

/*! Declare a tag to be used with @ref bgame_ui_state */
#define BUI_STATE_TAG(TYPE) struct { bgame_ui__tag_t bgame_ui__tag; TYPE bgame_ui__type; }

#define BUI_STATE_TAG_INIT(NAME) \
	{ .bgame_ui__tag = { .file = __FILE__, .name = #NAME, .line = __LINE__ } }

/*! Declare a tag to be used with @ref bgame_ui_push_ctx */
#define BUI_CTX_TAG(TYPE) struct { bgame_ui__ctx_link_t bgame_ui__link; TYPE bgame_ui__ctx; }

/**
 * Retrieve transient UI state
 *
 * Keyed by @p TAG and the open element, in an outlet too. Zero-initialized when first seen,
 * carried over from frame to frame while declared, and dropped a frame after
 * it stops being. The address is only good for the frame.
 */
#define bgame_ui_state(TAG) \
	((typeof(TAG.bgame_ui__type)*)bgame_ui__state( \
		sizeof(TAG.bgame_ui__type), \
		_Alignof(typeof(TAG.bgame_ui__type)), \
		&TAG.bgame_ui__tag \
	))

/**
 * Read another element's state
 *
 * NULL when the element did not declare it.
 */
#define bgame_ui_state_of(ID, TAG) \
	bgame_ui_state_of_ex(ID, TAG, BGAME_UI_STATE_PREVIOUS)

typedef enum {
	BGAME_UI_STATE_PREVIOUS = 0,
	BGAME_UI_STATE_CURRENT,
	BGAME_UI_STATE_LATEST,
} bgame_ui_state_frame_t;

#define bgame_ui_state_of_ex(ID, TAG, FRAME) \
	((typeof(TAG.bgame_ui__type)*)bgame_ui__state_of((ID), sizeof(TAG.bgame_ui__type), &TAG.bgame_ui__tag, (FRAME)))

#define BUI_STATE(TYPE, NAME) \
	static BUI_STATE_TAG(TYPE) NAME##_tag = { \
		.bgame_ui__tag = { .file = __FILE__, .scope = __func__, .name = #NAME, .line = __LINE__ }, \
	}; \
	typeof(NAME##_tag.bgame_ui__type)* const NAME = bgame_ui_state(NAME##_tag)

/**
 * Declare an inline element state
 *
 * This is useful for retaining application data during an exit transition:
 *
 *     // Display an item label that fades in and out
 *     BUI_PRESENCE("Item", item != NULL, { .transition = { .duration = 0.2f, .enter.fade = 1.f, .exit.fade = 1.f, } }) {
 *         BUI_STATE_WHEN(item != NULL, struct { const char* label; }, item_view) {
 *             // Executed when item is valid
 *             item_view->label = arena_copy(item->label);
 *         }
 *
 *         // Even when `item == NULL`, `item_view->label` is always valid and it
 *         // retains the most recent value of `item->label`
 *         BUI("Label", {
 *		       .content = BUI_TEXT({ .text = bgame_str(item_view->label) }),
 *         }) {
 *         }
 *     }
 *
 * A variable with name `NAME` of type `TYPE*` is declared.
 *
 * - When `COND` is true, the following code block will be executed to initialize
 *   and update the cached state.
 * - When `COND` is false, the previously declared state is used, allowing
 *   the UI to animate the element exiting using the last recorded state.
 */
#define BUI_STATE_WHEN(COND, TYPE, NAME) \
	BUI_STATE(TYPE, NAME); \
	if (COND)

/**
 * Push a copy of the current context, zero-initialized if there is none
 *
 * For passing data down a UI tree, such as a theme.
 */
#define bgame_ui_push_ctx(TAG) \
	((typeof(TAG.bgame_ui__ctx)*)bgame_ui__push_ctx( \
		sizeof(TAG), \
		_Alignof(typeof(TAG)), \
		offsetof(typeof(TAG), bgame_ui__ctx), \
		&TAG \
	))

/*! Pop the current context and return the previous one, NULL when the stack is empty */
#define bgame_ui_pop_ctx(TAG) \
	((typeof(TAG.bgame_ui__ctx)*)bgame_ui__pop_ctx( \
		offsetof(typeof(TAG), bgame_ui__ctx), \
		&TAG \
	))

/*! The current context, zero when nothing was pushed. Only the pusher may change it. */
#define bgame_ui_peek_ctx(TAG) \
	((const typeof(TAG.bgame_ui__ctx)*)bgame_ui__peek_ctx( \
		sizeof(TAG), \
		_Alignof(typeof(TAG)), \
		offsetof(typeof(TAG), bgame_ui__ctx), \
		&TAG \
	))

/**
 * Push a context for the duration of the following block
 *
 * The new entry is available as `BUI_CTX` inside the block.
 * An optional expression, evaluated once before the block, may initialize it.
 */
#define BUI_WITH_CTX(TAG, ...) \
	for ( \
		typeof(TAG.bgame_ui__ctx)* BUI_CTX = bgame_ui_push_ctx(TAG); \
		(BUI_CTX != NULL) && (__VA_OPT__((void)(__VA_ARGS__),) 1); \
		bgame_ui_pop_ctx(TAG), BUI_CTX = NULL \
	)

typedef struct bgame_ui__ctx_link_s bgame_ui__ctx_link_t;

struct bgame_ui__ctx_link_s {
	bgame_ui__ctx_link_t* next;
};

void*
bgame_ui__state(size_t size, size_t alignment, bgame_ui__tag_t* tag);

void*
bgame_ui__state_of(bgame_ui_id_t id, size_t size, bgame_ui__tag_t* tag, bgame_ui_state_frame_t frame);

void*
bgame_ui__push_ctx(size_t size, size_t alignment, ptrdiff_t offset, const void* tag);

void*
bgame_ui__pop_ctx(ptrdiff_t offset, const void* tag);

const void*
bgame_ui__peek_ctx(size_t size, size_t alignment, ptrdiff_t offset, const void* tag);

// }}}

#endif
