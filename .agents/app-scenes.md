# App setup, scenes and hot reload

## App setup

- The game's `src/main.c`: app entry (`BGAME_APP`, which also names the app: `company`, `name`
  and `title`, read back with `bgame_app_info`). The one-time setup is bgame's helpers, called
  by the app in its own order, like the scene hooks: `bgame_app_make`,
  `bgame_app_mount_assets`, `bgame_app_mount_user_dir`, `bgame_app_init_imgui` and
  `bgame_app_destroy`, each in place of the CF calls in its body. `bgame_app_mount_assets`
  takes `assets.bin` beside the executable when it exists, the zip `bgame_pack_assets` of
  `bgame.cmake` makes of the assets directory for a static build, else `./assets`. The window's
  size and flags are arguments of `bgame_app_make` because they will come from the player's
  settings. `cf_make_app` asserts when PhysFS is already up, so a settings file read before the
  window needs `cf_fs_init`, the user directory mount, the read, then `cf_fs_destroy` ahead of
  `bgame_app_make`. `bgame_app_t` is embedded in the loader's interface, so a change to it
  needs a restart, not a reload. `main.c` then pushes the `main_menu` scene and calls
  `load_assets()`. Scene `init` runs on the first `bgame_scene_update()`, so assets are loaded
  before any scene initializes. PhysFS resolves a write against the write directory by the
  virtual path as is, mount points do not apply, so a file read and written under the same path
  needs that directory mounted at the root, as `bgame_app_mount_user_dir` does: `/x` is
  `<user_dir>/x` both ways, and the game's files sit at the top of it.

## bgame scenes and hot reload

- A scene file sets `#define BGAME_SCENE_NAME name` before `#include <bgame/utils.h>`, which
  gives `SCENE { ... }`, `SCENE_VAR(type, name)`, a file-scope `scene_allocator`, and
  `SCENE_RC_COMMAND(name, ...)`, a remote control command of the scene (`rc.md`).
- `SCENE_VAR` persists across hot reload and is zeroed when the scene exits. `BGAME_VAR` persists
  and is never zeroed. A plain `static` resets on every reload.
- On reload the scene's `init` runs again with state `BGAME_SCENE_REINITIALIZING`. Guard one-time
  allocations with `bgame_current_scene_state() == BGAME_SCENE_INITIALIZING`; do unconditional
  re-registration (such as `bent_init`) outside that guard. The reload hooks and the reinit
  run on every scene in the stack, not only the one on screen (`check_reload` and
  `before_reload` top down, `after_reload` plus `init` bottom up, so the top's globals such
  as the clear color win), because a suspended scene keeps its `SCENE_VAR`s and its
  coroutines across the reload too. A reinit is an event, not a start: it preserves the
  scene's standing, running or suspended, so `suspend` and `resume` stay paired and a
  reinit rebuilds only what `cleanup` owns, never what `resume` will make. `main.c` calls
  `bgame_scene_check_reload` from the app's `check_reload`; without it no scene's veto runs.
  The app's `init` is re-run the same way and `bgame_app_state()` tells it apart:
  `BGAME_APP_INITIALIZING` once, `BGAME_APP_REINITIALIZING` after every reload. bgame sets
  it in the module around every call, so the loader reaches `init` and `cleanup` through
  the interface's wrappers, never the app struct; `main.c` guards the one-time CF setup
  with it.
- A coroutine's header includes `<bgame/bco.h>`, never `<bco.h>`: bgame's maps bco's
  hooks for a coroutine's entry point (`BCO_STATIC_INIT`, `BCO_STATIC_BIND`), which are
  applied where a coroutine is declared, to bsfn's before the first include. A unit that
  gets the plain header first and bgame's later, through `<bgame/rc.h>` for one, fails
  on the hooks' redefinition.
- A coroutine's name is a ref that bsfn binds with the module, so it is spawned by name
  from any file that sees its declaration and it is NULL until bsfn is bound. A record
  at file scope (a registration, a table) cannot hold that ref, which is no constant: it
  holds a weak ref (`bco_weak_ref_type`, `BCO_WEAK_REF_INIT`), resolved with
  `bco_weak_ref_resolve` where the coroutine is spawned or called. Only the resolved ref
  is kept in anything a reload keeps, a coroutine's variable or persisted state: a weak
  ref is an address in the module, which a reload moves.
- A scene's coroutine is spawned into bgame's group (`bgame_coros`, given in its spawn
  options) and the scene has no reload hook for it: bgame's three bco hooks veto, begin
  and end every member, and the app calls them beside the scenes' and rc's. The end is
  the app's to call, before the scenes' `after_reload` and reinit so that no scene sees
  a coroutine not yet ended, and is no `BGAME_AFTER_RELOAD` handler: those run before
  bsfn is bound, and ending a coroutine calls it through its wrapper. The group links
  through the members' own storage, so that storage is zeroed when first spawned into,
  spawned into again only once the coroutine has terminated, and terminated before it is
  freed or the pointer to it is zeroed with the scene's variables; a member left behind
  in freed memory corrupts the next reload, not the change that left it. rc's
  coroutines stay out of the group, since rc replies to each one a reload terminated.
- A suspended coroutine has no native frame, so gdb's `backtrace` never shows where one
  waits. The scripts that start gdb go through `run_gdb` (`cmd/common.sh`), which loads
  blibs's `bco-gdb.py` with `bgame_coros` as its default group: `help bco` there lists
  what prints the group's coroutines and one coroutine by its handle, which is the only
  way to rc's, since they are not in the group. Only a `bco_call` chain prints as one
  stack: a coroutine that waits on another spawned on its own storage shows as two
  entries with nothing between them, and the link is found in the waiter's variables at
  best. The script reads bco's private layout and the names its macros generate, with
  no test behind it, so a change of those in `bco.h` is made in the script too. Checked
  on optimized and unoptimized builds of gcc and clang, a core file, a remote target and
  the reloadable game under `cmd/linux/run`. Not tried: `deck/debug` against a Deck,
  another debugger than gdb.
- `BGAME_SCOPE(enter, exit)` is a one-iteration loop keyed on `__LINE__`. Two on one line collide.
  Leave one early with `continue`, which runs the exit; `break` skips it. The same holds
  for `BUI`, whose close is the loop's increment: a `break` leaves the element open.
- The allocator lives in the module, CF in the host: `libcute.so` is linked by the loader and
  outlives the game's module (`4rogues.so`), and CF's static `Map`, `Array`, and `String`
  globals free through `cf_free` at exit. So the loader's `SDL_AppQuit` installs a host-side
  allocator with a no-op free after `remodule_unload`, and what those destructors still hold
  leaks to the OS. Moving the allocator into `bgame-loader` would remove the special case.
- Scenes are named by token, never by string, from code: the game's `src/scenes.h` lists them
  with `BGAME_DECLARE_SCENE(name)` (an optional second argument is the scene's argument type,
  declared as `scene_<name>_arg_t`), and `bgame_switch_scene(name, { .x = 1 })` /
  `bgame_push_scene(name, value)` take the argument the way `bent_send` does: a brace
  initializer or a value, nothing for a scene declared without a type. bgame copies it into the
  scene stack entry, so it survives a push on top, a hot reload, and `bgame_reload_scene`, and
  `SCENE_ARG()` reads it for the scene's whole life (zero when none was given). Plain data by
  value only, like an op. The `_by_name` variants are for a name from outside the code (the F12
  switcher, the remote control commands of `rc.md`), and the caller checks it: an unknown
  name is logged and ends in the empty scene. The entry holds up to `BGAME_SCENE_ARG_MAX`
  bytes; a larger argument fails to compile.
- A scene runs at most once in the stack, since its `SCENE_VAR`s and statics are one copy
  per scene, not per entry. A switch to a scene that sits lower in the stack unwinds to
  it: every entry above it and the scene itself are cleaned up (no `resume` in between, so
  `cleanup` must work from a suspended scene) and it is initialized anew in its slot with
  the new argument, Android's `CLEAR_TOP` without `singleTop`. A push of a scene already in
  the stack is refused with an error. Returning to a lower scene with its state intact is
  a pop, never a switch. Code that starts a scene from wherever the app is asks
  `bgame_scene_in_stack(name)` first: a switch when it is, which unwinds to its slot and
  keeps what is under it, a push when it is not. Asking whether it is the current one
  is not enough once anything can be pushed over it, and remote control can.
