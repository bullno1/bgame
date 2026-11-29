# Remote control

- `bgame_rc` (`<bgame/rc.h>`) is a line protocol for driving a running game from outside,
  started on 2026-11-29 with the core only: `help` is its one command. The game starts
  it when launched with `--rc`, or `--rc=<path>` for a socket at a path, and not
  otherwise. The app places every call, as with scenes: `bgame_rc_start` once
  (whether to is the app's decision, from an argument or the environment),
  `bgame_rc_update` each frame before the scene's update, `bgame_rc_stop`, and
  `bgame_rc_check_reload` / `_before_reload` / `_after_reload` next to the scenes' three.
  Without a start every one of them does nothing. The stop goes before the scene stack
  is cleared, so a command still running is cancelled while its scene is alive.
- The protocol: one message is one line. A client sends a command's name and, after it,
  whatever the command reads as its arguments. Every line from the game says what it is:
  `| ` for a line of the running command's output, `ok` or `err` (a short value or the
  reason may follow) for its end, `! ` for an event, of which the greeting is the only
  one (`! hello <company>/<name> instance=<n> protocol=1`). The commands of one
  connection run one at a time in the order sent, so a reply needs no tag and a client
  may send several lines at once; doing two things at once is a second connection (four
  at most, a fifth waits to be accepted). Closing a connection cancels its command. A
  half close, the write side shut down, lets what was sent finish and then closes, which
  is what a one-shot client that pipes a script in does. A line over 1023 bytes is
  answered `err line too long`.
- A command is a registration (`BGAME_RC_COMMAND(name, .help, .output, .run)`), found by
  name on every step, so one that is polled lives through a reload with nothing to do.
  `.run` is called once and has three answers: `OK` or `ERR` at once; `PENDING`, to be
  called again on the next update (`bgame_rc_frame` counts them, `bgame_rc_state` is
  zeroed bytes that last for the call); or a coroutine spawned on the call's own slot
  with `bgame_rc_spawn`, resumed from then on instead of `.run`, the first time in the
  same update. `bgame_rc_spawn` is a statement, since `bco_spawn` is one, so `return
  BGAME_RC_PENDING` follows it. A coroutine reports through `bgame_rc_ok` /
  `bgame_rc_err` and returns nothing, because the caller cannot read a typed result
  without the coroutine's name; ending without either is ok. The slot is the channel's,
  so its three hooks manage every coroutine whoever defined it: a veto at the plain
  yield it is parked at, the begin, the end, and `err interrupted by a reload` for one
  whose point the new code no longer has. A cancel is `bco_terminate`, so the cleanup
  section runs.
- Its state is on the heap with only the pointer persisted: a persisted static is copied
  into the new module's variable, so its address moves, and a coroutine holds its call
  as an argument.
- `bgame_rc_print` takes bfmt arguments and marks every line of the text; the value of
  an `ok` and the reason of an `err` are one line, a newline in them becomes a space.
- The transport is behind `src/rc/internal.h`: listen, accept, read, write and close
  on an opaque handle, with the read telling a half close from a hang up. Linux
  (`src/rc/linux.c`) is a Unix socket: abstract and named `<company>/<name>/<index>`,
  the first index that binds, when the app gives no endpoint, a path when it does. The
  bind is the probe, so no PID is in the name (a PID is a number per namespace). An
  abstract socket leaves no file behind and is scoped by the network namespace, which
  an agent's sandbox shares with the host while its `XDG_RUNTIME_DIR` is its own; it
  has no permissions either, so a peer of another user is refused at accept. A path
  that nothing answers on is a stale file and is replaced, and the file is removed at
  stop. Every other platform gets stubs from the internal header and a start that warns
  and answers false; `src/rc/windows.c`, a named pipe, is not written.
- Checked two ways, no standing test. A headless driver linked against `libbgame.a`
  with a Python client covered the protocol: both kinds of command, several lines at
  once, the line limit, 20000 lines of output through the non-blocking write, the
  cancel, the half close, a fifth connection, two instances, and a path with a stale
  file. A unit of such a driver that defines a coroutine is compiled with
  `-DBGAME_RELOADABLE=0`: an unbound `BSFN` wrapper is NULL, and `bco_resume` calls
  it. The reload was checked in the real loader with the calls wired into `main.c`
  for the test: a coroutine parked at a `bco_at` went on in the new code 0.8 s after
  the edit with its variables intact, and one at a plain yield held the reload back,
  with its line in the log, until it ended.
- Not there yet: the Windows transport, every command that does
  something (injected input, a screenshot, waits, the console), events other than the
  greeting, a timeout for a command that never ends, and commands that know their scene
  so that a scene's exit cancels them. Two findings for those: CF builds its key and
  mouse state from SDL events alone, so `SDL_PushEvent` drives the real bindings (a
  press and its release in separate frames, the modifiers in the event, the window's
  id for dear imgui; tried from a preloaded library on 2026-11-29, mouse and keyboard
  only); and a readback of the app canvas at the top of a frame is the finished
  previous frame, without dear imgui, which CF draws after the blit (read from the
  source, not run).
