cmake_minimum_required(VERSION 3.24)
project(bgame)

# First: the shaders below are compiled with it.
add_subdirectory(tools)

set(SOURCES
	"src/libs.c"
	"src/bco.c"
	"src/log.c"
	"src/allocator.c"
	"src/allocator/tracked.c"
	"src/allocator/frame.c"
	"src/allocator/cute_framework.c"
	"src/entrypoint.c"
	"src/editor.c"
	"src/app.c"
	"src/steam.c"
	"src/scene.c"
	"src/shader.c"
	"src/metrics.c"
	"src/pref.c"
	"src/sound.c"
	"src/str.c"
	"src/sound/mix.c"
	"src/asset.c"
	"src/asset/sprite.c"
	"src/asset/audio.c"
	"src/asset/binary.c"
	"src/asset/translation.c"
	"src/asset/font.c"
	"src/asset/collision_shape.c"
	"src/asset/image.c"
	"src/collision.c"
	"src/ui.c"
	"src/ui/rich_text.c"
	"src/ui/sprite.c"
	"src/ui/fill.c"
	"src/ui/keycap.c"
	"src/ui/layers.c"
	"src/ui/focus.c"
	"src/ui/modal.c"
	"src/ui/presence.c"
	"src/ui/scroll.c"
	"src/ui/render.c"
	"src/ui/inspect.c"
	"src/ui/inspect_imgui.c"
	"src/ui/tween.c"
	"src/internal.c"
	"src/ui/gen/overlay_shd.h"
	"src/draw.c"
	"src/draw/gen/sprite_tiled_shd.h"
	"src/rc.c"
	"src/rc/input.c"
	"src/rc/gamepad.c"
	"src/rc/screenshot.c"
	"src/rc/ui.c"
	"src/rc/window.c"
)

if(NOT EMSCRIPTEN)
	list(APPEND SOURCES "src/rc/video.c")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	list(APPEND SOURCES "src/rc/linux.c")
endif()

compile_draw_shader(
	${CMAKE_CURRENT_SOURCE_DIR}/src/ui/overlay.glsl
	bgame_ui_overlay_shd_bytecode
	${CMAKE_CURRENT_SOURCE_DIR}/src/ui/gen/overlay_shd.h
)
compile_draw_shader(
	${CMAKE_CURRENT_SOURCE_DIR}/src/draw/sprite_tiled.glsl
	bgame_sprite_tiled_shd_bytecode
	${CMAKE_CURRENT_SOURCE_DIR}/src/draw/gen/sprite_tiled_shd.h
)

add_library(bgame STATIC "${SOURCES}")
if (TARGET bgame-inspector)
	set_source_files_properties(src/ui/inspect_imgui.c PROPERTIES COMPILE_DEFINITIONS
		"BGAME_INSPECTOR_PATH=\"$<TARGET_FILE:$<IF:$<BOOL:${RELOADABLE}>,bgame-inspector-loader,bgame-inspector>>\""
	)
endif ()
target_compile_definitions(bgame PUBLIC BGAME_RELOADABLE=$<IF:$<BOOL:${RELOADABLE}>,1,0>)
target_include_directories(bgame PUBLIC include)
set_target_properties(bgame PROPERTIES POSITION_INDEPENDENT_CODE "${RELOADABLE}")
target_link_libraries(bgame PUBLIC
	cute
	$<$<BOOL:${RELOADABLE}>:remodule>
	blibs
)
if(MSVC)
    target_compile_options(bgame PUBLIC "/experimental:c11atomics")
endif()

add_library(bgame-loader STATIC "src/loader.c")
target_compile_definitions(bgame-loader PUBLIC BGAME_RELOADABLE=$<IF:$<BOOL:${RELOADABLE}>,1,0>)
target_include_directories(bgame-loader PRIVATE include)
target_link_libraries(bgame-loader PUBLIC cute $<$<BOOL:${RELOADABLE}>:remodule> blibs)

add_library(bgame-loader-stub STATIC "src/loader_stub.c")
target_link_libraries(bgame-loader-stub PRIVATE cute)
