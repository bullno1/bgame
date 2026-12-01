# Sound

- bgame's `<bgame/sound.h>`: a sound (`bgame_sound_t`) is a name mapped to its clips and
  how they play, posted by presentation code with `bgame_sound_play(&snd_x, { .pos = p })`. `dungeon_event_t` is not a sound event: the log arrives after the tick and the
  director animates it over time, so the director posts at the animation's moment, which
  is also where the position comes from (a footstep goes at the cell a move starts toward,
  with the move animation).
- Definitions follow the asset pattern, the name being the variable: `BGAME_SOUND(snd_x, .bus =
  &bus_sfx, .clips = BGAME_AUDIO_LIST(&aud_a, &aud_b), ...)` and `BGAME_SOUND_BUS(bus_x)` in
  the game's dual-use `src/sounds.h` (definitions in `sounds.c` behind `BGAME_DEFINE_SOUNDS`).
  The prefixes are the game's: `aud_` for a clip, which is a `BGAME_AUDIO` asset like `spr_` is
  a sprite, `snd_` for a sound, `bus_` for a bus. Clips go in by the address of their variable
  (`CF_Audio**`), dereferenced at play, so a reloaded clip plays from the next post and a clip
  not loaded is logged once and dropped. Zero is the default everywhere: gain in dB, jitter in
  dB and semitones, no cooldown and no voice cap, and `max_distance` 0 an unplaced sound (full
  volume, center pan). A placed one falls off squared-linear between `min_distance` and
  `max_distance` and pans by the dot with the listener's right vector, `BGAME_SOUND_PAN_WIDTH`
  wide; past the max it is not played at all. The clip is picked uniformly among all but the
  last one played.
  A play can say that it is not placed whatever its definition's range is (`unplaced` in
  the play's arguments, since 2026-12-01): for what the listener itself makes. A placed
  voice is mixed again on every update, and one at the listener's position has no
  direction, so the first small move of the listener, a camera shake, pans it hard to a
  side and back.
- Sounds and buses are registrations like kinds, walked with `BGAME_FOREACH_DEFINED_SOUND`
  and `BGAME_FOREACH_DEFINED_SOUND_BUS` (the F12 panel, a settings screen). bgame keeps the
  bus volumes, the per-sound cooldown state and the live voices in one persisted state
  (`BGAME_PRIVATE_VAR`, fixed arrays, so a change to its structs restarts) with rows keyed
  by a copied name, because the registrations are module globals and move: on load and
  after every reload `sound_resolve` (bgame's own lifecycle hooks, before the app's `init`)
  finds or makes each registration's row and writes its index back, and logs a sound with
  no bus, no clips or a bad range once there; such a sound stays at index -1 and every
  play of it is refused. So a reload keeps the sliders and the voices still playing; a
  sound or bus the new module lacks keeps its row, unused.
- Voices are polled: `bgame_sound_update`, called by the app, not by bgame (the app decides
  when, as with the scenes), drops the voices `cf_sound_is_active` denies and re-pans the placed ones against
  the listener, so a sound keeps its place while the camera turns. CF's finish callback was
  not used: one global function pointer, called on the mixer thread, that would dangle
  across a reload. A voice records its gain before the bus and the falloff so either can be
  reapplied; `bgame_sound_set_bus_volume` walks the bus's voices. Past `MAX_VOICES` a sound
  plays untracked. The listener is a position and a rotation; the pan is the dot with its
  right axis.
- The falloff and pan are pure, `bgame_sound_mix` in bgame's `src/sound/mix.c`, declared in
  `src/sound/internal.h` with the dB and semitone conversions; the game's tests compile and
  include it (`tests/sound.c`). The CF calls and the tables are in `src/sound.c`. The F12 window's
  "Sound" section has the voice count, a slider per bus and a Play button per sound, at the
  listener.
- A session has no audio device to hear, but SDL can write what the mixer gives it to a
  file: the game started with `SDL_AUDIO_DRIVER=disk` and
  `SDL_AUDIO_DISK_OUTPUT_FILE=<path>`, which SDL reports as an error at the start
  together with the format (16 bit, stereo, 44100 Hz on 2026-12-01). The file grows in
  real time, silence included, so its length is a clock: a script that notes the length
  when a remote control event arrives (`rc.md`) finds that event's sound at that offset,
  within 0.05 s that day, and the two channels show a pan. A game's
  sounds were checked that way that day, by the peak of every 20 ms.
