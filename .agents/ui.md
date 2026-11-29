# UI

bgame's own layout library (`include/bgame/ui.h`, `src/ui.c`), which replaced clay on
2026-10-17. It manages boxes, hover and transitions; everything visible is a custom element's
`content.draw`, drawn by `bgame_ui_render` from a frame-lived command array
(`bgame_ui_commands`). The inspector (`<bgame/ui/inspect.h>`) is split the same way:
`bgame_ui_inspect_tree` is last frame's tree as its root (frame-lived, built on each call; the
nodes follow it in memory in declaration order and link through `first_child` and
`next_sibling`, walked with `BGAME_UI_INSPECT_FOREACH_CHILD`), `bgame_ui_inspect_hover` is the
one write back (called every frame a renderer is on screen, with the element under its pointer,
and what makes the selection highlighted), and `bgame_ui_inspect` is the default dear imgui
renderer over them, in `src/ui/inspect_imgui.c` (F12, "UI"), the only unit of the UI library
that includes imgui.

- One tree per frame in the frame arena, indexed by id with a bhamt. The previous frame's
  tree is read for hover, `bgame_ui_bounds` (`bgame_ui_content_bounds` for the box inside
  the padding, where a content draws), `bgame_ui_transition_state` and the carry-over
  of state and transition records, so every read-back is one frame behind and the frame
  allocator must advance exactly once per UI frame: a second advance frees the previous
  tree. `ui_previous` rotates at `bgame_ui_begin` and again at `bgame_ui_end`, so outside
  a frame it is the last completed tree, in the arena the next reset spares; a read-back
  before `bgame_ui_begin` (the dungeon's view box, the inspector) would otherwise find the
  tree of two frames ago in the arena just reset, intact only until something allocates
  (the inspector's Open button expanding the editor command did, and crashed). The node
  struct (`src/ui/internal.h`) is not hot reloadable, like a component.
  A function pointer that outlives the module goes through `BGAME_FN_WRAPPER`, as the
  state tables' hash and eq do (a bare one dangled after a reload, which was the
  first-reload crash); the trees' integer-keyed tables use bhamt's defaults. A node's
  `draw`, `measure` and `curve` are called within the frame that declared them.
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
  its id already resolved, so a read-back can take `key.id` before the declaration (how
  `BUI_MODAL` loops on `bgame_ui_exited`); it cannot sit in the declaration because the braces are evaluated after the
  element opens, as in clay, so `bgame_ui_state` inside a declaration is the element's own
  (the menu button's sprite instance). `bgame_ui_open` returns the id; a scene stores it to
  read the box back (`view_id` in the dungeon).
- Layout runs widths then heights, like clay: a `measure` callback is asked for its natural
  size (`FLT_MAX`) during the width pass only when the width sizing is on the fit
  basis (`BUI_FIT`), and again with the settled width before the height pass, which is how
  a growing text wraps in one frame. Sizing is modelled on flexbox and has no type: a
  `bgame_ui_sizing_t` is a `basis`, the size the element starts from before the parent's
  spare room is handed out, a `grow` weight, and `min` and `max`. The bases: `FIT`, the
  larger of what its children need and its own measured content, plus its padding;
  `ZERO`, nothing, with that fit as its floor; `VALUE`, the `value` field, the content
  ignored; `PERCENT`, `value` as a fraction of the parent, known only once the parent is
  sized, so it counts for nothing in the parent's own fit. `BUI_FLEX` spells
  them out, and the four old names are presets of it: `BUI_FIT` (fit, no grow, which
  is also what a zeroed sizing is), `BUI_GROW` (zero, grow 1), `BUI_FIXED` (value, no
  grow) and `BUI_PERCENT` (percent, no grow). A preset sets its fields explicitly, so
  repeating one in its arguments (`BUI_GROW(.grow = 2)`, `BUI_FIT(.grow = 1)`) is an
  initializer override, an error under the build's flags: write the `BUI_FLEX` out. A
  weight is a ratio among siblings, except that weights summing to less than 1 are
  fractions of the spare room and leave the rest to `child_align`, which is what makes a
  weight continuous down to 0; an element that hits its `max` hands its share on. The
  distribution is `distribute_child_slack` in `ui.c`, the flexbox loop (target, clamp,
  freeze the violators, repeat) run on the children themselves, with `flex_frozen` on the
  node as its one piece of scratch state; every pass freezes a child or stops, so it is
  bounded by the child count. It has no test: it was checked once against the smallest-first
  evening out it replaced and against an earlier array version, on random rows. Across the
  parent's direction it is the same rule for one item, so a weight of
  1 or more fills. Overflow is not flexbox's: it is taken from the zero basis children
  only, largest first, down to their `min`. `aspect_ratio` shrinks the box after both
  axes are sized, before positions. Floating elements are laid out after the flow in
  declaration order against their target's box and painted after it by z.
- `bgame_ui_begin(NULL)` reports the pointer as absent while dear imgui wants the mouse, so
  the debug window never hovers, clicks or picks what is under it. A caller passing its
  own frame decides that itself (`bgame_ui_app_frame` hands it the default to edit), and
  the keyboard is the scene's bindings' business.
