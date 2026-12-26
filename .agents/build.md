# Build and run

## Running the game in a session, and the watcher

A background agent session has a display: the sandbox runs a nested weston of its own, named by
the `WAYLAND_DISPLAY` of the session's environment (`wayland-0`), with the GPU behind it and no
X. A test game goes there by default, by the user's word: the loader with
`SDL_VIDEODRIVER=wayland` from the project root, nothing to start before it, and only the game
to stop, by the process id recorded at its start. The window is the game's own size, takes the
keyboard focus when it opens, and the user can watch it. That weston is not among the sandbox's
processes, so no session can stop it, and every session's game is a window on the one display.
A game left alone on it for eight minutes was still running, where a headless weston stops one
after five; whether the user's own input kept it awake is not known. A headless compositor of
the session's own is the fallback, for a picture with dear imgui in it or a window of a chosen
size: `weston --backend=headless --renderer=gl --socket=<name> --debug --idle-time=0
--width=<w> --height=<h>`, then the loader with `WAYLAND_DISPLAY=<name>` as well. Three things
differ in it. Without `--idle-time=0` it goes idle 300 seconds after its start, having no input
device to keep it awake, and stops repainting; the game then blocks for good in its present (the
main thread in `cf_sdlgpu_blit_canvas`, waiting on the compositor) and answers nothing. A window
in it never has the keyboard focus, and SDL then drops what a joystick device reports (`rc.md`
has what that means for a gamepad). And it is the session's to name and to stop: a socket name
of its own, and its process id recorded like the game's. A picture of the game is asked of the
game over the remote control channel (`rc.md`); only what dear imgui draws needs
`weston-screenshooter` under the same `WAYLAND_DISPLAY`, which the sandbox's display refuses
("Output capture error: unauthorized") and a headless weston started with `--debug` allows (it
comes out flipped vertically). Nothing can inject input from outside on either (no uinput, no
Xwayland for `xdotool`), so a press, a click or a gamepad is sent over the remote control
channel (`rc.md`: start the game with `--rc=<path>` and ask it for `help`), which pushes
synthetic SDL events from inside the process. What it has no command for is a reason to add the
command (`rc.md`), by the user's word, and not to hook the game for one check. The loader's
output is block buffered when it goes to a file, so run it under `stdbuf -oL` to read the log
while it runs. Stop by process id and never by name: sessions share one sandbox, so `pkill -x
weston`, `pkill -x` of the game or a compositor "already running" may be another session's, and
`pkill -f` on a command line also kills the shell that runs it. UI logic alone can be driven
without a window by linking the composite's sources against `libbgame.a` and `libcute.so` from
the `bin` directory with a stub `ui_frame`, as long as nothing measures text. The same link
drives bgame's own UI core (`bgame_allocator_init`, then `bgame_frame_allocator_next_frame`
before each `bgame_ui_layout_begin` with an explicit frame): it also needs the installed `libSDL3`, a
bgame source compiled by hand goes ahead of the archive to stand in for its unit, and that
compile needs the build's `-DNDEBUG`, or bsfn asserts that the module was never bound. Sessions
are also sandboxed and cannot see the user's processes: if `./cmd/linux/watch` is running, it
builds on every write under the directories of `WATCH_DIRS` (`bgame.env`). Every build script of a Unix platform (linux,
web, steamrt, appimage, msvc-wine) takes a lock on its build directory, a `flock`
(`lock_build_dir` of `cmd/common.sh`), held
from before the configure until the script ends. So a session runs a build whenever it wants
one: behind the watcher's it says that it waits, then finds its work done or does it. The lock
is the kernel's on the file, which the sandbox shares with the host: the watcher's build was
seen to wait behind one held from a session. It is taken on the host, around the container for
steamrt and appimage, and inside the image when the script already runs there (CI), where both
images have `flock`. The descriptor (9, the highest dash takes) is closed for every command the
script runs (`9>&-`, on a call of `steamsdk` or `appimagesdk` too), so nothing a build starts
can keep the lock past the script, and a command added to a build script needs the same. For
that reason the last command is never run with `exec`: the redirection would close the script's
own descriptor and let the lock go. msvc-wine's `configure` is a script of its own and takes the
lock when run by hand; `build` calls it with `BGAME_LOCKED_BUILD_DIR` naming the directory it
already holds, since a second `flock` on the file would wait on the first for good. Checked with
stub tools in a copy of the scripts, under bash and under dash. Not run for real with the lock:
any build but the Linux one. What it guards against: two ninja processes in one build directory
fail CMake's `try_compile` (the s2n probes) and can wedge `.ninja_deps` ("premature end of file;
recovering" on every run, everything rebuilt every time; repair with `ninja -t recompact`), and
the same race can leave an object recorded with no dependencies, which then never rebuilds when
a header changes: `ninja -t deps | grep "#deps 0,"` finds them, touching their sources fixes
them. Not covered: `cmd/win/build.bat` and a `cmake` or `ninja` run by hand in the directory.
A build after an
edit is still the watcher's when one runs, and waiting for it is a wait for the reload
(`wait_reload` in `rc.md`) or for the module's time to pass the source's, not a second build.
Whether one is running is asked with a write, not by watching the log for a while: the watcher
(`watch_and_build` and `WATCH_SETTLE` of `cmd/common.sh`) listens for a file closed after
writing under the watched directories and sees a session's
writes (an edit by the session's file tool writes a temporary file beside the target and renames
it, which is such a close), so after an edit or a `touch` of a watched source the log moves
within a second or there is no watcher. One edit, a session's first, was built only 20 s after
it, for a reason not found, when sixteen seconds of watching the log had concluded that no
watcher was running. In the game F12 opens the debug overlay with a scene switcher, a Reload
button, and `cf_draw3d_stats` under "Render stats".

## CI and platform builds

The game's CI (`.github/workflows/build.yml` in its repository) builds the static
RelWithDebInfo configuration on four platforms through the same scripts: `cmd/steamrt/build`
inside the Steam Runtime SDK image, `cmd/appimage/build` on a plain runner, which builds the
Debian image with the runner's podman (a locally built image cannot be a job's `container:`)
and keeps it between runs in a cache keyed on the Containerfile's hash, loaded before the build
so `sdk.sh` finds its tag; a cached image is never refreshed, so Debian's updates only arrive
with an edit of the file or a deleted cache entry, `cmd/web/build` with emsdk pinned to the
local version, and `cmd/win/build.bat` on a Visual Studio 2026 runner (through the submodule's
path, because Git for Windows checks the game's `cmd` symlink out as a text file). The web and
appimage jobs fetch LFS, since the page preloads `assets/` and the AppImage carries them; the
others pack pointer files, which a build never reads. The steamrt and appimage jobs also run
the tests; the other two only build them. The appimage job's ccache is the directory `sdk.sh`
mounts into the container. A non-reloadable build defines `BSFN_NO_RELOAD` through
`<bgame/reloadable.h>`, so include that, never `<bsfn.h>` directly: the latter is a hard error
on every target but x86_64 unix. To check the Windows build locally use `cmd/msvc-wine/build`.
Where SDL3 comes from is `BGAME_SYSTEM_SDL` of `cmake/prelude.cmake`, and its default `AUTO`
follows the build: a reloadable build links the installed SDL3 when there is one (a development
build), a static one fetches and builds CF's pinned SDL3 and links it in, so a release never
depends on the host's, a steamrt build always takes the SDK's, and a cross build never looks at
the host's. CF then picks the static library of an installed SDL3 for a static build when the
package has one, which the SDK's does, so the static steamrt binary has the SDK's SDL3 linked
in, not `libSDL3.so.0` from the runtime. s2n 1.6.3 does not compile against OpenSSL 4, so on
Linux the prelude points it at the `openssl-3` compat package when that is installed; the
SDK has OpenSSL 3 and no such directory. s2n
always links the shared libcrypto: CF forces `S2N_USE_CRYPTO_SHARED_LIBS` on in its own
`CMakeLists.txt`, since a distribution's `libcrypto.a` needs zlib and zstd that nothing links,
so a build that wants the static one has to change it there. A static Linux build directory
also caches the fetched SDL's configure probes, which a host glibc update can make stale (an
SDL source then fails on a function the header no longer declares): `cmake -U<HAVE_...> <build
dir>` runs the probe again. Known msvc-wine quirk: with CF's `tools` directory on the include
path, MSVC under Wine answers `__has_include(<endian.h>)` with yes and then fails to open it in
`yyjson.c`; native MSVC does not. To get past it locally, force-include a header that defines
`yyjson_has_include(x)` as 0 (`-DCMAKE_C_FLAGS=/FI<file>`).

## The console on Windows

An app is linked for the windows subsystem in every configuration, so a player never gets a
console window, and joins the console of whoever started it (`bgame_loader_attach_console`), so
the log shows in a terminal. It is in the loader because the console belongs to the process.

- Whether a stream needs reopening is asked of the C runtime, not of `GetStdHandle`: SDL's own
  log attaches to the parent too, which fills the Win32 handles and leaves `stdout` dead.
- A stream the launcher redirected is left alone, each on its own.
- `cmd` does not wait for such a program at its prompt, only in a batch file, so the log prints
  over the prompt of a game started by hand; `start /wait` waits.
- The `consoleAllocationPolicy` manifest was rejected: before Windows 11 24H2 the player gets a
  console window.
- Checked under Wine with a static runtime. Not tried: Windows itself, and a reloadable build,
  whose module has a `stdout` of its own when the runtime is static.

## AppImage

`cmd/appimage/build` makes the Linux release that is not for Steam: a static build inside
a Debian 12 image, packed into an AppImage (`OUTPUT` of `cmd/appimage/pack`). Debian 12
sets the glibc floor (the binary needs 2.34 today, so Ubuntu 22.04 runs it), and
`PLATFORM_NAME=appimage` is not `steamrt`, so the prelude fetches SDL and links it in.

- The image is `cmd/appimage/Containerfile`, tagged with the file's hash and built when
  that tag is missing, both by `sdk.sh` (`BUILD_IMAGE`, `appimagesdk_image`), so an edit
  of the file is a new image and nothing else is. `appimagesdk` there also holds the test
  for a script that already runs inside the image, as `steamsdk` does for the SDK. In the
  image appimagetool is extracted, since a container has no FUSE, and the AppImage runtime
  is a file (`APPIMAGETOOL_RUNTIME_FILE`), so packing never downloads.
  apt runs with `APT::Sandbox::User=root`: under rootless podman with a single mapped uid
  it cannot drop to `_apt`.
- `cmake/appimage.cmake` links with `--as-needed` and the image has no GLU package, so the
  GL libraries CF lists and nothing uses are not dependencies; the rpath is
  `$ORIGIN/../lib`, set as the install rpath and used for the build too, since an install
  would otherwise strip it.
- `cmd/appimage/pack` runs inside the image after the build. What ships is what CMake
  installs for the `bgame-app` component (`add_bgame_app` for a static build's executable,
  `bgame_pack_assets` for its zip, both of `bgame.cmake`); a game adds a file with its own
  `install(... COMPONENT bgame-app)`, under the prefix `pack` installs to. Libraries are
  bundled by `APP_IMAGE_BUNDLE` (`bgame.env`; `cmd/common.sh` has its form and default):
  shell patterns matched against the names `ldd` prints for the executable, so only a
  library that is linked, directly or through another, is copied. The default is libcrypto
  and what some distributions build it against; set but empty bundles nothing. The
  `.desktop` file and the icon come from `APP_IMAGE_DIR` (`bgame.env`), under the names
  `pack` looks for; without them a minimal entry is generated and bgame's default icon
  used (`cmd/appimage/icon.png`, rendered from CF's `assets/CF_Logo_Hifi.svg`). The game
  has both.
- `cmd/appimage/run` needs FUSE on the host; `--appimage-extract-and-run` is the way
  without it.
- A build generates nothing into the source tree. The header of a compiled shader is its
  target's own, in the build directory, attached as a header file set, which also puts
  its directory on the target's include path (`bgame_target_shader`). The headers were in
  the source tree once (`src/gen`), shared by every build directory, and that cost three
  things. ninja keeps the dependencies of a step with a depfile in its log against the
  output's time, so a header another directory wrote ran its step again in this one, same
  bytes or not, and that write ran it again in the other: a build in one directory made
  the next build in any other regenerate every header and relink, and two watchers, the
  Linux one and `deck/watch`, built without end on a single change. A build in another
  directory at the same time could rewrite a header under a compile, which clang reported
  as a crash with exit code 135 (a bus error). And a build woke the watchers with its own
  writes. Two fixes that kept the shared headers were made and dropped: `bgame-shaderc`
  leaving an output with the same content alone, refused by the user's word that the
  compiler writes what it is told to and knows nothing of what is there, and a copy into
  the source tree made only when the content differs, which still shared the file. A
  header left in an old checkout's `src/gen` is never found: the include is in angle
  brackets under `bgame/gen`. Not tried with the file set: the web, AppImage and Windows
  builds, the last on the Visual Studio generator, for which the rule makes its output
  directory itself.

## A Steam Deck

`cmd/steamrt/deck/pair` pairs with a Deck the way Valve's devkit client does, which has no
command line: its source (`steamos-devkit`, `register` and `new_or_ensure_game` of
`client/devkit_client`) and the Deck's side of it (`steamos-devkit-service`, the `/register`
handler and its hooks) are the reference for what is sent. `deck/upload` puts the static
steamrt build there as a devkit title, `deck/run` and `deck/debug` upload and then start
it, the second under gdbserver with gdb here. `deck/watch` is hot reload on a Deck: it
puts the reloadable build there, starts it, and pushes every build of the watched
directories after it. `deck/deck.sh` is sourced by all of them.

- The scripts are in a directory of their own under the platform's, and each sets
  `CMD_DIR` to the platform's directory, not to its own: `common.sh` finds the bgame
  checkout two levels above `CMD_DIR`, and the `build` and `sdk.sh` they use are the
  platform's.
- The key is the first `ssh-rsa` key of the ssh agent, by the user's word: no key file is
  made or read, the devkit client's own key is not shared, and ssh logs in through the agent
  with whatever it holds. It has to be RSA: the service refuses a key of any other type. The
  comment sent is the client's form of one and not the key's own, since it has to be one
  word: the dialog on the Deck shows the third word of the request.
- The request ends with a fixed phrase the client sends. The service does not check it
  today; it is sent in case a version does.
- The last Deck that answered is remembered (`DECK_LAST`) and asked first, over HTTP, and
  mDNS only when it does not answer or another is asked for (`deck_find`). mDNS alone is not
  enough: a Deck on a LAN, with its devkit service answering over HTTP, answered no mDNS
  question, multicast or unicast, not even for its own address, while three other hosts
  answered the same one. It only announces itself, so it is seen for as long as avahi still
  caches the last announcement. The service has `ForcePublishInterval` (its `[Settings]`)
  to announce on a timer, off by default; not tried.
- Only `avahi-browse` is asked, and only for IPv4, which is all the service listens on.
  `DECK` in the environment, or the argument of `deck/pair`, is a name, a host name or an
  address: it picks one of several, and an address mDNS does not know is used as it is.
  What is remembered is whatever answered last, so with several Decks it is the one last
  named.
- The login is asked of the service, not read from the mDNS record, so a Deck given by
  address needs nothing else.
- Registering and starting a title go through Valve's own scripts, which run on the Deck
  and are no part of SteamOS: the devkit client copies its `client/devkit-utils` there on
  every connection, and so does `deck_sync_utils`, from a clone of the client at a pinned
  commit (`DEVKIT_COMMIT`), fetched on first use and again when the pin moves. They are not
  rewritten here because they speak the Steam client's private pipe protocol and change
  with it: moving the pin follows them. The pin is the commit whose scripts and service
  everything here was read against, so a moved pin means reading what changed. The clone is
  beside `DECK_LAST` and not under a project's `.build`: it belongs to no project, and
  `deck/pair` needs no project root. Nothing is deleted on the Deck, as the client deletes
  nothing: a script a later commit drops stays there.
- A title is a name and needs no app id: Steam keeps it as a shortcut that is no Steam
  game. An app id only matters to a game that uses Steamworks (the client's "Force AppID"
  writes `steam_appid.txt`). The name is not the app's as it is but `DECK_TITLE`, made from
  it to fit the pattern the client checks before it uploads (`GAMEID_ALLOWED_PATTERN` of
  its `gui2`): Steam answers a name outside it, one that starts with a digit for one, with
  "missing/invalid arguments" and nothing more.
- `deck/upload` sends the static build, and `deck/run` and `deck/debug` through it: a
  reloadable one installs nothing, and is `deck/watch`'s alone. `deck/upload`
  builds it first, every time and not only when there is none, by the user's word that it
  should not be a separate step: a build that is behind the sources is as silent as an
  upload that is behind the build. It holds the build directory's lock over the build and
  the install, handing it to `build` as msvc-wine's `build` does to `configure`, and gives
  it up as soon as the stage is made, unlike a build script: a Deck that does not answer
  must not hold up the watcher's builds.
- What is uploaded is what CMake installs for the `bgame-app` component, as for the
  AppImage, so a game adds a file to both with one `install`. Nothing is deleted on the
  Deck, the client's default, so what the game writes beside itself stays.
- Steam is only ever told to run `launch.sh`, a file `deck_write_launcher` writes on the
  Deck, never part of the upload. The arguments and the debugger are in that file and not
  in the title's command line or environment: how Steam splits a command line is not
  known, and the Deck's script keeps the old environment when it is given an empty one.
  `deck/upload` and the end of `deck/debug` write the plain one, so the title started from
  the Deck's library is the game and not a gdbserver waiting for a debugger.
- The launcher sends the game's output to a file in the title's directory, which `deck/run`
  follows: the log of Steam that would hold it holds everything else too. The game's
  stdout is block buffered into a file, hence `stdbuf`, which the runtime has, as it has
  gdbserver (its package list is published beside its images).
- That Steam started the title is read off the launcher, not off Steam's answer
  (`deck_run_game`): the launcher's output file is removed before the request and awaited
  after it, since the launcher's shell creates it before the game runs. `steam-devkit-rpc`
  waits five seconds for the answer and then exits with success all the same, which is
  all Valve's client looks at; on a Deck the game was running while a check for the
  script's word of success had already failed the run. Only a refusal ends it at once
  (Steam not running, an error for an answer). The registration still goes by the word of
  success in its output, which a Deck gave. What a failed start shows leaves out the line
  with Steam's session token, since it is what gets pasted into a report.
- `deck/watch` needs nothing of the loader: the loader reloads on a file renamed over the
  module, which is how rsync writes by default, and an asset reloads the same way. Never
  `--inplace`, nor a copy that writes the file where it is: that writes into the file the
  game has mapped.
- What it sends is picked by name from the build's output directory (`build_and_stage`),
  there being no install: the loader, the module and the shared libraries, without the
  debug files. The copy into the stage is made under the build directory's lock and the
  push after the lock is given up, as in `deck/upload`.
- It goes into the same title, beside the static build's `bin` and never into it:
  `bgame_app_mount_assets` takes `assets.bin` beside the executable first, and a static
  upload leaves one in `bin`, which nothing deletes. The assets directory goes to the
  title's directory, the launcher's working directory, where a reloadable build mounts
  `./assets`. The two directories are mirrors, pushed with `--delete`, the one exception
  to deleting nothing on the Deck: only the push writes there, and an asset removed here
  that still loads there hides a mistake.
- The libraries are found through `LD_LIBRARY_PATH` in the launcher: the build's runpath
  is the build container's path, and the loader opens the module by its bare name through
  the same search. It is put ahead of what is there and not in its place, since the
  Steam runtime's container has its own directories in it. `$ORIGIN` as the runpath, as
  in `cmake/appimage.cmake`, was not taken: the launcher is the script's to write, and
  the build stays as it is.
- Only the module reloads. A push that sent anything else (the loader, CF) says to
  restart the game, read off rsync's list of what it sent (`report_restart`).
- A push that fails is reported and the loop goes on: rsync sends the state, so the next
  change brings what was missed. Its tests are not run, the Linux watcher's being the
  same ones.
- rsync compares times by the second, so a module of the same size built within the
  second of the last is not sent. A build is slower than that; a check that only
  touches the module is not, and waits a second between two.
- Started again while the game runs, it starts no second one (`game_running`). The test
  is the executable of a running process, by the end of its path: read from outside the
  container the path may not begin with the home directory, and a push over the loader
  leaves " (deleted)" after it. Not tried on a Deck.
- The follower of the game's output is the ssh itself as the background job, never
  `deck_ssh`: a function in the background is a subshell, and ending it leaves the ssh.
- The launcher stays the reloadable one when the watcher ends, since the title started
  from the library is still a game; `deck/upload` writes the static one back.
- It runs beside the Linux watcher: the two build directories share nothing a build
  writes, so each builds once for a change, of a source or of a shader (the AppImage
  section has what they once shared).
- gdb reaches gdbserver through ssh's stdio forward as a pipe target, so gdbserver listens
  on the Deck's loopback only (it has no authentication) and nothing is left behind here.
  Nothing may connect to that port first to see whether it is open: gdbserver runs with
  `--once` and would take the probe for its debugger, so the wait asks `ss`. The symbols
  are the local binary's, which is why `deck/debug` uploads first: an older binary on the
  Deck would be debugged with the wrong lines. Libraries are read from the Deck (gdb's
  default sysroot for a remote target), which is correct for a container whose files are
  not here; how long that takes over ssh is not measured.
- gdb is kept from its native target (`auto-connect-native-target`): the remote target ends
  with the game, since gdbserver exits with it, and a `run` after that would otherwise
  start the local binary, loaded only for its symbols, on this machine. It is refused
  instead, and the game is started again by running `deck/debug` again. A `run` that
  starts it again on the Deck needs the extended remote protocol and a gdbserver that
  outlives the game, which `--once`, the check of the port and the launcher written back
  at the end all count on not being there.
- Every ssh shares one connection that outlives the script (`DECK_SSH`): the agent is asked
  for the key once per connection, a run makes a dozen, and an agent that confirms each
  use asked that often. Three things follow. The connection is a process that stays, so
  no ssh may start while the build directory's lock is held, or it holds the lock for as
  long as it lives: `deck/upload` gives the lock up first. Its socket is named by the login
  and the host under the runtime directory, not by ssh's hash under the cache, since a
  socket's path is short and ssh adds to it. And a Deck that went away would leave it
  hanging, hence the keepalive; not tried.
- An ssh that sends nothing runs without stdin (`deck_ssh`, against `deck_ssh_stdin`):
  ssh reads whatever its stdin has, which is the input meant for gdb at the end of
  `deck/debug`.
- ssh never checks the host key (`deck_ssh`), as the client does not: a development Deck is
  reimaged and readdressed.
- ssh is held to public keys and not run in batch mode (`DECK_SSH`). An unpaired Deck must
  fail at once, where it would otherwise stop a script at a password prompt: `deck/pair`
  tells a paired Deck by a plain ssh that works. Batch mode does that too, but it also
  silences what ssh itself asks to unlock a key, a card's PIN among them, and the user's
  key is on a card: with it the first connection was refused without a question. An
  agent's own question never passed through ssh and was asked either way. Checked
  against an sshd of the session's own: an agent that confirms each use, and a key file
  with a passphrase standing in for the card, on a pseudo-terminal, also with no stdin
  and the output captured as the scripts call it. Not tried: a card.
- Checked against a stand-in Deck on one machine: a service that validates the pairing
  request with the real service's `write_key`, a fake Steam that answers the real
  `devkit-utils` scripts over their pipe, refuses a name outside the pattern and runs the
  title's command from its directory (which is what is assumed of Steam), a small CMake
  project as the game, a stub `avahi-browse`, `podman` and `ss`, with the real rsync,
  gdbserver and gdb, as `sh` of bash and of busybox. ssh is real in one pass, against an
  sshd of the session's own with an agent holding the key, where the count of logins is
  read from sshd's log, and a stub that runs the command locally in the other. Also for
  real: the fetch of the pinned commit, the lookup against a Deck, gdb reading a steamrt
  binary's separate debug file. On a Deck, by the user's runs and not a session's, which
  has no agent with the key: the pairing, the upload, the registration and Steam starting
  the game from `launch.sh`. Not tried there: the output followed by `deck/run` with the
  start read off the launcher, the game under gdbserver in the container, the keepalive.
  `deck/watch` was checked against a smaller stand-in: stubs for ssh and Steam's two
  calls, with the real rsync and inotifywait, and the game's count of reloads read over
  remote control. Once with a stub for the container's build and the Linux reloadable
  build as the game, as `sh` of bash and of busybox; once with the real SDK building the
  reloadable steamrt configuration in a copy of the project, so that the edits of the
  check were the copy's, and that build as the game, where an edited log line came
  out of the running game. The launcher it writes was also run in the runtime's platform
  image, as far as the module loads: there is no display there. A build with nothing to
  do takes 0.4 s through the container, which is what it adds to every change. The
  Linux watcher ran beside it in that copy, for the count of builds each makes of one
  change. Not tried for it: a Deck, a Deck that goes away while the output is followed.
  Not tried anywhere: `ss` and `avahi-browse` themselves,
  which a session cannot run (python-zeroconf can browse from a session, having a socket
  of its own), and Ctrl-C in gdb through the pipe target.
