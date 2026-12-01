# Text: formatting, rich text and translations

A string for the UI or any other frame-lived text is formatted with `bgame_print`,
`bgame_translate` and friends (`bgame_template` for a template only known at runtime), the bfmt
siblings of `bgame_fmt` (`<bgame/allocator/frame.h>`): the result is a `bgame_str_t` in the
frame arena, NUL-terminated, with no buffer to size or free. A call must not nest inside
another's formatting (a user formatter or a locale callback): the inner one logs an error,
writes nothing and yields an empty string. A formatter writes to its `ctx` instead. UI labels
go through `bgame_ui_text` / `bgame_ui_ptext` (`<bgame/ui/string.h>`), the same string
translated in the language `bgame_ui_set_translation` chose; `bgame_ui_rich_text_t::text` takes
it as is (`BGAME_LIT_STR` for a literal, `bgame_str` for a C string). Text is drawn with
`bgame_ui_rich_text` (`<bgame/ui/rich_text.h>`), a content like the sprite's, usually through
`BUI_TEXT(...)` in the element's `.content`; the element's width sizing decides wrap (grow or
fixed) or fit to the text. It is modelled on Flutter's `TextTheme` plus `DefaultTextStyle`:
`bgame_ui_rich_text_t` is the call (text, justify, `style`) and `bgame_ui_text_style_t` the
look (font, size, color, outline, shadow), always complete, since a nullable field would need a
sentinel and zero alpha is a color a fade reaches. The game's roles are `text_theme_t`
(`src/theme.h`: header, button, title, tooltip, and the `disabled` color no role owns), built
by `theme_default` and pushed by every scene at its root as the `text_theme` context, so a text
picks its role with `.style = &bgame_ui_peek_ctx(text_theme)->title`. bgame owns one context of
its own, `bgame_ui_text_style`: a `style` of NULL means the current one, so a scope that draws
many texts in one role pushes it once (the dungeon's HUD bar) and its texts pass nothing. A
one-off variation copies the role into a local and edits it (the disabled menu button); a
scope-wide one pushes `bgame_ui_text_style` and edits `BUI_CTX`, since a push copies the
parent. A style with no font, which is what an empty stack peeks, draws red in Calibri, CF's
embedded font, so a missing style is seen rather than crashed on. bgame's own widgets never
pick a role: one that needs text takes a style pointer. A language is a `bgame_translation_t`
asset (`<bgame/asset/translation.h>`, `BGAME_TRANSLATION(tr_de, "/assets/i18n/de.po")`), a
`.po` read into a table keyed by context and source text, with its `Language:` header for the
plural rules (`bfmt_cldr_plural_rule`, implemented in bgame's `libs.c`). Fuzzy, empty and
obsolete entries count as untranslated and plural forms are refused, since a plural lives
inside the template. It reloads in place when the file changes, keeping the old table if the
new file does not parse. `bgame_ui_set_translation` (NULL for the source text, English plural
rules) is what `bgame_ui_text` translates with: the UI builds the locale itself, in a plain
static rebuilt when the chosen asset, its version or the module changes, so no caller ever
holds a `bfmt_locale_t`; `bgame_ui_locale()` is for one use, never stored. A translation that
fails to render is logged once and dropped. `cmd/linux/extract` collects the text into the
catalog (`POT` in bgame.env, `i18n/4rogues.pot` for the game) and merges it into every `.po`
under `assets/i18n` (`TRANSLATIONS_DIR`): each unit under `EXTRACT_DIRS` (default `src`) is
preprocessed with `BFMT_EXTRACT` and fed to `xgettext`, so it needs a build first and sees only
what the compile database lists. Locations are per file, relative to the project root, and the
creation date is stripped, so the `.pot` only changes when the text does and is versioned.

A span in a color of its own is `<tint=#f4a13a>...</tint>`, bgame's tag since 2026-12-02,
not CF's `<color>`: CF's effect replaces the pushed color in every pass, so under a style
with a shadow or an outline the span's shadow and outline come out in the span's color
(seen that day in a game: a hard shadow doubled the name, a blurred one smeared it).
`tint` does what `color` does in the fill and nothing in the passes under it. CF hands an
effect no userdata and nothing pushed that tells the pass, so the pass is a file static
of `rich_text.c`, set around each `cf_draw_text`, which calls the effects before it
returns; outside the rich text it is the fill, so the tag works in a bare `cf_draw_text`
too. It is registered when the first rich text of a module is declared, through
`BGAME_FN_WRAPPER` since CF keeps the pointer in the host. It replaces the alpha too, as
`color` does. `<color>`, `<gradient>` and an effect of a game's that sets a color are as
they were: a game's would need the pass made public, which nothing asked for. The user
chose this over a pushed flag in the CF fork that drops every effect's color, which would
have covered those and been one more difference from upstream; and turning the effects
off for a pass (`cf_push_text_effect_active`) is no way, since CF then draws the tags as
text. Checked that day in the game's log panel, at 800 by 600: the name and the amount in
their colors over a shadow in the shadow's, the same after a reload.
