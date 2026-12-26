# Shaders

## Compiling

- Shaders compile with `bgame-shaderc` (`tools/shaderc.c`, a C port of the cute-shaderc front
  end) through `target_*_shader(<target> INPUT <file> VAR_NAME <name> INCLUDE_DIRS <dir>)`
  in the game's `src/CMakeLists.txt`, called in the directory that creates the target,
  since CMake ties a custom command's output to targets of the same directory.
  It writes a depfile covering every include, transitively, so includes are never listed by
  hand. The header is the target's, in the build directory, and a unit of the target
  includes it as `<bgame/gen/...>`: by default the input's path from the directory of the
  call with `.h` after it, `HEADER` for another (`build.md` has why it is not in the
  source tree).
  `include/glsl` is always on the search path and `BGAME_SHADER_STAGE` is always defined,
  as a plain number so it is right even without the header (`include/glsl/bgame.glsl` has the
  number of each stage): `#include "bgame.glsl"` for the names and `Varying(X)`, an `out` in a
  vertex shader and an `in` in a fragment shader. The game's `src/glsl/varyings.glsl` declares
  the interface of `default.vert.glsl` once with it; the vertex shader and every fragment
  shader paired with it include that file, so a new varying is added there and nowhere else.
  `src/glsl/uniforms.glsl` is likewise the one uniform block declaration for both stages.
  `bgame.glsl` also gives `CF_SAMPLER_SET` and `CF_UNIFORM_SET`, the descriptor sets SDL_GPU
  fixes per stage (the file has each stage's numbers and what else shares a set), so a shared
  declaration never spells a set number. CF fills each stage's block by member name at that
  stage's own offsets, zero-filling the rest, so the layouts may differ: `u_view_projection`
  sits behind a vertex-stage `#if` because CF sets it for the vertex stage only and refuses to
  let anyone else set it. Name project includes `.glsl` for syntax highlighting. Editor and
  checker setup is under "GLSL tooling" below.
- A shader for CF's built-in 3D shapes (`cf_make_draw3d_shape_shader`) is compiled with
  `target_shape_shader` and loaded with `bgame_load_shape_shader`. Its header holds the
  snippet's source with the includes resolved and the macros expanded, not bytecode: CF
  stitches the snippet between its own stroke and solid pipelines, whose text is private to
  `cute_draw3d.cpp`, and compiles both when the shader is made, which every build of CF can
  do. So the tool cannot produce what CF would run. It compiles the snippet against a
  stand-in of the contract instead (`shape_check_fs` in `tools/shaderc.c`, the
  `ShapeParams` of CF's header written again), so that a mistake fails the build with the
  snippet's line and not at load, where CF logs it and the shape is drawn by the built-in
  shader with nothing else to show for it. The stand-in follows CF's struct by hand. The
  preprocessor's line markers are taken out of the text (`strip_line_markers`): CF's
  compiler refuses them in a source it is given. The snippet declares its uniform block as
  a draw shader does, `shd_uniforms` at binding 1 of `CF_UNIFORM_SET`, and
  `BGAME_SHADER_STAGE` is `BGAME_SHADER_STAGE_SHAPE` in it. Checked in the game on Linux:
  the snippet fogging a disc, a changed snippet remade by a hot reload, and three broken
  snippets refused by the tool. `glslangValidator` refuses the snippet on its own for the
  unknown `ShapeParams`, as it does a draw shader's for `ShaderParams`.

## GLSL tooling

Shaders are checked in the editor by `shader-language-server` (crate `shader_language_server`,
library `shader-sense`, glslang underneath), with its support files generated under the
project's `.build/glsl`.

- In an agent sandbox the server is always `~/.cargo/bin/shader-language-server`. It is not on
  PATH, so call it by that path. The sandbox has its own filesystem apart from the project
  directory and that binary: anything else an agent writes under `~` (a clone, a build) is
  invisible to the user, so hand work over inside the project.
- Launch: `shader-language-server --stdio --glsl --config-file <project>/.build/glsl/config.json`.
  Every path in it is absolute, so `--cwd` does not matter. One missing include folder makes
  the server reject the whole config and run on defaults, so `.build/glsl/builtins` must
  exist: build once.
- `.build/glsl` is the one directory of editor support for shaders, written by `bgame.cmake`
  and shared by all build configurations; `BGAME_GLSL_DIR` moves it. The default is spelled
  with `CMAKE_SOURCE_DIR`: bgame's prelude points `CMAKE_BINARY_DIR` at the source tree.
- `.build/glsl/config.json` is the `compile_commands.json` of shaders: written on every
  configure from `cmake/glsl.json.in`. Its include list is the build's own, in the build's
  order (`bgame_write_glsl_config` in `bgame.cmake` has it). So a new shader include directory
  goes in the project's CMake files (the game's `src/CMakeLists.txt`) and nowhere else;
  anything that is not project specific (stage defines, target, preamble) is edited in the
  template. The server has no usable layering of its own: a second `--config-file` replaces
  the first, and `configOverride` appends includes and `stageDefine` but resolves paths
  against the cwd and ignores `preamble` and `version`.
- `.build/glsl/builtins` holds CF's builtin includes (`smooth_uv.shd`, ...), which otherwise
  only exist inside `bgame-shaderc`. Every build dumps them there.
- `include/glsl/preamble.glsl` is for tools only; shaders never include it and the build does
  not use it. The server pastes it in front of every file, which is how shaders without
  `#version` or `#extension` lines get `GL_GOOGLE_include_directive`. For `glslangValidator`
  pass the `#extension` line itself as `-P'<text>'`: there the directive must come first, and
  glslang ignores it after a comment or a blank line.
- Stage: glslang needs one. The server takes it from a dot-separated part of the file name
  (`pick.frag.glsl`, `default.vert.glsl`), else fragment, which is what every header opened on
  its own gets. `stageDefine` in the config then supplies `BGAME_SHADER_STAGE`, which the
  real build passes with `-D`. So a header's vertex-only `#if` block shows the hint "Code
  disabled by currently used macros" when the header is opened alone: expected, not an error.
  Keep shared headers self-contained and stage-neutral outside such guards; they are only
  checked through a real includer while that includer is open too.
- Upstream v1.6.2 has three bugs that matter here, fixed by three commits on the
  `fix-glsl-preamble-and-stage-define` branch of the upstream clone in the game's
  `shader-sense/` (ignored by git, based on upstream `main`): a preamble file ending with a
  newline is dropped; `stageDefine` only follows a client-sent variant and never the file name,
  so `BGAME_SHADER_STAGE` stays undefined and reads as the vertex stage everywhere; goto
  definition always answers `LocationLink[]` (`targetUri`, no `uri`) even to a client that
  never declared `textDocument.definition.linkSupport`, so vim cannot jump. Install with `cargo
  install --path shader-sense/shader-language-server --locked`; the version string stays 1.6.2,
  so tell a build apart by behaviour: `pick.frag.glsl` reports no errors with the first two
  fixes (two without), and a goto reply has `uri` with the third. The installed build has all
  three. `preamble.glsl` has no final newline because of the first bug; with the fix either
  form works.
- Quick check without the server, per file, from the project's root (`<bgame>` is where bgame
  is checked out, `src/glsl` the project's shader directory):
  `glslangValidator -V --glsl-version 450 -Isrc/glsl -I<bgame>/include/glsl -I.build/glsl/builtins -DBGAME_SHADER_STAGE=<n> -P'#extension GL_GOOGLE_include_directive : require' -o /dev/null <file>`.
  It reads the stage from the `.vert.glsl` / `.frag.glsl` suffix and is stricter than CF's
  compiler (it rejects a local that redeclares a parameter, for one).
- Driving the server from a script needs a small LSP client. It publishes diagnostics for a
  file more than once (the file on its own, then again as part of each open includer), so
  wait and keep the last; two same-named includes on the path resolve in no fixed order; look
  for leftover servers by process name (`ps -eo comm`), since matching on the command line
  also matches the shell that is looking.
- In `shader-sense/`, run `cargo test` in a sandbox clone, not in the project: `target/` grows
  past 2 GB. Known failures that are not regressions: the `hlsl_*` validator tests (no
  `libdxcompiler.so`), `test_engine_config` (asserts a Windows path), and
  `test_communication_tcp_listen`, which connects without waiting for the server, fails at
  random, and then leaves a server holding the port so the next run hangs.
