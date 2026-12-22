# UI: transitions, presence, modals and focus

- Transitions: a new id enters, a changed box moves
  from where it was displayed, `exiting` is declared by the widget and timed by the library,
  and a transition under an exiting one is exiting too,
  so a child's exit pose plays with its parent's and only the root of what leaves declares it;
  the widget keeps declaring until `bgame_ui_exited(id)` says the exit ran to its end last
  frame (the one phase the library never resets by itself), and
  the library never infers an exit from an element no longer declared, since its content
  died with its frame. A reversal mid-phase, an exit during the enter or a re-show during
  the exit, seeds the new phase's elapsed time from how far the old one got, so mirrored
  poses meet where the element was instead of snapping to identity first. The box glide
  runs on a clock of its own, started by a changed box and touched by nothing else, so a
  box that changes while the element is still entering or leaving glides from where it was
  displayed, and an enter that ends with a glide still running hands over to `MOVING`. On
  the phase's clock it jumped by however far the phase had got, which a floating element
  retargeted in its first frames showed (the modal's spotlight, the focus frame). Enter and
  exit poses (`bgame_ui_transform_t`, zero is identity) are one transform plus opacity
  around the subtree (`bgame_ui_pose_t`). Opacity travels per vertex, never as a uniform:
  the overlay shader (`src/ui/overlay.glsl`) stays pushed for the whole tree and a pose
  pushes vertex attributes scaled by its opacity (the top of CF's stack is the parent's),
  which the shader multiplies every channel by, since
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
  no call into `modal.c`: while the previous tree has a group flagged
  `BGAME_UI_FOCUS_MODAL` whose element is declared exiting, routing and
  pointer routing answer that group (so `ui_route` is silent),
  a move by navigation is refused and nothing is hovered or pointed at, so a click on
  the fading modal or on what is behind it does nothing. A focus set or a move by
  another cause is the code's own and goes through (the radial's pick enters its panel).
  The rule ends with the last frame the modal is declared in. Remote control restates it
  over the inspect tree to know when not to send input (`rc.md`), so a change to it is
  made there too.
  One frame stays uncovered for an exit a caller declares by its own condition (a plain
  presence): routing at the start of that frame has not seen the declaration, so it
  still names the element as the claimant and `ui_route` may voice it, though the
  element then refuses. Checked on the dungeon's target modal with an accept routed on
  every frame around the close.
  A box glide translates the subtree; a size glide changes only the
  element's own box.
- `transform` on an element is a pose at rest: `value`, a `bgame_ui_transform_t`, and
  `snap`. It began as a field named `snap` that was always drawn as
  declared, for a value the caller animates itself (a shake, a bump driven by a clock
  outside the UI), and was reworked by the user's word: everything else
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
  offset with it. Every pose is made after every transition has run
  (`run_transforms`), an element's enter or exit pose and then its transform's, since a
  glide of an ancestor moves the box the pivot is taken from. An enter or exit pose was
  made in the loop of `run_transitions` at first, before an ancestor had translated the
  subtree, and one with a shrink or a rotation under a gliding ancestor turned or shrank
  about a point as far off its box as the ancestor still had to glide. Checked with a
  headless driver by the pose commands of every frame: under an element that glides, a
  shrink and a half turn on the enter and a shrink on the exit leave the centre of the
  box where it is, and the matrices of an element with an enter pose and a transform
  under nothing that glides are the same as before. An identity
  transform on an element without a transition costs nothing. Checked in the game with a
  transform put on the dungeon's portraits for the check, on an element with a
  transition and on a child without one, the positions read from screenshots. No test.
  A rotation is counter-clockwise on screen, as the header says, and that holds on the
  CF fork only: `make_node_pose` negates the angle for the UI's space, y down, which is
  right for a matrix that turns counter-clockwise for a positive angle where y is up.
  Upstream's `cf_make_rotation`, `cf_make_transform_TSR` and `CF_MAKE_TSR` are the
  transpose of that, so `cf_draw_rotate` turns clockwise there, as upstream's camera
  topic documents, and a pose's rotation came out clockwise; no declaration had one
  until a game put one on an element, where a recording showed it. The fork's builders
  were given the direction of `cf_mul_sc_v2`, by the user's word, instead of a sign
  dropped here. `bgame_lerp_transform` takes its matrix from the same builder, so its
  rotation changed direction with it; nothing was found calling it.
  A rotation glides as the number it is, so a declared angle that wraps (270 degrees to
  0) turns the long way: the caller keeps it unwrapped.
  A box is recorded and glided in the space of the nearest ancestor that has a
  transition, not in the UI's: `run_transitions` takes the element's laid out box off that
  ancestor's laid out origin, which is still the layout's then, a child being run before
  its parents, and the ancestor's own glide translates the subtree. So a child that keeps
  its place inside a gliding parent has an unchanged target and moves with it once; one
  whose place inside changes too glides that change while it moves with the parent; a
  floating child attached to its parent moves with it like any other. In the UI's space,
  as it was at first, the child saw its own box change and started a glide to it under a
  parent that translated it by what was left of its own: a whole move behind where it
  was shown and double the travel, three times with three levels, and the child attached
  elsewhere was dragged off and back. The nearest ancestor with a transition and not the
  parent, so that under a parent without one that the layout moves a child still glides,
  and an element with no such ancestor is as it was. The subtraction rounds differently
  as the ancestor moves, which `rect_equal`'s tolerance takes, so the child reports no
  move. Not handled: an element whose nearest such ancestor is another one than last
  frame, whose record is then read in the new space, one jump; a record across the
  reload that brings this change in. Checked with a
  headless driver of the UI core, a child of each of those kinds under an element that
  glides, whole and fractional positions, by the boxes and the phases read every frame;
  and in a game by a recording of a child with a transition inside a floating element
  that glides. No test.
  A floating element attached to the root or to another element is outside every glide:
  no element it is declared in translates it or what is under it, and its record, and
  the records under it up to the next transition, are in the UI's space. Its box follows
  from its anchor and not from where it is declared, and while the declaring element
  translated it, one without a transition was dragged off its anchor by what the glide
  had left and came back with it, and one with a transition only stayed by gliding
  against that. These records being all in one space, an element that is attached to
  another anchor glides from where it was shown to the new one, which is what such an
  attachment is used for (a frame that follows the focus). Having it follow its anchor's
  glide instead was considered and not done: the record would be in the anchor's space,
  where two anchors of one size give the same target and no glide starts, and a glide
  between two spaces starts from the wrong place, so a record would have to keep its box
  on screen and the element it followed, and an anchor being no ancestor, the pass
  could no longer be one walk with children before parents. What that leaves: an
  element attached to something inside an element that glides aims at the anchor's laid
  out box, the end of the glide. With a transition of the same duration and curve it
  glides beside the anchor; without one it is there at once, also when the anchor is the
  element it is declared in, which it followed before this. An element that does not
  follow so is reported (`report_floating_not_following`): one attached by id to a
  gliding element or to something that moves with one, on the frames that element is
  off its laid out position. Declared under the gliding element, it is reported unless
  its own transition has that element's duration and curve, since it followed that
  element exactly before. Declared outside, only when it has no transition at all: one with a
  transition of its own glides on its own time on purpose, as a frame that follows the
  focus does, which can neither be declared under whatever has the focus nor match
  every element's transition. Not on the declaration alone, which would flag every such
  element under an ancestor whose transition only fades and never moves; the cost is a
  problem that comes and goes with each glide, read in the log rather than in the
  inspector. The message names the gliding element and what to declare instead: the
  attachment to the parent when the anchor is the parent, else the element under its
  anchor or the gliding element's transition. The check returns at once on a frame
  where nothing glides, which `run_transitions` counts, so it costs nothing at rest;
  while something glides it walks up from each such element's anchor, and from the
  element only to tell a transition that differs under the gliding element from one
  outside it. Not reported: an element whose longer transition is still running when
  the gliding element's has ended. And an element that changes
  between the attachment to its parent and another kind changes space, one jump by the
  origin of the ancestor. Checked with a headless driver, floating children of each
  attachment with and without a transition under an element that glides, one attached
  to another anchor on the frame of the move, one declared outside and attached inside,
  with the problems of every frame read back through the inspector's tree;
  and in a game by the boxes of re-attached elements sampled through their glides, each
  on the line between its ends, and no problem logged. No test.
- A custom property animates through `bgame_ui_tween`: one float per element and tag,
  gliding from the current value when the target changes and landing on it exactly, timed by
  `bgame_ui_dt` so a headless test drives it. Called inside the declaration it is the
  element's own, so `bgame_ui_focus_id() == bgame_ui_open_id()` is "this element is
  focused" there. An exit after the element stops being declared is the widget's, through
  the transition's `exiting`, as for poses.
- Presence and the modal are addons over the core UI, not parts of it: their units
  include public headers only, never `src/ui/internal.h`, so whatever one needs from the
  core is public API. `bgame_ui_report` and `bgame_ui_start_exit` are public for
  that reason; focus, the renderer and the inspector are core and keep the internal
  header.
- Presence is the general "keep declaring until the exit ran" (`BUI_PRESENCE`, or the
  `bgame_ui_presence_begin` / `bgame_ui_presence_end` pair), setting `exiting` itself, so
  the caller keeps nothing but the condition; an element with no transition is a plain
  conditional. The key must be findable before the open (never `BUI_GEN_KEY`). The modal
  is a presence whose condition the library owns; the list will be one per key.
  A presence opens before its declaration is evaluated, as `BUI` does, so a state, a
  tween or a query of the open element in the braces is the presence's own; the
  declaration was an argument of the begin call at first and saw the parent.
  `bgame_ui_presence_begin_at` was a function taking a finished element until the names
  were put under one rule (`ui.md`); it is a macro over the same two steps since, so a
  composite's declaration is evaluated after the open as well. A leaving presence
  starts its exit between the open and the
  declaration, which is why an exit started on an open element stands whatever is
  configured after it: `bgame_ui_configure` keeps the flag. Checked with a headless
  driver: the block, the pair and the form with a location leave over the same frames
  and are then gone, and one whose condition holds again while leaving stays.
- Modals: the library owns the one open modal, and
  `bgame_ui_modal_begin(key, decl)` is the request and the declaration at once, true
  while the modal is open or leaving, with `bgame_ui_modal_end` after the body
  (`bgame_ui_modal_begin_at` for a composite's location). Both are macros over
  `bgame_ui_modal_open` and `bgame_ui_modal_configure`, so a modal's declaration is
  evaluated with the modal open and may use its state, as any element's; the open is
  still the request, and answers false without the declaration being evaluated once
  the exit has run. The key is the element's, as
  `BUI` takes one, and is passed through: the modal is the element that key declares
  where the begin stands, so `bgame_ui_id_of` there names it, and a rooted key gives one
  whose id does not depend on the place. It took a name at first, hashed under a base
  of its own at the top, which kept a modal apart from an element of the same name and
  made a key mean something other than it says. It began as dear imgui's
  popups, an open by name and a begin that was inert without one, and the open was folded
  into the begin because every use was a coroutine that opened and then looped on the
  begin.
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
  check is exact only because the request is the declaration: with a request made apart
  from it, a modal requested and not yet begun was in neither tree.
  `bgame_ui_modal_dismiss()` between begin and end
  starts the exit the declared transition times. It was called a close until `close`
  became the name of what closes an element, the modal's included
  (`bgame_ui_modal_close`, which `bgame_ui_modal_end` is): a call left under the old
  name compiles and closes the element early instead of dismissing. No macro wraps the coroutine's loop:
  the end must sit between the body and the yield, which a for increment cannot reach.
  Checked with a headless driver, by the begin, the begin with a location and the three
  steps called directly, each open, dismissed and gone, and in a
  game through `rc.md`'s commands; no test.
  A dismissal from inside the block starts the exit of the modal's own element in the tree
  being built, not only at the next begin, so the exit starts on the frame of the dismissal
  and everything above about a leaving subtree holds from the next frame: what is
  declared inside guards no claim and sets no `passthrough` for the fade. That is
  `bgame_ui_start_exit(id)`, the core's one write to an element after its declaration:
  one flag, one way, and only for an element that is still open, the innermost or one
  around it, a problem otherwise, so nothing reaches an element it is not inside of. A
  dismissal from outside any block has no open element to start, and its exit begins at the
  next begin, a frame later; nothing in the game dismisses that way.
  `bgame_ui_modal_is_being_dismissed()`, between begin and end only (a problem elsewhere), answers
  whether the modal is leaving, from the dismissal's own frame and whoever dismissed it, for
  what is not input (the radial's pointer grab). A reader outside the block (the party
  panel during the slot pick) cannot ask, and gets a scene variable the coroutine sets
  at each close: derived from the query at the top of the block it would reach the HUD
  a frame after the overlay started to fade.
- A navigation that went nowhere is read with `bgame_ui_focus_refusal`, settled with the
  focus change and apart from it, so that a reader of the change has no case that is not
  one. A frame in which the focus moved reports no refusal. `bgame_ui_focus_move` records
  its own; an element that claims a direction and cannot act on it calls
  `bgame_ui_focus_refuse`, since a claimed action never reaches the move and only the
  claimant knows. The request and the direction are both told: the direction is a unit
  vector in UI space from whoever refuses, zero for none, as for a next or a previous of a
  lone target. It is not derived from the layout: next and previous go by the declaration
  order of the whole scope, which the direction of the target's parent says nothing about.
- A turn of the wheel is pointer input as a move is: it switches the input mode and, where
  hovering focuses, focuses the target under the pointer. Nothing scrolls by itself: a
  widget asks `bgame_ui_wheel` for its element and moves its clip offset or what it
  declares. It answers for every element under the pointer, so a scrolled element inside
  another has to settle which one takes the turn. A focus move goes by the displayed
  boxes, so one among elements that glide in opposite ways or appear at rest beside
  gliding ones can pick the wrong target; a list that scrolls claims the directions and
  steps by its own order (`ui-scroll.md`).
- Focus is declared through the element's `focus` field.
  An action routes from the focused element up (`bgame_ui_focus_route`) or from the
  innermost focus element under the pointer up (`bgame_ui_focus_route_pointer`, which
  leaves the input mode alone); the scene decides which a press means. While the
  focused element sits in a leaving subtree the action is swallowed and the one leaving
  is answered as the claimant, so the caller sees it handled and can tell
  by its transition. `bgame_ui_state_of(id, TAG)` reads what another element declared in
  its state last frame, the frame routing works on. A release on a
  hovered target is an `ACTION_ACCEPT` through focus, one on nothing an `ACTION_CLICK`
  through the pointer, so a shadow click reaches the dialog's overlay, which claims it
  with Back, while the window claims it as a shield and reads nothing.
