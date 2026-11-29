# Remote control

- `bgame_rc` (`<bgame/rc.h>`) is a line protocol for driving a running game from outside,
  started on 2026-11-29. Which commands and events a game has, and what each takes or
  sends, is asked of the running game with `help`, as a symbol's place is asked of
  clangd: no note lists them, since the registrations in the running code are the list
  and a copy of it goes stale with the next one. A note on a command or an event keeps
  what its help line cannot say: why it is polled, what it is ordered with, what it
  does across a reload. Both registration macros record their file and line, and `help
  <name>` answers with them, the path relative to the project (`bgame_project_file`),
  so the code of a command or the emit of an event is one read away from the
  connection. The line is the registration's last, where the compiler puts `__LINE__`
  for a macro call over several lines. A name that is both a command and an event gets
  both answers. The game starts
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
  reason may follow) for its end, `! ` for an event: the greeting every connection gets
  (`! hello <company>/<name> instance=<n> protocol=1`) and the events it subscribed
  to. The commands of one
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
- An event is a registration too (`BGAME_RC_EVENT(name, .help, .output, .retained)`,
  `BGAME_RC_DECLARE_EVENT(name)` for a header), named by token like a scene, so a
  misspelled one does not compile. `bgame_rc_emit(name, ...)` takes bfmt arguments and
  is one line, `! <name> <text>`, or `! <name>` without arguments; a newline in the text
  becomes a space. It goes to the connections that sent `subscribe <name>`
  (`unsubscribe <name>` ends it, closing does too, an unknown name is an `err`), and
  with nobody subscribed the arguments are not evaluated; `bgame_rc_subscribed(name)`
  is for a caller that prepares something costly first. Without a start it does
  nothing. `help` lists the events after the commands, each behind `! `. An emit is for
  the main thread only: it writes into the connections' buffers with no lock. A line
  reaches the socket when `bgame_rc_update` flushes, so one emitted during the scene's
  update leaves on the next frame.
- `.retained = true` is for an event that says what a state is now: the channel keeps
  the last line and `subscribe` sends it ahead of its `ok`, so a client that has read
  the `ok` knows the state with no race against the next change. Such an event is
  formatted on every emit, subscriber or not, and has nothing to send until its first
  emit after the start.
- An event line enters a connection's buffer whole. A command that emits between two
  prints gets `| a`, `! e`, `| b`, which the line classes keep readable. What cannot
  work is an emit while a line is being written, from a formatter of a
  `bgame_rc_print` or of another emit: the emit has its own stream and line buffer and
  asserts on it, instead of putting one line inside another. A formatter of
  `bgame_rc_ok` / `bgame_rc_err` may emit, since the result is buffered apart.
- The subscriptions and the retained lines are rows of the channel's state, keyed by a
  copy of the event's name, because a registration is a module global and moves: its
  `index` is written at the start and by bgame's own after-reload hook, which runs
  before the app's `init` and the scenes' hooks, so whatever those emit finds its row.
  A reload keeps every subscription; the row of an event the new module lacks stays,
  unused. The size of that state is persisted beside its pointer: a reload that changes
  it turns the channel off with an error (the listener stays bound until the restart)
  instead of running the new code on the old allocation. A game running with `--rc`
  took the reload that added the rows on 2026-11-29, before the check existed. A change
  of layout that keeps the size is not caught.
- What `help` does not say about bgame's own events. `log` is every line of
  the log down to trace, from a blog logger added at the start and again after every
  reload, since `bgame_log_init` sets blog up anew in each module (blog cannot remove
  one, so a flag silences it after a stop). On the main thread with no line being
  written it emits at once, which keeps a log line in order with the other events. A
  line from another thread, or from a formatter while a print or an emit is being
  written, goes into a fixed 16 KB queue under a spin lock, emptied by
  `bgame_rc_update` and before a reload; past that lines are dropped and counted, and
  one warning says how many. The logger formats with `snprintf` and never logs.
  `reload` begins in `bgame_rc_before_reload`, pushed to the sockets
  right there since no update runs until the new code is in, and ends last
  in `bgame_rc_after_reload`, so the app's order of the hooks decides what a client
  sees between the two. It is not retained: a wait on a reload count is still to be
  written and is the wait without a race. `scene` is the name of the current scene
  after every switch, push or pop has run its hooks, sent by the scene manager, and
  retained.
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
  with its line in the log, until it ended. The events were checked the same two ways:
  the driver with events and commands that emit (subscribing, two subscribers, the
  retained line, an emit between prints, a closed connection's slot taken by a new one,
  the log from the main thread, from another thread, from a formatter and past the
  queue's size, a stop and a start), and the game with input pushed from a preloaded
  library: `scene` on subscribe and on the new run, the log on a second connection,
  the game's own event, and `reload` around a real reload with every subscription
  still served after it.
- Injected input is a unit of registrations, `src/rc/input.c`, on rc's public API alone
  and with no header: it is in every app because `add_bgame_app` links bgame whole. An
  input is a synthetic SDL event through `SDL_PushEvent`, which is the whole of it,
  since CF builds its key and mouse state from SDL events alone and dear imgui gets the
  same events (it checks the window's id, so every event carries it). CF takes the key
  from the scancode and the `mod` of the event, so the unit tracks the modifiers it
  holds and puts them in every key event. `bgame_rc_update` runs before the scene's
  update, whose `cf_app_update` pumps the events, so an input is seen in the frame of
  its command. SDL's own polled state (`SDL_GetKeyboardState`) is not touched by a
  pushed event; nothing reads it.
- A key is named as CF names it, the table generated from `CF_KEY_BUTTON_DEFS` (and
  `CF_MOUSE_BUTTON_DEFS` for a button), so no name is spelled in bgame. What CF does not
  give is the way back to SDL: its map from an SDL keycode to its own number is a static
  function of `cute_input.cpp`, so the unit has a copy of it turned around, each `case`
  with its two sides swapped, to be redone when CF's key list changes. The copy tests
  the `case`s before the pass-through of everything below 127, the other way round from
  CF, because CF's own numbers 123 to 126 (caps lock, F1 to F3) sit inside that range.
  `SDL_GetScancodeFromKey` then answers the scancode of the current layout.
- A press and its release must reach CF in different frames, since it overwrites the
  state within one pump, so a tap and a click are coroutines that end a frame later, and
  their release is in the cleanup section: a tap cut short by a closing connection still
  releases, which a polled command, never told of its cancel, could not do. A chord is
  pressed one key a frame, in order, and released together: with the modifier and the
  key down in the same frame the game's mode on the held modifier never saw the key,
  as no hand would do it. What a command pressed is remembered across a reload, so a
  hold is not pressed twice, a tap of a held key leaves it down, and one command lets
  go of everything a dead client left held; rc has no notice of a closed connection for
  a command that has ended and was not given one for this.
- An input lands when the app is ready for it, like a person's: the game keeps a press
  for 0.2 s, and a tap sent while it still played a turn or started a run was dropped
  (seen twice in some twenty taps on 2026-11-29). A wait on the game being idle is the
  remedy and is not written; a wait of some frames is the stopgap.
- Checked in the game with these commands alone, no preloaded library: a pointer move
  and a click started a run, taps passed turns, a held modifier or a chord then return
  used a skill, a movement key moved the player, a chord of four took five frames, and
  a chord cancelled by its connection closing left its first key free to be pressed
  again. Not tried: relative mouse mode (free look, the radial's grab), a gamepad, text.
- The screenshot is a third unit of the kind, `src/rc/screenshot.c`: a readback of the
  app canvas, started in the frame of the command. `bgame_rc_update` runs before the
  scene's update, so the canvas then holds the last frame that was finished, and the
  readback copies it on a command buffer of its own, submitted at once. The command is
  a coroutine that waits for the copy at a named point and destroys the readback in its
  cleanup section, so a closed connection frees it (the destroy waits for the GPU) and
  writes no file. Dear imgui is not in the picture, because CF draws it after the
  canvas is blitted to the window; a capture by the compositor is the way to see it.
  The alpha is written as opaque: the canvas keeps whatever the blending left there
  (157 to 255 in the game) while the window shows the stored colour as it is, so the
  file would otherwise look washed out in a viewer that honours it. The PNG is encoded
  in memory and written with stdio, not PhysFS, which resolves a write against the
  write directory: the path is the client's, absolute or from the game's working
  directory, since an agent's sandbox shares only the project's directory with the
  host. A canvas that is not four bytes a pixel is refused. The size in the reply is
  the canvas's, which is the window's only while the two are the same. Checked in the
  game on 2026-11-29: the menu, a hovered button, the dungeon and the targeting panel
  came out upright and in the screen's colours at 800 by 600 in about four frames, a
  capture by the compositor with the F12 overlay open showed the overlay and the
  command's picture of the same moment did not, two connections at once each got their
  file, and a cancelled one left no file and a game that went on.
- Not there yet: the Windows transport, the console, waits on the game
  and on a reload count, a timeout for a command that never ends, and commands that
  know their scene so that a scene's exit cancels them.
