#include <bgame/ui/layers.h>
#include <bgame/allocator/frame.h>
#include <cute_math.h>
#include <string.h>

typedef struct {
	int num_layers;
	bgame_ui_content_t layers[];
} bgame_ui_layers_draw_t;

static void
bgame_ui_render_layers(const bgame_ui_box_t* box, void* userdata) {
	const bgame_ui_layers_draw_t* draw = userdata;
	for (int i = 0; i < draw->num_layers; ++i) {
		const bgame_ui_content_t* layer = &draw->layers[i];
		if (layer->draw != NULL) {
			layer->draw(box, layer->userdata);
		}
	}
}

static bgame_ui_size_t
bgame_ui_measure_layers(float width, void* userdata) {
	const bgame_ui_layers_draw_t* draw = userdata;
	bgame_ui_size_t size = { 0.f, 0.f };
	for (int i = 0; i < draw->num_layers; ++i) {
		const bgame_ui_content_t* layer = &draw->layers[i];
		if (layer->measure != NULL) {
			bgame_ui_size_t layer_size = layer->measure(width, layer->userdata);
			size.width = cf_max(size.width, layer_size.width);
			size.height = cf_max(size.height, layer_size.height);
		}
	}
	return size;
}

static void
describe_layers(bfmt_stream_t* out, void* userdata) {
	const bgame_ui_layers_draw_t* draw = userdata;
	bool first = true;
	for (int i = 0; i < draw->num_layers; ++i) {
		const bgame_ui_content_t* layer = &draw->layers[i];
		if (layer->draw != NULL) {
			if (!first) { bfmt_print(out, ", "); }
			bfmt_print(out, layer->debug_name != NULL ? layer->debug_name : "draw");
			if (layer->describe != NULL) {
				bfmt_print(out, " { ");
				layer->describe(out, layer->userdata);
				bfmt_print(out, " }");
			}
			first = false;
		}
	}
}

bgame_ui_content_t
bgame_ui_layers(int num_layers, const bgame_ui_content_t* layers) {
	bgame_ui_layers_draw_t* draw = bgame_alloc_for_frame(
		sizeof(bgame_ui_layers_draw_t) + sizeof(bgame_ui_content_t) * (size_t)num_layers,
		_Alignof(bgame_ui_layers_draw_t)
	);
	draw->num_layers = num_layers;
	memcpy(draw->layers, layers, sizeof(bgame_ui_content_t) * (size_t)num_layers);

	bool has_measure = false;
	for (int i = 0; i < num_layers; ++i) {
		has_measure = has_measure || layers[i].measure != NULL;
	}

	return (bgame_ui_content_t){
		.draw = bgame_ui_render_layers,
		.measure = has_measure ? bgame_ui_measure_layers : NULL,
		.userdata = draw,
		.debug_name = "layers",
		.describe = describe_layers,
	};
}
