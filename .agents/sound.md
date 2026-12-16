# Sound

- bgame's `<bgame/sound.h>`: a sound (`bgame_sound_t`) is a name mapped to its clips and
  how they play, posted by presentation code: `bgame_sound_play(&snd_x)` plays it unplaced,
  `bgame_sound_play_ex(&snd_x, (bgame_sound_play_args_t){ .pos = p })` places it or adjusts
  its gain or pitch.
  `dungeon_event_t` is not a sound event: the log arrives after the tick and the director
  animates it over time, so the director posts at the animation's moment, which is also
  where the position comes from (a footstep goes at the cell a move starts toward, with
  the move animation).
- Definitions follow the asset pattern, the name being the variable: `BGAME_SOUND(snd_x, .bus =
  &bus_sfx, .clips = BGAME_AUDIO_LIST(&aud_a, &aud_b), ...)` and `BGAME_SOUND_BUS(bus_x)` in
  the game's dual-use `src/sounds.h` (definitions in `sounds.c` behind `BGAME_DEFINE_SOUNDS`).
  The prefixes are the game's: `aud_` for a clip, which is a `BGAME_AUDIO` asset like `spr_` is
  a sprite, `snd_` for a sound, `bus_` for a bus. Clips go in by the address of their variable
  (`CF_Audio**`), dereferenced at play, so a reloaded clip plays from the next post and a clip
  not loaded is logged once and dropped. Zero is the default everywhere (`bgame_sound_t`
  documents each field and its unit), and a sound with no range is an unplaced one: full
  volume, center pan. A placed one's falloff and pan are `bgame_sound_mix`'s, the pan's width
  `BGAME_SOUND_PAN_WIDTH`.
  A play can say that it is not placed whatever its definition's range is (`unplaced` in
  the play's arguments, which the plain call sets): for what the listener itself makes and
  for the UI's. The plain call is unplaced since its callers have no position, and zeroed
  arguments would place a ranged sound at the world's origin. A placed voice is mixed again
  on every update, and one at the listener's position has no direction, so the first small
  move of the listener, a camera shake, pans it hard to a side and back.
- The pan law is bgame's, not CF's. `bgame_sound_mix` answers with the gain of each
  channel, the falloff in it: an unplaced sound has both at 1, the clip as its file has
  it, and a placed one keeps its near side and lowers the far one by the pan's width. That
  is a balance, the law for a stereo clip and miniaudio's default. A mono clip loses up to
  3 dB of its power at the side by it; constant power for a mono clip, as FMOD and Web
  Audio have it, is the law to add here, by the clip's channel count, when a placed mono
  sound shows the loss. CF takes the two gains as a volume and a pan
  (`bgame_sound_mix_to_cf`): its voice pan is linear, the left at `volume * (1 - pan)` and
  the right at `volume * pan`, as its header states, so every pair of gains has its volume
  and pan, and an unplaced sound is a volume of 2 at the center. Nothing caps that volume:
  a gain above 0 dB plays louder than the clip's file. It was capped at 1 at first, which
  made a positive gain do nothing on a sound already at full volume. CF's mixer has no
  limiter and saturates at 16 bits, so the headroom is the game's to leave, in its clips,
  gains and bus volumes. CF's global pan was linear as well, a second half at the center
  for every voice and for music with nothing gained by it: it is a balance now
  (`cs_global_pan_gain` of cute_sound) and music plays at its file's level. A centered
  voice was a quarter of its file before all this, so a level set by ear then is 12 dB
  too high now. Making CF's voice pan a balance too was tried and taken back, by the
  user's word: the linear pan is a law CF's users may count on, and the law of a placed
  sound belongs with its placement. Checked from recordings (the last point): cute_sound
  alone in a driver with test tones, for pans and global pans at and off the center, a
  mono and a stereo clip, the volumes and pans bgame sends, and music; in a game an
  unplaced sound at the samples of its file, the same with a gain of 3 dB set from a
  debugger, and a placed stereo one in line with the listener and on each side.
- Sounds and buses are registrations like kinds, walked with `BGAME_FOREACH_DEFINED_SOUND`
  and `BGAME_FOREACH_DEFINED_SOUND_BUS` (the F12 panel, a settings screen). bgame keeps the
  bus volumes, the per-sound cooldown state and the live voices in one persisted state
  (fixed arrays, so a change to its structs restarts) with rows keyed by a copied name,
  because the registrations are module globals and move: on load and after every reload
  bgame's own lifecycle hooks, before the app's `init`, find or make each registration's
  row and log there, once, a sound that cannot play (`sound_resolve` has what makes one);
  every play of such a sound is refused. So a reload keeps the sliders and the voices
  still playing; a sound or bus the new module lacks keeps its row, unused.
- Voices are polled: `bgame_sound_update`, called by the app, not by bgame (the app decides
  when, as with the scenes), drops the voices `cf_sound_is_active` denies and re-pans the
  placed ones against the listener, so a sound keeps its place while the camera turns.
  CF's finish callback was not used: one global function pointer, called on the mixer
  thread, that would dangle across a reload. A voice records its gain before the bus and
  the falloff so either can be reapplied, as `bgame_sound_set_bus_volume` does. Past
  `MAX_VOICES` a sound plays untracked. The listener is `bgame_sound_set_listener`'s.
- The falloff and pan are pure, `bgame_sound_mix` in bgame's `src/sound/mix.c` with the dB
  and semitone conversions; the game's tests compile and include it (`tests/sound.c`). The
  F12 window's "Sound" section has the voice count, a slider per bus and a Play button per
  sound, at the listener.
- A session has no audio device to hear, but SDL can write what the mixer gives it to a
  file: the game started with `SDL_AUDIO_DRIVER=disk` and
  `SDL_AUDIO_DISK_OUTPUT_FILE=<path>`, which SDL reports as an error at the start
  together with the format (16 bit, stereo, 44100 Hz when it was tried). The file grows
  in real time, silence included, so its length is a clock: a script that notes the
  length when a remote control event arrives (`rc.md`) finds that event's sound at that
  offset, within 0.05 s, and the two channels show a pan. A game's sounds were checked
  that way, by the peak of every 20 ms.
