#!/usr/bin/env bash
# Config menu for split-keyboard-hud — opened from the ironbar keyboard icon.
# Left click on the module runs this; right click toggles the HUD on/off.
# Requires: rofi, python3

HUD_BIN="/home/d4mag3/Documents/Repos/split-keyboard/widget/build/split-keyboard-hud"
LAYOUT="/home/d4mag3/Documents/Repos/split-keyboard/layout/layout.json"
VIL="/home/d4mag3/Documents/Repos/split-keyboard/layout/silakka54.vil"
CFG_DIR="$HOME/.config/split-keyboard-hud"
CFG="$CFG_DIR/config.json"

mkdir -p "$CFG_DIR"
[ -f "$CFG" ] || echo '{}' > "$CFG"

restart_hud() {
    pkill -f 'split-keyboard-hud' 2>/dev/null
    sleep 0.4
    setsid nohup "$HUD_BIN" --layout "$LAYOUT" >/dev/null 2>&1 &
    disown
}

toggle_hud() {
    if pgrep -f 'split-keyboard-hud' >/dev/null; then
        pkill -f 'split-keyboard-hud'
    else
        setsid nohup "$HUD_BIN" --layout "$LAYOUT" >/dev/null 2>&1 &
        disown
    fi
}

set_cfg() {  # $1 = key, $2 = value (auto-typed: int/float/string)
    python3 - "$CFG" "$1" "$2" <<'PY'
import json, sys, os
path, key, val = sys.argv[1], sys.argv[2], sys.argv[3]
try:
    cfg = json.load(open(path))
except Exception:
    cfg = {}
try:
    val = int(val)
except ValueError:
    try:
        val = float(val)
    except ValueError:
        pass
cfg[key] = val
json.dump(cfg, open(path, 'w'), indent=2)
PY
    restart_hud
}

choice=$(rofi -dmenu -i -p "Split Keyboard HUD" <<'EOF'
theme → amber
theme → cyan
theme → green
theme → pink
theme → mono
theme → rgb
opacity → 50
opacity → 60
opacity → 70
opacity → 80
opacity → 90
opacity → 100
scale → 20
scale → 22
scale → 24
scale → 26
scale → 28
scale → 30
──────────
toggle HUD (on/off)
regenerate layout.json
EOF
)
[ -z "$choice" ] && exit 0

case "$choice" in
    toggle*)     toggle_hud ;;
    regenerate*) touch "$VIL" ;;   # .vil watcher re-runs the generator
    ─*)          exit 0 ;;          # separator line
    *)
        key="${choice%% →*}"
        val="$(echo "${choice##*→}" | xargs)"
        set_cfg "$key" "$val"
        ;;
esac
