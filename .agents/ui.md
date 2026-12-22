# UI

bgame's own layout library, which replaced clay. It manages boxes, hover and transitions;
everything visible is a custom element's `content.draw`, drawn by `bgame_ui_render` from a
frame-lived command array (`bgame_ui_commands`). The inspector is split the same way:
`bgame_ui_inspect_tree` is last frame's tree (frame-lived, built on each call),
`bgame_ui_inspect_hover` is the one write back, and `bgame_ui_imgui_inspector_render` is the
default dear imgui renderer over them, in the only unit of the UI library that includes imgui.
`inspect.h` holds the logic alone; what renders the tree, here or in the remote inspector,
and what launches the latter is in `inspect_imgui.h`.

- One tree per frame in the frame arena. The previous frame's
  tree is read for hover, `bgame_ui_bounds` (`bgame_ui_content_bounds` for the box inside
  the padding, where a content draws), `bgame_ui_transition_state` and the carry-over
  of state and transition records, so every read-back is one frame behind and the frame
  allocator must advance exactly once per UI frame: a second advance frees the previous
  tree. `ui_previous` rotates at `bgame_ui_layout_begin` and again at `bgame_ui_layout_end`, so outside
  a frame it is the last completed tree, in the arena the next reset spares; a read-back
  before `bgame_ui_layout_begin` (the dungeon's view box, the inspector) would otherwise find the
  tree of two frames ago in the arena just reset, intact only until something allocates
  (the inspector's Open button expanding the editor command did, and crashed). The node
  struct (`bgame_ui_node_t`) is not hot reloadable, like a component.
  A function pointer that outlives the module goes through `BGAME_FN_WRAPPER`, as the
  state tables' hash and eq do (a bare one dangled after a reload, which was the
  first-reload crash). A node's `draw`, `measure` and `curve` are called within the frame
  that declared them.
- `bgame_ui_declared(id)` is the one read-back that also looks at the tree being built:
  whether the element was declared last frame or so far in this one, which is what tells
  an element that is alive from one whose caller stopped (the modal's stale check). An
  element is in the tree being built from its own open on, so for one that is new this
  frame the answer depends on where in the frame it is asked; outside a frame both trees
  are the last completed one. It is not `bgame_ui_bounds` with a second lookup: the tree
  being built has no boxes until the layout in `bgame_ui_layout_end`, so that would answer a
  zeroed rectangle where every caller relies on false for "no box yet", and a hidden
  element is declared without having a box.
- An element is declared by a key and read or changed by its id, and no public call
  mixes the two: a key (`bgame_ui_key_t`) never holds an id and nothing that declares
  takes one. A key is a name, `BUI_KEY(name, index)` with the item's identity as the
  index, never its position, `BUI_GEN_KEY()` for an anonymous element keyed by its ordinal
  among the anonymous elements declared beside it, or `BUI_KEY_UNDER(base, name, index)`,
  rooted under an id its maker picks, 0 for the top. The id is
  `hash(base, name, index)`, where the base of a key that is not rooted is the place it
  is declared in: the open element, or the outlet open in it. `bgame_ui_id_of(key)` is
  the one way from a key to an id: the id a declaration with that key would get at the
  point of the call. For a key that is not rooted it is therefore called where the
  element will be declared and never inside a child, and for an anonymous one it is the
  next anonymous element's; a rooted key answers the same anywhere, outside a frame
  too. A rooted key is what an identity that does not follow the tree is made of: an
  element that changes parent, a composite's items hashed under its root and not under
  the row they sit in, for which the composite asks `rooted` before it re-bases a
  caller's key. A child of an outlet cannot be named from outside by a rooted key, the
  outlet being a level of the hash with no id to give.
  A key held an id at first (a field, filled by a `bgame_ui_make_key`), which made it a
  template or an identifier depending on whether it had been resolved, and the place a
  key resolves in was public for it as a scope (`bgame_ui_scope_id`, with a pushed id
  that nothing used once a state was keyed by its element). `rooted` is a flag because
  0 is a base, the top's.
  The id cannot sit in the declaration because the braces are evaluated after the
  element opens, as in clay, so `bgame_ui_state` inside a declaration is the element's own
  (the menu button's sprite instance). `bgame_ui_begin` returns the id; a scene stores it to
  read the box back (`dungeon_view_id` in the dungeon), in a block taken inside it with
  `bgame_ui_open_id()`. An element's name is written once (the user's review): an id
  wanted after the element is taken in its block, and one wanted before the element
  is declared comes from a key held in a variable or made by a function, rooted under
  the open element (`BUI_KEY_UNDER(bgame_ui_open_id(), name, 0)`), which the
  declaration takes and `bgame_ui_id_of` resolves; never the name in a lookup and
  again in the declaration. Rooted, since the lookup may sit deeper than the
  declaration; the key then skips an outlet open at that place. Checked with a headless driver:
  the id taken from a named, an indexed, an anonymous and a rooted key before the
  declaration is the declared element's, in an outlet too, and the same over frames.
- What declares an element is named by one rule, the user's. `open`, `configure` and
  `close` are the three steps and are functions: open the element by its key at a
  location, give it its declaration, close it. `begin`, `begin_at` and `end` are macros
  over them: the open and the configure with the location of the call, the same with a
  location handed in, and the close under another name; a block macro (`BUI`,
  `BUI_PRESENCE`) is the pair as a loop. The loop is `BGAME_SCOPE`, whose variable is
  named by its line: a name shared by every block is correct but is a shadowing
  warning per nested block for a client building with `-Wshadow` or MSVC's `/W4`
  (compiled with each to see), which only two blocks nested on one line still are.
  `BUI_PRESENCE` has a loop of its own, its body being conditional, with a variable
  named the same way. `BUI` ran its body once off a flag in the core before, which
  `bgame_ui_configure` set and a call in the loop's condition took; that put state in
  the core, and a call in the presence, for what a loop variable does. A declaration is thus always evaluated with
  its element open, where its state is, and nothing that takes a declaration is a
  function, whose argument would be evaluated first. The step functions carry no `__`:
  no macro has their names, and they may be called directly. What the configure step takes is the element's
  config (`bgame_ui_element_config_t`, a braced list made one by
  `BUI_ELEMENT_CONFIG`), named as every composite's `_config_t` is; it was
  `bgame_ui_element_t`, though an element is what an id names, in the tree. A config
  is passed by value, to the configure steps as to every composite: it is copied into
  the element during the call, so a pointer only raised whether it may be NULL and
  how long it must live, and the callee edits its copy (the modal's root attachment).
  That is one more copy of the element's config per element and frame, weighed and
  dismissed. Every begin macro therefore takes a braced list or a variable. A pointer
  stays where NULL is an answer (the frame of `bgame_ui_layout_begin`). A `__` name is one that
  only the core's own macros use: what an addon (the presence, the modal) or a game
  uses is public and has none, which is why the conversion of a name or a key to a
  key is `BUI_KEY_OF`. The bare element has no
  word of its own in its names: `bgame_ui_begin` and `bgame_ui_end`
  over `bgame_ui_open`, `bgame_ui_configure` and `bgame_ui_close`. The frame is the
  layout's (`bgame_ui_layout_begin`, `bgame_ui_layout_end`), having held the bare pair
  first: a frame's end left under the old name compiles, closes an element that is not
  open and lays nothing out. A composite's root is named as one
  (`bgame_ui_composite_open`, `bgame_ui_composite_begin`, `bgame_ui_composite_end`,
  `BUI_COMPOSITE`; `ui-composites-inspector.md`) and has the one form, since it always
  takes its caller's location; it was the element's `begin_at` and `BUI_AT`, which read
  as a free element with a location and hid the ownership. `_at` thus means an explicit
  location and nothing else, and the bare element has no such form while nothing needs
  one. An outlet has an open and a close only (`bgame_ui_outlet_open`,
  `bgame_ui_outlet_close`, `BUI_OUTLET` as the block): it is no element, has no
  declaration to configure and takes no location, so a begin would be the open under
  a second name. The presence and the modal
  follow it under their own prefixes. Before the rule the core's step was a `begin`
  under an `open` macro and the presence's the reverse.
- `bgame_ui_state_of_ex` takes the frame to read, by the user's word: the previous one, as
  `bgame_ui_state_of` does, the current one, NULL until the element has declared the state
  in it, or the latest, the current one and the previous behind it. An element declared
  behind its target reads the latest, so that the state and the target's box are of one
  frame. The state tables rotate at the start of a UI frame alone, where the tree rotates at
  its end too: outside a frame and in a draw the last completed frame's state is the
  current one, and the latest is what to ask for.
- A state (`bgame_ui_state`) is the private memory of the code that declares it, keyed by
  its tag and the open element: in an outlet it
  is still the element's, and `bgame_ui_state_of` with the element's id finds it wherever
  under the element it was declared. The key was the place a key resolves in at first,
  with an id pushed without an element to keep the states of a loop's siblings apart, so
  that a state could sit before the element that needs its value; that hid a state
  declared in an outlet (a panel's body) from the element's id, and the state ahead of
  its element has a call of its own since. What follows from the element as the key: a
  loop that emits siblings declares each one's state
  inside the sibling or by its key, never between them with one tag; and what a caller
  declares in a composite's outlet is a record of the composite's element, which meets
  the composite's own only under the same tag. Outside any element it is the root's,
  whose id is 0.
  `BUI_STATE` declares a state and its tag in one statement, the tag a static of the
  block, for a state that one place declares and nothing else reads: no other code can
  name the tag, so a state read by id (`bgame_ui_state_of`) or declared at two places
  keeps a tag of its own (`BUI_STATE_TAG`). `BUI_STATE_WHEN` is the same with a
  condition on the refresh. It is also what a function's static that holds an element's
  UI state becomes: the static is one for every element the code declares and outlives
  them all, where the state starts zeroed with its element and is dropped with it. The
  game's reserve panel kept its pinned slot in such a static, which outlived the scene.
  Checked in the game over remote control: the pin held with its slot over hundreds of
  frames and was dropped by each way of dismissing it, and the radial kept its
  selection. Not tried: a sprite whose animation has more than one frame, the game
  having none in its UI.
  A tag is known by its file, the function it is declared in and its name, never by its
  address, and the key mixes in the type's size. A reload maps the module
  anew, and a static or data added ahead of a tag moves it; keyed by its address, every
  state was lost on such a reload, and one tag could land on another's old address and
  have that one's record copied into it, of another type. A change of name, function,
  file or size starts the state zeroed; a change of layout at the same size is misread,
  as a `BGAME_VAR`'s is. A named tag takes `BUI_STATE_TAG_INIT`, which has no function,
  `__func__` being valid only in one; a tag left without it has no identity and shares
  the empty one with every other such tag. What was an array of tags, one an item, is
  one state that holds an array, and a tween runs on a value held so by
  `bgame_ui_tween_update`; an index in the key was tried first and taken out by the
  user's word, being more of an API than an array in a state. In a
  `static inline` function of a header the tag has one identity in every unit, so the
  state is shared, where keyed by address it was one per unit. A state kept across a
  reload holds nothing that points into the module, a string literal or a bare function
  pointer, which the reset on a moved tag hid. Remapping the old addresses to the new
  ones at a reload, through remodule's variables, was weighed and rejected: it needs a
  unique name per tag all the same, which a block's static is not, and a rekey of the
  tables. Two tags of one identity and size meet on one element only by mistake, as two
  block statics of one name in one file do under `BUI_STATE_TAG_INIT`, which records no
  function. Each record keeps the address of the tag that made it, and a tag that finds a
  record of another reports the alias on the element, at its own line and naming the
  other's; the line is for the report only and stays out of the identity, which an edit
  would move. Records kept from before a load name tags of the old image, so last frame's
  owners are compared only from the module's second frame on. Only a shared record is
  reported: a list of every tag would have caught two of one identity apart as well, at
  the cost of flagging pairs that never meet and do no harm. A `BUI_STATE` in a
  `static inline` function of a header has an address per unit, so two units' copies
  meeting on one element are reported although the state is one. Checked with a headless
  driver of the UI core: a tag at another address with
  the same identity finds the first one's state, by `bgame_ui_state` and by
  `bgame_ui_state_of`, and is reported, within a frame and across frames, but not on the
  first frame after a load, stood in for by resetting the count; two tags on one element
  stay apart, a tag whose type changed size starts zeroed and is not reported, and two
  tweens of one state's array move apart. Not tried: a hot reload in a running game.
  What an element says about itself for someone else to read by its id is a state as
  well, assigned whole each frame (`*bgame_ui_state(tag) = value`) and read with
  `bgame_ui_state_of`. It had a pair of calls of its own (`bgame_ui_annotate`,
  `bgame_ui_annotation_of`) while a state was keyed by the scope, since a reader by id
  would not find one declared in an outlet; with the element as the key the pair said
  nothing a state does not and was removed. One that is not declared again is absent a
  frame later, and of two assignments on one element in a frame the last stands. The
  read-back answers
  last frame's, and unlike the tree's it does so only inside a frame: the tables rotate
  in `bgame_ui_layout_begin` alone, so after `bgame_ui_layout_end` they still answer the frame before
  the one just built. Checked with a headless driver of the UI core: states of
  an int, a struct and a function pointer read back by id in the following frame, and a
  state declared in an element's declaration and in an outlet, each the open
  element's.
  A state that an element's own declaration needs is declared by a function the
  declaration calls: the braces are evaluated after the element opens, so
  `bgame_ui_state` there is the element's own, and a function holds a statement such as
  `BUI_STATE_WHEN`, which no initializer does. A value that two fields of a declaration
  need is two calls of the function, which therefore answers the same twice in a frame:
  the initializers of a declaration are evaluated in no set order. Such a state was
  first taken by the element's key before it opened (`bgame_ui_state_for`,
  `BUI_STATE_FOR_WHEN`), which the user had removed once its one use had become such a
  function. It declared the record every frame, for an element out of the tree too.
  `bgame_ui_parent` is what makes such a state one that is inherited: a reader walks
  from an element up and takes the first one declared, as an action is routed up to its
  first claimant. The parent is the element a thing was declared in, for a floating
  element too and never its anchor, and an outlet is no step of the
  walk, having no element. It answers 0 for an element at the top and for an id the
  previous tree does not have, which an element new this frame is. It reads the tree,
  so after `bgame_ui_layout_end` it answers the frame just built while a state still
  answers the one before: the walk belongs inside a frame. Checked with the same kind
  of driver, the walk included, from a leaf, a floating element and an element that
  stopped being declared.
- Layout runs widths then heights, like clay: a `measure` callback is asked for its natural
  size (`FLT_MAX`) during the width pass only when the width sizing is on the fit
  basis (`BUI_FIT`), and again with the settled width before the height pass, which is how
  a growing text wraps in one frame. Sizing is modelled on flexbox and has no type: a
  `bgame_ui_sizing_t` is a `basis`, the size the element starts from before the parent's
  spare room is handed out, a `grow` weight, and `min` and `max`. Of the bases
  (`bgame_ui_basis_t`), `ZERO` keeps the fit size as its floor, and `PERCENT` is known
  only once the parent is sized, so it counts for nothing in the parent's own fit.
  `BUI_FLEX` spells them out, and the four old names (`BUI_FIT`, `BUI_GROW`, `BUI_FIXED`,
  `BUI_PERCENT`) are presets of it. A preset sets its fields explicitly, so
  repeating one in its arguments (`BUI_GROW(.grow = 2)`, `BUI_FIT(.grow = 1)`) is an
  initializer override, an error under the build's flags: write the `BUI_FLEX` out. A
  weight is a ratio among siblings, except that weights summing to less than 1 are
  fractions of the spare room and leave the rest to `child_align`, which is what makes a
  weight continuous down to 0; an element that hits its `max` hands its share on. The
  distribution is the flexbox loop (`distribute_child_slack`). It has no test: it was
  checked once against the smallest-first evening out it replaced, on random rows. Across
  the parent's direction it is the same rule for one item, so a weight of
  1 or more fills. Overflow is not flexbox's: it is taken from the zero basis children
  only, largest first, down to their `min`. `aspect_ratio` shrinks the box after both
  axes are sized, before positions. Floating elements are laid out after the flow in
  declaration order against their target's box and painted after it by z.
- `bgame_ui_layers` stacks contents on one element so a frame and its label need no child
  for the label. Folding a child in is the same layout only when the element's width is on
  the fit basis: a child's size is a floor for a `ZERO` basis, the element's own content is
  not, being measured for the width only on `FIT`. The game's menu button grows on a zero
  basis inside a column that fits its buttons, and with its label folded in the column
  shrank to its padding and the label wrapped at every letter, so the button keeps its label
  child; a fit basis with a grow instead would have made the dialog's two buttons unequal.
- `bgame_ui_layout_begin(NULL)` reports the pointer as absent while dear imgui wants the mouse, so
  the debug window never hovers, clicks or picks what is under it. A caller passing its
  own frame decides that itself (`bgame_ui_app_frame` hands it the default to edit), and
  the keyboard is the scene's bindings' business.
