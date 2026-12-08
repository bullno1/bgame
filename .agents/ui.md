# UI

bgame's own layout library, which replaced clay. It manages boxes, hover and transitions;
everything visible is a custom element's `content.draw`, drawn by `bgame_ui_render` from a
frame-lived command array (`bgame_ui_commands`). The inspector is split the same way:
`bgame_ui_inspect_tree` is last frame's tree (frame-lived, built on each call),
`bgame_ui_inspect_hover` is the one write back, and `bgame_ui_inspect` is the default dear
imgui renderer over them (F12, "UI"), the only unit of the UI library that includes imgui.

- One tree per frame in the frame arena. The previous frame's
  tree is read for hover, `bgame_ui_bounds` (`bgame_ui_content_bounds` for the box inside
  the padding, where a content draws), `bgame_ui_transition_state` and the carry-over
  of state and transition records, so every read-back is one frame behind and the frame
  allocator must advance exactly once per UI frame: a second advance frees the previous
  tree. `ui_previous` rotates at `bgame_ui_begin` and again at `bgame_ui_end`, so outside
  a frame it is the last completed tree, in the arena the next reset spares; a read-back
  before `bgame_ui_begin` (the dungeon's view box, the inspector) would otherwise find the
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
  being built has no boxes until the layout in `bgame_ui_end`, so that would answer a
  zeroed rectangle where every caller relies on false for "no box yet", and a hidden
  element is declared without having a box.
- An id is `hash(scope, name, index)`, local by default: the scope is the open element or the
  last `bgame_ui_push_id`. The key is the first argument of `BUI`, as clay's was: a name,
  `BUI_KEY(name, index)` with the item's identity as the index, never its position,
  `BUI_GEN_ID()` for an anonymous element keyed by its ordinal among the scope's anonymous
  children, or a key from `bgame_ui_make_key(scope, name, index)`, the same struct with
  its id already resolved, so a read-back can take `key.id` before the declaration;
  the id cannot sit in the declaration because the braces are evaluated after the
  element opens, as in clay, so `bgame_ui_state` inside a declaration is the element's own
  (the menu button's sprite instance). `bgame_ui_open` returns the id; a scene stores it to
  read the box back (`dungeon_view_id` in the dungeon).
- A state (`bgame_ui_state`) is the private memory of the code that declares it, keyed by
  its tag and the open scope and not the open element: a pushed id then keeps the states
  of a loop's siblings apart as it does their ids, and a state can sit before the element
  that needs its value. In an element's declaration or directly in its body the scope is
  the element, so `bgame_ui_state_of` with the element's id finds it; in an outlet or
  under a pushed id it does not, the scope there having an id that no element has. What
  an element says about itself for someone else to read by its id is an annotation
  (`bgame_ui_annotate`, `bgame_ui_annotation_of`), keyed by the open element whatever the
  scope. It is given whole every frame and nothing is carried over: one that is not
  declared again is absent a frame later, and of two on one element in a frame the last
  stands. Its tag has another shape than a state's (`BUI_ANNOTATION_TAG`), so one does
  not compile where the other is meant, which is also what lets the two share their
  tables. Outside any element it is the root's, whose id is 0. Both read-backs answer
  last frame's, and unlike the tree's they do so only inside a frame: the tables rotate
  in `bgame_ui_begin` alone, so after `bgame_ui_end` they still answer the frame before
  the one just built. Checked with a headless driver of the UI core, by annotations of
  an int, a struct and a function pointer read back in the following frame. Not tried:
  across a reload, where a tag has a new address and a state is lost for a frame.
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
- `bgame_ui_begin(NULL)` reports the pointer as absent while dear imgui wants the mouse, so
  the debug window never hovers, clicks or picks what is under it. A caller passing its
  own frame decides that itself (`bgame_ui_app_frame` hands it the default to edit), and
  the keyboard is the scene's bindings' business.
