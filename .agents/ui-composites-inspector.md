# UI: declaration locations, composites, the inspector and problems

- Every element carries where it was declared, and the line meant is the one a
  multi-line invocation ends on, where the children's block opens: the user's
  intention. So every macro that records a location is one plain function-like macro
  with `BUI_HERE()` in it, which is that line with clang and MSVC and the macro's own
  line with gcc, which gives a macro's name line whatever the macro's shape; nothing
  was found that gets the end line out of gcc (`__LINE__` or `__builtin_LINE()`, in
  any part of the macro, with macro tracking off). They were an object-like macro
  capturing `__LINE__` at its own token and handing the parentheses that follow to a
  second macro, which is the one way to get the first line from all three compilers
  and was built on the belief that it was needed for the end line; it also kept a
  helper from wrapping a macro. Measured with a three-line invocation compiled and run
  by each compiler, MSVC through msvc-wine with both of its preprocessors. A
  `__LINE__` the caller writes in the arguments is its own line with clang and gcc
  and the last line with MSVC. `BUI_CALL_WITH_LOC(fn_at, ...)` and
  `BUI_CALL_WITH_LOC_AND_CONFIG(fn_at, config_t, ...)` are the form for any
  function taking a location first, so a composite's macro is one line passing its
  arguments on.
  Content carries an optional `debug_name` for the inspector (`sprite`, `text`), not a
  location: goto definition from the declaration reaches the draw. The name, the file and
  the debug name are copied into the frame arena at declaration, because the inspector
  reads the previous tree before `bgame_ui_layout_begin`, which on the first frame after a reload
  is one the old module built: a literal of that module is gone, or reads as garbage where
  the new module landed.
  Only strings; the callbacks a node holds are called within their own frame.
  What a content shows is said by its optional `describe(out, userdata)`, for remote
  control and the inspector: a text writes its string, the raw one with its markup, a
  sprite its file and animation, the game's progress bar its fraction. It writes to a bfmt
  stream, so content with no string of its own needs no buffer and no rule on who owns
  one. It is called when the element is declared, by the rule of the other callbacks, in
  every frame, with no switch. A switch was built first, a request a reader made for the
  next frame, and taken out after a measurement: on the dungeon's tree of 67 elements, in
  a headless benchmark, keeping the descriptions cost 3.2 us a frame beside a UI pass of
  10 us with nothing drawn or measured, which is 0.02% of a frame at 60 Hz, and the switch
  cost every reader a frame of waiting and the library a call. The copies of the name, the
  two files and the debug name cost less still, so those are not switched either.
  Describing when the tree is read, in `bgame_ui_inspect_tree`, was turned down for
  another reason: the callback would run outside its frame, on what a scene may have freed
  in its cleanup. The text is read back as the inspect node's `description`, NULL when the
  content says nothing. The stream is the frame's one string stream, so a `describe` that
  calls `bgame_print` nests and loses its text. The inspector shows the description cut to
  a length (`ROW_DESCRIPTION_MAX`, `DETAIL_DESCRIPTION_MAX`), in the element's row and in
  the details; it was seen in the rows in the game, where the details line and a row long
  enough to be cut were not on screen. It shows a path through `bgame_project_file`,
  which finds the project root from the entry point as the log's init does
  (`BGAME_ENTRY_DEPTH_IN_PROJECT`); the editor command still gets the full path. The
  inspector's "Open" button goes to `bgame_open_in_editor`, bgame's and not the UI's so
  that any tool with a source location can use it, which logs `file:line` and runs the
  command in the `BGAME_EDITOR` environment variable when it is set. It takes a path
  relative to the project root as well, the form `ui_tree` writes, and resolves it
  (`bgame_project_path`) before the command or the web server sees it, since the server
  checks a real path (never through the clipboard: SDL3's X11 refusal of
  an unknown target leaves the target atom None, and an Xt client such as vim then
  discards the reply and waits out its 2 to 3 s timeout on every `+` read while the game
  owns the selection); `BGAME_UI_PICK_EDIT` documents its form and has templates for
  editors. The split into arguments comes first and each argument is then a template of
  its own with `file` and `line` bound, so a path with a space stays one argument and the
  syntax is `bfmt_template`'s. Nothing is reported for a bad template (it has no locale
  to report through): from the offending argument on the
  text goes to the editor as written, an unknown name such as `{column}` included. The web
  build has no process API, so there the page posts `file` and `line` to the server that
  serves it, `cmd/web/run`, which runs the same template on its machine for a file under
  the project root and refuses a request from any other page.
  That server is Python and renders each argument with `str.format_map`, which agrees
  with bfmt on `{file}` and `{line}` and on nothing else: its escape is `{{` and `}}`,
  not the apostrophe, and a template it cannot render (an unknown name, a lone brace) is
  refused with the error as the reply, which the page logs, where bfmt passes the rest
  through. A template meant for both builds keeps to the two plain names.
- A function that declares a subtree, a composite (`menu_button`, `dialog`; "widget"
  would name every element), declares its elements inside itself, so a pick would point
  at the composite. The convention is the `_at` pair: `menu_button_at(bgame_ui_loc_t loc,
  ...)` opens its root with `BUI_COMPOSITE(loc, ...)` and `#define menu_button(...)
  BUI_CALL_WITH_LOC_AND_CONFIG(menu_button_at, menu_button_config_t, __VA_ARGS__)`
  places the call. The root's `loc` is that line and its `def` the `BUI_COMPOSITE` line, shown as
  "Defined" by the inspector. An element opened with `BUI_COMPOSITE` or `bgame_ui_composite_begin` is a
  composite root, and every element the composite's own code declares under it has it
  as `owner` (an element under an owned one has the same owner), the relation React
  DevTools calls owner. A pick jumps from what is under the pointer to its owner, and on,
  until an element nobody owns, unless `BGAME_UI_PICK_DEEP` ("Into composites" in the
  debug window) is set. That is the
  boundary Flutter gets from its project root filter, declared instead of inferred from
  paths, so it works for a composite in the same file as its caller. Content the caller
  provides goes through an outlet (`bgame_ui_outlet_open("body")` /
  `bgame_ui_outlet_close`, or `BUI_OUTLET` around a callback): a begin/end composite opens
  it at the end of its begin and ends it at the start of its end. The outlet is a named
  id scope under the open element, so the caller's names and anonymous ordinals never
  meet the composite's, and what is declared in it
  has the composite's own owner (none from a scene, the enclosing composite when the
  composite sits in another's code), carries the outlet's name for the inspector
  ("Outlet") and is picked as the caller's. "Outlet" rather than slot because React and
  Vue use "portal" for the opposite, content escaping the parent's subtree, which here
  is a floating element attached to the root. The modal and the presence open no
  composite root, so their children are the caller's without an outlet.
- Picking is started from the inspector's "Pick" button only, by the user's decision (the
  game's F11 for it was taken out), which calls `bgame_ui_inspect_pick_start` with flags (`BGAME_UI_PICK_FLAGS`) and bgame reads the
  pointer for it in `bgame_ui_layout_begin`, hiding the pointer from the
  UI meanwhile unless `PASS_POINTER` is set, so the locking click activates nothing.
  A pick wants what is drawn, hover what can be interacted with, so while one is in
  progress `bgame_ui_layout_begin` builds a second chain for it that ignores `passthrough` and
  the block on entering and exiting elements; the hover chain is unchanged. Before that
  a composite made of passthrough floating elements (the radial, the portraits floating
  over the party's cells) could not be picked at all, deep or not: the pick fell through
  to whatever took the pointer below. The price is that a passthrough decoration on top
  takes the pick too, so the game's focus frame, which covers the focused element
  exactly, is not declared while `bgame_ui_inspect_picking()`. bgame hides the pointer
  only from itself: a composite that reads the pointer on its own, as the radial does
  through `ui_frame`, has to check for a pick too.
  bgame draws only the tree and properties; the selection is highlighted while picking or
  while they are drawn.
- The dear imgui inspector (`inspect_imgui.h`) is a renderer with no data of the UI: what
  it reads and what it does goes through a target of callbacks, bgame's local one for the
  app's own UI or the remote inspector's, which sends commands. That is so one panel
  serves both, where the live calls would read the remote process's own empty tree. It
  was a function of a view to a result applied after the draw first; the user chose the
  callbacks, through which a click takes effect at once and the external actions (the
  editor, a pick, a detach) go the same way as the rest. A NULL `detach` is no Detach
  button, and the local target has one only where `bgame-inspector` is built. Its state
  is opaque and outlives the module, so a target's callbacks are wrapped with
  `BGAME_FN_WRAPPER`, and a change of the state's layout needs a restart, which the
  renderer says in place of the panel. The pick options live in that state and are not
  saved, by the user's decision, with opening in the editor on. Checked by sweeping clicks
  over the panel with no window, the renderer compiled with `BGAME_RELOADABLE=0` ahead of
  the archive since an unbound bsfn stub is NULL: selection, hover, picks from the button,
  and a pick locked on a fresh state opening the editor.
- An enum of the UI that is written or read as text is an X list, `BENUM` for a value and
  `BMASK_ENUM` for flags, by the user's review: a name function per enum was repeated at
  every end (rc's JSON, the renderer, the remote inspector's parser). A member is written
  as its name without the prefix (`BGAME_UI_ENUM_NAME`, so `ui_tree` has `VALUE` and
  `CENTER`) and read by expanding the list and comparing; `ui_pick` takes the flags so, in
  any case, like the input commands' button names. A member's doc comment sits in the
  list, continued like the rest of the macro. The renderer's `sizing_name` is a function: it
  names a combination of basis and grow, not a member.
- The remote inspector is `bgame-inspector` in `tools`, the same renderer in a window of
  its own for a cramped screen, started by `bgame_ui_inspect_remote` against the app's
  remote control channel (`rc.md`). It is a bgame app and not a plain tool like
  `bgame-shaderc`: a plain executable cannot use bgame's entry point with the archive of
  a reloadable build, and without it has no frame arena behind `bgame_print`; as an app
  it has all of bgame and reloads with the game when the renderer changes. The tree goes
  as `ui_tree`'s JSON, polled one request at a time, and not through shared memory, which
  would make the structs the contract between two processes that reload apart and add a
  second form of the tree beside the one scripts read. So the tool fills `content.draw`
  and `measure` with callbacks of its own that are never called, only tested, and drops
  its tree on its own reload, since they point into the old module; the next poll
  refills it. Starting the channel is the app's decision, and calling the function is
  that decision, so it starts one when there is none. It starts nothing while a
  connection subscribes to `ui_inspect`, which is how a tool still running from before a
  restart of the game, and reconnected, is not doubled, nor for a moment after a launch,
  before the new one has subscribed. `bgame_ui_inspect_remote_state` tells an app the same,
  so a panel of its own can hide while the tool has the inspector and come back when it is
  closed. The end of the subscription is the closure and the tool sends no goodbye, since a
  crash would not send one; a reload of either side keeps the connection and is not a
  closure. The launch counts as present, so the panel hides at the click on Detach, and it
  is forgotten once the tool has subscribed, or a tool closed right after its start would
  keep the panel away. Any connection that subscribes counts, a script's too.
  That subscription is also the presence in rc: while there
  is one, rc shows the remote hover and highlights the selection every update, as a
  renderer that calls `bgame_ui_inspect_hover` does. Hover keeps an element over 0 in a
  frame, so the game's own panel open at the same time does not erase the remote one.
  `open_in_editor`, rc's command for `bgame_open_in_editor` and kept out of the UI's
  commands since nothing in it is the UI's, takes the file as `ui_tree` writes a
  location, so the game runs `BGAME_EDITOR`, one launcher for both; the tool could not resolve the path,
  its own project root being bgame's. The launch is SDL's background process, so
  the tool outlives the game and reconnects to it; SDL sends a background process's
  output to `/dev/null` even when told to inherit it, so a launched tool shows the
  game's last refusal in its window, and only one started by hand logs. The tool takes
  the game as `--connect` and serves a channel of its own with `--rc`, as an app does,
  which is how a session drives it. Its name is `bgame-inspector` because CF's user
  directory on Linux leaves the company out. `add_bgame_app` takes `NO_INSTALL` for it,
  so a static build does not package it, and it is declared on Linux only, the one
  transport. Checked with the game and the tool on SDL's offscreen driver, the session
  having no compositor: clicks injected into the tool over its channel, read back as the
  game's `ui_inspect` events, editor runs and screenshots of the highlight, a restart of
  the game under a running tool and a reload of each; and in a headless compositor, the
  game's panel across a Detach and the end of the tool. Not tried: a window on a real
  display, so the saved position, and any build but Linux.
- A mistake in how the UI is declared flags the element instead of asserting, which is
  too strong under hot reload, or logging every frame: `bgame_ui_report(loc, message)`
  attaches a problem to the innermost open element, in the frame arena like
  the tree, so it is gone on the first frame after the code is fixed and reloaded;
  outside a frame it is a plain error log. A problem has a location of its own, the call
  that was wrong, or the element's when the call carries none
  (`BUI_AT_ELEMENT`, the zeroed location), which is why
  `bgame_ui_focus_action` is a `BUI_CALL_WITH_LOC` macro. Among what reports: an action
  queried that the open focus element does not claim, or outside any focus element
  (claims stay declared in the element, the query is the cross-check and still answers
  false), a duplicate id, and an element still open when the frame ends. The last
  lands on the outermost element left open, not on the culprit, since every close after
  the missing one closes one level too deep. What only the layout or the transitions
  show is reported after the declaration, on the node it is about (`report_on_node`),
  before the commands and the log are made, as a floating element that does not follow
  its target through an ancestor's glide is (`ui-transitions-focus.md`). A missing float target is not a problem:
  the caller often cannot know, and hiding is the right answer. A duplicate id is salted
  with its occurrence, hashed under the first element's id, so the second has state, a
  transition record, a focus node and an inspector row of its own and its children do
  not collide in turn; only the later one is flagged, with the first's location in its
  message, since a report always lands on the open element and the first is closed by
  then, and a read-back through `bgame_ui_id_of`
  still means the first. The inspector lists the problems above the tree, each with
  "Open" for its location, and marks the flagged rows, and the flagged elements are
  outlined while a renderer shows the tree or a pick is on. An element's problems and
  the frame's both read last reported first: nothing needs the order, only that it is
  the same every frame. The nudge to look is the log: the problems are hashed in the
  list's order and the set is logged only when the hash changes, "none" included. The
  hash takes the file's text, the line and the message: never the file's
  pointer, a new frame copy every frame, and never the element's id, which would follow
  a list's items. A report equal to the one before it is skipped, so a loop counts once,
  and the hash is a `BGAME_VAR`, so a reload that fixes nothing stays quiet. A message is
  therefore fixed per location or formatted from values that do not change by the
  frame. A problem that lasts one frame logs twice, when it appears and when the set
  empties. A dear imgui row for anything in the frame arena is keyed by the element's id
  and an ordinal, as the tree's rows are, never by its pointer: the pointer is new every
  frame and a click is a press and a release on one id, so the problems' "Open" and
  their rows were dead at first. Checked with a headless driver, by a screenshot of the
  inspector with injected problems, and by clicking through the inspector without a
  window: a dear imgui context with no backend (`ImGuiBackendFlags_RendererHasTextures`
  set, so no atlas is built), with mouse events swept over `bgame_ui_inspect`. No
  standing test.
