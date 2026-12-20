# Language data files

Each language is a single `.inc` file in this directory containing **only**
designated initializer entries for the `kStrings[STR_COUNT]` table declared in
`../src/ui/i18n.c`.  No functions, conditionals or helper code belong here.

Example entry:

```c
[STR_ABOUT_AUTHOR] = "Lefteris Garyfalakis",
```

`../src/ui/i18n.c` selects the file with a compile-time `OPENLCR_LANG` check and
provides `i18n_text()`, `i18n_utf8_next()` and `i18n_text_cells()`.  Strings
are UTF-8; non-ASCII glyphs are resolved through `ui_font_lookup()` in
`../src/ui/ui_assets.c`.

To add a language:

1. Add `OPENLCR_LANG_xx` to `../include/config.h`.
2. Copy `lang_en.inc` to `lang_xx.inc`, translate every entry, and keep each
   string to at most 21 cells (126 px at 6 px/cell).
3. Add a matching branch in `../src/ui/i18n.c` that includes `lang_xx.inc`
   (unsupported selections are a compile-time `#error`).
4. If the language needs non-ASCII glyphs, provide a 12-row, 6-column extra
   glyph table via `UI_EXTRA_FONT_COUNT` / `g_ui_extra_font[]` and extend the
   host i18n test for the new table.
