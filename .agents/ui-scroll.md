# UI: the scrolling list

- `BUI_SCROLL` (`<bgame/ui/scroll.h>`) shows a range of indices and declares only the ones
  near its view, so a long list costs what is on screen. It uses the public API alone, like
  the modal. An item is an element declared with `bgame_ui_scroll_item_key(index)`, once for each
  index `BUI_SCROLL_FOREACH` hands out. The index is the item's identity: a ring keeps
  counting and moves `first` and `end`, and never reuses an index. `break` leaves the
  loop's elements open, as in `BUI_LIST_FOREACH`.
- The position is the index at the end of the view and not an offset in pixels, so items
  added while the user reads elsewhere move nothing. It is vertical and anchored at its end;
  a list anchored at its start was left until something needs one.
- The items slide as one block: the clip's offset takes the height of every item the
  position passes and decays. Each item gliding by its own transition was tried first: under
  a fast scroll every item was at another point of its glide and the new ones were at rest
  already, which looked compressed. So an item has no glide of its own.
- What an item takes is the distance between its end and the one before it, last frame. So
  anything may be declared between two items, a separator, and is counted. An item that has
  not been laid out is taken for as tall as the shortest that was, the shortest so that too
  many are declared and not too few; the height was a field of the config first and is
  measured by the user's word. Before anything was measured only `overscan` items are
  declared, for a frame. An item added at the end is declared a frame before the view moves
  to it, to have its size. The items past the end sit in an element of no height, so that
  they follow the last one without moving it.
- `overscan` is how many items are declared past either edge. It bounds how far the drawn
  items trail the position, so a lower `settle_rate` or a faster scroll wants more of it.
- An item is declared by a key and not by calls of its own (an open, a configure and a
  close): with a key any composite that takes one is an item, and its root is what a step
  focuses, where a wrapper would take the focus from the composite inside it.
- The element is a focus group. The caller declares the claims, reads the actions and the
  wheel in the block and queues what they mean, by the user's word, with one call,
  `bgame_ui_scroll_control`: `step` and `page` move the focus and the view after it, `slide`
  moves the view and the focus stays under the pointer. They are separate fields because of
  what happens to the focus, and one call because a list wants all of them in one place and
  they exclude each other: a step drops a page of the same frame, and either ends a slide.
  Queued in the block they are applied in the next frame. A claim of the group is only reached from
  a focus inside it. A step goes by the index and not by the focus's search, which goes by
  the displayed boxes and once went backwards under a held direction. An item has to be a
  focus target for a step to land on it.
- A step or a page that leaves the focused item where it is, at either end, is reported
  with `bgame_ui_focus_refuse` (`ui-transitions-focus.md`) when it is applied, and not
  returned by `bgame_ui_scroll_control`: the call only queues, and an item added or a
  focus request before the next declaration changes the answer. It is reported as up or
  down for a page too, since the list does not know which action its caller made a page
  of. A `slide` at an end is not reported: the wheel has no focus to refuse.
- A `page` is anchored on the focused item, which goes to the other edge of the
  view, and the focus goes to the farthest item that fits with it. It is a field of its own
  and not a step by the count of items in view, which was tried first: where the items ahead
  are taller, or have more declared between them, that count skipped items. What is ahead
  may not be measured yet, so the page is taken again from its anchor a frame later.
- The view follows the focus only under navigation: under the pointer, hovering an item cut
  at the edge would scroll for as long as the pointer moves. After a `slide` the
  focus stays with what is under the pointer until the next key. While `follow_end` holds
  it does nothing, and neither does it under navigation with the focus in the list, since the view would go straight back.
- `bgame_ui_scroll_focus` leaves a request in the list's state, taken when the list is
  declared next, because an item out of the view is not in the tree to take a focus.
- `bgame_ui_scroll_displacement` is how far the items are from where they come to rest, for what attaches to an item and has a transition: a glide
  starts over when its target moves, so it stands still during a scroll unless the displacement is
  taken out of its target, in the declaration and not in the draw.
- `bgame_ui_scroll_visible_range` is what is in view, in indices with a fraction, for a scroll
  indicator the caller draws. It counts items and not pixels, since the height of those out
  of the view is not known, so the size of a thumb made from it varies a little where the
  heights do. It has the displacement in it, so a thumb moves with the items and takes no
  transition of its own. `BUI_SCROLL_FOREACH` captures it from last frame's boxes, by the
  user's word, so it is asked after the loop; a walk over the heights was there first. An
  edge that no declared item crosses keeps its last value: a page or a jump can leave the
  item at last frame's edge undeclared, and the thumb would change size for a frame.
  An edge is snapped to an item's end it all but touches: a rounding error there read as a
  list that does not fit.
- Checked in a game over remote control by the boxes of the tree on sampled frames. Not
  tried: a focus request far from the view, focus targets inside an item, a list in a list.
