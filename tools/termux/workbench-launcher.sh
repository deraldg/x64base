#!/data/data/com.termux/files/usr/bin/sh
# workbench-launcher.sh -- the `workbench` command: start the ArcticTalk Workbench
# (the wxWidgets GUI) in the Termux:X11 app, maximized.
# Install:  cp tools/termux/workbench-launcher.sh $PREFIX/bin/workbench && chmod +x $PREFIX/bin/workbench
# Needs:    pkg install x11-repo && pkg install termux-x11-nightly xfwm4 wmctrl xdotool,
#           and the Termux:X11 Android app. Setup: ANDROID_TERMUX_QUICKSTART.md, "Workbench".
R="${DOTTALKPP_HOME:-$HOME/dottalkpp}"
cd "$R/data" || exit 1
export DISPLAY="${DISPLAY:-:1}"
if ! pgrep -f "termux-x11.*${DISPLAY}" >/dev/null 2>&1; then
    termux-x11 "$DISPLAY" >/dev/null 2>&1 &
    sleep 3
fi
# A window manager gives the Workbench a title bar, and a maximized window
# fills the screen and follows a rotation. Start XFCE xfwm4 if none is running.
if ! wmctrl -m >/dev/null 2>&1; then
    xfwm4 --compositor=off >/dev/null 2>&1 &
    sleep 2
fi
am start -n com.termux.x11/.MainActivity >/dev/null 2>&1
"$R/bin/arctictalk_workbench" "$@" &
WB=$!
# Maximize the window once it appears (Alt+F10 is the xfwm4 maximize key).
(
    i=0
    while [ $i -lt 90 ]; do
        W=$(xdotool search --name "ArcticTalk Workbench" 2>/dev/null | head -1)
        if [ -n "$W" ]; then
            sleep 1
            xdotool windowactivate --sync "$W" key --clearmodifiers alt+F10
            break
        fi
        i=$((i + 1))
        sleep 1
    done
) &
wait $WB
