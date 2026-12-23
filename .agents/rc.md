# Remote control

- `bgame_rc` (`<bgame/rc.h>`) is a line protocol for driving a running game from
  outside. Which commands and events a game has, and what each takes or sends, is asked
  of the running game with `help`, as a symbol's place is asked of clangd: no note lists
  them, since the registrations in the running code are the list and a copy of it goes
  stale with the next one. A note on a command or an event keeps what its help line
  cannot say: why it is polled, what it is ordered with, what it does across a reload.
  `help <name>` answers with the file and line of the registration, so the code of a
  command or the emit of an event is one read away from the connection. The line is the
  registration's last, where the compiler puts `__LINE__` for a macro call over several
  lines. The game starts it when launched with `--rc`, or `--rc=<path>` for a socket at
  a path, and not otherwise. The app places every call, as with scenes: `bgame_rc_start`
  once (whether to is the app's decision, from an argument or the environment),
  `bgame_rc_update` each frame before the scene's update, `bgame_rc_stop`, and
  `bgame_rc_check_reload` / `_before_reload` / `_after_reload` next to the scenes'
  three. Without a start every one of them does nothing. The stop goes before the scene
  stack is cleared, so a command still running is cancelled while its scene is alive.
- The commands are not a closed set. When driving or checking a game needs something the
  channel cannot do, the command is added, here when any app could use it and in the
  game when it is the game's, by the user's word: not a hook in the game behind an
  environment variable, not a preloaded library, not a checklist handed to the user. A
  command stays and the next check has it.
- The protocol: one message is one line. A client sends a command's name and, after it,
  whatever the command reads as its arguments. Every line from the game says what it is:
  `| ` for a line of the running command's output, `ok` or `err` (a short value or the
  reason may follow) for its end, `! ` for an event: the greeting every connection gets
  (`rc_open_connection` writes it) and the events it subscribed to. The commands of one
  connection run one at a time in the order sent, so a reply needs no tag and a client
  may send several lines at once; doing two things at once is a second connection
  (`RC_MAX_CONNECTIONS` at most, and one too many waits to be accepted). Closing a
  connection cancels its command. A half close, the write side shut down, lets what was
  sent finish and then closes, which is what a one-shot client that pipes a script in
  does. A line longer than `RC_LINE_MAX` allows is answered with an `err`.
- A command is a registration (`BGAME_RC_COMMAND`), found by name on every step, so one
  that is polled lives through a reload with nothing to do. `.run` has three answers:
  `OK` or `ERR` at once; `PENDING`, to be called again on the next update
  (the render clock of `bgame_rc_clock` counts them, `bgame_rc_state` is zeroed bytes
  that last for the call); or a coroutine spawned on the call's own slot with `bgame_rc_spawn`, resumed
  from then on instead of `.run`, the first time in the same update. `bgame_rc_spawn` is
  a statement, since `bco_spawn` is one, so `return BGAME_RC_PENDING` follows it. A
  coroutine reports through `bgame_rc_ok` / `bgame_rc_err` and returns nothing, because
  the caller cannot read a typed result without a ref to the coroutine; ending without
  either is ok. The slot is the channel's, so its three hooks manage every coroutine
  whoever defined it: a veto at the plain yield it is parked at, the begin, the end, and
  `err interrupted by a reload` for one whose point the new code no longer has. A cancel
  is `bco_terminate`, so the cleanup section runs.
- A command reads its arguments with the reader (`bgame_rc_make_reader`), whose first failure
  sticks: the reads after it give 0 and a loop on `BGAME_RC_ARGS_MORE` ends, so one test
  of `bgame_rc_args_state` before the values are used covers every argument. The test is
  `!= BGAME_RC_ARGS_DONE` and not `== BGAME_RC_ARGS_ERR`, since an extra argument leaves
  the state at `MORE`. An argument is a whole word. What is the rest of the line (a text, a path, a
  name) stays with `bgame_rc_args`, and so does `video_start`, whose path may have spaces
  and whose rate is therefore looked for from the end.
- Its state is on the heap with only the pointer persisted: a persisted static is copied
  into the new module's variable, so its address moves, and a coroutine holds its call
  as an argument.
- A command of one scene is `BGAME_RC_SCENE_COMMAND(scene, name, ...)`, the scene named
  by token, so one that is misspelled, or not declared in the unit, does not compile; in
  the scene's own file it is `SCENE_RC_COMMAND(name, ...)`, named so because a game may
  have commands of another kind, a console's. It runs only while that scene is the
  current one and is refused in any other, so its code reads the scene's variables and
  argument with no guard of its own. The scene is a condition, not a namespace: the
  names stay one flat list, and `help` shows every command, a scoped one with its scene,
  whether it can run now or not, since a client reads the list once and as a rule at a
  menu. Current, and not merely in the stack: a suspended scene does not update, so a
  wait on it would never end, and a coroutine parked at a plain yield would hold a
  reload back for as long as the scene above it stays.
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
- The scenes are navigated over the channel by the manager's four calls as commands: a
  switch, a push, a pop and the restart of the current scene. The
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
  still made. All are polled, and the expected name they keep is interned, which the
  host keeps, so a reload has nothing to carry.
- `scene_wait <name>` answers once that scene is the current one and no change is
  pending: a scene about to end is not waited for. It is the wait of a client that
  cannot read the retained `scene` event, a script sent line by line, and with a
  `timeout` it is the check that an input leads to a scene: the click, the wait, and
  the `err` of the timeout is the failure. A level answered by a reply, as
  `wait_reload` is against `reload`. An unknown name is refused, since the wait could
  not end. Two limits: a wrong scene shows as the timeout only, since a way to a scene
  may lead through another, and a restart is not seen, the name being the same before
  and after, which the event does show.
- `scene_list` prints the scenes that are not in the stack in the order of the link,
  which means nothing. The depth counts the scenes, not the slots: an app that pushes
  its first scene leaves the slot under it empty.
- Checked in a driver with scenes that record their hooks and a command that stalls the
  loop so that two connections' lines meet in one update, and in the game, a real reload
  included.
- A connection can limit its commands with `timeout`: a command still pending that
  many seconds after it began is cancelled as a closed connection cancels it, cleanup
  section and all. A limit is in seconds and nothing else, by the user's word: a game
  may have no fixed timestep or another rate of it, so a count of updates or renders is
  no length of time from one game to the next, and a count of updates never runs out in
  an app that does not step. It took a unit like `wait` for a while, and nothing had a
  use for a limit in the other two.
  The limit is the connection's, not a command's and not the channel's: a script sets it
  once, a second connection waits as long as it likes, and no command carries a limit of
  its own for the case that it never ends (the input commands keep theirs, which is
  shorter and names the key that was not seen). There is none until one is set, so a
  long wait is what it was; once set nothing is exempt, a wait longer than the limit
  included. A limit can only fire in an update of the channel, so it ends a command no
  sooner than asked and later by up to a render. It was a count of frames at first, a
  limit in seconds ending every pending command of a game held in a debugger the moment
  it went on; the seconds clock's cap on one render is what answers that. It
  also lets go of a reload that a coroutine parked at a plain yield holds back. The
  limit is in the channel's state, so it lives through a reload, and is zeroed when the
  connection closes, since the next one takes the slot. Checked in the driver and in the
  game, a real reload included.
- Checked the same two ways, a command of one scene: the driver with two scenes and
  commands of each, the game with commands of the menu and of the dungeon added for the
  test, a real reload included.
- What becomes of a newline is the stream's: `rc_write_output` for a `bgame_rc_print`,
  `rc_write_result` for the value of an `ok` and the reason of an `err`,
  `rc_write_event` for an emit.
- An event is a registration too (`BGAME_RC_EVENT`, `BGAME_RC_DECLARE_EVENT` for a
  header), named by token like a scene, so a misspelled one does not compile.
  `bgame_rc_emit` is one line and goes to the connections that subscribed to the event;
  with nobody subscribed the arguments are not evaluated, and `bgame_rc_subscribed` is
  for a caller that prepares something costly first. Without a start it does nothing. An
  emit is for the main thread only: it writes into the connections' buffers with no
  lock. A line reaches the socket when `bgame_rc_update` flushes, so one emitted during
  the scene's update leaves on the next frame.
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
  instead of running the new code on the old allocation. A change of layout that keeps
  the size is not caught.
- What `help` does not say about bgame's own events. `log` is every line of the log down
  to trace, from a blog logger added at the start and again after every reload, since
  `bgame_log_init` sets blog up anew in each module (blog cannot remove one, so a flag
  silences it after a stop). `subscribe` takes no level and the channel filters nothing,
  by the user's decision: every line starts with its level, so a client drops what it
  does not want, behind `socat` with `grep -v '^! log \(trace\|debug\)'`, and on a local
  socket a filter in the game would save nothing worth its state per connection. What
  was weighed against it: a line is formatted for every subscriber's sake whatever its
  level, and a line from another thread is queued with nobody subscribed, so unwanted
  ones can fill the queue ahead of wanted ones. On the main thread with no line being
  written it emits at once, which keeps a log line in order with the other events. A
  line from another thread, or from a formatter while a print or an emit is being
  written, goes into a fixed queue (`RC_LOG_QUEUE_MAX`), emptied by `bgame_rc_update` and
  before a reload; past its size lines are dropped and counted, and one warning says how
  many. The logger formats with `snprintf` and never logs. `reload` begins in
  `bgame_rc_before_reload`, pushed to the sockets right there since no update runs until
  the new code is in, and ends last in `bgame_rc_after_reload`, so the app's order of the
  hooks decides what a client sees between the two. It is not retained: `wait_reload` is
  the wait without a race. `scene` is sent after every switch, push or pop has run its
  hooks.
- The channel counts the hot reloads it went through, from zero at its start, so a stop
  and a start begin again. `wait_reload` is the wait for a reload after an edit of the
  code. It waits on the count, a level, where the event is an edge: it is right whenever
  it is sent, while a client that subscribes after the build has ended waits for a line
  that has gone by. Its `ok` carries the count, so `wait_reload 0` asks for it and a
  script reads the count, writes the source and waits for one more. It is polled, so it
  lives through the reload it waits for with nothing to do, and on a connection
  subscribed to `reload` both event lines come ahead of its `ok`. The count says that a
  reload ended, not what was in it: a watcher builds on a write and again for what was
  written meanwhile, so a script that wrote several files can be answered by a reload
  that has only the first. A build that fails is no reload, and the wait then ends by
  the connection's `timeout` or not at all. Checked in the driver with a command that
  runs the three hooks and in the game across real reloads.
- `quit` ends the app, and it is the window's close button: `cf_app_signal_shutdown`, so
  the frame of the command is finished and the app's `cleanup` runs as on any exit. It
  asks nothing of the app, which is why it is bgame's: whatever an app must do before it
  ends, closing the window already needs in `cleanup`. Its `ok` leaves in the update of
  the command and the channel is stopped a frame later, by the app's `bgame_rc_stop`, so
  the end of the connection, and the socket's file gone for a path, say that the app has
  stopped. A line queued behind it on the same connection still runs in that update, and
  whatever is pending then, there or on another connection, is cancelled by the stop and
  never answered. It was written as the game's command and moved here by the user's
  word. Checked in the game, no test: from the menu and from a run, with commands in
  flight on other connections. The headless driver of the protocol checks has no CF app,
  so the command that ends it has a name of its own and bgame's `quit` is never sent
  there.
- The transport is behind `src/rc/internal.h`. Linux (`src/rc/linux.c`) is a Unix
  socket: abstract and named `<company>/<name>/<index>`, the first index that binds,
  when the app gives no endpoint, a path when it does. The bind is the probe, so no PID
  is in the name (a PID is a number per namespace). An abstract socket leaves no file
  behind and is scoped by the network namespace, which an agent's sandbox shares with
  the host while its `XDG_RUNTIME_DIR` is its own; it has no permissions either, so a
  peer of another user is refused at accept. A path that nothing answers on is a stale
  file and is replaced, and the file is removed at stop. Every other platform gets a
  start that warns and answers false; `src/rc/windows.c`, a named pipe, is not written.
  The layer also connects, for a client in another bgame app (`bgame-inspector`), and
  `bgame_rc_endpoint` names what was bound in the form a client takes, `@` before an
  abstract name.
- Checked two ways, no standing test: a headless driver linked against `libbgame.a` with
  a Python client for the protocol and the events, and the real loader and the game for
  a reload. A unit of such a driver that defines a coroutine is compiled with
  `-DBGAME_RELOADABLE=0`: the entry point of a coroutine that bsfn never bound is NULL,
  which `bco_spawn` asserts on and, without asserts, `bco_resume` calls.
- Injected input is a unit of registrations, `src/rc/input.c`, on rc's public API alone:
  it is in every app because `add_bgame_app` links bgame whole. It knows nothing of the
  UI. What another unit of remote control builds on is the `bgame_rc_input_` calls. An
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
  function of `cute_input.cpp`, so the unit has a copy of it turned around, `rc_sdl_key`,
  each `case` with its two sides swapped, to be redone when CF's key list changes. The
  copy tests the `case`s before the pass-through of everything below 127, the other way
  round from CF, because CF's own numbers 123 to 126 (caps lock, F1 to F3) sit inside
  that range. `SDL_GetScancodeFromKey` then answers the scancode of the current layout.
- A press and its release must reach CF in different pumps, since it overwrites the
  state within one, so a tap and a click are coroutines that wait for CF's own state at
  each edge: the release goes out once `cf_key_down` (`cf_mouse_down`) shows the press,
  and the command answers once it shows the release, so the next command's press cannot
  share a pump with it either. A coroutine is resumed before the scene's update, so by
  the time it reads the key down the frame that pumped the press has ended and the app
  has polled it. The release is also in the cleanup section: a tap cut short by a
  closing connection still releases, which a polled command, never told of its cancel,
  could not do. A chord presses each key once the one before reads down, in order, and
  releases them together: with the modifier and the key down in the same pump the game's
  mode on the held modifier never saw the key, as no hand would do it. A wait gives up
  after `BGAME_RC_INPUT_ACK_SECONDS` with an `err` that names the
  key, and what was pressed is released: a key something else let go of first, or one CF
  maps back to another key, would otherwise hold the connection for good. `hold` and
  `release` wait the same way, by the user's word: `hold` answers once every key reads
  down and `release` once every key it let go of reads up, so what a script sends next
  is in a later pump with no wait of its own between them. They answered at once at
  first, and a `hold` and a tap, or a `hold` and its `release`, could meet in one pump.
  A `hold` that gives up, or is cancelled before the app saw it, lets go of what it
  pressed. A `release` of every held key finds CF's keys through the names, the way
  back from a scancode being CF's own.
  What a command pressed is remembered across a reload, so a hold is not pressed twice,
  a tap of a held key leaves it down, and one command lets go of everything a dead
  client left held; rc has no notice of a closed connection for a command that has ended
  and was not given one for this.
- The channel has three clocks and everything that counts names one, by the user's
  word (`bgame_rc_clock_t`): updates, one for each step CF ran (`rc_count_updates`), of
  which a render holds none, one or several under a fixed timestep; renders, one for
  each update of the channel; and seconds. CF pumps the events in a step, so updates are
  the clock of everything the app reads, renders that of what it draws, the UI's tree
  included, and seconds that of anything that takes time, since neither count is a
  length of time across games. Seconds are real ones added up a render at a time, and a
  render adds no more than `RC_UPDATE_SECONDS_MAX`: a game that stood still, in a
  debugger or stopped by a signal, has lost that much and not the whole stall, so a
  wait or a limit in seconds comes no sooner than asked and never all at once when the
  game goes on. A call reads a clock since it began (`bgame_rc_clock`), as a `double`
  for all three, and never counts an update that ran before it. `wait` takes an
  amount and the unit (`updates`, `renders`, `seconds`), and there is no wait without
  one, so that no script means the wrong clock; `timeout` takes seconds. Nothing in C
  reads the other two clocks: they are a script's counts, of pumps to let pass and of
  frames to let the app draw, not lengths of time. The input commands' waits for
  the app, the gamepad's and `ui_click`'s among them, give up in seconds, by the
  user's word. They counted updates at first, as what they wait on changes in a pump,
  but the count only ever meant a length of time: it never ran out in an app that does
  not step, which then held the connection with no limit set, and was some tens of
  milliseconds without a fixed timestep at a high rate, too short for an element's
  transition or a gamepad that attaches. The limit has to stay above two of the seconds
  clock's caps on a render: an edge takes two renders to be seen, and under two caps a
  game that stood still could give up before them.
  There was one count of renders at first: on a compositor that did not throttle, at
  some thousand frames a second, the eight frames a script waited between a `hold` and
  a tap were a quarter of a step, the modifier and the key met in one pump, the game's
  mode on the modifier found the key already down and took no press, and it read as a
  game that refused the input; the frames an input command gave the app were a few
  steps. A 75 or 144 Hz monitor differs from the step the same way. Tried on the way
  and not kept: a count of the renders in which the app had updated, which is neither
  clock; two accessors and two wait commands, one a clock, where the clock is now an
  argument and a unit; a limit that could not be in seconds. The limit is answered as a
  whole number or to bfmt's default digits (`rc_format_seconds`): more digits print the
  error of its float conversion, 0.83 as 0.829999999329448. Checked in the game, each
  clock against the wall clock in a wait, a wait and a limit in seconds
  over a game stopped by a signal for longer than them, and the keyboard, gamepad and
  UI commands' waits by scripts; and in an app that only updates the channel, with no
  CF loop, where the update clock stands still and the other two serve. Not tried: a
  display far from the step's rate since the split, and CF without a fixed timestep,
  where an update is a render that stepped.
- An edge of an input costs two renders, not one: CF runs on SDL's main callbacks, so
  an event pushed in one iteration reaches CF's queue before the next and is pumped
  there, and the channel sees it the iteration after. A script that counted one render
  an edge was right before that and is the kind of count the waits on CF's state
  replace.
- An input lands when the app is ready for it, like a person's: the game keeps a press
  for a short time only, and a tap sent while it still played a turn or started a run
  was dropped. A wait on the game being idle is the remedy, and it is the game's to
  write, as a command of the scene that reads the input, since only that scene knows
  when it does; the game has one. A `wait` of some updates is the stopgap for an app
  without it.
- Why the waits: a tap first released a frame after its press, and a frame apart is not
  a pump apart. CF pumps the events and updates the bindings in its update callback,
  which `cf_update_time` calls once per fixed step for an app that set a fixed timestep,
  not once per rendered frame: a frame that runs no step pumps nothing, the release of
  the next frame joins the press in the queue, and the one pump that follows handles
  both, so the key was never down. Frames without a step come with uneven frame times,
  after a hitch above all, and `screenshot` waits on the GPU and makes one. Measured in
  a game with a 60 Hz step: with a screenshot before each tap 5% of the frames ran no
  step and half of the taps were never seen as just pressed, every one a press delivered
  in a frame with no step and its release in the next; without one every frame ran one
  step and every tap landed. With the waits, under the same screenshots, every tap,
  click and chord landed. A person's press spans several steps, so for one this takes a
  press shorter than a step or one that falls whole inside a hitch: the cure for that is
  in CF, a pump per frame or a press edge that survives its release, and was not looked
  at.
- A drag is `mouse_hold`, then `pointer` moves, then `mouse_release`, which wait for CF's
  button state as `hold` and `release` do for keys; a motion pushed while a button is held
  carries it in its state. A wheel turn leaves no state in CF to read back, since CF
  clears the wheel each pump, so `wheel` answers once its event has left SDL's queue, as
  `text_input` does. A pointer moved onto a spot and a wheel or a press sent in the same
  update reach dear imgui before it has seen the pointer there: its `WantCaptureMouse` is
  still the last frame's, so a script waits a render between the two.
- Checked in the game with these commands alone, no preloaded library. Not tried:
  relative mouse mode (free look, the radial's grab).
- Text is `text_input`: one pushed `SDL_EVENT_TEXT_INPUT` with the rest of the line,
  which dear imgui and CF's input text both take from the pump. A pushed event does not
  need SDL's text input started, so it types whether or not a field asked for it, and
  into nothing when nothing has the keyboard. The event carries a pointer and SDL copies
  none of a pushed one, so the text is the call's own line and the command stays pending
  until the event has left SDL's queue, asked with `SDL_FilterEvents` used as a scan: CF
  has no state to read the text back from, since an app may clear its input text every
  frame. Gone from the queue means taken: the pump hands the event to dear imgui and CF,
  which copy the characters, before it returns. The same scan removes the event in the
  cleanup section, so a call cut short leaves no event pointing at a line the next call
  overwrites. Answering only then also orders it with what follows: the `key return`
  behind it is pushed after the text was pumped. A push SDL refuses is an `err` at once
  with SDL's reason, since an event never queued looks to the scan like one already
  taken: SDL clears its error when an event filter dropped the event, so an empty reason
  is reported as that. What an `ok` says is that the event went through the pump, not
  that a field took the characters: with nothing holding the keyboard they are dropped
  and the answer is the same. Checked in the game, in a field of dear imgui. Not tried:
  a refused push, text into CF's input text, more than ASCII, a call cancelled before
  the pump.
- Dear imgui is driven by the same events and by nothing else yet. What works: a key, a
  click at a position (one outside every window took the keyboard from a field), text.
  What is missing is the half that bgame's own UI has: no dump, so a script knows where
  a widget is only from `imgui.ini` or a guess, no click on a widget by its name, no
  wait, and no picture, the screenshot being the canvas. A check worked around it by
  behaviour: a field focuses itself when its window appears, and who has the keyboard
  was read off whether a game key still did something. Two ways to the rest, neither
  written. Windows only: the context's window list, the focused window, the active id
  and the capture flags are in `dcimgui_internal.h`, which CF ships, enough for a dump
  of windows and a query of who has the keyboard. Widgets: dear imgui calls
  `ImGuiTestEngineHook_ItemAdd` and `_ItemInfo` for every item, with its id, box, label
  and status, when built with `IMGUI_ENABLE_TEST_ENGINE` and the context's
  `TestEngineHookItems` set; a unit that defines those hooks, in C++ since they are C++
  symbols, could dump the items of the last frame and aim a click at one by label, as
  `ui_click` does, without the test engine library itself. The define has to reach CF's
  build of dear imgui, which is CF's and off today.
- Gamepads are a unit of their own, `src/rc/gamepad.c`. The channel has its own, each an
  SDL virtual joystick of the gamepad type: a device inside the process's SDL, which no
  other process sees, and which CF opens and gives a player like any pad. The device is
  there so that a pad has a slot: CF keeps buttons and axes per slot and drops the event
  of an id it holds no slot for. What a command changes is not the device's state but a
  pushed `SDL_EVENT_GAMEPAD_*` event with the device's id, as a key is a pushed event:
  SDL drops a joystick's press while the app has a window and no keyboard focus, and a
  window in a headless compositor never has it, nor has a game left in the background
  while a terminal sends the commands. Tried in a bare SDL program: a press set on the
  device (`SDL_SetJoystickVirtualButton`) never came under headless weston and came on
  the sandbox's display, where the window was focused; a pushed event came both times.
  The device's own state stays at rest, and nothing reads it, since CF builds a pad's
  state from events alone.
- A gamepad is plugged in and unplugged by a command, never at the start and never by
  the first press, because a plug is an event the app sees and it decides the slots. CF
  gives a new pad the first free player and never moves one, so a pad plugged in behind
  a real one is player 1, which an app that reads player 0 ignores, and one plugged in
  first holds player 0 against a real pad that comes later, which then keeps its player
  even after the unplug, until it is plugged in again. The plug answers with the player,
  once CF has one for it: CF takes a pad in the pump after its attach and an event
  before that is dropped, so the wait is in this one command. The unplug answers once CF
  has let go, since CF fills slots before it frees them in a pump: an unplug and a plug
  sent together would otherwise find the old slot still taken. An unplugged pad needs no
  release, CF zeroes the slot. Which slot is rc's is asked without the pad's name: CF
  has opened the device, SDL has a player index for its id, and CF says that player is
  connected. The name was the first test and failed for every pad but the first: SDL
  finds a virtual pad's mapping by a GUID that carries nine characters of the name, and
  the gamepad's name is the mapping's, so pads whose names differ behind the ninth
  character all read as the first one plugged in. Hence the index is at the name's
  front. A plug is refused when SDL's gamepad subsystem is off, which an app on CF never
  is; the attach crashes inside SDL there.
- The index of a gamepad is rc's, not CF's player: it is the script's name for the pad,
  while the player follows from the order of the plugs and from real pads. Which one a
  connection's commands act on is the connection's (`gamepad_select`), so a script with
  one pad never names it and two connections drive two pads at once. That selection is
  in the core's connection (`bgame_rc_gamepad_selection`), zeroed when it closes: a unit
  of commands is not told of a closed connection, and the next one takes the slot. The
  pads themselves are the channel's, like held keys: any connection drives or unplugs
  one, a reload keeps them (the devices and CF's slots are the host's, the ids and the
  held buttons are persisted), and a stop unplugs them all.
- A button and an axis are named as CF names them, from `CF_JOYPAD_BUTTON_DEFS` and
  `CF_JOYPAD_AXIS_DEFS`, and CF's numbers are SDL's, since it passes the event's number
  through: no map back as the keys need. A tap has the waits of a key tap for the same
  reason, a pad's state being overwritten within a pump, and the same release in its
  cleanup; a hold is not pressed twice and a tap of a held button leaves it down.
  `gamepad_hold` and `gamepad_release` wait as the keyboard's do, by the user's word,
  having answered at once at first: a hold until every button reads down, letting go of
  what it pressed when it gives up or is cancelled, and a release until what it let go
  of reads up. A release of everything also puts every axis back and waits for CF to
  read them at 0, as a line that sets an axis does. An
  axis is a level: it stays until set again, and a line sets several at once, because a
  stick is two axes and a frame between them is a direction nobody asked for, which a
  radial reads as a selection. The command answers once CF reads the values, so two
  lines are a trigger's press and release in two pumps.
- Checked in the game with `gamepad.py` of the game's scratch checks, in a headless
  compositor and again on the sandbox's display, a real reload and a `quit` with pads
  plugged in included. A press sent straight behind another did nothing in the game,
  from a pad as from the keyboard, as a tap or as a hold: the game takes no second press
  while it plays the first, which is the game's and a wait for it to be idle between the
  two answers. Not tried: a real pad beside a virtual one (the sandbox has no
  input devices), a ninth pad, any platform but Linux.
- The screenshot is a third unit of the kind, `src/rc/screenshot.c`: a readback of the
  app canvas, started in the frame of the command. `bgame_rc_update` runs before the
  scene's update, so the canvas then holds the last frame that was finished. The command
  is a coroutine that waits for the copy at a named point and destroys the readback in
  its cleanup section, so a closed connection frees it and writes no file. Dear imgui is
  not in the picture, because CF draws it after the canvas is blitted to the window; a
  capture by the compositor is the way to see it. The alpha is written as opaque: the
  canvas keeps whatever the blending left there while the window shows the stored colour
  as it is, so the file would otherwise look washed out in a viewer that honours it. The
  PNG is written with stdio, not PhysFS, which resolves a write against the write
  directory: the path is the client's, absolute or from the game's working directory,
  since an agent's sandbox shares only the project's directory with the host. The size
  in the reply is the canvas's, which is the window's only while the two are the same.
  Checked in the game by its pictures, one against a capture by the compositor with dear
  imgui open, with two connections at once and with a cancelled one.
- A video is another unit of the kind, `src/rc/video.c`: `video_start` and `video_end`
  around what is to be seen, every frame piped raw to an `ffmpeg` child process. It came
  out of a check of an animation that took a loop of screenshots on a second connection
  and a script to find the frames that had moved. A pair and not one command with a
  length, by the user's word: the length is not known when a recording starts. So a
  recording outlives a command and is the channel's, like a held key or a pad.
  ffmpeg and not CF's own encoder (`cute_video.h`), which it used at first. On Linux CF
  encodes in software, about 0.19 s a frame at 800 by 600 against ffmpeg's 1 to 3 ms,
  and CF's call for the bytes blocks until every frame is encoded, so the end of a
  recording stopped the game for 12 s for each second recorded. Its worker thread also
  allocates through functions of the module, which made a reload wait for the end.
  The unit runs before the connections, so a recording holds the frames finished from
  the one of `video_start` to the one before `video_end`, the canvas there being the
  last finished frame, as for the screenshot. A render of the game is a frame of the
  video; the rate is only what the file plays at. No frame is dropped: a write to
  the child's pipe does not block, so the unit retries until the frame is in, and the
  game waits for an encoder slower than it. At 800 by 600 it did not have to: 120 frames
  took the same time with a recording as without.
  The arguments to ffmpeg are fixed and the path's extension chooses the format. The
  input is `rgb0` because the canvas's alpha is whatever blending left there. The output
  asks for `yuv420p`, which H.264 needs to play everywhere; ffmpeg replaces it by itself
  for an encoder that cannot take it, so the same arguments serve a video, a GIF and a
  pattern of numbered PNGs, and the PNGs are the frames exactly (one was identical to a
  screenshot of its frame). The rate comes after the path, being optional, by the user's
  word: a number after the last space is the rate, so a path that ends that way needs
  the rate given. ffmpeg's stderr is read every frame, since a pipe nobody reads fills
  and blocks the child, and its first line is the answer to a failure, ffmpeg saying the
  cause first.
  The end is the unit's work, not the command's: a polled command has no cleanup
  section, so a `video_end` whose connection closed would leave the recording half
  ended. The unit finishes the file by itself with the game going on, and the next
  `video_end`, anyone's, gets the answer. A stop of the channel also lets ffmpeg finish,
  so quitting in the middle leaves a file that plays. A reload needs nothing: the
  process is SDL's, in the host, and no thread runs the module's code.
  A web build leaves the unit out (`BGAME_RC_VIDEO_SUPPORTED`): Emscripten's SDL3 has
  no process API, so the unit does not link there, and a unit of bgame's is linked
  whole into every app. Another unit that needs a child process gets the same.
  Checked in the game: the error answers, the frame counts against `ffprobe` in five
  formats, a recording across a reload, a connection closed during the end, a quit in
  the middle. Not tried: a resize, an ffmpeg that stops reading, a canvas that is not
  four bytes a pixel, any platform but Linux.
- The window's size is a command, `window_size`, a unit of its own on the public API
  (`src/rc/window.c`). It came out of a check of a drawing that snaps to device pixels,
  which had to be seen at more than one zoom of a game's UI: nothing outside the
  process resizes a window on the sandbox's display, and until then every check of a
  UI said that another zoom was not tried. It asks CF for the size and answers once
  the window has it. The size is the window system's to give, so one that gives
  another (a tiling compositor, a size past the output) is an `err` that says the size
  the window has, after the limit the input commands give up by. The canvas and the
  UI's tree follow in the frames after, so a screenshot or a dump behind it waits some
  renders first. Checked in the game on the sandbox's display, three sizes and back.
  Not tried: a headless compositor, a size that is refused, any platform but Linux.
- The UI is dumped by a fourth unit, `src/rc/ui.c`, on the public inspect and focus
  calls alone, the ones the inspector draws from: nothing of it needs the app, since
  bgame's UI has one tree and reads it back without a frame. What a command sees between
  two frames is the tree of the frame that ended last, because the end of a frame makes
  its tree the previous one. The tree is a data dump: JSON, an array with an element a
  line in declaration order, so the lines joined are one document and a line without its
  comma is an object by itself; the depth and the count of descendants give the shape
  back. Boxes stay in UI units, as the code declares them. A client that wants to point
  at one scales by the window's size over the root's box, which is the UI's space
  stretched over the window. An id is written as sixteen hex digits in a string, a
  64-bit number being more than a JSON reader need keep. A field that says nothing is
  left out; `rc_format_node` writes them all. An element has its declaration whole
  under `config`, by the user's word: the dump had only what remote control drives an
  element by (its focus, whether it draws, `exiting`), each at the top of the element,
  and a check of a declared transform and floating z had to read them under a debugger.
  Zero is left out there as well, an object with nothing left in it included, which is
  why `rc_json_t` writes an object's key only when a field of it is written. A pointer
  is `true` when set, an address saying nothing to a client, and the claims are a
  number, since the bits are the app's. Beside its declaration an element has what the
  library made of it: its boxes, the phase of its transition, and `description`, what
  the content says of itself (`ui-composites-inspector.md`). What a transition has made
  of the transform in a frame is not there, the inspect calls not having it, so an
  opacity on screen is still read off a picture. Every frame keeps the tree, so both
  dump commands answer at once. Checked in the game: the dump parsed whole and line by
  line, a click aimed at the box of an element found by its name started a run, and an
  element's declared offset and z were read frame by frame through a shake, its fade
  and `exiting` as it left. Every kind of field was seen that way, not every field.
- An element is named over the channel by its id as the dump writes it and by nothing
  else: there is no path syntax. A name is free text (the game has an element called
  `HP/MP`), so a path would need an escape, and a client could not hash one into an id
  either, since an outlet is a level of the hash that is not an element. Walking
  the dump by names is the client's, in its own language, where a path is a list. The
  id is a hash of names with a fixed seed, so it stays the same until a declaration's
  names change, and a command looks it up in the frame it acts in, so no box is stale.
- The waits on an element and the click on one came out of a measurement: of three
  plain clicks sent to a game, each answered `ok`, two did
  nothing, one on a dialog's button while the dialog faded in and one on the menu
  behind it while it faded out, and nothing in the dump showed either fade. Settled
  does not mean that no transition runs: a moving element takes input (a node is
  unhoverable only while entering or exiting), and a wait on the whole tree is held by
  anything that enters or leaves anywhere. So a wait is on one element, by the rules
  the library goes by. `ui_wait_ready` answers once the element is in the last tree,
  neither it nor an element around it is entering, exiting or declared exiting, and no
  modal is leaving, which the unit reads off the tree as the library does:
  `rc_ui_modal_leaving` is the rule of `find_leaving_modal`, restated and not asked of
  the focus tree, since nothing but remote control would ask (a public query for it was
  added and taken out again), so a change to how focus finds a leaving modal is made in
  both places. An element not declared yet is waited for, a dialog about to open being
  the use, and the disabled flag is not looked at, the dump has it. `ui_wait_gone` is
  the wait after a close: a leaving modal answers every input for exactly as long as it
  is declared. Both are polled and end by the connection's `timeout` or not at all.
- `ui_click` needs neither wait. It moves the pointer to the middle of the element's
  visible box, scaled by the window's size over the root's box, and presses only once
  the library says a press would land, which `rc_ui_aim` asks. That one answer covers a
  fade, an element under another, a leaving modal, a disabled target and a pointer dear
  imgui holds. It gives up after `BGAME_RC_INPUT_ACK_SECONDS` like
  the other inputs. The pointer is moved again only when it has left the box, so a gliding element
  is followed without a motion every frame. The click on a container is a click at its
  middle, which may be a child's. The aim is the UI unit's, polled with its own state,
  and when it lands the call is handed to the input unit, which spawns `click`'s
  coroutine on it; a polled command may spawn on a later step, and the state of the aim,
  in the same bytes of the call, is done with by then. So the click is the input unit's
  alone and it holds no element. Checked in the game over a fresh game and one with a
  save, a real reload included. Not tried: a window whose UI zoom is not one, where the
  scaling does something.
- Not there yet: the Windows transport, an event that knows its scene, so that its
  retained line does not outlive the scene, and a dump of dear imgui with a click on a
  widget.
