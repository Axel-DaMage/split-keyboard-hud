#!/usr/bin/env bash
# Toggle for the split-keyboard HUD Qt widget.
# comm name is truncated to 15 chars → "split-keyboard-" (trailing hyphen kept).
if pgrep -x 'split-keyboard-' >/dev/null 2>&1; then
    pkill -x 'split-keyboard-'
else
    nohup /home/d4mag3/Documents/Repos/split-keyboard/widget/build/split-keyboard-hud \
        --layout /home/d4mag3/Documents/Repos/split-keyboard/layout/layout.json \
        >/dev/null 2>&1 &
fi
exit 0
