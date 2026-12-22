# DotTalk++ on Android (Termux) -- quickstart

Status: review-needed. The native Termux port: build the real `dottalkpp` CLI
on the device and reach its prompt, with no change to database semantics.
Measured on a device since 2026-12-19; see "What has been verified" below.

## What this is

A NATIVE build. Termux's own clang compiles `dottalkpp` on the phone for the
phone's userspace (normally `aarch64`). It is not an Android NDK cross-compile,
not an APK, and does not use vcpkg. Android is treated as one more Linux-like
platform:

    Windows  -> dottalkpp.exe
    Ubuntu   -> dottalkpp
    WSL      -> dottalkpp
    Android  -> dottalkpp (Termux)

## Preset

`termux-core` (in `CMakePresets.json`): LEAN / PROD, `DOTTALK_INDEX_MODE=LMDB`
(xindex: LMDB-backed CDX, CNX, INX and the in-memory house B+tree), no BBS
daemon (`DOTTALK_BUILD_BBSD=OFF`),
no Turbo Vision, GUI, wxWidgets or Python bindings, tests ON. It sets
`DOTTALK_SYSTEM_DEPS=ON`, which resolves lmdb, libsodium and nlohmann_json from
Termux packages via pkg-config (`cmake/sysdeps/DotTalkSystemDeps.cmake`) while
leaving every vcpkg preset untouched. SQLite comes from CMake's FindSQLite3.

LMDB is linked regardless of the index engine: the runtime message catalog
keeps LMDB mirrors (`src/CMakeLists.txt`). Until 2026-12-20 the preset used
index mode NONE, which left out xindex, the CDX/CNX/INDEX/SEEK commands and
`x64base_sqld`; pass `-DDOTTALK_INDEX_MODE=NONE` for that table-only build.
`LEGACY` also builds on the device (CNX, INX, B+tree) but x64 tables index
through an LMDB-backed CDX, which LEGACY refuses.

## Build

Keep the source tree and all live data under `$HOME`, not shared storage
(`/sdcard`): shared storage is FUSE-backed and does not give the engine's
`.lock` sidecars and rename-based writes the semantics they assume.

    pkg update && pkg upgrade
    pkg install git clang cmake ninja pkg-config python \
        liblmdb libsodium nlohmann-json sqlite

    cd ~
    git clone https://github.com/deraldg/x64base.git
    cd x64base
    git checkout development

    cmake --preset termux-core
    cmake --build --preset termux-core --target dottalkpp

A phone has few cores and little RAM compared with a desktop. If the build is
killed (Android's low-memory killer) lower parallelism:
`cmake --build --preset termux-core --target dottalkpp -j2`.

## Run

    bash ./datarun.sh

`datarun.sh` finds the newest built `dottalkpp` (it searches
`build/termux-core`), stages it into `dottalkpp/bin`, and runs it from
`dottalkpp/data`. Call it through `bash` rather than `./datarun.sh` if
`/usr/bin/env` is not remapped on your device (Termux normally remaps it via
termux-exec).

Batch form:

    bash ./datarun.sh -CommandLines 'VERSION' 'HELP'

## Local AI (TALK)

`TALK` works on the phone, either with a small model in Termux's own Ollama or
with a PC's model through an SSH tunnel the PC keeps open. Setup, timings and
the `dottalkpp` launcher that picks between the two:
[`docs/manuals/user/talk-on-android.md`](../manuals/user/talk-on-android.md).

## ArcticTalk (the Turbo Vision TUI)

ArcticTalk is the full-screen text UI (menus, an Output pane, a Command line
and a Workspace inspector). It needs a second build with Turbo Vision, which
Termux does not package, so build it from source first:

    cd ~
    git clone https://github.com/magiblot/tvision.git
    cmake -S tvision -B tvision/build -DCMAKE_BUILD_TYPE=Release \
        -DTV_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX=$HOME/tvision-install
    cmake --build tvision/build -j4 && cmake --install tvision/build

    cd ~/x64base
    cmake --preset termux-core -B build/termux-tv -DDOTTALK_WITH_TV=ON \
        -DCMAKE_PREFIX_PATH=$HOME/tvision-install
    cmake --build build/termux-tv --target dottalkpp -j4

Install it beside the lean build, with the launcher and the keys:

    cp build/termux-tv/src/dottalkpp ~/dottalkpp/bin/dottalkpp-tv
    cp tools/termux/arctictalk-launcher.sh $PREFIX/bin/arctictalk
    chmod +x $PREFIX/bin/arctictalk
    cat tools/termux/termux-extra-keys.properties >> ~/.termux/termux.properties
    termux-reload-settings

Type `arctictalk`. Tap a pane or the Command line to focus it; tap
**KEYBOARD** on the extra-keys row to bring up the on-screen keyboard (Termux
does not raise it by itself while a TUI takes taps as mouse clicks). F2, F3 and
F4 bring the Output, Record and Workspace panes forward, F10 opens the menu,
and Alt-X leaves.

On a phone:

- Portrait works best. A rotation lays the panes out again for the new shape.
- Opening or closing the keyboard keeps the panes where you put them, and keeps
  the Command line on screen.
- Drag a title bar to move a pane, and its bottom-right corner to resize it.
  The close box hides a pane; F2, F4 or Ctrl-Q brings it back.
- The Output pane does not wrap long lines; they are cut at the right edge.

## Workbench (the wxWidgets GUI)

The Workbench (`arctictalk_workbench`) builds against Termux's wxWidgets
(GTK 3) and runs in the Termux:X11 app. Install the Termux:X11 app from its
GitHub releases (https://github.com/termux/termux-x11), then:

    pkg install x11-repo
    pkg install termux-x11-nightly wxwidgets xfwm4 wmctrl xdotool

    cd ~/x64base
    cmake --preset termux-core -B build/termux-wb -DDOTTALK_BUILD_UIDEF_WORKBENCH=ON
    cmake --build build/termux-wb --target arctictalk_workbench -j4

    cp build/termux-wb/arctictalk_workbench ~/dottalkpp/bin/
    cp tools/termux/workbench-launcher.sh $PREFIX/bin/workbench
    chmod +x $PREFIX/bin/workbench

Type `workbench`. It starts the X server if needed, starts XFCE's window
manager (xfwm4) if none is running, opens Termux:X11, and maximizes the window,
so it fills the screen and follows a rotation. It takes 20 to 30 seconds to
appear. The X, L, M and R buttons over the window are Termux:X11's own mouse
buttons.

Saved catalogs made on Windows carry Windows paths (`DBF_ROOT`, `IDX_ROOT`).
**Load definition** asks for the table and index folders: point it at the
phone's copies (for example `~/dottalkpp/data/dbf/x64` and
`~/dottalkpp/data/indexes/x64`).

## Home-screen shortcuts

One-tap icons come from the Termux:Widget add-on. Install it from the same
place Termux came from (F-Droid or GitHub), or Android will not let the two
work together; `echo $TERMUX_APK_RELEASE` in Termux says which. Then:

    sh ~/x64base/tools/termux/install-shortcuts.sh

On the home screen, long-press an empty spot, tap **Widgets**, search for
`termux`, and drag **Termux shortcut** onto the screen; pick **DotTalk++**,
**ArcticTalk** or **tasks/Workbench**, and repeat for the others. DotTalk++
and ArcticTalk open in a Termux window. The Workbench runs without one, which
is why Termux:Widget lists it under `tasks/`.

## What has been verified

- Configure and full build of the `termux-core` preset with clang on x86_64
  Ubuntu (a stand-in: same flags and dependency path, glibc and libstdc++ rather
  than Bionic and libc++).
- The vcpkg presets do not include the system-deps path (option defaults OFF).
- On an Android phone (Termux, aarch64, 2026-12-19 to 2026-12-22): the
  `termux-core` build, `ctest` (67 of 72 at development `547e18aa2`; the five
  failures are named in the PR 597 and 598 records), opening x64 tables with
  their CDX tags, SEEK, `BUILDLMDB` over copied CDX containers, and `TALK` on
  both routes above.
- On the same phone (2026-12-21 to 2026-12-22): the ArcticTalk build and its
  phone fixes (PRs 672 and 683: resize, keyboard, close box, Output scrolling),
  the Workbench build (PR 680) opening in Termux:X11 and loading a saved x64
  definition (13 tables), and the three Termux:Widget shortcuts.

Not yet verified on the device: the full acceptance checklist (FPT64 memos,
SQLsel, relations, the regression suite).
