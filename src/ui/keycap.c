#include <bgame/ui/keycap.h>
#include <bgame/allocator/frame.h>
#include <cute_app.h>
#include <cute_draw.h>
#include <float.h>
#include <math.h>
#include <string.h>

#if defined(_WIN32)
#	define BGAME_UI_KEYCAP_LGUI "L WIN"
#	define BGAME_UI_KEYCAP_RGUI "R WIN"
#elif defined(__APPLE__)
#	define BGAME_UI_KEYCAP_LGUI "L CMD"
#	define BGAME_UI_KEYCAP_RGUI "R CMD"
#else
#	define BGAME_UI_KEYCAP_LGUI "L SUPER"
#	define BGAME_UI_KEYCAP_RGUI "R SUPER"
#endif

bgame_ui_keycap_style_tag_t bgame_ui_keycap_style;

typedef struct {
	bgame_ui_keycap_style_t style;
	CF_KeyButton key;
	bool arrow;
	bool pixel_snap;
	bgame_ui_content_t label;
	bgame_ui_size_t label_size;
} bgame_ui_keycap_draw_t;

typedef struct {
	CF_V2 scale;
	CF_V2 offset;
} bgame_ui_keycap_grid_t;

static const char* const bgame_ui_keycap_names[] = {
	[CF_KEY_RETURN] = "ENTER",
	[CF_KEY_ESCAPE] = "ESC",
	[CF_KEY_BACKSPACE] = "BKSP",
	[CF_KEY_TAB] = "TAB",
	[CF_KEY_SPACE] = "SPACE",
	[CF_KEY_LESS] = "/<",
	[CF_KEY_CAPSLOCK] = "CAPS",
	[CF_KEY_PRINTSCREEN] = "PRT SC",
	[CF_KEY_SCROLLLOCK] = "SCR LK",
	[CF_KEY_PAUSE] = "PAUSE",
	[CF_KEY_INSERT] = "INS",
	[CF_KEY_HOME] = "HOME",
	[CF_KEY_PAGEUP] = "PG UP",
	[CF_KEY_DELETE] = "DEL",
	[CF_KEY_END] = "END",
	[CF_KEY_PAGEDOWN] = "PG DN",
	[CF_KEY_NUMLOCKCLEAR] = "NUM LK",
	[CF_KEY_KP_DIVIDE] = "KP /",
	[CF_KEY_KP_MULTIPLY] = "KP *",
	[CF_KEY_KP_MINUS] = "KP -",
	[CF_KEY_KP_PLUS] = "KP +",
	[CF_KEY_KP_ENTER] = "KP ENTER",
	[CF_KEY_KP_1] = "KP 1",
	[CF_KEY_KP_2] = "KP 2",
	[CF_KEY_KP_3] = "KP 3",
	[CF_KEY_KP_4] = "KP 4",
	[CF_KEY_KP_5] = "KP 5",
	[CF_KEY_KP_6] = "KP 6",
	[CF_KEY_KP_7] = "KP 7",
	[CF_KEY_KP_8] = "KP 8",
	[CF_KEY_KP_9] = "KP 9",
	[CF_KEY_KP_0] = "KP 0",
	[CF_KEY_KP_PERIOD] = "KP .",
	[CF_KEY_KP_EQUALS] = "KP =",
	[CF_KEY_KP_COMMA] = "KP ,",
	[CF_KEY_APPLICATION] = "MENU",
	[CF_KEY_MENU] = "MENU",
	[CF_KEY_SYSREQ] = "SYS RQ",
	[CF_KEY_LCTRL] = "L CTRL",
	[CF_KEY_LSHIFT] = "L SHIFT",
	[CF_KEY_LALT] = "L ALT",
	[CF_KEY_LGUI] = BGAME_UI_KEYCAP_LGUI,
	[CF_KEY_RCTRL] = "R CTRL",
	[CF_KEY_RSHIFT] = "R SHIFT",
	[CF_KEY_RALT] = "R ALT",
	[CF_KEY_RGUI] = BGAME_UI_KEYCAP_RGUI,
};

static bool
bgame_ui_keycap_is_arrow(CF_KeyButton key) {
	return key == CF_KEY_UP || key == CF_KEY_DOWN || key == CF_KEY_LEFT || key == CF_KEY_RIGHT;
}

static bgame_str_t
bgame_ui_keycap_fallback_name(CF_KeyButton key) {
	const char* name = cf_key_button_to_string(key);
	size_t prefix = sizeof("CF_KEY_") - 1;
	return (bgame_str_t){ .chars = name + prefix, .len = (int)(strlen(name) - prefix) };
}

static bgame_str_t
bgame_ui_keycap_label(CF_KeyButton key) {
	size_t num_names = sizeof(bgame_ui_keycap_names) / sizeof(bgame_ui_keycap_names[0]);
	if ((size_t)key < num_names && bgame_ui_keycap_names[key] != NULL) {
		return bgame_str(bgame_ui_keycap_names[key]);
	}
	if (key > CF_KEY_SPACE && key <= CF_KEY_Z) {
		char* chars = bgame_alloc_for_frame(2, _Alignof(char));
		chars[0] = key >= CF_KEY_A ? (char)(key - CF_KEY_A + 'A') : (char)key;
		chars[1] = '\0';
		return (bgame_str_t){ .chars = chars, .len = 1 };
	}
	if (key >= CF_KEY_F1 && key <= CF_KEY_F12) {
		return bgame_print("F", (int)(key - CF_KEY_F1) + 1);
	}
	if (key >= CF_KEY_F13 && key <= CF_KEY_F24) {
		return bgame_print("F", (int)(key - CF_KEY_F13) + 13);
	}
	return bgame_ui_keycap_fallback_name(key);
}

static float
bgame_ui_keycap_border(const bgame_ui_keycap_style_t* style) {
	return style->border.a > 0.f ? style->border_thickness : 0.f;
}

static bool
bgame_ui_keycap_pixel_grid(bgame_ui_keycap_grid_t* grid) {
	CF_M3x2 transform = cf_draw_peek();
	if (
		transform.m.x.y != 0.f || transform.m.y.x != 0.f
		|| transform.m.x.x <= 0.f || transform.m.y.y <= 0.f
	) {
		return false;
	}
	float pixel_scale = cf_app_get_pixel_scale();
	*grid = (bgame_ui_keycap_grid_t){
		.scale = { transform.m.x.x * pixel_scale, transform.m.y.y * pixel_scale },
		.offset = { transform.p.x * pixel_scale, -transform.p.y * pixel_scale },
	};
	return true;
}

static float
bgame_ui_keycap_snap(float value, float scale, float offset) {
	return (roundf(value * scale + offset) - offset) / scale;
}

static bgame_ui_size_t
bgame_ui_measure_keycap(float width, void* userdata) {
	(void)width;
	bgame_ui_keycap_draw_t* draw = userdata;
	draw->label_size = draw->label.measure(FLT_MAX, draw->label.userdata);
	float border = bgame_ui_keycap_border(&draw->style);
	float height = draw->label_size.height + 2.f * (draw->style.padding.y + border);
	float label_width = draw->arrow ? 0.f : draw->label_size.width + 2.f * (draw->style.padding.x + border);
	return (bgame_ui_size_t){ cf_max(height, label_width), height };
}

static void
bgame_ui_draw_keycap_arrow(const bgame_ui_keycap_draw_t* draw, CF_V2 center, CF_Color color) {
	float size = draw->label_size.height;
	CF_V2 dir;
	switch (draw->key) {
		case CF_KEY_UP: dir = cf_v2(0.f, 1.f); break;
		case CF_KEY_DOWN: dir = cf_v2(0.f, -1.f); break;
		case CF_KEY_LEFT: dir = cf_v2(-1.f, 0.f); break;
		default: dir = cf_v2(1.f, 0.f); break;
	}
	CF_V2 half = cf_mul_v2_f(dir, size * 0.3f);
	cf_draw_push_color(color);
	cf_draw_arrow(cf_sub_v2(center, half), cf_add_v2(center, half), cf_max(size * 0.1f, 1.f), size * 0.25f);
	cf_draw_pop_color();
}

static void
bgame_ui_render_keycap(const bgame_ui_box_t* box, void* userdata) {
	const bgame_ui_keycap_draw_t* draw = userdata;
	const bgame_ui_keycap_style_t* style = &draw->style;
	bgame_ui_rect_t bounds = box->content;
	bgame_ui_keycap_grid_t grid;
	bool on_grid = draw->pixel_snap && bgame_ui_keycap_pixel_grid(&grid);
	if (on_grid) {
		bounds = (bgame_ui_rect_t){
			.x = bgame_ui_keycap_snap(bounds.x, grid.scale.x, grid.offset.x),
			.y = bgame_ui_keycap_snap(bounds.y, grid.scale.y, grid.offset.y),
			.width = roundf(bounds.width * grid.scale.x) / grid.scale.x,
			.height = roundf(bounds.height * grid.scale.y) / grid.scale.y,
		};
	}

	if (style->face.a > 0.f) {
		cf_draw_push_color(style->face);
		cf_draw_box_rounded_fill(bgame_ui_aabb(bounds), style->radius);
		cf_draw_pop_color();
	}
	float border = bgame_ui_keycap_border(style);
	if (border > 0.f) {
		cf_draw_push_color(style->border);
		cf_draw_box_rounded(bgame_ui_aabb(bounds), border, style->radius);
		cf_draw_pop_color();
	}

	if (draw->arrow) {
		CF_V2 center = { bounds.x + bounds.width * 0.5f, -(bounds.y + bounds.height * 0.5f) };
		const bgame_ui_text_shadow_t* shadow = &style->label.shadow;
		if (shadow->color.a > 0.f) {
			bgame_ui_draw_keycap_arrow(draw, cf_v2(center.x + shadow->offset.x, center.y - shadow->offset.y), shadow->color);
		}
		bgame_ui_draw_keycap_arrow(draw, center, style->label.color);
		return;
	}

	bgame_ui_box_t label_box = *box;
	label_box.content = (bgame_ui_rect_t){
		.x = bounds.x + (bounds.width - draw->label_size.width) * 0.5f,
		.y = bounds.y + (bounds.height - draw->label_size.height) * 0.5f,
		.width = draw->label_size.width,
		.height = draw->label_size.height,
	};
	if (!on_grid) {
		draw->label.draw(&label_box, draw->label.userdata);
		return;
	}

	float x = bgame_ui_keycap_snap(label_box.content.x, grid.scale.x, grid.offset.x);
	float y = bgame_ui_keycap_snap(label_box.content.y, grid.scale.y, grid.offset.y);
	label_box.content.x = floorf(x);
	label_box.content.y = floorf(y);
	cf_draw_push();
	cf_draw_translate(x - label_box.content.x, label_box.content.y - y);
	draw->label.draw(&label_box, draw->label.userdata);
	cf_draw_pop();
}

static void
describe_keycap(bfmt_stream_t* out, void* userdata) {
	const bgame_ui_keycap_draw_t* draw = userdata;
	if (draw->arrow) {
		bgame_str_t name = bgame_ui_keycap_fallback_name(draw->key);
		bfmt_print(out, bfmt(name.chars, { .precision = bfmt_precision(name.len) }));
	} else {
		draw->label.describe(out, draw->label.userdata);
	}
}

bgame_ui_content_t
bgame_ui_keycap(bgame_ui_keycap_t keycap) {
	const bgame_ui_keycap_style_t* style = keycap.style != NULL
		? keycap.style
		: bgame_ui_peek_ctx(bgame_ui_keycap_style);
	bool arrow = false;
	bgame_str_t text;
	if (keycap.label.chars != NULL) {
		text = keycap.label;
	} else if (bgame_ui_keycap_is_arrow(keycap.key)) {
		arrow = true;
		text = (bgame_str_t)BGAME_LIT_STR("M");
	} else {
		text = bgame_ui_keycap_label(keycap.key);
	}

	bgame_ui_keycap_draw_t* draw = bgame_make_frame_copy(((bgame_ui_keycap_draw_t){
		.style = *style,
		.key = keycap.key,
		.arrow = arrow,
		.pixel_snap = keycap.pixel_snap,
		.label = bgame_ui_rich_text((bgame_ui_rich_text_t){
			.text = text,
			.style = &style->label,
		}),
	}));

	return (bgame_ui_content_t){
		.draw = bgame_ui_render_keycap,
		.measure = bgame_ui_measure_keycap,
		.userdata = draw,
		.debug_name = "keycap",
		.describe = describe_keycap,
	};
}
