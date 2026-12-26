# Steam without Steamworks

`bgame/steam.h` is what an app can learn of Steam from its environment and the client's files,
with no Steamworks and no app id. Its functions keep nothing: each call reads again, and the
caller holds what it wants kept.

- `bgame_steam_is_deck` is Steam's `SteamDeck` variable, read as the hint SDL itself reads
  it by. It is also set in a Deck's desktop mode. Gamescope scales a window to the screen
  and keeps its aspect, and nothing there resizes one, so a windowed app has black bars
  beside it: fullscreen is the app's to ask for, the window's flags being its arguments.
- Steam's "Use Nintendo Button Layout", a setting of one controller, makes its virtual pad
  send A for B and X for Y, and nothing in the input says so. SDL undoes it only for a pad
  Steam types as a Switch one, which `bgame_steam_face_button_reversed` therefore answers
  no for. It reads the setting from the client's own files, which is unsupported ground,
  found by reading the client's UI code and settings on a Deck: the handle of the slot in
  the file `SteamVirtualGamepadInfo` names, the controller's `preferences_<serial>.vdf`
  whose serial ends in the handle's low 32 bits, the key
  `reverse_button_diamond_layout_v2`, whose suffix says it was renamed before. Steam
  rewrites that file the moment the setting changes. Steam Input's API would be the
  supported way and needs Steamworks.
- The slot is Steam's number for a virtual pad, not CF's player. CF gives player numbers
  in SDL's order and opens a pad in its first update, so an app that reads the setting at
  its start cannot ask SDL for a player's handle yet: it names the slot, the first by
  default.
- What a face button of an input means is the app's to say
  (`bgame_gamepad_face_button_mapping_t`): directional when the app uses where the button
  is, conventional when it uses what the platform makes of the letter, as a menu's accept
  and back do. `bgame_gamepad_face_button_pair` answers both sides of that under a
  reversed layout: the button to listen to and the one to draw, a prompt being a
  position. A third meaning, literal, for a binding the player changed, did as
  conventional and was removed by the user's word.
- Checked in a game over remote control with a copy of a Deck's two files and a virtual
  pad, by which button acts and which a prompt draws, and by the log for the setting off,
  a Switch type, a missing file and a missing key; the window's size in a headless
  compositor with and without the variable. Not tried: on a Deck, a Switch pad, a second
  controller (the rule from handle to serial comes from one), a Steam on Windows, whose
  path has other separators. Not covered: the first match is taken when several users of
  the client have the controller's file, and dear imgui's pad navigation reads SDL itself.
