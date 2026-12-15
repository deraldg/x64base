# DEV-46 UI Vocabulary: the Industry Names We Use

```yaml
page_id: DEV-46
title: "UI Vocabulary: the Industry Names We Use"
status: DRAFT
review: PENDING
anchor: null
last_verified: 2026-12-14
evidence_classes: [SOURCE, EXTERNAL]
lane: self_describing_objects
related_lanes: [AIF-120, AIF-201]
related_chapters: [DEV-13, DEV-22, DEV-23, DEV-33]
```

What do we call the parts of a screen? This page answers that once, for every
front end the house has or plans: the wx GUI, the Tk and HTML renderers, the
Turbo Vision TUI (`src/tv`), the character-cell renderer, and the clients that
read DESCRIBE. Owner, 2026-12-14: "What is the industry standard -- we will use
it but I would like the list in our references for dev."

## 1. The rule

1. **A widget, control or region is named by its WAI-ARIA 1.2 role.** ARIA is a
   W3C Recommendation (6 June 2023), it is platform-neutral, and every
   accessibility API maps it: Microsoft UI Automation, Apple NSAccessibility,
   Linux AT-SPI (W3C Core-AAM). One word then means the same thing on the web,
   on Windows and to a screen reader.
2. **Window furniture ARIA does not cover is named by its Microsoft UI
   Automation control type.** The web has no title bar, no window border and no
   desktop, so ARIA has no roles for them. UIA does: `Window`, `TitleBar`,
   `MenuBar`, `ToolBar`, `StatusBar`, `Pane`, `ScrollBar`.
3. **The drawn edge, client area and desktop take the Win32 terms**
   (non-client area, border, client area, desktop), which UIA inherits and
   Turbo Vision uses too.
4. **Existing house names are not renamed by this page.** The UIDEF `KIND`
   vocabulary (DEV-22 section 5) was ruled, is VFP-derived, and is checked by
   its own gate. The tables below are the crosswalk. New identifiers and new
   prose use the standard name.
5. **"Frame" is never used alone.** It means four different things in the tools
   we touch (section 4). Say window, border, data frame, or iframe.

## 2. The screen, outside in

| concept | standard name | UIA control type | Turbo Vision (`src/tv`) | VFP | UIDEF `KIND` |
| --- | --- | --- | --- | --- | --- |
| whole display surface behind all windows | **desktop** | `Pane` (desktop root) | `TDesktop` | `_SCREEN` | none |
| the fill pattern drawn on the desktop | **background** | none | `TBackground` | `_SCREEN.Picture` / `BackColor` | none |
| an application's top-level window | **window** (main window) | `Window` | `TApplication` + `TWindow` | top-level `Form` (`ShowWindow = 2`) | `form` |
| the drawn edge of a window | **border** (window border) | part of `Window` | `TFrame` | `BorderStyle` | none |
| the strip with the window's name and buttons | **title bar** | `TitleBar` | drawn by `TFrame` | `TitleBar` property | none |
| everything inside the border and title bar | **client area** | `Pane` | the `TWindow` interior | form surface | none |
| the row of top-level menus | **menu bar** (ARIA `menubar`) | `MenuBar` | `TMenuBar` | `_MSYSMENU` | none |
| a drop-down or pop-up list of commands | **menu** (ARIA `menu`) | `Menu` | `TMenuBox` / `TMenuPopup` | `DEFINE POPUP` | `menu` |
| one command in a menu | **menu item** (ARIA `menuitem`) | `MenuItem` | `TMenuItem` | `DEFINE BAR` | none |
| a row of tool buttons | **toolbar** (ARIA `toolbar`) | `ToolBar` | none | `Toolbar` | none |
| the bottom line of status and key hints | **status bar** (ARIA `status`) | `StatusBar` | `TStatusLine` | status bar (`SET STATUS BAR`) | `statusbar` |
| a scroll control on an edge | **scroll bar** (ARIA `scrollbar`) | `ScrollBar` | `TScrollBar` | `ScrollBars` property | none |
| a window that asks and waits | **dialog** (ARIA `dialog`); modal or modeless | `Window` (modal) | `TDialog` | modal `Form` | `form` |
| a dialog that warns or confirms | **alert dialog** (ARIA `alertdialog`), message box | `Window` | `messageBox()` | `MESSAGEBOX()` | none |
| a pop-up hint on hover | **tooltip** (ARIA `tooltip`) | `ToolTip` | none | `ToolTipText` | none |

## 3. Inside the client area

| concept | ARIA 1.2 role | UIA control type | Turbo Vision | VFP base class | UIDEF `KIND` |
| --- | --- | --- | --- | --- | --- |
| an untitled container of controls | `group` (named: `region`) | `Pane` / `Group` | `TGroup` | `Container` | `panel` |
| a titled box around related controls | `group` | `Group` | none | `Shape` + `Label`, or `Container` | `group` |
| tabbed pages | `tablist` + `tab` + `tabpanel` | `Tab` + `TabItem` | none | `PageFrame` + `Page` | `pageset` + `page` |
| a movable divider between panes | `separator` (focusable, has a value) | `Thumb` / `Separator` | none | none (wx `wxSplitterWindow`) | `splitter` |
| fixed text naming another control | (the HTML `label`; gives the accessible name) | `Text` | `TLabel` / `TStaticText` | `Label` | `label` |
| one-line text entry | `textbox` (`searchbox` for search) | `Edit` | `TInputLine` | `TextBox` | `text` |
| multi-line text entry | `textbox` with `aria-multiline` | `Edit` / `Document` | `TMemo` / `TEditor` | `EditBox` | `text` |
| push button | `button` | `Button` | `TButton` | `CommandButton` | `button` |
| yes/no box | `checkbox` (`switch` for on/off) | `CheckBox` | `TCheckBoxes` | `CheckBox` | `check` |
| one choice of several | `radiogroup` + `radio` | `RadioButton` | `TRadioButtons` | `OptionGroup` + `OptionButton` | `radio` |
| a list to pick from | `listbox` + `option` | `List` + `ListItem` | `TListBox` / `TListViewer` | `ListBox` | `list` |
| text entry with a drop-down list | `combobox` | `ComboBox` | `TInputLine` + `THistory` | `ComboBox` | `combo` |
| number with up/down arrows | `spinbutton` | `Spinner` | none | `Spinner` | none |
| picture | `img` | `Image` | none | `Image` | `image` |
| rows and columns of records | `grid` (`row`, `gridcell`, `columnheader`, `rowheader`) | `DataGrid` + `DataItem`, `Header` + `HeaderItem` | `TListViewer` (one column) | `Grid` + `Column` + `Header` | `grid` |
| expandable hierarchy | `tree` + `treeitem` (`treegrid` with columns) | `Tree` + `TreeItem` | `TOutline` | ActiveX TreeView | `tree` |
| one record's fields laid out as a form | `form` landmark or `group` | `Pane` | `TDialog` of `TInputLine`s | `Form` with bound controls | `detail` |
| progress | `progressbar` | `ProgressBar` | none | none | none |
| value on a track | `slider` | `Slider` | none | none | none |
| link | `link` | `Hyperlink` | none | `Hyperlink` | none |

UIDEF's `summary` data frame has no single standard counterpart. It is a
read-only aggregate view; ARIA would mark it `table` or `region`.

## 4. Words that collide

| word | means here | means elsewhere | say instead |
| --- | --- | --- | --- |
| frame | UIDEF "data frame" (`grid`, `tree`, `detail`, `summary`, `statusbar`) | wx `wxFrame` and MFC `CFrameWnd` = top-level window; Turbo Vision `TFrame` = the border; HTML `frame`/`iframe` = embedded page | data frame, window, border, iframe |
| panel | UIDEF `panel` = container | ncurses `panel` library = a stacked window; wx `wxPanel` = container | container (curses: stacked window) |
| window | top-level window | curses `WINDOW` = any rectangular drawing surface, even a sub-area | window (curses: drawing surface) |
| form | UIDEF `form` = top-level window | ARIA `form` = a landmark holding inputs; HTML `form` = a submission unit | window, or "data-entry form" for the ARIA sense |
| screen | the whole display | VFP `_SCREEN` = the main desktop window; a "screen" in FoxPro 2.x = a form (.SCX) | desktop |
| status line | Turbo Vision's name | everywhere else "status bar" | status bar |
| caption | DESCRIBE caption, VFP `Caption` | ARIA calls it the accessible **name** (`aria-label`); ARIA `caption` is a table or figure caption | caption in our tables; accessible name when mapping to ARIA |

## 5. Behaviour words

| term | meaning | ARIA / UIA spelling |
| --- | --- | --- |
| focus | the one control that receives keystrokes | `focus`; UIA `HasKeyboardFocus` |
| tab order | the order focus moves with Tab | `tabindex`; UIA `NavigateDirection` |
| modal / modeless | blocks the rest of the app until closed, or not | `aria-modal`; UIA `IsModal` |
| default button / cancel button | Enter presses one, Esc presses the other | (convention; Win32 `DEFPUSHBUTTON` / `IDCANCEL`) |
| accelerator | a key chord that runs a command (Ctrl+S) | `aria-keyshortcuts`; UIA `AcceleratorKey` |
| mnemonic (hot key) | the underlined letter (Alt+F) | UIA `AccessKey` |
| enabled / disabled | can be used or not | `aria-disabled`; UIA `IsEnabled` |
| read-only | shows a value that cannot be changed | `aria-readonly` |
| hidden | not shown and not announced | `aria-hidden`; UIA `IsOffscreen` |
| help text | a longer description | `aria-description` / `aria-describedby`; UIA `HelpText` |

DESCRIBE's display hints (DEV-22, AIF-201) line up with that last block on
purpose: `caption` -> accessible name, `help` -> `HelpText` /
`aria-description`, `hidden` -> `aria-hidden`, `align` and `display_width`
have no accessibility mapping because they are layout, not meaning.

## 6. Character-cell (TUI) words

| term | meaning |
| --- | --- |
| cell | one character position on the screen; DESCRIBE widths are counted in cells |
| rows x columns | a TUI size, never pixels (24 x 80 is the classic) |
| attribute / palette | a cell's colour and style; Turbo Vision maps colours through palettes (`TPalette`) |
| view | Turbo Vision's base class for anything drawn (`TView`); a group of views is a `TGroup` |
| event | keyboard, mouse, command or broadcast message (`TEvent`) |
| box-drawing characters | the line characters a border is drawn with |

## 7. Sources (credited; nothing copied)

- W3C, *Accessible Rich Internet Applications (WAI-ARIA) 1.2*, W3C
  Recommendation, 6 June 2023: https://www.w3.org/TR/WAI-ARIA/ (role
  categories, section 5.3).
- W3C, *ARIA in HTML* and *Core Accessibility API Mappings 1.2*:
  https://www.w3.org/TR/html-aria/ ,
  https://www.w3.org/TR/core-aam-1.2/
- Microsoft, *UI Automation Control Types Overview*:
  https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-controltypesoverview
- Turbo Vision: Borland's class library, used here through the open-source
  `tvision` port (vcpkg feature `tv`, `src/tv/CMakeLists.txt`). Classes
  `src/tv` uses today (measured 2026-12-14): `TWindow`, `TScrollBar`,
  `TMenuBar`, `TStatusLine`, `TButton`, `TInputLine`, `TDialog`,
  `TStaticText`, `TBackground`. The other class names in the tables are from
  the library's own headers and are not yet used here.
- Visual FoxPro base classes and properties: as already registered in DEV-23
  (hackfox) and DEV-22.

## 8. How to change this page

Add a row when a front end gains a part that has no row. Name the standard
term first, then the house name. If the house name differs and is not already
ruled, open the question with the owner before using it in code.
