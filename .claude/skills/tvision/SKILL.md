---
name: "tvision"
description: "Use to build, change, debug or test Turbo Vision (tvision) text screens such as ArcticTalk, FoxTalk, FOXTUI, FOXPRO and BROWSETV. Not for the wx ArcticTalk Workbench."
---

# tvision -- Turbo Vision screens in x64base

Source facts were read from `development` at 83da76c7e and from Turbo Vision at
the commit we build. Paths and names move: grep before relying on one. This
skill does not restate `CLAUDE.md` or the `x64base` and `xconnect` skills; use
those for tree rules, proving commands, and landing by PR.

## 1. Which screen is meant

| Command | What it is | Source |
| --- | --- | --- |
| `ARCTICTALK`, `FOXTALK` (old alias), `TVISION` | The main text desktop, one app | `src/tv/foxtalk_*.cpp`, `include/tv/` |
| `FOXTUI` | Separate small command window | `src/cli/tui/foxpro.cpp`, `src/cli/cmd_foxtui.cpp` |
| `FOXPRO` | Older FoxPro-style screen | `src/tv/cmd_foxpro.cpp` |
| `GENERIC` | Small sample app | `src/tv/cmd_generic.cpp` |
| `BROWSETV`, `RECORDVIEW`, `RECORD` | Child windows, opened inside a running app | `src/tv/cmd_recordview.cpp` |
| `BROWSETUI` | NOT Turbo Vision: own console drawing | `src/tv/cmd_browsetui.cpp` |

- **ArcticTalk Workbench is a different program**: wxWidgets, `gui/uidef`,
  command `WORKBENCH`. Nothing here applies to it. If the request says only
  "ArcticTalk", check whether text screen or Workbench is meant.
- The internal name is still `foxtalk` (files, namespace, settings folder). Do
  not rename it in passing.
- Whether `FOXPRO` is retired is the owner's open decision. Do not remove it or
  build on it without asking.
- Lane doc: `docs/maintenance/ARCTICTALK_RETRO_TUI_WORKBENCH_LANE_V1.md`. The
  screen shows engine state; it must not keep its own version of it.

## 2. Library version and where to learn

We build the vcpkg package `tvision` 2024-05-22, which is upstream commit
`966226d643cd638fb516b621ac90a31f3ec8d1f6` of github.com/magiblot/tvision.
Upstream has moved on. Check that an API exists in our headers first:
`build/vcpkg_installed/x64-windows/include/tvision/`. The re-check:
`grep magiblot build/vcpkg_installed/x64-windows/share/tvision/vcpkg.spdx.json`.

The owner's library copy is `D:\code\tvision`; its commit may differ, so run
`git log -1` there. To read examples at our version:

    git clone https://github.com/magiblot/tvision && cd tvision
    git checkout 966226d643cd638fb516b621ac90a31f3ec8d1f6

**Start from a library example; do not invent a widget.** Under `examples/`:

| Need | Read |
| --- | --- |
| Smallest whole app: menu, status line, dialog | `hello.cpp` (repo root) |
| Scrolling text or rows, UTF-8 safe | `tvdemo/fileview.cpp` |
| See the exact key and mouse events | `tvdemo/evntview.cpp`; run `tvdemo`, Alt-0 |
| Log pane written through an `ostream` | `tvdemo/evntview.cpp` (`TTerminal`) |
| Clock or other idle-time update | `tvdemo/gadgets.cpp`, `TVDemo::idle` in `tvdemo3.cpp` |
| Input dialog: labels, history, check boxes | `tvedit/tvedit2.cpp` |
| Text editor window, file open and save | `tvedit/tvedit1.cpp` to `tvedit3.cpp` |
| Data-entry form, required and numeric fields, "save changes?" | `tvforms/forms.cpp`, `tvforms/fields.cpp` |
| Pick list that opens a form | `tvforms/listdlg.cpp` |
| Tree beside a list, split window | `tvdir/tvdir.cpp` |
| Button grid, custom keys | `tvdemo/calc.cpp` |
| Mouse handling, custom drawing | `tvdemo/puzzle.cpp`, `tvdemo/mousedlg.cpp` |
| Swap whole menu bars | `mmenu/mmenu.cpp` |
| Colors and palettes, explained | `palette/README.md`, `palette/palette.cpp` |
| Color picker, save and restore the desktop | `tvdemo/tvdemo2.cpp`, `tvdemo/tvdemo1.cpp` |
| Help windows and the help compiler | `tvhc/`, `tvdemo/demohelp.h` |

The upstream `README.md` is the reference for what the modern port added: UTF-8,
clipboard, timers, 24-bit color, environment variables. Borland's 1990s guides
explain the ideas. Credit Turbo Vision when a borrowed piece is documented;
check the file header and `COPYRIGHT` before copying code into the tree.

## 3. Build and run

`build.ps1` turns Turbo Vision on by default (`-NoTV` turns it off). By hand it
needs `DOTTALK_WITH_TV=ON` and the vcpkg feature `tv`. The CMake default is OFF.

    cmake --build D:\code\ccode\build --target dottalkpp --config Release
    .\tvision.run.ps1            # ArcticTalk
    .\foxtui.run.ps1             # FOXTUI
    .\arctictalk.datarun.ps1     # ArcticTalk through its DotScript

Screens live in the static library `dottalk_tvui` (`src/tv/CMakeLists.txt`).
That file lists sources by hand: a new `.cpp` in `src/tv` is not built until you
add it. `src/cli/tui/foxpro.cpp` is added from `src/CMakeLists.txt`.

Linux, or a cloud thread with no Windows build:

    # apt: ninja-build libncurses-dev liblmdb-dev libsodium-dev nlohmann-json3-dev libsqlite3-dev tmux
    cmake -S tvision -B /tmp/tvb -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build /tmp/tvb
    cmake --install /tmp/tvb --prefix /tmp/tvi
    cmake -S x64base -B /tmp/dtb -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DDOTTALK_SYSTEM_DEPS=ON -DDOTTALK_WITH_TV=ON -DDOTTALK_WITH_INDEX=ON \
      -DBUILD_PYDOTTALK=OFF -DCMAKE_PREFIX_PATH=/tmp/tvi
    cmake --build /tmp/dtb --target dottalkpp

Files that look live but are not built: `src/tv/hello.cpp`,
`src/tv/foxtalk_menu.phase4_professional.cpp`, and `src/cli/CMakeLists.txt`.
`src/tv/foxtalk_pro_menu_ids.hpp` is an old copy; the real one is in
`include/tv/`. `DOTTALK_TV_TESTS` currently builds nothing.

## 4. Patterns

**Headers.** Define `Uses_TXxx` for each class before the first
`#include <tvision/tv.h>` in the file. A missing one shows up as an unknown
type, not a missing include. Guard with `#if DOTTALK_TV_AVAILABLE`, never
`#ifdef`: without Turbo Vision the macro is defined as 0.

**Rows in a window** (compiled and run against our commit):

```cpp
class RowsView : public TScroller {
public:
    RowsView(const TRect& r, TScrollBar* h, TScrollBar* v, std::vector<std::string> rows)
        : TScroller(r, h, v), rows_(std::move(rows)) {
        growMode = gfGrowHiX | gfGrowHiY;
        int wide = 0;
        for (auto& s : rows_) wide = std::max(wide, strwidth(s)); // columns, not bytes
        setLimit(wide, (int)rows_.size());
    }
    void draw() override {
        TColorAttr c = getColor(1);
        for (int y = 0; y < size.y; ++y) {               // paint every row, blanks too
            TDrawBuffer b;
            b.moveChar(0, ' ', c, size.x);
            size_t i = delta.y + y;
            if (i < rows_.size()) b.moveStr(0, rows_[i], c, size.x, delta.x);
            writeBuf(0, y, size.x, 1, b);
        }
    }
private:
    std::vector<std::string> rows_;
};

class RowsWindow : public TWindow {
public:
    RowsWindow(const TRect& r, const char* title, std::vector<std::string> rows)
        : TWindowInit(&RowsWindow::initFrame), TWindow(r, title, wnNoNumber) {
        TScrollBar* h = standardScrollBar(sbHorizontal | sbHandleKeyboard);
        TScrollBar* v = standardScrollBar(sbVertical | sbHandleKeyboard);
        insert(new RowsView(getExtent().grow(-1, -1), h, v, std::move(rows)));
    }
};
// from the app: insertWindow(new RowsWindow(TRect(5, 2, 50, 14), "Rows", rows));
```

**Dialog with data.**

```cpp
auto* d = new TDialog(TRect(0, 0, 40, 9), "Name");
d->options |= ofCentered;
auto* in = new TInputLine(TRect(3, 3, 36, 4), 21);
d->insert(in);
d->insert(new TLabel(TRect(2, 2, 12, 3), "~N~ame", in));
d->insert(new TButton(TRect(8, 6, 18, 8), "O~K~", cmOK, bfDefault));
d->insert(new TButton(TRect(21, 6, 31, 8), "Cancel", cmCancel, bfNormal));
d->selectNext(False);                     // focus the first field
char name[21] = "";                       // same size as the input's limit
if (executeDialog(d, name) != cmCancel) { /* use name */ }   // also destroys d
```

The data block is every control's data in insertion order with no padding. A
wrong size writes past your buffer; print `d->dataSize()` when unsure. With
`deskTop->execView(d)` instead, call `destroy(d)` yourself.

**Events.** Call the base `handleEvent` first unless you must take a key before
the children see it (ArcticTalk does this for a few commands). After handling an
event, call `clearEvent(event)`, or it travels on and may act twice.

**Commands.** The library uses 0-99 and parts of 256-1006 (`TFileDialog` returns
1001-1006). Use 100-255 for commands that must gray out in menus: only numbers
up to 255 can be disabled. Otherwise take a free block in `foxtalk_ids.hpp` or
at the END of `foxtalk_pro_menu_ids.hpp`, so existing ids stay stable.

**A new ArcticTalk menu item** touches three places: the id header,
`src/tv/foxtalk_menu.cpp`, and `TFoxtalkApp::dispatchMenu`. There, `run("CMD")`
executes, `prefill("CMD ")` waits for arguments, `info("...")` explains.
Destructive commands use `info` or `prefill`, not `run`.

**Engine work goes through the shell.** Send a command line to
`shell_execute_line(area, line)` (ArcticTalk's `ShellBridge` does this). Fetch
the current area from the engine each time; a command may have changed it.

**A child window opened by a command** follows `cmd_BROWSETV`: test
`TProgram::application`, insert into `TProgram::deskTop`, `select()`, return, and
give a plain-text fallback. Never start a second `TApplication` inside a running
one; `isNestedTvCommand` in `foxtalk_app.cpp` holds the block list.

**A new shell command** is registered in the Turbo Vision block of
`src/cli/shell_commands.cpp`, needs a `@dottalk.usage v1` header, and needs the
`SYSCMD` catalog regenerated or the coverage check fails. After an app's `run()`
returns, call `xbase::clear_shell_exit_request()`, or leaving the screen may also
leave the CLI. Give the terminal back too (see the first trap):

    dottalk::tui::TvConsoleSession console;   // tv/tv_console_session.hpp
    TMyApp app;                               // after the session, never before
    app.run();
    xbase::clear_shell_exit_request();

## 5. Traps

- **Leaving a screen does not restore the terminal.** The library does that only
  when the whole program exits. Without help the CLI prompt after Alt-X is dead:
  no typing on Linux, nothing shown on Windows. `TvConsoleSession` (PR 836; if the
  file is missing, the PR has not been merged) hands the console back and takes it
  again on the next launch. It also restores the signal handlers curses leaves
  behind; with a bare `suspend()`, resizing the window at the prompt closed the
  program.
- **`putEvent` holds one event.** A second call before the first is read replaces
  it, silently. Tested: posting A then B delivers only B. ArcticTalk's log posts
  an event when text is printed, so printing after you post `cmQuit` or `cmRunCmd`
  can lose that command. Print first, post last.
- **Printing draws over the screen.** While an app runs, stdout must be captured.
  Three routes exist: `std::cout`/`cerr`, C `printf` (fd 1 and 2), and
  `cli::OutputRouter`, which keeps its own console buffer. Capture all three and
  restore them in reverse order; see `foxtalk_redirect.cpp`. Missing the router
  put `CALC` results above their own command (PR 816). Guard test:
  `dottalkpp_arctictalk_output_order_test`; it runs without Turbo Vision.
- **Views are not thread safe.** A reader thread may only add to a locked queue;
  the UI drains it in `idle()` or on an event, as ArcticTalk does.
- **`idle()` runs only when no event waits**, and not at all during a long
  command. For progress inside a loop, draw and call `TScreen::flushScreen()`.
- **`close()` destroys the window.** If the app keeps a pointer to it, override
  `close()` to `hide()`, as `FoxtalkOutputWindow` does; the leftover pointer
  crashed on Termux. Never `delete` a view; use `destroy()`.
- **Desktop size.** ArcticTalk's desktop covers the whole screen, so the menu bar
  hides its row 0 and the status line its last row. Keep windows between them.
- **"My layout change does nothing."** Saved positions win. They are in
  `%APPDATA%\Foxtalk\foxtalk.ini` (Linux `~/.foxtalk/foxtalk.ini`). Type
  `WIN DEFAULTS`, or test with a throwaway `HOME`. Do not delete the owner's file.
- **Screen resize.** Set `growMode`, and test a resize. ArcticTalk lays out again
  in `relayoutIfDesktopResized`; phones resize whenever the keyboard opens.
- **Width is columns, not bytes.** Use `strwidth`, `cstrlen` and `moveStr` with
  its width and indent arguments, not `strlen` and `substr`.
- **Colors.** `getColor(n)` is a palette index resolved through each owner, not a
  color. White on light red is the library's error color: a bad index. Use
  `TColorAttr`/`TAttrPair`, not `uchar`/`ushort`, to keep extended colors.
- **`~X~` highlights only through `moveCStr`** and the classes that use it (menus,
  labels, buttons). `TStaticText` and `moveStr` print the tildes.
- **A status line item's key is taken from every window.** The status line sees
  keys first, so an item with a key and command 0 swallows that key. Give a hint
  `kbNoKey`. ArcticTalk lost Esc and Down this way until PR 836.
- **Focus.** ArcticTalk's Command window takes the focus back after a command,
  unless the command opened and selected a window of its own (since PR 836;
  before it, press F6 or click). A new window must call `select()`.
- **Broadcasts.** A plain `TView` does not receive `evBroadcast` until you add it
  to `eventMask`. Timers and scroll-bar changes arrive as broadcasts.
- **Constructor order.** A window subclass with its own frame must initialize
  `TWindowInit(&Mine::initFrame)`; an app needs `TProgInit(status, menu, desktop)`
  in that order.
- **Windows macros.** Define `NOMINMAX` before `<windows.h>`.

## 6. Test a screen without a person

tmux gives a real terminal you can type into and read back. Send the text and
`Enter` as separate calls with a pause: sent together, Enter arrived as a space
and the command never ran.

    k() { tmux send-keys -t t -l "$1"; sleep 0.4; tmux send-keys -t t Enter; sleep 1.5; }
    tmux -u new-session -d -s t -x 120 -y 34 "cd dottalkpp/data && HOME=/tmp/tvhome /tmp/dtb/src/dottalkpp"
    sleep 3
    k "ARCTICTALK"; k "CALC 2+3"
    tmux send-keys -t t F2; sleep 0.5      # bring the Output window to the front
    tmux capture-pane -t t -p              # the screen as text
    tmux send-keys -t t C-q                # back to the Command line
    k "USE dbf/x64/STUDENTS"; k "BROWSETV"; tmux capture-pane -t t -p
    tmux resize-window -t t -x 60 -y 40; sleep 1; tmux capture-pane -t t -p
    tmux send-keys -t t M-x; sleep 1       # Alt-X leaves
    k "CALC 6*7"; tmux capture-pane -t t -p
    tmux kill-session -t t

Create `/tmp/tvhome` first. Keys: `F2`, `M-x` (Alt-X), `C-q` (Ctrl-Q), `NPage`,
`Escape`. Add `-e` to `capture-pane` to see colors. Run from a scratch copy of the
data when the commands write. At the default layout the Workspace window covers the
left of Output, so short results look missing until F2.

On Windows use `tools/checks/pr/tv_screens_console_check.py` (PR 836): it runs the
CLI in a pseudoconsole, types, and reads what is painted. Reading the screen buffer
directly fails with error 32, because Turbo Vision opens its own without sharing.
`Check-TVSCREENS-Windows.ps1` beside it builds first and then runs it.

Minimum check for a change: it opens; the changed thing works; output lands in
its window in order; a resize to a small size keeps the command line visible;
Alt-X returns to the CLI prompt and the CLI still answers. Then have Windows
checked too: console, keys and output capture take different code paths there.
Say which platform you tested and what you did not test.
