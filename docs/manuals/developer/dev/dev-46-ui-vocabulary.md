# DEV-46 UI Vocabulary: the Industry Names We Use

```yaml
page_id: DEV-46
title: "UI Vocabulary: the Industry Names We Use"
status: DRAFT
review: PENDING
anchor: null
last_verified: 2026-12-24
revision: 3 (owner 2026-12-24 "yes and yes": UI descriptors and renderers, section 1b)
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

## 1b. What the engine publishes, and what draws it

Owner, 2026-12-24 ("yes and yes" to both names):

> x64base publishes **UI descriptors** that any GUI client can render, and our
> free house renderer is built on wx.

| name | what it is | in the tree |
| --- | --- | --- |
| **UI descriptors** | the engine's description of a user interface, as data. Two kinds, and both keep their own names | UIDEF and DESCRIBE, below |
| -- UIDEF | describes a **screen** somebody designed: which controls, bound to what, laid out how. A table of rows (DEV-22) | `gui/uidef/uidef.py`; documents are `.DBF` |
| -- DESCRIBE | describes the **data**: each field's caption, format, width, alignment, help, and what is hidden. Read live from the table (DEV-51) | `DESCRIBE [<alias>] AS JSON`, XWP META kind 6 |
| **renderer** | a program that reads UI descriptors and draws them with its own toolkit | below |
| -- house renderer | wx, free with the house apps (Cascade sample app, ArcticTalk Workbench) | `gui/uidef/uidef_wx.py`, `uidef_grid.cpp`, `uidef_form.cpp` |
| -- other renderers | Tk, HTML, character cell | `uidef_tk.py`, `uidef_html.py`, `uidef_text.py` |
| **default form** | the screen a renderer makes for a table with no UIDEF, from DESCRIBE alone. In VFP it was AutoForm, in Access the one-click Form | `gui/uidef/uidef_form.hpp` (wx) |

What a descriptor is not: a drawing. It names a control, a caption, a width in
characters. It holds no lines, shapes or pixels, so "vector data" is the wrong
picture for it, and each renderer is free to look like its own platform.

Neighbours, for a reader who knows them: XAML and Qt Designer's `.ui` describe
screens the way UIDEF does; OData's UI annotations and JSON Schema form
generators describe data the way DESCRIBE does; Naked Objects and Django's admin
make a screen from the data's own description, as the default form does.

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

### 3b. The same parts in the toolkits we render to

UIDEF documents render through wxWidgets, Tk and HTML, and the TUI through Turbo
Vision. The class a backend uses is an implementation name, never the term in
prose. Measured 2026-12-14: the wx and Tk names marked * are the ones the tree
already uses (`src/`, `gui/`); the rest are the toolkit's standard class.

| standard term | wxWidgets | Tk (ttk) | HTML element (+ ARIA) |
| --- | --- | --- | --- |
| window (top level) | `wxFrame`* | `Tk` / `Toplevel` | the page (`body`) |
| dialog | `wxDialog`* | `Toplevel` + `grab_set()` | `dialog` |
| menu bar | `wxMenuBar`* | `Menu`* as the window's `menu` | `nav` + `role="menubar"` |
| menu | `wxMenu`* | `Menu`* | `ul role="menu"` |
| toolbar | `wxToolBar` | `ttk.Frame` of buttons | `div role="toolbar"` |
| status bar | `wxStatusBar` | `ttk.Label` at the bottom | `div role="status"` |
| container | `wxPanel`* | `ttk.Frame`* | `div` / `section` |
| titled group | `wxStaticBox`* / `wxStaticBoxSizer`* | `ttk.LabelFrame`* | `fieldset` + `legend` |
| tabbed pages | `wxNotebook`* | `ttk.Notebook`* | `role="tablist"` / `tab` / `tabpanel` |
| splitter | `wxSplitterWindow`* | `ttk.PanedWindow`* | (CSS resize; `role="separator"`) |
| label | `wxStaticText`* | `ttk.Label`* | `label` |
| text box | `wxTextCtrl`* | `ttk.Entry`* / `Text`* | `input type="text"` / `textarea` |
| button | `wxButton`* | `ttk.Button`* | `button` |
| check box | `wxCheckBox`* | `ttk.Checkbutton`* | `input type="checkbox"` |
| radio button | `wxRadioButton`* / `wxRadioBox` | `ttk.Radiobutton`* | `input type="radio"` |
| list box | `wxListBox`* / `wxListCtrl`* | `Listbox`* | `select size>1` / `role="listbox"` |
| combo box | `wxComboBox`* / `wxChoice`* | `ttk.Combobox`* | `select` / `input list=` |
| spinner | `wxSpinCtrl` | `ttk.Spinbox` | `input type="number"` |
| grid | `wxGrid`* | `ttk.Treeview`* (columns) | `table role="grid"` |
| tree | `wxTreeCtrl`* | `ttk.Treeview`* | `role="tree"` |
| image | `wxStaticBitmap` | `Label image=` / `Canvas`* | `img` |
| scroll area | `wxScrolledWindow`* | `Canvas` + `Scrollbar` | `overflow: auto` |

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

### 5b. Layout words

| term | meaning | where it shows up here |
| --- | --- | --- |
| layout manager (sizer, geometry manager) | the object that sizes and places children | wx sizers (`wxBoxSizer`, `wxGridBagSizer`), Tk `pack`/`grid`/`place`, CSS flex/grid; UIDEF `FLOW` states the INTENT and each backend picks its manager (DEV-22 section 6) |
| box (stack) layout | children in one row or one column | `wxBoxSizer`, Tk `pack`, CSS flex |
| grid layout | children in rows and columns of a table | `wxGridBagSizer`/`wxFlexGridSizer`, Tk `grid`, CSS grid |
| absolute (fixed) positioning | children at stated x,y | Tk `place`, VFP `Top`/`Left`; UIDEF `ORIGIN` is quarantined advisory data for exactly this reason |
| margin / padding | space outside / inside an element's edge | CSS terms; wx "border" flag means margin, not a drawn line |
| alignment | left, right, center (horizontal); top, middle, bottom (vertical) | DESCRIBE `align` is horizontal only |
| stretch (fill, weight, proportion) | how a child shares spare space | UIDEF `fill` / `weight`; wx `proportion`; CSS `flex-grow` |
| anchor / dock | pin a control to an edge so it moves or grows with the window | WinForms/VFP `Anchor`; wx `wxEXPAND` + alignment |
| minimum size | the size below which a child is not squeezed | UIDEF `minpane` for splitter panes |
| tab order (z-order is different) | focus order vs. stacking order | z-order is which window is on top |
| viewport | the visible part of a scrollable area | grid and tree frames scroll their rows |
| responsive | layout that changes with the window size | HTML; for the TUI, DESCRIBE `FIT` (phase D3, planned) is meant to answer it |

### 5c. State and appearance words

| term | meaning |
| --- | --- |
| selected / selection | the item(s) chosen in a list, grid or tree (ARIA `aria-selected`) |
| current (active) item | the one row the cursor is on; in a grid this is the record pointer |
| highlighted | drawn in the selection colour; not the same as selected or focused |
| hover | the pointer is over it (no keyboard equivalent) |
| pressed | a button held down; a toggle button's on state (ARIA `aria-pressed`) |
| checked | a check box or radio that is on (ARIA `aria-checked`, may be `mixed`) |
| expanded / collapsed | a tree node or drop-down open or shut (ARIA `aria-expanded`) |
| dirty (modified) | the edit buffer differs from the stored record |
| invalid | a value that failed validation (ARIA `aria-invalid`); our field rules (AIF-184) say why |
| placeholder | grey hint text inside an empty text box; never a substitute for a label |
| theme / palette | the named set of colours and fonts; Turbo Vision `TPalette`, COLOR GREEN/AMBER here |
| contrast | WCAG 2.2 asks 4.5:1 for normal text (1.4.3); not yet measured for our themes |

### 5d. Window and dialog conventions

| term | meaning |
| --- | --- |
| OK / Cancel / Apply | commit and close; discard and close; commit and stay |
| default button | the one Enter presses, drawn emphasised |
| cancel button | the one Esc presses; Close on a window means the same |
| modal dialog | blocks its owner until closed; use for a question that must be answered |
| modeless dialog | lives beside its owner (find/replace, property sheets) |
| wizard (assistant) | a sequence of pages with Back / Next / Finish |
| property sheet | a tabbed dialog of settings |
| message box | an alert dialog with fixed buttons (OK; Yes/No; Retry/Cancel) |
| master-detail | a list (master) beside the selected record's fields (detail); UIDEF `grid` + `detail` |
| MDI / SDI / tabbed documents | many child windows inside one window / one document per window / documents as tabs |

## 6. Character-cell (TUI) words

| term | meaning |
| --- | --- |
| cell | one character position on the screen; DESCRIBE widths are counted in cells |
| rows x columns | a TUI size, never pixels (24 x 80 is the classic) |
| attribute / palette | a cell's colour and style; Turbo Vision maps colours through palettes (`TPalette`) |
| view | Turbo Vision's base class for anything drawn (`TView`); a group of views is a `TGroup` |
| event | keyboard, mouse, command or broadcast message (`TEvent`) |
| box-drawing characters | the line characters a border is drawn with |
| shadow | the offset dark cells Turbo Vision draws under a window or dialog |
| hot key | a letter shown highlighted (`~F~ile` in Turbo Vision menu text) that selects the item |
| status line hints | the key/command pairs shown in the status bar (`F1 Help  Alt-X Exit`) |
| text-mode mouse | the cell-sized cursor; clicks are reported in cell coordinates |
| code page | which characters the cells can show (CP437 box drawing vs. UTF-8) |

## 7. Sources (credited; nothing copied)

- W3C, *Accessible Rich Internet Applications (WAI-ARIA) 1.2*, W3C
  Recommendation, 6 June 2023: https://www.w3.org/TR/WAI-ARIA/ (role
  categories, section 5.3).
- W3C, *ARIA in HTML* and *Core Accessibility API Mappings 1.2*:
  https://www.w3.org/TR/html-aria/ ,
  https://www.w3.org/TR/core-aam-1.2/
- W3C, *Web Content Accessibility Guidelines (WCAG) 2.2*, success criterion
  1.4.3 Contrast (Minimum): https://www.w3.org/TR/WCAG22/
- wxWidgets class reference: https://docs.wxwidgets.org/ ; Tk/ttk reference:
  https://www.tcl.tk/man/tcl/TkCmd/ ; HTML Living Standard (WHATWG):
  https://html.spec.whatwg.org/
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
