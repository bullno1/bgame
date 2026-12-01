# UI: transitions, presence, modals and focus

- Transitions: a record per id in the carry-over table. A new id enters, a changed box moves
  from where it was displayed, `exiting` is declared by the widget and timed by the library,
  and a transition under an exiting one is exiting too (`run_transitions` walks the parents),
  so a child's exit pose plays with its parent's and only the root of what leaves declares it;
  the widget keeps declaring until `bgame_ui_exited(id)` says the exit ran to its end last
  frame (exiting at progress one, the one phase the library never resets by itself), and
  the library never infers an exit from an element no longer declared, since its content
  died with its frame. A reversal mid-phase, an exit during the enter or a re-show during
  the exit, seeds the new phase's elapsed time from how far the old one got, so mirrored
  poses meet where the element was instead of snapping to identity first. The box glide
  runs on a clock of its own, started by a changed box and touched by nothing else, so a
  box that changes while the element is still entering or leaving glides from where it was
  displayed, and an enter that ends with a glide still running hands over to `MOVING`. On
  the phase's clock it jumped by however far the phase had got, which a floating element
  retargeted in its first frames showed (the modal's spotlight, the focus frame). Enter and exit poses
  (`bgame_ui_transform_t`, zero is identity) become one `CF_M3x2` plus opacity around the
  subtree (`POSE_BEGIN`/`END`), computed in UI space with the rotation negated so the
  renderer's y flip turns it counter-clockwise on screen. Opacity travels per
  vertex, never as a uniform: `bgame_ui_render` keeps the overlay shader pushed for the whole
  tree with vertex attributes of 1, a pose pushes the attributes scaled by its opacity (the
  top of CF's stack is the parent's), and the shader multiplies every channel by them, since
  CF's colors are premultiplied. A uniform or a shader push starts a CF command and ends the
  batch, which made every element in transition a draw call of its own; an attribute push
  starts none. So content drawn with its own shader or attributes is not faded by a pose and
  fades itself (the modal's spotlight) or not at all (`bgame_draw_sprite_tiled`), and
  geometry CF does not stamp with the attributes is invisible in the UI, which text was
  until the CF fork stamped it. A subtree is not hoverable while
  entering or exiting, and while exiting it takes no routed action or focus move either,
  so a widget reads its buttons the same way whether it is deciding or fading out. What
  focus and hover go by is the declaration, not the phase: `transition.exiting` on the
  element or any ancestor in the UI tree (the one leaving need not be a focus node), with
  or without a duration, since an element that is on its way out takes no input whether
  or not there is an exit to play; only the animation asks for the duration. Each reader
  takes it from the tree it is working on: routing and a focus move from the previous
  tree, the end of frame fallback from the tree just built, and `bgame_ui_focus_action`
  from the tree being built, where the ancestors are already declared, so an element
  under an exit declared this very frame does not get the action the previous tree
  routed to it. Hover takes each floating element as a root and so asks its parents the
  same question; before that a floating child with no transition of its own stayed under
  the pointer for its parent's whole exit. Focus inside a leaving subtree falls back on
  the frame the exit is declared, as if the subtree were gone, so the focus frame glides
  back to the menu while the dialog fades. What is behind is live again at once for a
  subtree that is not modal, and only once it is gone for one that is: a press during a
  modal's fade was meant for the modal, most often the same button again, and here A and
  B also command a monster from the view. That is a rule of the focus tree alone, with
  no call into `modal.c`: at the end of a frame focus notes on its tree a group flagged
  `BGAME_UI_FOCUS_MODAL` whose element is declared exiting, and while the previous tree
  has the note, routing and pointer routing answer that group (so `ui_route` is silent),
  a move by navigation is refused and nothing is hovered or pointed at, so a click on
  the fading modal or on what is behind it does nothing. A focus set or a move by
  another cause is the code's own and goes through (the radial's pick enters its panel).
  The note is gone with the last frame the modal is declared in, about 0.23 s after the
  close for the game's 0.2 s fade. Remote control restates the rule over the inspect tree to
  know when not to send input (`rc.md`), so a change to it is made there too. The tree's struct grew for it, so the reload that
  brings the change in reads one tree of the old size: restart once.
  One frame stays uncovered for an exit a caller declares by its own condition (a plain
  presence): routing at the start of that frame has not seen the declaration, so it
  still names the element as the claimant and `ui_route` may voice it, though the
  element then refuses. Measured on the dungeon's target modal with an accept routed on
  every frame around the close: before, the target saw the action twice and the focus
  left on the fourth frame; now once, the focus is out on the next frame, and every
  accept and click until the modal is gone is answered by the leaving modal.
  A box glide translates the subtree; a size glide changes only the
  element's own box.
- `transform` on an element is a pose at rest: `value`, a `bgame_ui_transform_t`, and
  `snap`. It began on 2026-12-01 as a field named `snap` that was always drawn as
  declared, for a value the caller animates itself (a shake, a bump driven by a clock
  outside the UI), and was reworked the same day by the user's word: everything else
  in a declaration is a state the library carries the element toward, so the transform
  is one too and glides under the element's own transition as its box does, on a clock
  of its own so that neither restarts the other, and the caller that animates the
  value itself says so with `snap`. `snap` is a statement about one frame and not a
  mode, which is what makes a flip need no handling: the record keeps what was
  displayed, a frame with `snap` displays the declared value and records it, and a
  frame without glides from whatever was displayed last to a value that differs from
  last frame's. So off to on jumps to the declared value, and on to off glides from
  the last snapped one, or does nothing when the value did not change. An element
  without a transition has no record and nothing interpolated, so its transform is
  always drawn as declared and `snap` says nothing there. A new element starts on its
  value. The glide reports no phase and leaves hover alone. Like an enter or exit pose
  the transform only changes what is drawn: the box, hover, focus and whatever is
  attached to the element stay where the layout put them. On an element that is also
  entering or leaving the two are one pose, the transform applied first and the
  phase's around it, opacities multiplied, so a shrinking exit shrinks the transform's
  offset with it. The poses of transforms are made after every transition has run,
  since a glide of an ancestor moves the box the pivot is taken from; an enter or exit
  pose is still made in the loop, before an ancestor declared earlier has translated
  the subtree, so one with a shrink or a rotation under a gliding ancestor takes its
  pivot a glide's step off (not looked into further). An identity transform on an
  element without a transition costs nothing: the element is not listed and emits no
  pose. The element, the node, the tree and the record grew for it: restart once
  after the reload that brings it in. Checked on 2026-12-01 in the game with a
  transform put on the dungeon's portraits for the check: on the keyed element, which
  has a transition (set to 1 s), an offset switching between 0 and 40 every 2 s with
  `snap` switching every 4 s, the portrait's position read from screenshots 0.03 s
  apart; on its child, which has none, a rotation and a shrink. Without `snap` the
  portrait took 1 s over the 40 units, with it the whole way was in one screenshot,
  the frame `snap` went off with a new value it glided from where it had been snapped
  to, and the child was drawn turned and smaller throughout; with the first version,
  the boxes in `ui_tree` were still on their slots and the fade of the enter played at
  the snapped place. No test.
- A custom property animates through `bgame_ui_tween` (`<bgame/ui/tween.h>`): one float per
  element and tag in the state table, given a target, duration and curve each frame, gliding
  from the current value when the target changes and landing on it exactly, timed by
  `bgame_ui_dt` so a headless test drives it. Called inside the declaration it is the
  element's own, so `bgame_ui_focus_id() == bgame_ui_scope_id()` is "this element is
  focused" there. An exit after the element stops being declared is the widget's, through
  the transition's `exiting`, as for poses.
- Presence and the modal are addons over the core UI, not parts of it: their units
  include public headers only, never `src/ui/internal.h`, so whatever one needs from the
  core is public API. `bgame_ui_report` and `bgame_ui_start_exit` are public for
  that reason; focus, the renderer and the inspector are core and keep the internal
  header.
- Presence (`<bgame/ui/presence.h>`, `ui/presence.c`) is the general "keep declaring until the
  exit ran": `BUI_PRESENCE(key, present, decl) { children }`, or the `bgame_ui_presence_begin`
  / `bgame_ui_presence_end` pair, declares the element while the condition holds and, once it
  stops, until `bgame_ui_exited` says the exit ran, setting `exiting` itself, so the caller
  keeps nothing but the condition; an element with no transition is a plain conditional. The
  key must be findable before the open (never `BUI_GEN_ID`). The modal is a presence whose
  condition the library owns; the list will be one per key.
- Modals (`<bgame/ui/modal.h>`, `ui/modal.c`): the library owns the one open modal, and
  `bgame_ui_modal_begin(name, decl)` is the request and the declaration at once. With no
  modal active it opens the named one, then declares it wherever it is drawn, forcing root
  attachment and the modal autofocused group, true while open or leaving, with
  `bgame_ui_modal_end()` after the body. It began as dear imgui's popups, an open by name
  and a begin that was inert without one, and the open was folded into the begin on
  2026-11-29 because every use was a coroutine that opened and then looped on the begin.
  So a begin that is reached is never inert, and it belongs in a loop that stops at its
  first false: a coroutine writes `while`, one frame per iteration, ending the modal
  before it yields, which is how the menu's confirm coroutine drives one and acts on the
  outcome after the fade. An `if` reached every frame needs a flag of the caller's,
  cleared when begin answers false, or the modal is back the frame after it closed; the
  library cannot tell that from a new request. False is also the answer while another
  modal is open or leaving, which is what keeps a press during the fade from opening a
  second one. That begin is reported as a problem, at its own location and on whatever
  element is open there, for the one frame it is reached, so the log is where it is seen;
  `bgame_ui_modal_active()` is how a caller knows first, since a problem has to be
  avoidable. The open modal is only believed while its element is declared
  (`bgame_ui_declared`, see `ui.md`), so one whose caller stopped declaring it, a
  terminated coroutine above all, is forgotten a frame later instead of refusing every
  other modal for good, and a modal must be declared every frame to keep its claim. That
  check is exact only because opening is declaring: with a separate open, a modal opened
  and not yet begun was in neither tree. `bgame_ui_modal_close()` between begin and end,
  through a context holding the current modal's id, starts the exit the declared
  transition times. Begin is an object-like macro over `bgame_ui_modal_begin_at` for the
  location, like `BUI`. No macro wraps the coroutine's loop: the end must sit between the
  body and the yield, which a for increment cannot reach. Modal names hash under a scope
  of their own. Checked on 2026-11-29 with a headless driver (open, close, fade and
  reopen, a second request in the same frame and a frame later, an orphan of another
  name, the same name cut off in its fade) and in a game through `rc.md`'s commands; no
  test. A close from inside the block starts the exit of the modal's own element in the tree
  being built, not only at the next begin, so the exit starts on the frame of the close
  and everything above about a leaving subtree holds from the next frame: what is
  declared inside guards no claim and sets no `passthrough` for the fade. That is
  `bgame_ui_start_exit(id)`, the core's one write to an element after its declaration:
  one flag, one way, and only for an element that is still open, the innermost or one
  around it, a problem otherwise, so nothing reaches an element it is not inside of. A
  close from outside any block has no open element to start, and its exit begins at the
  next begin, a frame later; nothing in the game closes that way.
  `bgame_ui_modal_closing()`, between begin and end only (a problem elsewhere), answers
  whether the modal is leaving, from the close's own frame and whoever closed it, for
  what is not input (the radial's pointer grab). A reader outside the block (the party
  panel during the slot pick) cannot ask, and gets a scene variable the coroutine sets
  at each close: derived from the query at the top of the block it would reach the HUD
  a frame after the overlay started to fade.
- Focus (`ui/focus.c`) is declared through the element's `focus` field; the core calls its
  open and close hooks and hands it the `over` list at begin and the final boxes at end.
  An action routes from the focused element up (`bgame_ui_focus_route`) or from the
  innermost focus element under the pointer up (`bgame_ui_focus_route_pointer`, which
  leaves the input mode alone); the scene decides which a press means. Both answer the
  claimant's id, 0 for none; while the focused element sits in a leaving subtree the action
  is swallowed and the one leaving is answered, so the caller sees it handled and can tell
  by its transition. `bgame_ui_state_of(id, TAG)` reads what another element declared in
  its state last frame, the frame routing works on, NULL when it declared nothing. A release on a
  hovered target is an `ACTION_ACCEPT` through focus, one on nothing an `ACTION_CLICK`
  through the pointer, so a shadow click reaches the dialog's overlay, which claims it
  with Back, while the window claims it as a shield and reads nothing.
