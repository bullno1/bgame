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
- The commands are not a closed set. When driving or checking a game needs something
  the channel cannot do, the command is added, here when any app could use it and in
  the game when it is the game's, by the user's word on 2026-12-01: not a hook in the
  game behind an environment variable, not a preloaded library, not a checklist handed
  to the user. A command stays and the next check has it. `text_input` came that way,
  out of a check that had to type into a dear imgui field.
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
- A command of one scene is `BGAME_RC_SCENE_COMMAND(scene, name, ...)`, the scene named
  by token, so one that is misspelled, or not declared in the unit, does not compile;
  in the scene's own file it is `SCENE_RC_COMMAND(name, ...)` of `<bgame/utils.h>`,
  named so because a game may have commands of another kind, a console's. It
  runs only while that scene is the current one: sent in any other it is answered `err
  not in scene <its scene>: <the current one>`, so its code reads the scene's variables
  and argument with no guard of its own. The scene is a condition, not a namespace:
  the names stay one flat list, and `help` shows every command, a scoped one with
  `(scene <name>)` behind its name, whether it can run now or not, since a client reads
  the list once and as a rule at a menu. Current, and not merely in the stack: a
  suspended scene does not update, so a wait on it would never end, and a coroutine
  parked at a plain yield would hold a reload back for as long as the scene above it
  stays.
- A scoped call in flight is ended by the scene manager, before the scene's `cleanup`
  and before its `suspend`, with `err scene <name> ended` or `suspended`. It is not left
  to a comparison on rc's next update for two reasons: a coroutine's cleanup section
  has to run while the scene's state is alive, and a scene restarted or switched to
  itself has the same name before and after with all of its state replaced. A result
  the coroutine had already given is kept. The reply is written during the scene's
  update, ahead of the `scene` event of the same change, and both leave on the next
  flush; the connection's next line then runs as after any reply. Which calls are a
  scene's is read from the registration by the call's name, as the command is on every
  step, so a reload has nothing to carry: the definitions compared are both the new
  module's. `bgame_rc_update` runs before the scene's update, so a scoped command sent
  right behind the input that changes the scene is still refused, for a frame or more:
  the retained `scene` event is the wait, and `scene_wait` for a client that reads no
  events. A command that asks for the change itself
  can be the wait instead: it asks, lets one update pass and answers, since the
  scene's update of the frame between has made the change. As a coroutine that is one
  yield at a named point, the first resume being in the update of the spawn; polled,
  it is the second call. The wait is the one update and not a condition on the scene:
  a scene restarted by a switch to itself is already the current one when it is
  asked for.
- The scenes are navigated over the channel, since 2026-12-01, by the manager's four
  calls as commands: a switch, a push, a pop and the restart of the current scene. The
  two with a name are the `_by_name` calls, so the scene starts with a zeroed argument,
  which every scene has to take anyway; a start with data is a command of the app's,
  which alone can make the argument from text. They are for a scene nothing leads to,
  a test scene, and for putting the app in a known place before a script. They are in
  `src/scene.c` beside the `scene` event and not a unit on the public API like the
  dumps, because a refusal reads the stack, its size and the pending change, none of
  it public.
- Each refuses what the manager only logs before doing something else: an unknown
  name ends in the empty scene, and so does a pop of the only scene, where the app
  draws nothing and nothing in it leads out (a push over the channel does); a push of
  a scene already in the stack, or onto a full one, is dropped. Every stack can be
  built without the empty scene on the way, so refusing that pop takes nothing away.
  The app's own pop is not refused: an app whose scene pops itself at its end lands in
  the empty scene when a switch over the channel had put that scene at the bottom.
- A change is asked for and made by the scene's update of the same frame, and a second
  request before that update replaces the first. So a navigation command waits until
  no change is pending, judges the stack as it then is, asks, lets one update pass and
  answers with the current scene. Two connections that ask in one update each get
  their change, in the order of the connections, and a command sent behind an input
  that changed the scene acts on the scene the input led to. What it cannot wait out
  is a change asked after its own in the same update by code that does not wait, a
  command of the app's that switches at once: it then finds another scene than the
  one it asked for and answers `err`, the scene it was sent for never having run. The
  restart cannot tell, its scene having the same name either way. A `timeout` shorter
  than the two calls a change takes ends the command with its `err` and the change is
  still made. All are polled, with a flag and the expected name as state, and the name
  is interned, which the host keeps, so a reload has nothing to carry.
- `scene_wait <name>` answers once that scene is the current one and no change is
  pending: a scene about to end is not waited for. It is the wait of a client that
  cannot read the retained `scene` event, a script sent line by line, and with a
  `timeout` it is the check that an input leads to a scene: the click, the wait, and
  the `err` of the timeout is the failure. A level answered by a reply, as
  `wait_reload` is against `reload`. An unknown name is refused, since the wait could
  not end. Two limits: a wrong scene shows as the timeout only, since a way to a scene
  may lead through another, and a restart is not seen, the name being the same before
  and after, which the event does show.
- `scene_list` prints the stack from its bottom and then the scenes not in it, those in
  the order of the link, which means nothing. The depth counts the scenes, not the
  slots: an app that pushes its first scene leaves the slot under it empty.
- Checked on 2026-12-01 in a driver with eight scenes that record their hooks, 77
  checks: every refusal with the stack and the hooks untouched and nothing logged by
  the manager, the hooks of each change in order, a switch to itself and to a scene
  three lower, the argument given again by a restart and zeroed by a switch, seven
  deep and the eighth refused, the wait from a second connection and on a suspended
  scene, the event ahead of the `ok`, and, with a command that stalls the loop so that
  two connections' lines meet in one update, two switches both made, a push and a pop,
  a switch replaced by one made at once, and a pop and a push judged after the change
  they waited for. In the game: the scratch scene reached and photographed, a click on
  New Game then `scene_wait dungeon` answered in 0.07 s with a command of the dungeon
  right behind it, a restart starting the run over from its argument, a pop to the
  menu and a push continuing the saved run at its turn, a wait pending through a real
  reload, and a run ended in a dungeon switched to from the menu, which left the app
  in the empty scene until a push of the menu.
- A connection can limit its commands: `timeout <frames>` sets the limit, 0 removes it,
  and a command still pending after that many frames, the count `bgame_rc_frame` gives
  it, is cancelled as a closed connection cancels it, cleanup section and all, and
  answered `err timed out after <n> frames`. A result it had already given is kept. The
  limit is the connection's, not a command's and not the channel's: a script sets it
  once, a second connection waits as long as it likes, and no command carries a limit
  of its own for the case that it never ends (the input commands keep theirs, which is
  shorter and names the key that was not seen). There is none until one is set, so a
  long `wait` is what it was; once set nothing is exempt, a `wait` longer than the limit
  included. It is counted in frames like every other number here: a limit can only fire
  in an update, so a clock would add nothing while the game runs, and one in seconds
  would end every pending command of a game held in a debugger the moment it went on.
  It also lets go of a reload that a coroutine parked at a plain yield holds back. The
  limit is in the channel's state, so it lives through a reload, and is zeroed when the
  connection closes, since the next one takes the slot. Adding it on 2026-11-30 changed
  that state's size, and a game running with `--rc` then turned its channel off at the
  reload, as the check on the size intends. Checked that day in the driver (the limit
  set, asked and refused, a polled command and a coroutine one frame under it and at
  it, the cleanup section, a result given early, lines queued behind the ended call, a
  scene's end coming first, a limit of one frame, a second connection without one, a
  closed connection's slot starting without one) and in the game: a wait behind an open
  modal ended after 120 frames with the game going on, taps and a screenshot under the
  limit untouched, and the limit still there and still working after a real reload.
- Checked on 2026-11-29 the same two ways. The driver, with two scenes and commands of
  each: the refusal of both kinds of command, a polled call and a coroutine ended by a
  switch, a push (the cleanup section before the `suspend` hook), a pop, a restart of
  the same scene (the cleanup section with the old state alive) and an unwind to a
  scene lower in the stack, two connections at once, lines queued behind the ended
  call, an unscoped call living through a switch, a result given early, and a closed
  connection and a stop still cleaning up. The game, with commands of the menu and of
  the dungeon added for the test: the menu's call ended by the push that starts a run,
  a coroutine parked in the dungeon silent across a real reload, the scopes still
  matching in the new code, and that coroutine ended by a pop with the world still
  there in its cleanup section.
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
  one, so a flag silences it after a stop). `subscribe` takes no level and the
  channel filters nothing, by the user's decision on 2026-12-01: every line starts
  with its level, so a client drops what it does not want, behind `socat` with
  `grep -v '^! log \(trace\|debug\)'`, and on a local socket a filter in the game
  would save nothing worth its state per connection. What was weighed against it: a line is
  formatted for every subscriber's sake whatever its level, and a line from another
  thread is queued with nobody subscribed, so unwanted ones can fill the 16 KB queue
  ahead of wanted ones. On the main thread with no line being
  written it emits at once, which keeps a log line in order with the other events. A
  line from another thread, or from a formatter while a print or an emit is being
  written, goes into a fixed 16 KB queue under a spin lock, emptied by
  `bgame_rc_update` and before a reload; past that lines are dropped and counted, and
  one warning says how many. The logger formats with `snprintf` and never logs.
  `reload` begins in `bgame_rc_before_reload`, pushed to the sockets
  right there since no update runs until the new code is in, and ends last
  in `bgame_rc_after_reload`, so the app's order of the hooks decides what a client
  sees between the two. Both lines carry the number of that reload, which is the
  count once it has ended, so the two of one reload match. It is not retained:
  `wait_reload` is the wait without a race. `scene` is the name of the current scene
  after every switch, push or pop has run its hooks, sent by the scene manager, and
  retained.
- The channel counts the hot reloads it went through, from zero at its start, in its
  state, so a stop and a start begin again. `wait_reload <count>`, added on
  2026-11-30, is the wait for a reload after an edit of the code. It waits on the
  count, a level, where the event is an edge: it is right whenever it is sent, while a
  client that subscribes after the build has ended waits for a line that has gone by.
  Its `ok` carries the count, so `wait_reload 0` asks for it and a script reads the
  count, writes the source and waits for one more. It is polled, so it lives through
  the reload it waits for with nothing to do, and on a connection subscribed to
  `reload` both event lines come ahead of its `ok`. The count says that a reload
  ended, not what was in it: a watcher builds on a write and again for what was
  written meanwhile, so a script that wrote several files can be answered by a reload
  that has only the first (five writes to `src/rc.c` a few seconds apart were five
  reloads that day). A build that fails is no reload, and the wait then ends by the
  connection's `timeout` or not at all. The count took the four bytes of padding
  behind the identity in the state, which the allocation had zeroed, so the size
  check passed and a game running with `--rc` kept its channel through the reload
  that added it, counting from there. Checked in the driver with a command that runs
  the three hooks (the usage, the count at the start, a waiter below, at and past its
  count, two waiters on different counts, three reloads in three frames, lines queued
  behind the wait, the timeout, a closed waiter's slot, a stop and a start) and in
  the game across real reloads: a wait sent before the write answered half a second
  after it behind its two events, and one for the count after that stayed pending
  through the first reload and answered on the second.
- `quit` ends the app, and it is the window's close button: `cf_app_signal_shutdown`,
  so the frame of the command is finished and the app's `cleanup` runs as on any
  exit. It asks nothing of the app, which is why it is bgame's: whatever an app must
  do before it ends, closing the window already needs in `cleanup`. Its `ok` leaves
  in the update of the command and the channel is stopped a frame later, by the
  app's `bgame_rc_stop`, so the end of the connection, and the socket's file gone
  for a path, say that the app has stopped. A line queued behind it on the same
  connection still runs in that update, and whatever is pending then, there or on
  another connection, is cancelled by the stop and never answered. It was written
  as the game's command on 2026-11-30 and moved here the same day by the user's
  word. Checked in the game that day, no test: from the menu and from a run, with a
  `wait` and a screenshot in flight on a second connection and an idle third, twice
  on one connection, the exit code 0 each time 0.15 to 0.2 s after the line was
  sent and no error in the log, and the run quit at turn 4 offered by the menu on
  the next start, the game's save being written turn by turn. The headless driver
  of the protocol checks has no CF app, so the command that ends it has a name of
  its own and bgame's `quit` is never sent there.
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
- Injected input is a unit of registrations, `src/rc/input.c`, on rc's public API alone:
  it is in every app because `add_bgame_app` links bgame whole. It knows nothing of the
  UI. What another unit of remote control builds on, a pointer move and a click started
  on a call, is in `src/rc/input.h`, which the UI unit includes for `ui_click`. An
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
- A press and its release must reach CF in different pumps, since it overwrites the
  state within one, so a tap and a click are coroutines that wait for CF's own state at
  each edge: the release goes out once `cf_key_down` (`cf_mouse_down`) shows the press,
  and the command answers once it shows the release, so the next command's press cannot
  share a pump with it either. A coroutine is resumed before the scene's update, so by
  the time it reads the key down the frame that pumped the press has ended and the app
  has polled it. The release is also in the cleanup section: a tap cut short by a
  closing connection still releases, which a polled command, never told of its cancel,
  could not do. A chord presses each key once the one before reads down, in order, and
  releases them together: with the modifier and the key down in the same pump the
  game's mode on the held modifier never saw the key, as no hand would do it. A wait
  gives up after `RC_ACK_FRAMES` frames with an `err` that names the key, and what was
  pressed is released: a key something else let go of first, or one CF maps back to
  another key, would otherwise hold the connection for good. The chord keeps CF's key
  beside the scancode for that question. `hold` and `release` answer at once and wait
  for nothing, so those two sent back to back can still cancel out. What a command
  pressed is remembered across a reload, so a
  hold is not pressed twice, a tap of a held key leaves it down, and one command lets
  go of everything a dead client left held; rc has no notice of a closed connection for
  a command that has ended and was not given one for this.
- An input lands when the app is ready for it, like a person's: the game keeps a press
  for 0.2 s, and a tap sent while it still played a turn or started a run was dropped
  (seen twice in some twenty taps on 2026-11-29). A wait on the game being idle is the
  remedy, and it is the game's to write, as a command of the scene that reads the
  input, since only that scene knows when it does; the game has one. A wait of some
  frames is the stopgap for an app without it.
- Why the waits: until 2026-11-29 a tap released a frame after its press, and a frame
  apart is not a pump apart. CF pumps the events and updates the
  bindings in its update callback, which `cf_update_time` calls once per fixed step for
  an app that set a fixed timestep, not once per rendered frame: a frame that runs no
  step pumps nothing, the release of the next frame joins the press in the queue, and
  the one pump that follows handles both, so the key was never down. Frames without a
  step come with uneven frame times, after a hitch above all, and `screenshot` waits on
  the GPU and makes one. Measured in a game with a 60 Hz step on 2026-11-29, with a
  preloaded library counting the callback's calls per `cf_app_update`: with a
  screenshot before each tap 5% of the frames ran no step and 49 of 98 taps were never
  seen as just pressed, every one a press delivered in a frame with no step and its
  release in the next; without one every frame ran one step and 150 of 150 landed. With
  the waits, under the same screenshots and 7 to 16% of the frames without a step: 100
  of 100 taps, 100 of 100 taps sent in pairs with nothing between, 100 of 100 clicks
  with both edges seen, 30 of 30 chords with the modifier down at the key's press, a
  press reaching its release in two or three frames, and a key and a button the
  library swallowed answered with the `err` after two seconds, with a chord's modifier
  let go. A person's press spans several steps, so for one this takes a press shorter
  than a step or one that falls whole inside a hitch: the cure for that is in CF, a
  pump per frame or a press edge that survives its release, and was not looked at.
- Checked in the game with these commands alone, no preloaded library: a pointer move
  and a click started a run, taps passed turns, a held modifier or a chord then return
  used a skill, a movement key moved the player, a chord of four took five frames (before
  the waits, which make it longer), and
  a chord cancelled by its connection closing left its first key free to be pressed
  again. Not tried: relative mouse mode (free look, the radial's grab).
- Text is `text_input`, added on 2026-12-01: one pushed `SDL_EVENT_TEXT_INPUT` with the
  rest of the line, which dear imgui and CF's input text both take from the pump. A
  pushed event does not need SDL's text input started, so it types whether or not a
  field asked for it, and into nothing when nothing has the keyboard. Enter, backspace
  and shortcuts are keys, not text. The event carries a pointer and SDL copies none of
  a pushed one, so the text is the call's own line and the command stays pending until
  the event has left SDL's queue, asked with `SDL_FilterEvents` used as a scan: CF has
  no state to read the text back from, since an app may clear its input text every
  frame. Gone from the queue means taken: the pump hands the event to dear imgui and
  CF, which copy the characters, before it returns. The same scan removes the event in
  the cleanup section, so a call cut short leaves no event pointing at a line the next
  call overwrites. Answering only then also orders it with what follows: the `key
  return` behind it is pushed after the text was pumped. Checked in the game that day:
  a line typed into the console's field of the F12 tools and entered ran its command.
  A push SDL refuses is an `err` at once with SDL's reason, since an event never
  queued looks to the scan like one already taken: SDL clears its error when an event
  filter dropped the event, so an empty reason is reported as that. What an
  `ok` says is that the event went through the pump, not that a field took the
  characters: with nothing holding the keyboard they are dropped and the answer is the
  same. Not tried: a refused push, text into CF's input text, more than ASCII, a call
  cancelled before the pump.
- Dear imgui is driven by the same events and by nothing else yet. What works: a key
  (F12 opened the game's debug tools, return submitted a field), a click at a position
  (one outside every window took the keyboard from a field), text. What is missing is
  the half that bgame's own UI has: no dump, so a script knows where a widget is only
  from `imgui.ini` or a guess, no click on a widget by its name, no wait, and no
  picture, the screenshot being the canvas. The check of 2026-12-01 worked around it
  by behaviour: a field focuses itself when its window appears, and who has the
  keyboard was read off whether a game key still did something. Two ways to the rest,
  neither written. Windows only: the context's window list, the focused window, the
  active id and the capture flags are in `dcimgui_internal.h`, which CF ships, enough
  for a dump of windows and a query of who has the keyboard. Widgets: dear imgui calls
  `ImGuiTestEngineHook_ItemAdd` and `_ItemInfo` for every item, with its id, box,
  label and status, when built with `IMGUI_ENABLE_TEST_ENGINE` and the context's
  `TestEngineHookItems` set; a unit that defines those hooks, in C++ since they are
  C++ symbols, could dump the items of the last frame and aim a click at one by label,
  as `ui_click` does, without the test engine library itself. The define has to reach CF's build of dear imgui, which is
  CF's and off today.
- Gamepads are a unit of their own, `src/rc/gamepad.c`, added on 2026-12-01. The channel
  has four of its own, each an SDL virtual joystick of the gamepad type: a device inside
  the process's SDL, which no other process sees, and which CF opens and gives a player
  like any pad. The device is there so that a pad has a slot: CF keeps buttons and axes
  per slot and drops the event of an id it holds no slot for. What a command changes is
  not the device's state but a pushed `SDL_EVENT_GAMEPAD_*` event with the device's id,
  as a key is a pushed event: SDL drops a joystick's press while the app has a window
  and no keyboard focus, and a window in a headless compositor never has it, nor has a
  game left in the background while a terminal sends the commands. Tried that day in a
  bare SDL program: a press set on the device (`SDL_SetJoystickVirtualButton`) never
  came under headless weston and came on the sandbox's display, where the window was
  focused; a pushed event came both times. The device's own state stays at rest, and nothing reads
  it, since CF builds a pad's state from events alone.
- A gamepad is plugged in and unplugged by a command, never at the start and never by
  the first press, because a plug is an event the app sees and it decides the slots.
  CF gives a new pad the first free player and never moves one, so a pad plugged in
  behind a real one is player 1, which an app that reads player 0 ignores, and one
  plugged in first holds player 0 against a real pad that comes later, which then
  keeps its player even after the unplug, until it is plugged in again. The plug
  answers with the player, once CF has one for it: CF takes a pad in the pump after
  its attach and an event before that is dropped, so the wait is in this one command.
  Plugged in already, it answers the same player at once. The unplug answers once CF
  has let go, since CF fills slots before it frees them in a pump: an unplug and a
  plug sent together would otherwise find the old slot still taken. An unplugged pad
  needs no release, CF zeroes the slot. Which slot is rc's is asked without the pad's
  name: CF has opened the device, SDL has a player index for its id, and CF says that
  player is connected. The name was the first test and failed for every pad but the
  first: SDL finds a virtual pad's mapping by a GUID that carries nine characters of
  the name, and the gamepad's name is the mapping's, so pads whose names differ behind
  the ninth character all read as the first one plugged in. Hence the index is at the
  name's front. A plug is refused when SDL's gamepad subsystem is off, which an app on
  CF never is; the attach crashes inside SDL there.
- The index of a gamepad is rc's, not CF's player: it is the script's name for the
  pad, while the player follows from the order of the plugs and from real pads. Which
  one a connection's commands act on is the connection's (`gamepad_select`, 0 until
  set), so a script with one pad never names it and two connections drive two pads at
  once. That selection is in the core's connection, zeroed when it closes, and the
  unit reaches it through `src/rc/internal.h`: a unit of commands is not told of a
  closed connection, and the next one takes the slot. The pads themselves are the
  channel's, like held keys: any connection drives or unplugs one, a reload keeps
  them (the devices and CF's slots are the host's, the ids and the held buttons are
  persisted), and a stop unplugs them all. The selection took the padding behind the
  connection's input buffer, so the state's size did not change.
- A button and an axis are named as CF names them, from `CF_JOYPAD_BUTTON_DEFS` and
  `CF_JOYPAD_AXIS_DEFS`, and CF's numbers are SDL's, since it passes the event's number
  through: no map back as the keys need. The lookup of a name and the split of a chord
  are the input unit's, shared through `src/rc/input.h`. A tap has the waits of a key
  tap for the same reason, a pad's state being overwritten within a pump, and the same
  release in its cleanup; held buttons are a bit each per pad, so a hold is not
  pressed twice and a tap of a held button leaves it down. An axis is a level: it
  stays until set again, and a line sets several at once, because a stick is two axes
  and a frame between them is a direction nobody asked for, which a radial reads as a
  selection. The command answers once CF reads the values, so two lines are a
  trigger's press and release in two pumps. A stick is -1 to 1 with y down, a trigger
  0 to 1. `gamepad_release` without a name also puts every axis at 0.
- Checked in the game on 2026-12-01 with `gamepad.py` of the game's scratch checks, 110
  assertions, in a headless compositor and again on the sandbox's display: the
  selection per connection and its reset
  with the slot, every command refused on a pad not plugged in, the d-pad moving the
  menu's focus and `a` starting a run, the d-pad making the moves the keys make from
  the same seed, a trigger pressed and let go a turn and one at 0.4 none, two presses
  sent in one write two turns, a held direction repeating, a tap of it leaving it
  down, the right stick turning the view and a release putting it back (pictures),
  the left stick opening the game's radial on an item and on another, a second pad as
  player 1 whose buttons the game ignores, pad 1 plugged in first as player 0 and
  then driving the game, four at once, an unplug with a button held, an unplug and a
  plug in one write, a tap cut short by its connection releasing its button, and
  across a real reload the pads, the players, the selections, a held button and a
  pushed stick. A `quit` with two plugged in and one holding a button ended the game
  cleanly. Not tried: a real pad beside a virtual one (the sandbox has no input
  devices), a ninth pad, any platform but Linux.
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
- A video is another unit of the kind, `src/rc/video.c`, since 2026-12-02: `video_start`
  and `video_end` around what is to be seen, every frame piped raw to an `ffmpeg` child
  process through SDL's process API. It came out of a check of an animation that took a
  loop of screenshots on a second connection, a picture every 70 ms with each one
  waiting on the GPU, and a script to find the frames that had moved. A pair and not one
  command with a length, by the user's word: the length is not known when a recording
  starts, and a pair ends it after a wait. So a recording outlives a command and is the
  channel's, like a held key or a pad: one at a time, and any connection ends it.
  It was on CF's own H.264 encoder (`cute_video.h`) for a few hours and moved to ffmpeg
  the same day by the user's word. Measured in the game at 800 by 600, on Linux, where
  CF has no hardware encoder: its software one took 0.19 s a frame, and CF's call for
  the bytes blocks until every frame is encoded, so the end of a lossy recording stopped
  the game for 12 s for each second recorded; lossless kept up at 45 MB a second, in
  4:2:0 all the same; and its worker thread allocates through CF's allocator, which
  bgame overrides with functions of the module, so a reload had to wait for the end.
  ffmpeg encoded the same frames in 1 to 3 ms each (libx264 at two presets, NVENC).
  The core calls the unit every frame before it runs the connections, so what is
  recorded is every frame finished from the one of `video_start` to the one before
  `video_end`: the canvas there holds the last finished frame, as for the screenshot,
  and dear imgui is not in it for the same reason. Each frame is a readback of its own,
  up to eight in flight and taken in order as they complete, so nothing waits on the
  GPU. A frame of the game is a frame of the video: nothing is paced by time, which is
  what the channel counts in everywhere else (`wait`, `timeout`), and the rate is only
  what the file plays at, so a display faster than it makes a slow video. Nothing is
  dropped either, and there is no queue: a write to the child's pipe does not block
  (with the reader asleep a write of 8 MB came back after 64 KB), so a frame is written
  in a loop that sleeps 50 microseconds while the pipe is full, and the game waits for
  an encoder slower than it. Two seconds without a byte taken kill ffmpeg and cut the
  recording. 8 MB went to a reading `cat` in 2.9 ms, and 120 frames of the game took
  2.02 s with a recording and without.
  The arguments are fixed and the path's extension chooses the format, as ffmpeg does.
  The input is `rgb0`: the canvas's alpha is whatever blending left there (the
  screenshot writes it as opaque for that). The output asks for `yuv420p`, which H.264
  needs to play everywhere and which ffmpeg replaces by itself for an encoder that
  cannot take it (PNG got `rgb24`, GIF `bgra`). So one set served `.mp4`, `.mkv`,
  `.mov`, `.webm`, `.gif` and a pattern of numbered PNGs (`frames/%04d.png`). The PNGs
  are the frames themselves, one of them identical pixel for pixel to a screenshot
  taken in its frame; H.264 is lossy and 4:2:0. An odd width or height fails in libx264
  and comes back as ffmpeg's message. The path is `video_start`'s, since ffmpeg writes
  as it goes, and the rate comes after it, being optional, by the user's word: a number
  after the last space is the rate, so a path that ends that way cannot be given without
  one. ffmpeg's stderr is piped too and read every frame, since a pipe nobody reads fills and blocks the child; its first line
  is kept for the answer, ffmpeg saying the cause first and the generalities after.
  The end is the unit's, not the command's. `video_end` asks for it and is polled until
  it is over; the unit's update takes the readbacks still in flight, closes the pipe and
  asks whether the child has exited. So the game goes on while ffmpeg finishes the file
  (0.05 to 0.1 s for H.264, 0.7 s for VP9), and a connection that closes meanwhile
  changes nothing: the file is finished and the next `video_end`, anyone's, gets the
  answer, while a `video_start` over an answer nobody took discards it. A polled command
  has no cleanup section, which is why the work is not in it. A stop of the channel
  closes the pipe and waits for ffmpeg, two seconds at most before killing it, so
  quitting in the middle leaves a finished file of what was recorded. A reload needs
  nothing: the process and its streams are SDL's, in the host, the frame's buffer is on
  the heap, the state is persisted, and no thread runs the module's code. A canvas of
  another size stops the recording there and the answer says so.
  Checked in the game that day: the errors (an end without a start, a second start, bad
  arguments, a directory that is not there answered with ffmpeg's own line, ffmpeg not
  on the PATH answered at the start); the counts answered equal to the ones `ffprobe`
  counts in the files of all five formats; a member's bump in the dungeon, 107 frames
  in 1.92 s as an `.mp4` of 129 KB, and 47 PNGs of the next one; a recording across a
  reload, 42 frames and a file that plays; the end asked and the connection closed 0.1 s
  later, then `video_start` refused while ffmpeg finished and the answer given to
  another connection 2 s on; a quit during a recording, a file of 61 frames that plays
  and no ffmpeg left behind; CF's memory at the exit what it is with no recording, after
  a finished one and after a quit in the middle. Not tried: a resize, an ffmpeg that
  stops reading, a canvas that is not four bytes a pixel, any platform but Linux.
- The UI is dumped by a fourth unit, `src/rc/ui.c`, on the public inspect and focus
  calls alone, the ones the inspector draws from: nothing of it needs the app, since
  bgame's UI has one tree and reads it back without a frame. What a command sees
  between two frames is the tree of the frame that ended last, because the end of a
  frame makes its tree the previous one. The tree is a data dump: JSON, an array with
  an element a line in declaration order, so the lines joined are one document and a
  line without its comma is an object by itself; the depth and the count of
  descendants give the shape back. Boxes stay in UI units, as the code declares them.
  A client that wants to point at one scales by the window's size over the root's box,
  which is the UI's space stretched over the window. An id is written as sixteen hex
  digits in a string, a 64-bit number being more than a JSON reader need keep. A
  field that says nothing is left out (no name, no composite, no outlet, no problem,
  not focused, not hovered). Since 2026-11-30 an element also has what remote control
  needs to drive it, each left out when it says nothing: the focus kind, the focus
  flags by name, the claims as a number, since the bits are the app's, the transition
  phase when it is not idle, `exiting` as declared, `draws`, the content's debug name
  (`content` was taken by the box), and `description`, what the content says of itself
  (`ui-composites-inspector.md`). Every frame keeps it, so both dump commands answer at
  once. Checked in the game on 2026-11-29: 12 elements
  in the menu and 68 in the dungeon (15 KB, under 20 ms), parsed whole and line by
  line, depths agreeing with the counts, the hovered mark following the pointer and
  the focused one the keys, and a click aimed at the box of the element named New Game
  starting a run.
- An element is named over the channel by its id as the dump writes it and by nothing
  else: there is no path syntax. A name is free text (the game has an element called
  `HP/MP`), so a path would need an escape, and a client could not hash one into an id
  either, since outlets and pushed ids are scope levels that are not elements. Walking
  the dump by names is the client's, in its own language, where a path is a list. The
  id is a hash of names with a fixed seed, so it stays the same until a declaration's
  names change, and a command looks it up in the frame it acts in, so no box is stale.
- The waits on an element and the click on one came out of a measurement on
  2026-11-30: of three plain clicks sent to a game, each answered `ok`, two did
  nothing, one on a dialog's button while the dialog faded in and one on the menu
  behind it while it faded out, and nothing in the dump showed either fade. Settled
  does not mean that no transition runs: a moving element takes input (a node is
  unhoverable only while entering or exiting), and a wait on the whole tree is held by
  anything that enters or leaves anywhere. So a wait is on one element, by the rules
  the library goes by. `ui_wait_ready` answers once the element is in the last tree,
  neither it nor an element around it is entering, exiting or declared exiting, and no
  modal is leaving, which the unit reads off the tree as the library does: an element
  with the modal focus flag that is declared exiting or sits under one that is. The
  rule is restated there and not asked of the focus tree, since nothing but remote
  control would ask (a public query for it was added and taken out the same day), so
  a change to how focus finds a leaving modal is made in both places. An element not
  declared yet is waited for, a dialog about to open
  being the use, and the disabled flag is not looked at, the dump has it.
  `ui_wait_gone` is the wait after a close: a leaving modal answers every input for
  exactly as long as it is declared. Both are polled and end by the connection's
  `timeout` or not at all.
- `ui_click` needs neither wait. It moves the pointer to the middle of the element's
  visible box, scaled by the window's size over the root's box, and presses only once
  the library says a press would land: CF has the pointer there, the element is in the
  chain under the pointer, and the nearest focus target from the element up is the
  hovered one; for an element with no target around it, that no modal is leaving.
  That one answer covers a fade, an element under another, a leaving modal, a disabled
  target and a pointer dear imgui holds. It gives up after `RC_ACK_FRAMES` like the
  other inputs, and the `err` has the innermost element under the pointer and the
  hovered one, zero for none. The pointer is moved again only when it has left the
  box, so a gliding element is followed without a motion every frame. The click on a
  container is a click at its middle, which may be a child's. The aim is
  the UI unit's, polled with its own state, and when it lands the call is handed to
  the input unit, which spawns `click`'s coroutine on it; a polled command may spawn on
  a later step, and the state of the aim, in the same bytes of the call, is done with
  by then. So the click is the input unit's alone and it holds no element. Checked in
  the game that day, 55 checks over a
  fresh game and one with a save: the new fields and the descriptions of the menu, the dialog
  and the dungeon (41 of 68 elements say something), the usage of the three commands,
  both waits on an element that is there, one that stays and an unknown id, a disabled
  button and a button under a dialog refused after two seconds with what is there
  instead, a click aimed at a label inside its button, the fade in and the fade out
  seen in the dump, `key escape` and a click on the menu behind in one write (0.6 s,
  the dialog open again), a `ui_wait_ready` on the menu's button behind a leaving
  dialog answered when the dialog was gone (0.3 s), a dialog opened and confirmed in one write (0.4 s, the run
  started), and the dump and a wait after a real reload. Not tried: a window whose UI
  zoom is not one, where the scaling does something.
- Not there yet: the Windows transport, an event that knows its scene, so that its
  retained line does not outlive the scene, and a dump of dear imgui with a click on a
  widget.
