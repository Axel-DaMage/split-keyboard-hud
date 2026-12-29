#!/usr/bin/env bash
# Deploy the split-keyboard HUD on this machine:
#   1. builds the Qt widget
#   2. installs the ironbar toggle script
#   3. prints the hyprland.lua lines you still need to add (windowrule,
#      autostart, keybind) — or applies them if HYPR_EDIT=1
#
# The firmware side is separate: ./firmware/build.sh flash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# --- 1. widget ---------------------------------------------------------------
cd "$REPO_ROOT/widget"
cmake -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j"$(nproc)"
echo "[ok] widget built: $REPO_ROOT/widget/build/split-keyboard-hud"

# --- 2. ironbar script --------------------------------------------------------
IRONBAR_SCRIPTS="$HOME/.config/ironbar/scripts"
mkdir -p "$IRONBAR_SCRIPTS"
install -m 755 "$REPO_ROOT/deploy/ironbar/split_kb_hud.sh" \
    "$IRONBAR_SCRIPTS/split_kb_hud.sh"
echo "[ok] toggle script -> $IRONBAR_SCRIPTS/split_kb_hud.sh"

if ! grep -q 'split-kb-hud' "$HOME/.config/ironbar/config.toml" 2>/dev/null; then
    echo "[!!] ironbar module missing — append deploy/ironbar/config.toml.snippet"
    echo "     to ~/.config/ironbar/config.toml, then: systemctl --user restart ironbar"
else
    echo "[ok] ironbar module already present"
fi

# --- 2b. app launcher entry (rofi drun etc.) ---------------------------------
install -D -m 644 "$REPO_ROOT/deploy/applications/split-keyboard-hud.desktop" \
    "$HOME/.local/share/applications/split-keyboard-hud.desktop"
update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
echo "[ok] desktop entry -> ~/.local/share/applications/split-keyboard-hud.desktop"

# --- 3. hyprland --------------------------------------------------------------
LUA="$HOME/.config/hypr/hyprland.lua"
if grep -q 'split-keyboard-hud' "$LUA"; then
    echo "[ok] hyprland windowrule already present"
else
    echo "[!!] add the windowrule from deploy/hyprland/windowrule.lua to $LUA"
fi

BIN="$REPO_ROOT/widget/build/split-keyboard-hud"
LAYOUT="$REPO_ROOT/layout/layout.json"
if ! grep -q 'split-keyboard-hud --layout' "$LUA"; then
    echo "[!!] autostart missing — add to $LUA:"
    echo "     hl.exec_cmd(\"$BIN --layout $LAYOUT\")   # match & / nohup convention of neighbors"
fi

echo
echo "Done. Remaining manual steps are printed above (if any)."
echo "Firmware: $REPO_ROOT/firmware/build.sh flash"
