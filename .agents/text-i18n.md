# Text: formatting, rich text and translations

A string for the UI or any other frame-lived text is formatted with `bgame_print`,
`bgame_translate` and friends (`bgame_template` for a template only known at runtime), the bfmt
siblings of `bgame_fmt`: the result is a `bgame_str_t` in the frame arena, NUL-terminated, with
no buffer to size or free. A call must not nest inside another's formatting (a user formatter
or a locale callback): the inner one logs an error, writes nothing and yields an empty string.
A formatter writes to its `ctx` instead. UI labels go through `bgame_ui_text` /
`bgame_ui_ptext`, the same string translated in the language `bgame_ui_set_translation` chose;
`bgame_ui_rich_text_t::text` takes it as is (`BGAME_LIT_STR` for a literal, `bgame_str` for a
C string). Text is drawn with `bgame_ui_rich_text`, a content like the sprite's, usually
through `BUI_TEXT(...)` in the element's `.content`; the element's width sizing decides wrap
(grow or fixed) or fit to the text. It is modelled on Flutter's `TextTheme` plus
`DefaultTextStyle`: `bgame_ui_rich_text_t` is the call and `bgame_ui_text_style_t` the look,
always complete, since a nullable field would need a sentinel and zero alpha is a color a fade
reaches. The game's roles are `text_theme_t`, built by `theme_default` and pushed by every
scene at its root as the `text_theme` context, so a text picks its role with
`.style = &bgame_ui_peek_ctx(text_theme)->title`. bgame owns one context of its own,
`bgame_ui_text_style`: a `style` of NULL means the current one, so a scope that draws many
texts in one role pushes it once (the dungeon's HUD bar) and its texts pass nothing. A one-off
variation copies the role into a local and edits it (the disabled menu button); a scope-wide
one pushes `bgame_ui_text_style` and edits `BUI_CTX`, since a push copies the parent. A style
with no font, which is what an empty stack peeks, draws red in Calibri, CF's embedded font, so
a missing style is seen rather than crashed on. bgame's own widgets never pick a role: one that
needs text takes a style pointer. A language is a `bgame_translation_t` asset
(`BGAME_TRANSLATION(tr_de, "/assets/i18n/de.po")`), a `.po` keyed by context and source text,
with its `Language:` header for the plural rules (`bfmt_cldr_plural_rule` has the languages
it knows). Fuzzy, empty and obsolete entries count as untranslated and plural forms are
refused, since a plural lives inside the template. It reloads in place when the file changes,
keeping the old table if the new file does not parse.
`bgame_ui_set_translation` (NULL for the source text, English plural rules) is what
`bgame_ui_text` translates with: the UI builds the locale itself, in a plain static rebuilt
when the chosen asset, its version or the module changes, so no caller ever holds a
`bfmt_locale_t`; `bgame_ui_locale()` is for one use, never stored. A translation that fails to
render is logged once and dropped. `cmd/linux/extract` collects the text into the catalog
(`POT`) and merges it into every `.po` under `TRANSLATIONS_DIR`: each unit under
`EXTRACT_DIRS` (`cmd/common.sh` has the defaults of the three, bgame.env the project's) is
preprocessed with `BFMT_EXTRACT` and fed to `xgettext`, so it needs a build first and sees only
what the compile database lists. Locations are per file, relative to the project root, and the
creation date is stripped, so the `.pot` only changes when the text does and is versioned.

A span in a color of its own is `<tint=#f4a13a>...</tint>`, bgame's tag, not CF's
`<color>`: CF's effect replaces the pushed color in every pass, so under a style with a
shadow or an outline the span's shadow and outline come out in the span's color (a hard
shadow doubled the name, a blurred one smeared it). `tint` does what `color` does in the
fill and nothing in the passes under it. CF hands an effect no userdata and nothing pushed
that tells the pass, so the pass is a file static of `rich_text.c`, set around each
`cf_draw_text`, which calls the effects before it returns; outside the rich text it is the
fill, so the tag works in a bare `cf_draw_text` too. It is registered when the first rich
text of a module is declared, through `BGAME_FN_WRAPPER` since CF keeps the pointer in the
host. It replaces the alpha too, as `color` does. `<color>`, `<gradient>` and an effect of
a game's that sets a color are as they were: a game's would need the pass made public,
which nothing asked for. The user chose this over a pushed flag in the CF fork that drops
every effect's color, which would have covered those and been one more difference from
upstream; and turning the effects off for a pass (`cf_push_text_effect_active`) is no way,
since CF then draws the tags as text. Checked in the game's log panel: a name and an
amount in their colors over a shadow in the shadow's, the same after a reload.

A keyboard key is drawn with `bgame_ui_keycap`, a content that holds a rich text content
for its label and calls that content's own measure and draw, the draw with a copy of the
box whose `content` places the label in the cap: rich text's draw reads only the box's
`content` and `id`, so this is how one content places another without a public call
for it. Drawing the label again from the style would have been a second copy of the passes,
losing the outline, the shadow and `<tint>` the day rich text changes. The label is CF
markup like any rich text, so the `<` key's is `/<`, CF's escape; any label added to the
table that holds a `<` needs the same. Labels are not translated, by the user's decision.
An arrow key has no text and draws an arrow
in the label's color and shadow, sized from a one-character stand-in measured by the same
rich text, so its cap is as tall as every other and square. The padding is the space
between the label and the border's inner edge when the style draws a border, and the
cap's edge when it does not, so a filled and an outlined cap of one padding show the same
margin around the label.

The label is centred in the cap on the box rich text measures, across and down, and on
nothing of the font's own: every label of one style is as tall as the next, so a row of
them shares a baseline, and `.` and `_` sit low as on a printed key. A style without a font
or a size is centred the same way, so its red fallback shows. Centring the ink, read back
from markup bounds, is not needed: the CF fork measures a line's width without the
rasterizer's pad and draws a glyph where it measures it.

A keycap declared with `pixel_snap` rounds itself to device pixels when it draws, by the
user's decision that CF's text is not snapped there for every text. It is an option and off
unless asked for, since a cap that rounds itself steps by whole pixels while a transition
moves it; without it a keycap draws as any other content does. With it: its box (the place and the size apart, so that caps of
one size stay one size) and the label's top left, both through the draw transform
(`cf_draw_peek`), which holds the UI's zoom. CF rounds a text's pen to whole units, a unit
and a half of a pixel apart at a zoom of 1.5, so the label is drawn at whole units under a
translation by the remainder: the rounding CF does is then of nothing. Every cap of one
size is the same picture, where a label placed by the layout alone sat up to three quarters
of a pixel off, differently in each row. Under a transform with a rotation or a skew, or a
scale of zero, nothing is rounded. Not solved: the baseline is a whole count of units under
the label's top, the font's ascent rounded, which a keycap cannot read, so at a zoom that is
not whole the baseline can fall between two pixels, in every cap alike (Rubik Bold at 16 and
a zoom of 1.5 does). A glyph's side bearings still move a label up to a pixel across.
