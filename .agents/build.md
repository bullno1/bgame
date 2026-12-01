# Build and run

## Running the game in a session, and the watcher

A background agent session has a display: the sandbox runs a nested weston of its own, named by
the `WAYLAND_DISPLAY` of the session's environment (`wayland-0`), with the GPU behind it and no
X. A test game goes there by default, by the user's word on 2026-12-01: the loader with
`SDL_VIDEODRIVER=wayland` from the project root, nothing to start before it, and only the game
to stop, by the process id recorded at its start. The window is the game's own size (800 by
600), takes the keyboard focus when it opens (a bare SDL window did that day), and the user can
watch it. That weston is not among the sandbox's processes, so no session can stop it, and every
session's game is a window on the one display. A game left alone on it for eight minutes was
still running, where a headless weston stops one after five; whether the user's own input kept
it awake is not known. Until that day these notes sent every game into a headless compositor of
the session's own, which is now the fallback, for a picture with dear imgui in it or a window of
a chosen size: `weston --backend=headless --renderer=gl --socket=<name> --debug --idle-time=0
--width=<w> --height=<h>`, then the loader with `WAYLAND_DISPLAY=<name>` as well. Three things
differ in it. Without `--idle-time=0` it goes idle 300 seconds after its start, having no input
device to keep it awake, and stops repainting; the game then blocks for good in its present (the
main thread in `cf_sdlgpu_blit_canvas`, waiting on the compositor) and answers nothing, seen
twice on 2026-12-01 and again after 20 seconds with `--idle-time=20`. A window in it never has
the keyboard focus, and SDL then drops what a joystick device reports (`rc.md` has what that
means for a gamepad). And it is the session's to name and to stop: a socket name of its own, and
its process id recorded like the game's. A picture of the game is asked of the game over the
remote control channel (`rc.md`); only what dear imgui draws needs `weston-screenshooter` under
the same `WAYLAND_DISPLAY`, which the sandbox's display refuses ("Output capture error:
unauthorized") and a headless weston started with `--debug` allows (it comes out flipped
vertically). Nothing can inject input from outside on either (no uinput, no Xwayland for
`xdotool`), so a press, a click or a gamepad is sent over the remote control channel (`rc.md`:
start the game with `--rc=<path>` and ask it for `help`), which pushes synthetic SDL events from
inside the process. What it has no command for is a reason to add the command (`rc.md`), by the
user's word on 2026-12-01, and not to hook the game for one check: typed text was a temporary
hook behind an environment variable until `text_input` was added that day. The loader's output is block buffered when it goes to a file, so run it under
`stdbuf -oL` to read the log while it runs. Stop by process id and never by name: sessions share one sandbox, so `pkill -x weston`, `pkill
-x` of the game or a compositor "already running" may be another session's (found on
2026-11-29, with two at work), and `pkill -f` on a command line also kills the shell that
runs it. UI logic alone can
be driven without a window by linking the composite's sources against `libbgame.a` and
`libcute.so` from the `bin` directory with a stub `ui_frame`, as long as nothing measures text.
The same link drives bgame's own UI core (`bgame_allocator_init`, then
`bgame_frame_allocator_next_frame` before each `bgame_ui_begin` with an explicit frame): it
also needs the installed `libSDL3`, a bgame source compiled by hand goes ahead of the archive
to stand in for its unit, and that compile needs the build's `-DNDEBUG`, or bsfn asserts that
the module was never bound. The transition glide was checked that way, with a floating element
retargeted in each phase. They are also sandboxed and cannot see the user's processes: if
`./cmd/linux/watch` is running, it builds on every write under the project's `src` or `deps`,
including the headers a build generates into its `src/gen`. Every build script of a Unix
platform (linux, web, steamrt, appimage, msvc-wine) takes a lock on its build directory since
2026-12-01: `lock_build_dir` of `cmd/common.sh`, a `flock` on `.lock` inside the directory,
held from before the configure until the script ends. So a session runs a build whenever it
wants one: behind the watcher's it says that it waits, then finds its work done or does it.
The lock is the kernel's on the file, which the sandbox shares with the host: with it held
from a session for six seconds, the watcher's Linux build of a touched source started 5.6 s
after the touch instead of 0.4 s. It is taken on the host, around the container for steamrt
and appimage, and inside the image when the script already runs there (CI), where both
images have `flock`. The descriptor, 9, the highest dash takes, is closed for every command
the script runs (`9>&-`, on a call of `steamsdk` or `appimagesdk` too), so nothing a build
starts can keep the lock past the script, and a command added to a build script needs the
same. For that reason the last command is never run with `exec`: the redirection would
close the script's own descriptor and let the lock go. msvc-wine's `configure` is a script
of its own and takes the lock when run by hand; `build` calls it with
`BGAME_LOCKED_BUILD_DIR` naming the directory it already holds, which makes the function
return, since a second `flock` on the file would wait on the first for good. Checked that
day with stub tools in a copy of the scripts, under bash and under dash in the appimage
image: each script alone, two at once taking twice the time of one, the descriptor closed
in every tool, the nested configure, a configure by hand waiting behind a build. Not run
for real with the lock: any build but the Linux one. What it guards against: two ninja processes in one build
directory fail CMake's `try_compile` (the s2n probes) and can wedge `.ninja_deps` ("premature
end of file; recovering" on every run, everything rebuilt every time; repair with `ninja -t
recompact`), and the same race can leave an object recorded with no dependencies, which then
never rebuilds when a header changes: `ninja -t deps | grep "#deps 0,"` finds them, touching
their sources fixes them. Not covered: `cmd/win/build.bat`, a `cmake` or `ninja` run by hand in the directory, and
builds in two directories at once, which share the generated shader headers. A build after an edit is
still the watcher's when one runs, and waiting for it is a wait for the reload
(`wait_reload` in `rc.md`) or for the module's time to pass the source's, not a second
build. Whether one is running is asked with a write, not by watching the log for a while:
the watcher listens for a file closed after writing under the watched directories, sees a
session's writes (an edit by the session's file tool writes a temporary file beside the
target and renames it, which is such a close), drains for 0.3 s and builds, so after an edit
or a `touch` of a watched source the log moves within a second or there is no watcher.
Measured on 2026-12-01: 0.40 s after a `touch`, and after each of six edits the module was
rebuilt before the session's next command. The session's first edit that day was built only
20 s after it, for a reason not found (a watcher started in between builds once at its
start), and sixteen seconds of watching the log had by then concluded that none was running.
In the game F12 opens the debug
overlay with a scene switcher, a Reload button, and `cf_draw3d_stats` under "Render stats".

## CI and platform builds

The game's CI (`.github/workflows/build.yml` in its repository) builds the static
RelWithDebInfo configuration on four platforms through the same scripts: `cmd/steamrt/build`
inside the Steam Runtime SDK image (`sdk.sh` runs the tools directly there),
`cmd/appimage/build` on a plain runner, which builds the Debian image with the runner's podman
(a locally built image cannot be a job's `container:`) and keeps it between runs as a `podman
save` archive in a cache keyed on the Containerfile's hash, loaded before the build so `sdk.sh`
finds its tag; a cached image is never refreshed, so Debian's updates only arrive with an edit
of the file or a deleted cache entry (the upload of the AppImage as an artifact is commented
out), `cmd/web/build` with emsdk pinned to the local version, and `cmd/win/build.bat` on a
Visual Studio 2026 runner (through the submodule's path, `deps/bgame/cmd/win/build.bat`,
because Git for Windows checks the game's `cmd` symlink out as a text file). The web and
appimage jobs fetch LFS, since the page preloads `assets/` and the AppImage carries them; the
others pack pointer files, which a build never reads. The steamrt and appimage jobs also run
the tests (`cmd/steamrt/test`, `cmd/appimage/test`); the other two only build them. The
appimage job's ccache is `~/.cache/ccache` on the runner, the directory `sdk.sh` mounts into
the container. A non-reloadable build defines `BSFN_NO_RELOAD` through `<bgame/reloadable.h>`,
so include that, never `<bsfn.h>` directly: the latter is a hard error on every target but
x86_64 unix. To check the Windows build locally use `cmd/msvc-wine/build`. Where SDL3 comes
from is `BGAME_SYSTEM_SDL` in `prelude.cmake`, and its default `AUTO` follows the build: a
reloadable build links the installed SDL3 when there is one (a development build), a static one
fetches and builds CF's pinned SDL3 and links it in, so a release never depends on the host's,
a steamrt build (`PLATFORM_NAME`) always takes the SDK's, and a cross build never looks at the
host's. CF then picks the static library of an installed SDL3 for a static build when the
package has one, which the SDK's does, so the static steamrt binary has the SDK's SDL3 linked
in, not `libSDL3.so.0` from the runtime. s2n 1.6.3 does not compile against OpenSSL 4, so on
Linux the prelude points it at the `openssl-3` compat package (`/usr/include/openssl-3`,
`/usr/lib/openssl-3`) when that is installed; the SDK has OpenSSL 3 and no such directory. s2n
always links the shared libcrypto: CF forces `S2N_USE_CRYPTO_SHARED_LIBS` on in its own
`CMakeLists.txt`, since a distribution's `libcrypto.a` needs zlib and zstd that nothing links,
so a build that wants the static one has to change it there. A static Linux build directory
also caches the fetched SDL's configure probes, which a host glibc update can make stale (an
SDL source then fails on a function the header no longer declares): `cmake -U<HAVE_...> <build
dir>` runs the probe again. Known msvc-wine quirk: with CF's `tools` directory on the include
path, MSVC under Wine answers `__has_include(<endian.h>)` with yes and then fails to open it in
`yyjson.c`; native MSVC does not. To get past it locally, force-include a header that defines
`yyjson_has_include(x)` as 0 (`-DCMAKE_C_FLAGS=/FI<file>`).

## AppImage

`cmd/appimage/build` makes the Linux release that is not for Steam: a static build inside
a Debian 12 image, packed into `bin/appimage/<config>-static/<APP>-x86_64.AppImage`. Debian 12 sets the glibc floor (the binary needs 2.34 today, so Ubuntu 22.04
runs it), and `PLATFORM_NAME=appimage` is not `steamrt`, so the prelude fetches SDL and
links it in.

- The image is `cmd/appimage/Containerfile`, tagged `localhost/bgame-appimage:<first 12
  of the file's sha256>` and built by `sdk.sh` when that tag is missing, so an edit of the
  file is a new image and nothing else is. It holds clang 19 and, pinned by version and
  checksum, mold, appimagetool (extracted, since a container has no FUSE) and the AppImage
  runtime (`APPIMAGETOOL_RUNTIME_FILE`, so packing never downloads). `BGAME_SDK=appimage`
  inside it makes the scripts run the tools directly, as `ID=steamrt` does for the SDK.
  apt runs with `APT::Sandbox::User=root`: under rootless podman with a single mapped uid
  it cannot drop to `_apt`.
- `cmake/appimage.cmake` links with `--as-needed` and the image has no GLU package, so the
  GL libraries CF lists and nothing uses are not dependencies; the rpath is
  `$ORIGIN/../lib`, set as the install rpath and used for the build too, since an install
  would otherwise strip it.
- `cmd/appimage/pack` runs inside the image after the build. What ships is what CMake
  installs for the `bgame-app` component (`add_bgame_app` for a static build's executable,
  `bgame_pack_assets` for its zip), into `AppDir/usr/bin`; a game adds a file with its own
  `install(... COMPONENT bgame-app)`. Libraries are bundled by `APP_IMAGE_BUNDLE`
  (`bgame.env`): shell patterns separated by spaces, matched against the names `ldd`
  prints for the executable, so only a library that is linked, directly or through
  another, is copied, into `usr/lib` with its rpath set to `$ORIGIN`. The default is
  libcrypto and what some distributions build it against (zstd, brotli); set but empty
  bundles nothing. The `.desktop` file and the icon come from `APP_IMAGE_DIR`
  (`packaging/appimage`: `<APP>.desktop`, and `<Icon>.png` or `.svg`); without them a
  minimal entry is generated and bgame's default icon used (`cmd/appimage/icon.png`, CF's
  `assets/CF_Logo_Hifi.svg` rendered by ImageMagick into a 256-pixel square). The game has the desktop
  file and no icon yet.
- `cmd/appimage/run` needs FUSE on the host; `--appimage-extract-and-run` is the way
  without it.
- Generated shader headers (the game's `src/gen`, bgame's `src/draw/gen`) are in the source
  tree and shared by every build directory. A build in another directory at the same time, the
  watcher's above all, can rewrite one under a compile, which clang reports as a crash with
  exit code 135 (a bus error) in the file that includes it: run the build again.
