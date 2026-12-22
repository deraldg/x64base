#!/data/data/com.termux/files/usr/bin/sh
# install-shortcuts.sh -- home-screen icons for Termux:Widget.
# Writes ~/.shortcuts/DotTalk++, ~/.shortcuts/ArcticTalk (each opens a Termux
# window) and ~/.shortcuts/tasks/Workbench (runs without a terminal window;
# Termux:Widget lists it as tasks/Workbench). Run once:  sh tools/termux/install-shortcuts.sh
# Then add the "Termux shortcut" widget on the home screen. Termux:Widget must come
# from the same source as Termux (F-Droid or GitHub), or Android will not let them work together.
set -e
mkdir -p "$HOME/.shortcuts/tasks"
chmod 700 "$HOME/.shortcuts" "$HOME/.shortcuts/tasks"
mk() { printf '#!/data/data/com.termux/files/usr/bin/sh\nexec %s\n' "$2" > "$1"; chmod 700 "$1"; echo "wrote $1"; }
mk "$HOME/.shortcuts/DotTalk++"        dottalkpp
mk "$HOME/.shortcuts/ArcticTalk"       arctictalk
mk "$HOME/.shortcuts/tasks/Workbench"  workbench
