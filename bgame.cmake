option(RELOADABLE "Is the program reloadable" ON)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_EXTENSIONS OFF)

if (MSVC)
	add_compile_options(/W3 /WX)
	add_compile_options(/wd4200) # Flexible array member is a standard feature since C99
	add_compile_options(/wd4324) # _Alignof is intentional
	add_compile_options(/wd4100) # Unreferenced parameter
	add_compile_options(/wd4459) # Hiding global definition
	add_compile_options(/wd4116) # Unnamed struct in a for-init (BHASH_FOREACH)
	add_compile_options(/experimental:c11atomics)  # Atomics
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
	add_compile_options(
		-Wall -Wextra -pedantic -Werror
		-Wno-unused-parameter
		-Wno-unused-variable
		-Wno-unused-function
		-Wno-overlength-strings
		-Wno-missing-field-initializers
		-Wno-dollar-in-identifier-extension
		-Wno-error=c23-extensions
	)
endif()

function (add_bgame_app NAME SOURCES)
	cmake_parse_arguments(PARSE_ARGV 2 ARG "NO_INSTALL" "" "")

	if (RELOADABLE)
		add_library(${NAME} SHARED ${SOURCES})
		set_target_properties(${NAME} PROPERTIES C_VISIBILITY_PRESET hidden)
		target_link_libraries(${NAME} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,bgame>")
		if (NOT MSVC)
			target_link_options(${NAME} PRIVATE
				-Wl,--exclude-libs,ALL
				-Wl,--no-undefined
			)
		endif ()
		set_target_properties(${NAME} PROPERTIES
			OUTPUT_NAME "${NAME}"
			PREFIX ""
		)

		add_executable(${NAME}-loader "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/loader_stub.c")
		target_link_libraries(${NAME}-loader PRIVATE bgame-loader)
		set_target_properties(${NAME}-loader PROPERTIES
			OUTPUT_NAME "${NAME}"
			PREFIX ""
			WIN32_EXECUTABLE ON
		)
	else ()
		add_executable(${NAME} ${SOURCES})
		set_target_properties(${NAME} PROPERTIES WIN32_EXECUTABLE ON)
		target_link_libraries(${NAME} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,bgame>" bgame-loader-stub bgame-loader)
		if (NOT ARG_NO_INSTALL)
			install(TARGETS ${NAME} RUNTIME DESTINATION bin COMPONENT bgame-app)
		endif ()
	endif ()

	if (TARGET bgame-inspector AND NOT NAME STREQUAL "bgame-inspector")
		add_dependencies(${NAME} bgame-inspector)
		if (TARGET bgame-inspector-loader)
			add_dependencies(${NAME} bgame-inspector-loader)
		endif ()
	endif ()

	if (EMSCRIPTEN)
		set_target_properties(${NAME} PROPERTIES OUTPUT_NAME "${NAME}" SUFFIX ".html")
		target_compile_options(${NAME} PRIVATE
			-fno-rtti
			-fno-exceptions
			-gsplit-dwarf
		)
		target_link_options(${NAME} PRIVATE
			-sASYNCIFY=1
			-sALLOW_MEMORY_GROWTH=1
			-gseparate-dwarf
		)
	endif ()
endfunction ()

# Packs DIR into the zip OUTPUT for a static build
function (bgame_pack_assets OUTPUT DIR)
	if (RELOADABLE)
		return ()
	endif ()
	cmake_path(ABSOLUTE_PATH DIR BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
	cmake_path(GET OUTPUT FILENAME NAME)
	# The list file changes only with the set of files, so a removed file repacks too
	file(GLOB_RECURSE FILES RELATIVE "${DIR}" CONFIGURE_DEPENDS "${DIR}/*")
	list(SORT FILES)
	set(LIST_FILE "${CMAKE_CURRENT_BINARY_DIR}/pack-${NAME}.txt")
	list(JOIN FILES "\n" LIST_CONTENT)
	file(CONFIGURE OUTPUT "${LIST_FILE}" CONTENT "${LIST_CONTENT}\n" @ONLY)
	list(TRANSFORM FILES PREPEND "${DIR}/")

	add_custom_command(
		OUTPUT "${OUTPUT}"
		COMMAND ${CMAKE_COMMAND} -E tar cf "${OUTPUT}" --format=zip "--files-from=${LIST_FILE}"
		WORKING_DIRECTORY "${DIR}"
		DEPENDS ${FILES} "${LIST_FILE}"
		COMMENT "Packing ${DIR} into ${NAME}"
		VERBATIM
	)
	add_custom_target(pack-${NAME} ALL DEPENDS "${OUTPUT}")
	install(FILES "${OUTPUT}" DESTINATION bin COMPONENT bgame-app)
endfunction ()

# Compiles with bgame-shaderc (tools/shaderc.c) into a C header.
#
# BGAME_SHADER_STAGE is always defined, as a plain number so it means the same with or without
# any header. include/glsl is always on the search path: `#include "bgame.glsl"` for the
# BGAME_SHADER_STAGE_* names of those numbers, along with Varying().
#
# INCLUDE_DIRS: search path for `#include "file"`, ahead of bgame's and CF's builtin includes.
# DEFINES: more preprocessor macros.
# DEPENDS: only for an include that is itself generated. Everything a shader includes,
# transitively, is tracked through the depfile the compiler writes.
function (bgame_target_shader TARGET TYPE)
	cmake_parse_arguments(PARSE_ARGV 2 ARG "" "INPUT;VAR_NAME;HEADER" "INCLUDE_DIRS;DEFINES;DEPENDS")
	if (
		NOT DEFINED ARG_INPUT
		OR NOT DEFINED ARG_VAR_NAME
		OR DEFINED ARG_UNPARSED_ARGUMENTS
		OR DEFINED ARG_KEYWORDS_MISSING_VALUES
	)
		message(FATAL_ERROR "target_${TYPE}_shader(${TARGET} ...) takes INPUT <file> VAR_NAME <name> [HEADER <path>] [INCLUDE_DIRS <dir>...] [DEFINES <name>[=<value>]...] [DEPENDS <file>...]")
	endif ()

	cmake_path(ABSOLUTE_PATH ARG_INPUT BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE INPUT)
	if (NOT DEFINED ARG_HEADER)
		cmake_path(RELATIVE_PATH INPUT BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE ARG_HEADER)
		string(APPEND ARG_HEADER ".h")
	endif ()
	set(INCLUDE_ROOT "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.include")
	set(HEADER "${INCLUDE_ROOT}/bgame/gen/${ARG_HEADER}")
	cmake_path(GET HEADER PARENT_PATH HEADER_DIR)

	set(INCLUDE_FLAGS "")
	foreach (DIR IN LISTS ARG_INCLUDE_DIRS)
		list(APPEND INCLUDE_FLAGS "-I${DIR}")
		# For the editor config, see bgame_write_glsl_config.
		cmake_path(ABSOLUTE_PATH DIR BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
		set_property(GLOBAL APPEND PROPERTY BGAME_SHADER_INCLUDE_DIRS "${DIR}")
	endforeach ()
	list(APPEND INCLUDE_FLAGS "-I${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include/glsl")

	# Keep in sync with BGAME_SHADER_STAGE_* in include/glsl/bgame.glsl and the stageDefine
	# block of cmake/glsl.json.in.
	if (TYPE STREQUAL "vertex")
		set(STAGE 0)
	elseif (TYPE STREQUAL "fragment")
		set(STAGE 1)
	elseif (TYPE STREQUAL "compute")
		set(STAGE 2)
	elseif (TYPE STREQUAL "draw")
		set(STAGE 3)
	elseif (TYPE STREQUAL "shape")
		set(STAGE 4)
	else ()
		message(FATAL_ERROR "Unknown shader type: ${TYPE}")
	endif ()
	set(DEFINE_FLAGS "-DBGAME_SHADER_STAGE=${STAGE}")
	foreach (DEFINE IN LISTS ARG_DEFINES)
		list(APPEND DEFINE_FLAGS "-D${DEFINE}")
	endforeach ()

	set(DEPFILE "${HEADER}.d")

	add_custom_command(
		OUTPUT "${HEADER}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${HEADER_DIR}"
		COMMAND bgame-shaderc
			--type=${TYPE}
			--varname=${ARG_VAR_NAME}
			--header=${HEADER}
			--depfile=${DEPFILE}
			${INCLUDE_FLAGS}
			${DEFINE_FLAGS}
			${INPUT}
		DEPENDS ${INPUT} ${ARG_DEPENDS} bgame-shaderc
		DEPFILE ${DEPFILE}
	)
	target_sources(${TARGET} PRIVATE
		FILE_SET bgame_gen TYPE HEADERS
		BASE_DIRS "${INCLUDE_ROOT}"
		FILES "${HEADER}"
	)
endfunction ()

function (target_draw_shader TARGET)
	bgame_target_shader(${TARGET} draw ${ARGN})
endfunction ()

function (target_vertex_shader TARGET)
	bgame_target_shader(${TARGET} vertex ${ARGN})
endfunction ()

function (target_fragment_shader TARGET)
	bgame_target_shader(${TARGET} fragment ${ARGN})
endfunction ()

function (target_shape_shader TARGET)
	bgame_target_shader(${TARGET} shape ${ARGN})
endfunction ()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR})

# Editor support for shaders lives in one directory, for a language server or glslangValidator:
#   builtins/    CF's builtin shader includes, dumped by every build
#   config.json  the shader-language-server config, written by every configure
#
# Empty means .build/glsl under the project root, next to the build directories the cmd
# scripts create: one path for the editor whatever the platform or build type. Every
# configuration writes the same content there.
set(BGAME_GLSL_DIR "" CACHE PATH
	"Where editor support for shaders is written (builtins/, config.json). Empty: .build/glsl under the project root")
if (BGAME_GLSL_DIR)
	set(BGAME_GLSL_OUT "${BGAME_GLSL_DIR}")
else ()
	# Spelled with CMAKE_SOURCE_DIR: prelude.cmake points CMAKE_BINARY_DIR at the source tree.
	set(BGAME_GLSL_OUT "${CMAKE_SOURCE_DIR}/.build/glsl")
endif ()
# A property as well: the deferred bgame_write_glsl_config runs in the top directory's scope,
# which is not this one when a subdirectory includes this file.
set_property(GLOBAL PROPERTY BGAME_GLSL_OUT "${BGAME_GLSL_OUT}")

# CF's builtin shader includes (smooth_uv.shd and friends) only exist inside bgame-shaderc.
# Editor tooling resolves #include on disk, so every build keeps a copy. The tool only
# rewrites a file whose content changed.
#
# The stamp is the output rather than the files: their mtime only moves when CF changes them,
# so a Makefile generator would find them older than a rebuilt tool on every build. It stays
# in this configuration's build directory while the files are shared, or one configuration's
# dump would mark it done for all the others. The tool is the only dependency since the
# builtins are compiled into it.
set(BGAME_GLSL_BUILTINS_STAMP "${CMAKE_CURRENT_BINARY_DIR}/glsl-builtins.stamp")
add_custom_command(
	OUTPUT "${BGAME_GLSL_BUILTINS_STAMP}"
	COMMAND ${CMAKE_COMMAND} -E make_directory "${BGAME_GLSL_OUT}/builtins"
	COMMAND bgame-shaderc --dump-builtins "${BGAME_GLSL_OUT}/builtins"
	COMMAND ${CMAKE_COMMAND} -E touch "${BGAME_GLSL_BUILTINS_STAMP}"
	DEPENDS bgame-shaderc
	COMMENT "Dumping CF's builtin shader includes to ${BGAME_GLSL_OUT}/builtins"
)
add_custom_target(bgame-shader-builtins ALL
	DEPENDS "${BGAME_GLSL_BUILTINS_STAMP}"
)

# config.json is the compile_commands.json of shaders: written from cmake/glsl.json.in,
# launch the server with `--config-file` on it. The include path is what the build uses, in
# the same order: every INCLUDE_DIRS given to target_<type>_shader, then include/glsl, then
# the builtins dumped above. All paths are absolute, so the server's `--cwd` does not matter.
# One missing include directory makes the server reject the whole config, and the builtins
# only exist after a build.
function (bgame_write_glsl_config)
	get_property(INCLUDE_DIRS GLOBAL PROPERTY BGAME_SHADER_INCLUDE_DIRS)
	get_property(OUT_DIR GLOBAL PROPERTY BGAME_GLSL_OUT)

	list(APPEND INCLUDE_DIRS
		"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include/glsl"
		"${OUT_DIR}/builtins"
	)
	list(REMOVE_DUPLICATES INCLUDE_DIRS)
	list(TRANSFORM INCLUDE_DIRS PREPEND "\t\t\"")
	list(TRANSFORM INCLUDE_DIRS APPEND "\"")
	list(JOIN INCLUDE_DIRS ",\n" BGAME_GLSL_CONFIG_INCLUDES)
	set(BGAME_GLSL_CONFIG_PREAMBLE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include/glsl/preamble.glsl")

	configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/cmake/glsl.json.in" "${OUT_DIR}/config.json" @ONLY)
endfunction ()
# Deferred to the end of the configure, once every shader has been declared.
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL bgame_write_glsl_config)

if (EMSCRIPTEN)
	add_custom_target(copy-emscripten-shell
		COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_CURRENT_LIST_DIR}/emscripten ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/emscripten
	)
	add_library(bgame-emscripten-shell INTERFACE)
	add_dependencies(bgame-emscripten-shell copy-emscripten-shell)
	target_link_options(bgame-emscripten-shell INTERFACE
		--shell-file "${CMAKE_CURRENT_LIST_DIR}/emscripten/shell.html"
		-lidbfs.js
		-sEXPORTED_RUNTIME_METHODS=FS,IDBFS,ENV,addRunDependency,removeRunDependency
	)
elseif (LINUX)
	get_target_property(S2N_OPTS s2n COMPILE_OPTIONS)
	list(REMOVE_ITEM S2N_OPTS "-std=gnu99")
	set_target_properties(s2n PROPERTIES COMPILE_OPTIONS "${S2N_OPTS}")
endif ()
