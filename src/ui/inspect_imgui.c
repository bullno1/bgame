#include <bgame/ui/inspect_imgui.h>
#include <bgame/entrypoint.h>
#include <bgame/editor.h>
#include <bgame/reloadable.h>
#include <bgame/allocator.h>
#include <bgame/allocator/frame.h>
#include <bgame/rc.h>
#include <bfmt_log.h>
#include <cute_time.h>
#include <dcimgui.h>
#include <inttypes.h>
#include <string.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_error.h>

#define PROBLEM_COLOR ((ImVec4){ 1.f, 0.35f, 0.35f, 1.f })
#define PROBLEM_INSIDE_COLOR ((ImVec4){ 1.f, 0.7f, 0.3f, 1.f })
#define ROW_DESCRIPTION_MAX 32
#define DETAIL_DESCRIPTION_MAX 96
#define REMOTE_LAUNCH_GUARD_SECONDS 3.

BGAME_RC_DECLARE_EVENT(ui_inspect);

BGAME_PRIVATE_VAR(bgame_ui_inspect_imgui, uint64_t, remote_launched_at)

struct bgame_ui_imgui_inspector_s {
	size_t size;
	bgame_allocator_t* allocator;
	bgame_ui_inspect_target_t target;
	bool pick_edits;
	bool pick_deep;
	bool was_picking;
};

typedef struct {
	const bgame_ui_inspect_target_t* target;
	const bgame_ui_inspect_node_t* tree;
	const bgame_ui_inspect_node_t* reveal;
	bgame_ui_id_t selected;
	bgame_ui_id_t hovered;
} frame_t;

static void
draw_loc(frame_t* frame, const char* label, bgame_ui_loc_t loc) {
	if (loc.file == NULL) { return; }
	ImGui_LabelText(label, "%s:%d", bgame_project_file(loc.file), loc.line);
	ImGui_SameLine();
	ImGui_PushIDPtr(label);
	if (ImGui_Button("Open")) { frame->target->open(frame->target->userdata, loc); }
	ImGui_PopID();
}

static const char*
content_name(const bgame_ui_element_config_t* decl) {
	if (decl->content.draw == NULL) { return ""; }
	return decl->content.debug_name != NULL ? decl->content.debug_name : "draw";
}

static int
description_cut(const char* text, int max_len) {
	int cut = 0;
	while (text[cut] != '\0' && text[cut] != '\n' && cut < max_len) { ++cut; }
	if (text[cut] == '\0') { return cut; }

	while (cut > 0 && ((unsigned char)text[cut] & 0xC0) == 0x80) { --cut; }
	return cut;
}

static void
draw_node(frame_t* frame, const bgame_ui_inspect_node_t* node) {
	bgame_ui_id_t selected = frame->selected;
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow
		| ImGuiTreeNodeFlags_SpanFullWidth
		| ImGuiTreeNodeFlags_DefaultOpen;
	if (node->first_child == NULL) { flags |= ImGuiTreeNodeFlags_Leaf; }
	if (node->id == selected) { flags |= ImGuiTreeNodeFlags_Selected; }

	bool colored = true;
	if (node->problems != NULL) {
		ImGui_PushStyleColorImVec4(ImGuiCol_Text, PROBLEM_COLOR);
	} else if (node->num_problems > 0) {
		ImGui_PushStyleColorImVec4(ImGuiCol_Text, PROBLEM_INSIDE_COLOR);
	} else if (node->owner != 0) {
		ImGui_PushStyleColorImVec4(ImGuiCol_Text, *ImGui_GetStyleColorVec4(ImGuiCol_TextDisabled));
	} else {
		colored = false;
	}

	if (frame->reveal > node && frame->reveal <= node + node->num_descendants) {
		ImGui_SetNextItemOpen(true, ImGuiCond_Always);
	}

	// The id is the tree key, since the node itself is new every frame
	const char* description = node->description != NULL ? node->description : "";
	int description_len = description_cut(description, ROW_DESCRIPTION_MAX);
	bool open = ImGui_TreeNodeExPtr(
		(const void*)(uintptr_t)node->id, flags,
		"%s #%" PRIu64 "  %s%s%.*s%s",
		node->name != NULL ? node->name : "(anonymous)", node->index,
		content_name(node->decl),
		description[0] != '\0' ? "  " : "",
		description_len, description,
		description[description_len] != '\0' ? "..." : ""
	);
	if (colored) { ImGui_PopStyleColor(); }
	if (frame->reveal == node) { ImGui_SetScrollHereY(0.5f); }
	if (ImGui_IsItemHovered(0)) { frame->hovered = node->id; }
	if (ImGui_IsItemClicked()) {
		frame->selected = selected == node->id ? 0 : node->id;
		frame->target->select(frame->target->userdata, frame->selected);
	}

	if (open) {
		BGAME_UI_INSPECT_FOREACH_CHILD(child, node) {
			draw_node(frame, child);
		}
		ImGui_TreePop();
	}
}

static void
draw_problems(frame_t* frame) {
	const bgame_ui_inspect_node_t* tree = frame->tree;
	if (tree->num_problems == 0) { return; }
	ImGui_PushStyleColorImVec4(ImGuiCol_Text, PROBLEM_COLOR);
	ImGui_SeparatorText("Problems");
	ImGui_PopStyleColor();
	for (int i = 0; i <= tree->num_descendants; ++i) {
		const bgame_ui_inspect_node_t* node = &tree[i];
		int ordinal = 0;
		ImGui_PushIDPtr((const void*)(uintptr_t)node->id);
		for (const bgame_ui_inspect_problem_t* problem = node->problems; problem != NULL; problem = problem->next) {
			ImGui_PushIDInt(ordinal++);
			if (ImGui_SmallButton("Open")) { frame->target->open(frame->target->userdata, problem->loc); }
			ImGui_SameLine();
			bgame_str_t label = bgame_print(
				i == 0 ? "(root)" : (node->name != NULL ? node->name : "(anonymous)"),
				" #", node->index, ": ", problem->message
			);
			if (ImGui_SelectableEx(label.chars, node->id != 0 && node->id == frame->selected, 0, (ImVec2){ 0.f, 0.f })) {
				frame->selected = node->id;
				frame->reveal = node;
				frame->target->select(frame->target->userdata, frame->selected);
			}
			if (ImGui_IsItemHovered(0)) { frame->hovered = node->id; }
			ImGui_PopID();
		}
		ImGui_PopID();
	}
}

static const char*
sizing_name(const bgame_ui_sizing_t* sizing) {
	if (sizing->grow == 1.f && sizing->basis == BGAME_UI_BASIS_ZERO) { return "grow"; }
	if (sizing->grow != 0.f) { return "flex"; }
	switch (sizing->basis) {
		case BGAME_UI_BASIS_FIT: return "fit";
		case BGAME_UI_BASIS_ZERO: return "flex";
		case BGAME_UI_BASIS_VALUE: return "fixed";
		case BGAME_UI_BASIS_PERCENT: return "percent";
	}
	return "?";
}

static void
draw_sizing(const char* label, const bgame_ui_sizing_t* sizing) {
	bool preset = sizing->grow == 0.f
		? sizing->basis != BGAME_UI_BASIS_ZERO
		: sizing->grow == 1.f && sizing->basis == BGAME_UI_BASIS_ZERO;
	if (!preset) {
		ImGui_LabelText(
			label, "%s %.1f [%.0f, %.0f] grow %.2f basis %s",
			sizing_name(sizing), sizing->value, sizing->min, sizing->max,
			sizing->grow, BGAME_UI_ENUM_NAME(BGAME_UI_BASIS, bgame_ui_basis_to_str(sizing->basis))
		);
	} else {
		ImGui_LabelText(label, "%s %.1f [%.0f, %.0f]", sizing_name(sizing), sizing->value, sizing->min, sizing->max);
	}
}

static void
draw_details(frame_t* frame, const bgame_ui_inspect_node_t* node) {
	const bgame_ui_element_config_t* decl = node->decl;
	ImGui_SeparatorText(node->name != NULL ? node->name : "(anonymous)");

	int ordinal = 0;
	for (const bgame_ui_inspect_problem_t* problem = node->problems; problem != NULL; problem = problem->next) {
		ImGui_PushIDInt(ordinal++);
		ImGui_PushStyleColorImVec4(ImGuiCol_Text, PROBLEM_COLOR);
		ImGui_TextWrapped("%s", problem->message);
		ImGui_PopStyleColor();
		draw_loc(frame, "Problem", problem->loc);
		ImGui_PopID();
	}

	draw_loc(frame, "Source", node->loc);
	draw_loc(frame, "Defined", node->def);
	if (node->outlet != NULL) { ImGui_LabelText("Outlet", "%s", node->outlet); }
	if (node->owner != 0) {
		const bgame_ui_inspect_node_t* owner = bgame_ui_inspect_find(frame->tree, node->owner);
		if (owner != NULL) {
			ImGui_LabelText("Owner", "%s #%" PRIu64, owner->name != NULL ? owner->name : "(anonymous)", owner->index);
		}
	}
	ImGui_LabelText("Id", "%016" PRIx64, node->id);
	ImGui_LabelText("Bounds", "%.1f, %.1f  %.1f x %.1f", node->bounds.x, node->bounds.y, node->bounds.width, node->bounds.height);
	ImGui_LabelText("Content", "%.1f, %.1f  %.1f x %.1f", node->content.x, node->content.y, node->content.width, node->content.height);
	ImGui_LabelText("Visible", "%.1f, %.1f  %.1f x %.1f", node->clip.x, node->clip.y, node->clip.width, node->clip.height);
	draw_sizing("Width", &decl->layout.sizing.width);
	draw_sizing("Height", &decl->layout.sizing.height);
	ImGui_LabelText("Direction", "%s", BGAME_UI_ENUM_NAME(BGAME_UI, bgame_ui_direction_to_str(decl->layout.direction)));
	ImGui_LabelText("Padding", "%.0f %.0f %.0f %.0f", decl->layout.padding.left, decl->layout.padding.right, decl->layout.padding.top, decl->layout.padding.bottom);
	ImGui_LabelText("Child gap", "%.0f", decl->layout.child_gap);
	ImGui_LabelText(
		"Child align", "%s, %s",
		BGAME_UI_ENUM_NAME(BGAME_UI_ALIGN, bgame_ui_align_to_str(decl->layout.child_align.x)),
		BGAME_UI_ENUM_NAME(BGAME_UI_ALIGN, bgame_ui_align_to_str(decl->layout.child_align.y))
	);
	if (decl->layout.aspect_ratio > 0.f) { ImGui_LabelText("Aspect ratio", "%.3f", decl->layout.aspect_ratio); }
	if (decl->clip.horizontal || decl->clip.vertical) {
		ImGui_LabelText("Clip", "%s%s offset %.0f, %.0f", decl->clip.horizontal ? "h" : "", decl->clip.vertical ? "v" : "", decl->clip.offset.x, decl->clip.offset.y);
	}
	if (decl->floating.attach != BGAME_UI_ATTACH_NONE) {
		ImGui_LabelText(
			"Floating", "%s z %d%s",
			BGAME_UI_ENUM_NAME(BGAME_UI_ATTACH, bgame_ui_attach_to_str(decl->floating.attach)),
			decl->floating.z, decl->floating.passthrough ? " passthrough" : ""
		);
	}
	if (decl->content.draw != NULL) {
		ImGui_LabelText("Content", "%s%s", content_name(decl), decl->content.measure != NULL ? ", measured" : "");
	}
	if (node->description != NULL) {
		int description_len = description_cut(node->description, DETAIL_DESCRIPTION_MAX);
		bool cut = node->description[description_len] != '\0';
		ImGui_LabelText("Description","%.*s%s", description_len, node->description, cut ? "..." : "");
		if (cut && ImGui_BeginItemTooltip()) {
			ImGui_PushTextWrapPos(ImGui_GetFontSize() * 35.f);
			ImGui_TextUnformatted(node->description);
			ImGui_PopTextWrapPos();
			ImGui_EndTooltip();
		}
	}
	if (decl->focus.kind != BGAME_UI_FOCUS_NONE) {
		ImGui_LabelText(
			"Focus", "%s flags %x claims %x",
			BGAME_UI_ENUM_NAME(BGAME_UI_FOCUS, bgame_ui_focus_kind_to_str(decl->focus.kind)),
			decl->focus.flags, decl->focus.claims
		);
	}
	if (node->transition != NULL) {
		ImGui_LabelText(
			"Transition", "%s %.2f",
			BGAME_UI_ENUM_NAME(BGAME_UI_TRANSITION, bgame_ui_transition_phase_to_str(node->transition->phase)),
			node->transition->progress
		);
	}
}

static void
draw_controls(bgame_ui_imgui_inspector_t* inspector) {
	const bgame_ui_inspect_target_t* target = &inspector->target;
	if (target->picking(target->userdata)) {
		if (ImGui_Button("Picking: click to lock, right click to cancel")) { target->pick_stop(target->userdata); }
	} else if (ImGui_Button("Pick")) {
		uint32_t flags = BGAME_UI_PICK_LOCK_ON_CLICK | BGAME_UI_PICK_CANCEL_ON_ALT;
		if (inspector->pick_edits) { flags |= BGAME_UI_PICK_EDIT; }
		if (inspector->pick_deep) { flags |= BGAME_UI_PICK_DEEP; }
		target->pick_start(target->userdata, flags);
	}
	ImGui_SameLine();
	ImGui_Checkbox("Open in editor", &inspector->pick_edits);
	ImGui_SameLine();
	ImGui_Checkbox("Into composites", &inspector->pick_deep);
	if (target->detach != NULL) {
		ImGui_SameLine();
		if (ImGui_Button("Detach")) { target->detach(target->userdata); }
	}
}

bgame_ui_imgui_inspector_t*
bgame_ui_imgui_inspector_init(bgame_ui_inspect_target_t target, bgame_allocator_t* allocator) {
	bgame_ui_imgui_inspector_t* inspector = bgame_malloc(sizeof(bgame_ui_imgui_inspector_t), allocator);
	*inspector = (bgame_ui_imgui_inspector_t){
		.size = sizeof(bgame_ui_imgui_inspector_t),
		.allocator = allocator,
		.target = target,
		.pick_edits = true,
	};
	return inspector;
}

void
bgame_ui_imgui_inspector_render(bgame_ui_imgui_inspector_t* inspector) {
	if (inspector->size != sizeof(bgame_ui_imgui_inspector_t)) {
		ImGui_TextWrapped("A reload changed the inspector's state: restart the app");
		return;
	}

	draw_controls(inspector);

	const bgame_ui_inspect_target_t* target = &inspector->target;
	frame_t frame = {
		.target = target,
		.tree = target->tree(target->userdata),
		.selected = target->selected(target->userdata),
	};
	if (frame.tree == NULL) {
		ImGui_TextDisabled("No frame yet");
		return;
	}
	ImGui_Text("%d elements, %d commands", frame.tree->num_descendants, target->num_commands(target->userdata));

	bool picking = target->picking(target->userdata);
	if (inspector->was_picking && !picking) {
		frame.reveal = bgame_ui_inspect_find(frame.tree, frame.selected);
	}
	inspector->was_picking = picking;

	draw_problems(&frame);
	if (ImGui_BeginChild("Tree", (ImVec2){ 0.f, 300.f }, ImGuiChildFlags_ResizeY, 0)) {
		BGAME_UI_INSPECT_FOREACH_CHILD(child, frame.tree) {
			draw_node(&frame, child);
		}
	}
	ImGui_EndChild();
	target->hover(target->userdata, frame.hovered);

	bgame_ui_id_t shown = frame.hovered != 0 ? frame.hovered : frame.selected;
	const bgame_ui_inspect_node_t* node = bgame_ui_inspect_find(frame.tree, shown);
	if (node != NULL) { draw_details(&frame, node); }
}

void
bgame_ui_imgui_inspector_cleanup(bgame_ui_imgui_inspector_t* inspector) {
	bgame_free(inspector, inspector->allocator);
}

static const bgame_ui_inspect_node_t*
local_tree(void* userdata) {
	(void)userdata;
	return bgame_ui_inspect_tree();
}

static bgame_ui_id_t
local_selected(void* userdata) {
	(void)userdata;
	return bgame_ui_inspect_selected();
}

static bool
local_picking(void* userdata) {
	(void)userdata;
	return bgame_ui_inspect_picking();
}

static int
local_num_commands(void* userdata) {
	(void)userdata;
	int num_commands;
	bgame_ui_commands(&num_commands);
	return num_commands;
}

static void
local_select(void* userdata, bgame_ui_id_t id) {
	(void)userdata;
	bgame_ui_inspect_select(id);
}

static void
local_hover(void* userdata, bgame_ui_id_t id) {
	(void)userdata;
	bgame_ui_inspect_hover(id);
}

static void
local_open(void* userdata, bgame_ui_loc_t loc) {
	(void)userdata;
	bgame_open_in_editor(loc.file, loc.line);
}

static void
local_pick_start(void* userdata, uint32_t flags) {
	(void)userdata;
	bgame_ui_inspect_pick_start(flags);
}

static void
local_pick_stop(void* userdata) {
	(void)userdata;
	bgame_ui_inspect_pick_stop();
}

#ifdef BGAME_INSPECTOR_PATH

static void
local_detach(void* userdata) {
	(void)userdata;
	bgame_ui_inspect_remote();
}

#endif

bgame_ui_inspect_target_t
bgame_ui_inspect_local_target(void) {
	return (bgame_ui_inspect_target_t){
		.tree = BGAME_FN_WRAPPER(local_tree),
		.selected = BGAME_FN_WRAPPER(local_selected),
		.picking = BGAME_FN_WRAPPER(local_picking),
		.num_commands = BGAME_FN_WRAPPER(local_num_commands),
		.select = BGAME_FN_WRAPPER(local_select),
		.hover = BGAME_FN_WRAPPER(local_hover),
		.open = BGAME_FN_WRAPPER(local_open),
		.pick_start = BGAME_FN_WRAPPER(local_pick_start),
		.pick_stop = BGAME_FN_WRAPPER(local_pick_stop),
#ifdef BGAME_INSPECTOR_PATH
		.detach = BGAME_FN_WRAPPER(local_detach),
#endif
	};
}

bgame_ui_inspect_remote_state_t
bgame_ui_inspect_remote_state(void) {
	if (bgame_rc_subscribed(ui_inspect)) {
		remote_launched_at = 0;
		return BGAME_UI_INSPECT_REMOTE_ATTACHED;
	}
	if (remote_launched_at == 0) { return BGAME_UI_INSPECT_REMOTE_NONE; }

	double since = (double)(cf_get_ticks() - remote_launched_at) / (double)cf_get_tick_frequency();
	return since < REMOTE_LAUNCH_GUARD_SECONDS ? BGAME_UI_INSPECT_REMOTE_STARTING : BGAME_UI_INSPECT_REMOTE_NONE;
}

bool
bgame_ui_inspect_remote(void) {
#ifndef BGAME_INSPECTOR_PATH
	BFMT_WARN("The remote inspector is not built for this platform");
	return false;
#else
	if (!bgame_rc_start((bgame_rc_options_t){ 0 })) { return false; }
	if (bgame_ui_inspect_remote_state() != BGAME_UI_INSPECT_REMOTE_NONE) { return true; }

	const char* path = BGAME_INSPECTOR_PATH;
	bgame_str_t connect = bgame_print("--connect=", bgame_rc_endpoint());
	const char* args[] = { path, connect.chars, NULL };
	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args);
	SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	SDL_Process* process = SDL_CreateProcessWithProperties(props);
	SDL_DestroyProperties(props);
	if (process == NULL) {
		BFMT_ERROR("Could not start the remote inspector ", path, ": ", SDL_GetError());
		return false;
	}

	SDL_DestroyProcess(process);
	remote_launched_at = cf_get_ticks();
	BFMT_INFO("Remote inspector started for ", bgame_rc_endpoint());
	return true;
#endif
}
