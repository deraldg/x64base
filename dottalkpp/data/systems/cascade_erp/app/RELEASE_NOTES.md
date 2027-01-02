# Cascade sample app (cascade_app): release notes

The version is set once, in `gui/uidef/CMakeLists.txt` (`CASCADE_APP_VERSION`
and `CASCADE_APP_MATURITY` on the `cascade_app` target), and shown by the
engine's rule: 1.0 with maturity alpha reads "alpha 1.a". It is the app's own
version; the engine inside it keeps its own ("beta 1.e").

## Unreleased (version not bumped yet)

- Seven languages (owner "go" 2027-01-01). The app follows the computer's language and
  region, and Edit, Preferences changes both. Its own words are in `words/CASCADE_App_Words`:
  machine translations, not checked by a native speaker. Dates are text in these tables, so
  they keep their look. An older data copy gets Preferences after a start with `-Reset`.
- The designed screens in the browser, read-only (owner "go for it" 2026-12-25 PT).
  `.\cascade_app.run.ps1 -Web` opens on Sales and receivables; the tabs, the lists that
  follow the selected row and the reports are drawn from the table
  `CASCADE_App_Screens`, which is made from the same description as this app.
- The same rules with and without `-Server` (owner 2026-12-25: "all must sync ...
  processes and code"). Through the server a unique code is now locked once its row is
  saved, an ID that points to another table must exist there where the table asks for
  it (HARD relations), and the Add row form marks the fields that need a value and
  shows defaults. Without a server, Commit edits and Roll back now take every
  window's changes, all or none, as they do through the server. Editing through the
  server needs a server built from this source or newer (XWP 1.5). All house apps
  get this.
- Commit edits and Roll back, the buttons and the menu items, are grey until there
  is a change to write or drop (owner 2026-12-25: the student app "rolls back when
  there is nothing to roll back"). All house apps get this.
- Six reports are live (owner "yes" 2026-12-24): Open sales orders, Available
  stock, Reorder alert, Trial balance, Work order status and BOM explosion. Each
  is worked out from the tables when its tab is shown and when you come back to
  the window, in the app and with `-Server`. A change shows after Commit
  (over the server, your own shows at once). The status bar says LIVE. AR aging, AP aging and Three-way match are still copies
  made when the database was built, and now say so on their tab.
- The app is one row (GUI app harness step 3; owner "yes" 2026-12-24). The row
  `cascade` in `dottalkpp/data/apps/HOUSE_Apps` names its title, database, menu
  and first screen, and every house app starts from its row the same way
  (`dottalkpp/data/apps/README.md`). `.\cascade_app.run.ps1` and its switches
  work as before. Help, About this menu also says where the row is.
  - `-CheckMenu` checks the row too, and its exit code now reaches the caller.
  - A new data copy made where Cascade's display catalog has not been built gets
    its captions from `display/`, so the grids no longer show field names.
- The menu checker and fixed screen ids (GUI app harness step 2; owner "yes"
  2026-12-24). `.\cascade_app.run.ps1 -CheckMenu` says what is wrong with the
  menu table and starts nothing: an unknown action, screen or table, a key used
  twice or not allowed, a row under no menu. Every start runs it too and prints
  the rows to fix. It uses the same rules as the app.
  - Every screen has a fixed id (`SALES`, `ITEMS`, `CU_SO` for a customer's sales
    orders), and a menu row's Target names it, so a tab can get a new caption
    without breaking the menu. A wrong id makes the checker print them all. A
    Target that is a caption, as in the first menu table, still works and gets a
    note.
- Easier to read forms (owner's screenshot of the student app, 2026-12-24):
  field names are no longer cut off at larger text sizes, and neither are the
  buttons under them. A date without a display format of its own is shown and
  typed as 2026-04-06, not 20260406. The key's box says in few words that it
  can't be changed. All house apps get this.
- Clearer row colors (owner 2026-12-24: the two shades were "very faded and
  hard to differentiate"): every second row of a grid is pale green, on the
  detail grids too, the selected row is also bold, and a box that cannot be
  typed in is a darker grey. The ArcticTalk Workbench's grids get the same.
- The menu is a table (GUI app harness step 1; owner go 2026-12-24). File,
  Edit, View and Help come from `CASCADE_App_Menu`, one row per item, read each
  time the app starts: change a row, start the app again, and the menu has
  changed. File, Open table... opens the menu table like any other; Help, About
  this menu says where it is kept and names any row that is wrong. Such a row is
  greyed or left out and the rest work. With no menu table the app says so and
  shows the menus it had before.
  - `Action` is one of: file.open_table, file.exit, row.commit, row.rollback,
    row.edit, row.add, row.delete, edit.copy, edit.cut, edit.paste,
    edit.select_all, view.text_larger, view.text_smaller, view.text_normal,
    open.screen (Target a screen's id, such as `ITEMS`), open.table (Target a table name),
    help.about, help.menu. A row that runs an engine command is not possible yet.
  - The Tables menu is now File, Open table..., and its key is Ctrl+O (it was
    Ctrl+T). View, Go to and Ctrl+1 to Ctrl+8 show the eight screens.
  - The shipped rows are `app/menu/CASCADE_App_Menu.csv` (built into the table by
    `cascade_app_menu.dts`). The app reads the copy in `app/data/dbf`, so your
    changes are yours: a new version's rows arrive only with `-Reset`, or by
    copying the table over.
- Tables menu (AIF-201 D5; owner 2026-12-24: "yes and yes", "begin"): "Open a
  table..." (Ctrl+T) lists every table in the database and opens a form for the
  one you pick, also for a table no screen was designed for. The rows are on
  top, 200 at a time, and the selected row is below with its captions, formats,
  help and whole memos. It works in-process and with -Server;
  over a server it reaches the first 5,000 rows of a table and says so. Nothing
  is generated or rebuilt: the form is made from the table's own description
  (DESCRIBE). The designed screens are unchanged.
- Editing in those forms (owner 2026-12-24: "yes add editing"): type in a box
  under the rows, or double-click a cell. Leaving the box stages the value;
  Enter goes to the next field, Esc puts the old value back. Add row, Delete
  row, Commit edits and Roll back are the designed screens'. A value the table
  refuses stays in its box with the reason. Greyed boxes cannot be changed (the
  key, for one). Closing the form, or the app, with changes not written asks
  what to do with them. Over a server all windows share one transaction, so
  Commit edits in one writes what the others staged too, and the form says so.
- Add row starts with the cursor in the first box, on the designed screens too.
- Add row marks the fields that need a value with `*` and shows a field's
  default in its empty box (in-process mode; a server does not send the rules).
  A missing value is refused in one plain sentence. The message after Commit
  edits no longer shows the engine's "[INDEX TRACE]" lines.
- Shared grid paging and row state (DQ-0134): the shared grid can page
  through a table, show leading Record and State columns, and keep the
  current record selected. The Cascade app does not turn these on yet, so
  nothing changes on screen.
- Shared grid code (DQ-0128): filling a grid, the drill-down to child tabs,
  the status bar and editing now live in one file (gui/uidef/uidef_grid.cpp)
  that the ArcticTalk Workbench can use too. Nothing changes on screen.
- Filtered grids find every match (DQ-0129): a grid whose filter matched
  only records past its first page showed no rows (in-process mode). A
  drill-down child now shows its rows wherever they sit in the table.
- Text size (DQ-0112; owner 2026-12-18: "add it to our erp browser too" and
  "one source of truth for all our apps"). View menu: Larger text (Ctrl+=),
  Smaller text (Ctrl+-), Normal text size (Ctrl+0). The choice is saved in the
  per-user file the LabTalk Portal and the ArcticTalk Workbench read too
  (docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md).
- Layout follows the text size (DQ-0117): the edit hint wraps and the row
  buttons flow onto a new line, entry boxes keep room for their hint, lists
  scroll sideways, and the status bar grows to fit its line (checked 8, 20, 32 pt).
- At large text sizes a page scrolls instead of squeezing a panel out of sight,
  each grid keeps room for its header and a few rows, and "Roll back" keeps its
  own width (DQ-0118).
- The window opens within the screen work area at any text size (DQ-0119).
- Sharp on scaled Windows displays (DQ-0127): the app is scaling-aware and draws for
  the display (150% and so on) instead of being stretched by Windows.
- Faster start (DQ-0062; owner 2026-12-17: "about a 20 second start time on
  the app"). The app used to read every grid on every tab before the window
  opened: on Grimwood over the server, 322 requests in 17 seconds. Now it
  reads only the grids on screen, and a tab's grids when that tab is first
  opened. Over the server, each table's display hints are read once per
  session. Cloud measure over the server: 5 requests and 0.8 s to the end of
  the start, was 192 and 9.9 s.

## alpha 1.a (1.0.0) -- 2026-12-17, first versioned build

Owner 2026-12-17: "we version it starting alpha", and "yes" to the app having
its own version.

- Cascade ERP over its own data copy (`.\cascade_app.run.ps1`, `-Reset` makes a
  fresh copy and moves the old one aside), or through x64base_sqld
  (`-Server host:port/db`).
- Edit cells, Add row, Delete row, Commit edits and Roll back, in both modes.
  An edit is refused when someone changed the value first. Grids re-read on
  their own (no Refresh button).

Where the version shows: the window title ("Cascade Precision Mfg - alpha 1.a")
and the app's console log, with the engine version and commit. In server mode
the log also names the server's version from its greeting.
