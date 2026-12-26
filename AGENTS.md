# bgame: notes for agents

A C23 library for a game on cute_framework (CF): the entry point and the loader that hot
reloads the game's code (remodule), scenes, assets that reload in place, a UI library, sound,
a remote control channel, the shader compiler and the build scripts of every platform. This
file records what is not obvious from reading one file at a time: what applies to every
change, then an index of the topics in `.agents/`. Nothing but this file is loaded by itself:
read a topic's file before working on the topic. Verify a claim against the code before
building on it; files change often.

## The project around it

bgame is never built alone: it has no dependency checked in and no app or test of its own. A
project has it as a submodule beside cute_framework, blibs and remodule and builds it as part
of itself, so a change here is checked by building and running a project that uses it.

- The project's top `CMakeLists.txt` includes `cmake/prelude.cmake` right after `project()`
  and before any `add_subdirectory`, since it sets the output directories and CF's options
  for every target. `bgame_add_dependencies()` then adds the three dependencies from the
  directory that holds them, adding or checking out a submodule that is missing.
  `bgame.cmake` is included after them, so its warning flags do not reach them, and adds
  bgame itself.
- `add_bgame_app(name sources)` is the app: in a reloadable build a shared library and a
  loader executable of the same name, in a static build one executable. It links bgame
  whole (`$<LINK_LIBRARY:WHOLE_ARCHIVE,bgame>`, which is why CMake 3.24 is the minimum),
  so a unit that only registers something (a remote control command, an asset type, a
  lifecycle hook) is in every app with nothing calling into it. The other side of it:
  an app cannot leave a unit out by not using it, so every unit must link in every app
  and its registrations must be harmless unused.
- The scripts in `cmd/<platform>/` are run from the project's root, which holds `bgame.env`
  (`cmd/common.sh` lists its variables). A project usually links its own `cmd` to this one.
  They configure under the project's `.build/<platform>/` and every target lands in its
  `bin/<platform>/<type>-<reloadable|static>`.

## Build and run

From the root of a project that uses bgame:

```
./cmd/linux/build     # Ninja, RelWithDebInfo, reloadable by default
./cmd/linux/watch     # rebuild on change for hot reload
./cmd/linux/run       # launch under gdb
./cmd/linux/test      # the project's test binary, when bgame.env names one
```

`BUILD_TYPE` and `RELOADABLE` in the environment choose the configuration. Before the first
build or run of a session read `.agents/build.md`: a watcher may already be building, which
a build script waits for.

## Layout

- `include/bgame` is the public API, `include/bgame/ui` the UI's contents and addons.
  `include/glsl` holds includes for a project's shaders and is always on their search path.
- `src` has a unit per subsystem and a directory of the same name for the rest of it. A
  declaration that is not public goes in `src/<subsystem>/internal.h`, never in
  `src/internal.h`, which is for the low-level internals only (the lifecycle hooks, the init
  entry points). Platform code is a file per platform in the subsystem's directory, behind
  that header (`src/rc`).
- `src/libs.c` holds the one implementation of the single-header libraries bgame uses (blibs:
  bfmt, bhash, bco, bent and others), so a project implements only the ones bgame does not.
- The loader is the host and the game is the module. `src/loader.c` is the host's side
  (`bgame-loader`); the rest is linked into the module, which a reloadable build unloads and
  loads again, while CF stays in the host. What lives on which side decides what survives a
  reload (`.agents/app-scenes.md`).
- A build generates nothing into the source tree: the header of a compiled shader is in the
  build directory, per target (`.agents/build.md`).
- `tools` is `bgame-shaderc` and `bgame-inspector`, `emscripten` the web page's shell, `snippets` code to copy into
  a project.

## The notes and the game

Paths in the notes are relative to this repository. bgame is developed together with a game,
4rogues, which has it at `deps/bgame`, and the notes take their evidence from there: "the
game", its scenes (the dungeon, the main menu, the scratch scene), its composites (the
dialog, the radial) and a path called the game's (`src/main.c`, `src/scenes.h`) are that
project's. They show a rule at work and how it was checked; none of it is part of bgame.

## Topics

- `.agents/build.md`: the first build or run of a session: the watcher and ninja, the game on
  the sandbox's display or in a headless compositor, input from a session. Also CI, the static,
  steamrt, appimage, web and msvc builds, where SDL and OpenSSL come from, generated shader
  headers, the subsystem and the console of a Windows app, a Steam Deck: pairing,
  finding one on the network, uploading, running and debugging a build on it, hot reload
  on it.
- `.agents/app-scenes.md`: the app's setup in `main.c` (window, asset and user directory mounts,
  PhysFS write paths); writing a scene: `SCENE_VAR`, what `init` guards on a reinit, the reload
  hooks, scene arguments, a switch against a push; a scene's coroutines, bgame's group of
  them and where one waits, seen from gdb; anything that must survive a hot reload.
- `.agents/text-i18n.md`: any text shown to the player: `bgame_print` and friends,
  `bgame_ui_text`, rich text and text styles, the text theme, translations and
  `cmd/linux/extract`, a keyboard key drawn as a keycap.
- `.agents/ui.md`: declaring UI: the tree of a frame and its read-backs one frame behind, ids
  and keys, an element's state and its read-back by id, sizing (`BUI_FLEX` and its presets), the
  layout passes, floating elements,
  several contents on one element (`bgame_ui_layers`), the pointer under dear imgui.
- `.agents/ui-transitions-focus.md`: transitions and poses (enter, exit, move), opacity,
  tweens, presence, modals, focus and action routing, what a leaving subtree does with input.
- `.agents/ui-scroll.md`: a list that scrolls (`BUI_SCROLL`): its items and range, stepping by
  the focus, the wheel, what attaches to an item that slides.
- `.agents/ui-composites-inspector.md`: writing a composite (the `_at` pair, owners, outlets),
  declaration locations, the inspector, the remote inspector (`bgame-inspector`), picking and
  `BGAME_EDITOR`, reporting a mistake in a declaration (`bgame_ui_report`).
- `.agents/sound.md`: defining and posting sounds and buses, falloff and pan, voices and the
  listener, what a reload keeps, recording what a game plays in a session.
- `.agents/prefs.md`: declaring a preference (`BGAME_PREF_SECTION` and its groups), reading
  and changing one (an edit, a commit or a discard), what the file holds and keeps, opening
  and flushing it, what a reload does to a section.
- `.agents/steam.md`: what an app learns of Steam without Steamworks (`bgame/steam.h`): a
  Steam Deck, a controller whose face buttons Steam sends reversed, what a face button of
  an input means under it.
- `.agents/shaders.md`: writing or including GLSL: `bgame-shaderc`, the shared varying and
  uniform declarations, a shader for CF's built-in 3D shapes, the shader language server,
  `glslangValidator`.
- `.agents/rc.md`: the remote control channel (`--rc`): the protocol, commands and adding
  one a check needs, a command of one scene, changing the scene and waiting for one, events and
  the log sent as one, injected keys, text and mouse, what of dear imgui it reaches, virtual
  gamepads, the screenshot, the video recording, the window's size, the dump of the UI tree,
  the waits on a UI element and the click on one, a coroutine command across a reload, the
  count of reloads and the wait for one after an edit, quitting the app, the transport.

## Keeping the notes

- A note goes into the file of its topic. A rule of bgame's API or build goes here; how one
  game uses it goes into that game's notes.
- A note keeps what the code cannot say: a rule to follow, the reason for it, what was tried
  and rejected, a caution, what is not covered. It has no date (`git blame` has it), no
  place of a symbol and no list of commands (clangd and remote control's `help` answer
  those), nothing the code states outright (a constant, a size, a timeout, the steps of a
  mechanism), and no account of each thing a check ran: one sentence on the kind of check
  and the list of what was not tried are enough. A measurement stays when it is the reason
  for a decision. Where a reader will need such a detail, the note names the function that
  holds it instead of repeating it, or the file for GLSL, which clangd does not index.
- This file gets a line when a file is added or what it covers changes, never a fact. A line
  says when to read the file, since that is all an agent sees of it.
