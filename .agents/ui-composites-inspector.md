# UI: declaration locations, composites, the inspector and problems

- Every element carries where it was declared. `BUI` and `bgame_ui_open` are object-like
  macros that capture `__LINE__` at their own token and hand the parenthesized text that
  follows to a function-like macro, because clang gives a multi-line invocation the line
  of its last token (gcc its first); the block runs through `bgame_ui__block`, a flag the
  open sets and the block test or the close clears, rather than a `BGAME_SCOPE` variable.
  `BUI_CALL_WITH_LOC(fn_at)` and `BUI_CALL_WITH_LOC_AND_CONFIG(fn_at, config_t)` package the same trick for any
  function taking a location first, so a widget's macro is one object-like line.
  Content carries an optional `debug_name` for the inspector (`sprite`, `text`), not a
  location: goto definition from the declaration reaches the draw. The name, the file and
  the debug name are copied into the frame arena at declaration (the two literals once per
  distinct pointer per frame), because the inspector reads the previous tree before
  `bgame_ui_begin`, which on the first frame after a reload is one the old module built:
  a literal of that module is gone, or reads as garbage where the new module landed.
  Only strings; the callbacks a node holds are called within their own frame.
  What a content shows is said by its optional `describe(out, userdata)`, added on
  2026-11-30 for remote control and the inspector: a text writes its string, the raw
  one with its markup, a sprite its file and animation, the game's progress bar its
  fraction. It writes to a bfmt stream, so content with no string of its own needs no
  buffer and no rule on who owns one. It is called when the element is declared, by
  the rule of the other callbacks, in every frame, with no switch. A switch was built
  first, a request a reader made for the next frame, and taken out the same day after
  a measurement: on the dungeon's tree of 67 elements, in a headless benchmark over
  the elements a dump of the game gave, keeping the 41 descriptions (1.3 KB) cost
  3.2 us a frame beside a UI pass of 10 us with nothing drawn or measured, which is
  0.02% of a frame at 60 Hz, and it cost every reader a frame of waiting and the
  library a call. The same benchmark put the copies of the name, the two files and
  the debug name at 1.4 us together, about 20 ns an element, so those are not
  switched either. Describing when the tree is read, in `bgame_ui_inspect_tree`, was
  turned down for another reason: the callback would run outside its frame, on what a
  scene may have freed in its cleanup. The
  text is kept with the node in the frame arena and read back as the inspect node's
  `description`, NULL when the content says nothing. The
  stream is the frame's one string stream, so a `describe` that calls `bgame_print`
  nests and loses its text. The inspector shows it in the element's row, cut at 32
  bytes or at the first line end, and as "Description" in the details, cut at 96 with the
  whole text in a tooltip; a cut never splits a UTF-8 character. The content struct
  and the node grew for it, so a game that takes the change by a reload restarts once.
  Seen in the inspector's rows in the game by a capture of the compositor; the details
  line and a row long enough to be cut were not on screen, the cut was run by itself. The
  inspector shows a path through `bgame_project_file` (`<bgame/project.h>`): relative
  to the project root, which is one directory up from the entry point as the log takes
  it (`BGAME_ENTRY_DEPTH_IN_PROJECT`, shared with the log's init), and in full for a
  file outside it; the editor command still gets the full path. The
  inspector's "Open"
  button logs `file:line` and runs the command in the `BGAME_EDITOR` environment variable
  when it is set (never through the clipboard: SDL3's X11 refusal of an unknown target
  leaves the target atom None, and an Xt client such as vim then discards the reply and
  waits out its 2 to 3 s timeout on every `+` read while the game owns the selection):
  whitespace-separated, double quotes grouping, run detached through SDL. The split comes
  first and each argument is then a template of its own, rendered with `bgame_template`
  (`bfmt_template` into the frame arena) with `file` and `line` bound, so a path with a
  space stays one argument and the syntax is bfmt's: an apostrophe before `{`, `}` or `#`
  quotes up to the next lone one and `''` is one apostrophe. Nothing is reported for a
  bad template (`bfmt_template` has no locale to report through): from the offending
  argument on the text goes to the editor as written, an unknown name such as `{column}`
  included. Templates for vim, nvim and vscode are on `BGAME_UI_PICK_EDIT` in
  `<bgame/ui/inspect.h>`. The web build has no process API, so there the page posts
  `file` and `line` to `/__open-in-editor` on the server that serves it, `cmd/web/run`,
  which runs the same template on its machine for a file under the project root and
  refuses a request from any other page (Host, Origin and Sec-Fetch-Site are checked).
  That server is Python and renders each argument with `str.format_map`, which agrees
  with bfmt on `{file}` and `{line}` and on nothing else: its escape is `{{` and `}}`,
  not the apostrophe, and a template it cannot render (an unknown name, a lone brace) is
  refused with the error as the reply, which the page logs, where bfmt passes the rest
  through. A template meant for both builds keeps to the two plain names.
- A function that declares a subtree, a composite (`menu_button`, `dialog`; "widget"
  would name every element), declares its elements inside itself, so a pick would point
  at the composite. The convention is the `_at` pair: `menu_button_at(bgame_ui_loc_t loc,
  ...)` opens its root with `BUI_AT(loc, ...)` and `#define menu_button
  BUI_CALL_WITH_LOC_AND_CONFIG(menu_button_at, menu_button_config_t)` places the call at
  its first line. The root's `loc` is that line and its `def` the `BUI_AT` line, shown as
  "Defined" by the inspector. An element opened with `BUI_AT` or `bgame_ui_open_at` is a
  composite root, and every element the composite's own code declares under it has it
  as `owner` (an element under an owned one has the same owner), the relation React
  DevTools calls owner. A pick jumps from what is under the pointer to its owner, and on,
  until an element nobody owns, unless `BGAME_UI_PICK_DEEP` ("Into composites" in the
  debug window) is set; the inspector dims owned rows and names the owner. That is the
  boundary Flutter gets from its project root filter, declared instead of inferred from
  paths, so it works for a composite in the same file as its caller. Content the caller
  provides goes through an outlet (`bgame_ui_outlet_begin("body")` /
  `bgame_ui_outlet_end`, or `BUI_OUTLET` around a callback): a begin/end composite opens
  it at the end of its begin and ends it at the start of its end. The outlet is a named
  id scope under the open element, so the caller's names and anonymous ordinals never
  meet the composite's, and what is declared in it, through nested `BUI_ID_SCOPE`s too,
  has the composite's own owner (none from a scene, the enclosing composite when the
  composite sits in another's code), carries the outlet's name for the inspector
  ("Outlet") and is picked as the caller's. "Outlet" rather than slot because React and
  Vue use "portal" for the opposite, content escaping the parent's subtree, which here
  is a floating element attached to the root. The modal and the presence open no
  composite root, so their children are the caller's without an outlet.
- Picking is driven by the game: the "Pick" button and F11 (`PICK_KEY`) in `common.c` call
  `bgame_ui_inspect_pick_start` with flags (lock on left click, cancel on right click
  restoring the previous selection, optionally open the editor on lock, optionally into
  composites; `NAMED` skips anonymous elements and the game does not set it) and bgame
  reads the pointer for it in `bgame_ui_begin`, hiding the pointer from the
  UI meanwhile unless `PASS_POINTER` is set, so the locking click activates nothing.
  A pick wants what is drawn, hover what can be interacted with, so while one is in
  progress `bgame_ui_begin` builds a second chain for it that ignores `passthrough` and
  the block on entering and exiting elements; the hover chain is unchanged. Before that
  a composite made of passthrough floating elements (the radial, the portraits floating
  over the party's cells) could not be picked at all, deep or not: the pick fell through
  to whatever took the pointer below. The price is that a passthrough decoration on top
  takes the pick too, so the game's focus frame, which covers the focused element
  exactly, is not declared while `bgame_ui_inspect_picking()`. bgame hides the pointer
  only from itself: a composite that reads the pointer on its own, as the radial does
  through `ui_frame`, has to check for a pick too.
  `bgame_ui_inspect_picked` is non-zero for the one frame a pick locked. bgame draws only the
  tree and properties; the selection is highlighted while picking or while they are drawn.
- A mistake in how the UI is declared flags the element instead of asserting, which is
  too strong under hot reload, or logging every frame: `bgame_ui_report(loc, message)`
  attaches a problem to the innermost open element, in the frame arena like
  the tree, so it is gone on the first frame after the code is fixed and reloaded;
  outside a frame it is a plain error log. A problem has a location of its own, the call
  that was wrong, or the element's when the call carries none
  (`BUI_AT_ELEMENT`, the zeroed location), which is why
  `bgame_ui_focus_action` is a `BUI_CALL_WITH_LOC` macro. What reports: an action
  queried that the open focus element does not claim, or outside any focus element
  (claims stay declared in the element, the query is the cross-check and still answers
  false), a duplicate id, focus flags or claims without a kind, an anonymous presence, a
  wrong `bgame_ui_modal_close`, a modal begun while another is open, and an element still
  open when the frame ends. The last
  lands on the outermost element left open, not on the culprit, since every close after
  the missing one closes one level too deep. A missing float target is not a problem:
  the caller often cannot know, and hiding is the right answer. A duplicate id is salted
  with its occurrence, hashed under the first element's id, so the second has state, a
  transition record, a focus node and an inspector row of its own and its children do
  not collide in turn; only the later one is flagged, with the first's location in its
  message, since a report always lands on the open element and the first is closed by
  then, and a read-back through `bgame_ui_make_key`
  still means the first. The inspector lists the problems above the tree, each with
  "Open" for its location, draws a flagged row red and a row with a flagged descendant
  orange, and `bgame_ui_end` outlines the flagged elements in red while a renderer shows
  the tree or a pick is on. An element's problems and the frame's are both lists a
  report is prepended to, so neither the node nor the tree carries a tail pointer and
  both read last reported first: nothing needs the order, only that it is the same every
  frame. The nudge to look is the log: the problems are hashed in the list's order and
  the set is logged, capped to the last ones reported, only when the hash changes,
  "none" included. The hash takes the file's text, the line and the message: never the file's
  pointer, a new frame copy every frame, and never the element's id, which would follow
  a list's items. A report equal to the one before it is skipped, so a loop counts once,
  and the hash is a `BGAME_VAR`, so a reload that fixes nothing stays quiet. A message is
  therefore fixed per location or formatted from values that do not change by the
  frame. A problem that lasts one frame logs twice, when it appears and when the set
  empties. A dear imgui row for anything in the frame arena is keyed by the element's id
  and an ordinal, as the tree's rows are, never by its pointer: the pointer is new every
  frame and a click is a press and a release on one id, so the problems' "Open" and
  their rows were dead at first. Checked with a headless driver (each report, the salted
  ids, one log per change), by a screenshot of the inspector over the main menu with two
  injected problems, and by clicking through the inspector without a window: a dear
  imgui context with no backend (`ImGuiBackendFlags_RendererHasTextures` set, so no
  atlas is built), `bgame_ui_inspect` in a window at a fixed position, and
  `ImGuiIO_AddMousePosEvent` / `AddMouseButtonEvent` swept over it, counting the lines
  "Open" logs. No standing test.
