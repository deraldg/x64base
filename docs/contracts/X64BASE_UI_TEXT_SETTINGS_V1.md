# x64base UI text settings contract v1

Status: active (owner "go" 2026-12-18 PT). Owner: member.derald.
Project: project.x64base.gui.

## Rule

Owner, 2026-12-18 PT: typeface and size settings are "central, one source of
truth for all our apps". Every house GUI -- the LabTalk Portal, the Cascade
ERP browser, the ArcticTalk Workbench and its data-dictionary view, and every
later app -- takes its text size and typeface from ONE per-user setting,
through ONE reader per language. No app keeps its own copy, and none hard-codes
a font family or size.

## The file

| Platform | Path |
| --- | --- |
| Windows | `%LOCALAPPDATA%\x64base\ui\text_size.json` |
| elsewhere | `$XDG_CONFIG_HOME/x64base/ui/text_size.json` (`~/.config` when unset) |

```json
{"version": 1, "font_size": 14, "font_family": "", "fixed_family": ""}
```

| Key | Meaning |
| --- | --- |
| `version` | `1`. A reader ignores keys it does not know. |
| `font_size` | Points, integer, clamped to 8..32. `0`, a negative value or a missing key = the system size. |
| `font_family` | Proportional typeface; `""` = the system font. |
| `fixed_family` | Fixed-width typeface for detail/text panes; `""` = the system fixed font. |

### The look (added 2026-12-29 PT, AIF-215)

The desktop house apps (`house_app`, `cascade_app`, `sap_app`) keep more
choices here. The first four are made in **View, Colors**, and all of them in
**Edit, Preferences**. A missing key is the usual look.

| Key | Meaning |
| --- | --- |
| `theme` | A `Theme_ID` of `HOUSE_Themes`; missing = the theme the app's own row names; `none` = the system's colors. An app whose table has no such theme uses its own. |
| `light` | `light` or `dark`; missing = what the system has. |
| `grid_lines` | `true` = lines around every row and column of a list. |
| `row_selector` | `left`, `right`, `both` or `none`: where every list has its row selector; missing = where its screen says (`RowSelector` of the grid), and on the left when it says nothing and a theme is in use. |
| `region` | A `Region_ID` of `HOUSE_Regions`, such as `de-DE`: how dates and numbers are written. Missing = the region of the app's own row. Only an app whose row has a `Region` reads it (added 2027-01-01 PT, AIF-120). |
| `language` | `en-US`, `es`, `fr`, `de`, `it`, `pt-BR` or `nl`: the language of the shared words, read when an app starts. Missing = the language of the app's own row. Only an app whose row has a `Language` reads it (added 2027-01-01 PT, AIF-120). |
| `date_format` | A name of `SET DATE`, such as `GERMAN`; missing = as the region. Read by the same apps. |

An app whose menu asks for it also has **Edit, Preferences** (added 2027-01-01
PT): one window for these and the text size. It reads and writes the same
keys, and a size picked there is `font_size`; "Normal" is the reset below.

The other apps ignore them and keep them. The web page serves browsers, on any
computer, so it keeps its own choices in the browser.

- **Per user**, outside the repository: it is the person's preference, not
  project or database state. It is read before any database is open, which is
  why it is a JSON file and not an x64 table.
- **Missing or unreadable file = system defaults.** Never an error dialog.
- **Writes** replace the whole file atomically (temp file, then rename) and
  keep keys the writer does not know, so one app never drops another's key.
- **Shared, not live:** whichever app the user changes it in writes the file;
  the others pick it up the next time they start.

## Controls (same in every app)

| Action | Keys | Effect |
| --- | --- | --- |
| Larger text | Ctrl+= (also Ctrl++ and keypad +) | `font_size` + 1 point |
| Smaller text | Ctrl+- (also keypad -) | `font_size` - 1 point |
| Reset | Ctrl+0 | removes `font_size`, empties both families |

Plus a **View** menu with the same three entries, a text size list, a font
list and a fixed-width font list (families that are installed).

## Readers (one per language)

| Language | Reader | Used by |
| --- | --- | --- |
| Python | `gui/shared/ui_text_settings.py` | LabTalk Portal (`labtalk/portal/labtalk_portal.py`); pycrud and the GUI preview tool still to adopt |
| C++ (wx) | `gui/uidef/ui_text_settings.hpp` / `.cpp` | the shared UIDEF wx runtime: Cascade ERP app, ArcticTalk Workbench, metadata/ddict view |

How each toolkit applies it:

- **Tk:** resize Tk's named fonts (`TkDefaultFont`, `TkTextFont`, `TkMenuFont`,
  `TkHeadingFont`, ... and `TkFixedFont` with `fixed_family`); title and
  heading fonts are derived from the size (+6 / +2 points).
- **wx / UIDEF:** the setting is the target default font (`FONTREF 0`);
  authored FONT rows scale by `font_size / system size`, so a form keeps its
  proportions while plain controls land on the chosen size.

## Guards

- `labtalk/portal/tests/test_ui_text_settings.py` -- the file contract
  (paths, clamp, 0 = system, reset, unknown keys kept, no temp left behind).
- `labtalk/portal/tests/test_gui_fonts_central.py` -- adopted Python GUIs
  import the shared reader and hard-code no font; the not-yet-adopted list must
  stay current.
- The C++ reader carries its own test with the wx runtime.

## History

- 2026-12-18 PT: owner asked for larger text in the portal and the ERP
  browser, then ruled one central setting for all apps; plan approved ("go").
