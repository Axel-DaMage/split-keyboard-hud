# split-keyboard

Mini keyboard HUD for the Silakka54 split keyboard — a monkeytype-style,
always-on-top, translucent overlay that mirrors your custom firmware layers in
real time.

```
┌──────────────────────────────────────────────────────────────────┐
│  Silakka54 (2× RP2040, QMK/Vial)                                 │
│    keymap.c  ──matrix_scan_user()──▶  raw HID report (32 B)      │
└──────────────────────────────┬───────────────────────────────────┘
                               │ /dev/hidrawN  (usage page 0xFF60)
                               ▼
┌──────────────────────────────────────────────────────────────────┐
│  split-keyboard-hud (Qt6 Widgets)                                │
│    hidraw reader ──▶ layer-aware keycaps ──▶ bottom-right OSD     │
└──────────────────────────────────────────────────────────────────┘
```

- **Firmware** (`firmware/`): QMK keymap `viz` for `silakka54` in a
  [vial-qmk](https://github.com/vial-kb/vial-qmk) tree. Keeps full Vial/VIA
  compatibility and adds a raw-HID reporter that sends the debounced matrix +
  active layer bitmask on every change.
- **Widget** (`widget/`): frameless, translucent, click-through Qt6 panel,
  anchored bottom-right via Hyprland window rules. Pressed keys flash amber;
  held layers swap every label (TRNS falls through to lower layers).
- **Layout pipeline** (`tools/` + `layout/`): `generate_layout.py` turns your
  `.vil` export + `vial.json` geometry into `layout.json`. The widget watches
  the source files and **regenerates automatically** when you re-save your
  keymap in Vial.

## Repository layout

```
firmware/
  build.sh                  # compile (+ optional flash) the viz keymap
  keymaps/viz/              # keymap.c, rules.mk, config.h, vial.json
layout/
  silakka54.vil             # canonical Vial export (EDIT/SAVE HERE)
  silakka54.vial.json       # KLE geometry for the PCB
  layout.json               # generated — do not edit by hand
tools/
  generate_layout.py        # .vil + vial.json → layout.json
widget/
  CMakeLists.txt, src/      # Qt6 HUD app
```

## Widget

### Build

```bash
cd widget
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

### Run

```bash
./build/split-keyboard-hud                      # live mode (auto-detects KB)
./build/split-keyboard-hud --demo               # synthetic input, no hardware
./build/split-keyboard-hud --scale 34 -m 24     # bigger keys / margin
./build/split-keyboard-hud --no-watch           # disable auto-regen
./build/split-keyboard-hud --interactive        # accept mouse input
```

Options: `-l/--layout`, `-s/--scale` (px per key unit, default 30),
`-m/--margin`, `--vid`/`--pid` (default `feed:0000`), `--demo`,
`--interactive`, `--no-watch`.

### Auto-update on keymap changes

The widget watches the `.vil` and `vial.json` recorded inside `layout.json`
(`src` field) and re-runs `tools/generate_layout.py` ~400 ms after they change,
then reloads in place. **In Vial, always "Save as" to
`layout/silakka54.vil`** — that is the file being watched.

### Closing it

Click the **⌨** module at the far right of the ironbar top bar — it toggles the
HUD (label shows `⌨ •` while running). The toggle script lives at
`~/.config/ironbar/scripts/split_kb_hud.sh`.

## Hyprland integration (already applied)

`~/.config/hypr/hyprland.lua` contains:

```lua
hl.window_rule({ name = "split-keyboard-hud",
    match = { class = "^split-keyboard-hud$" },
    float = true, pin = true, no_focus = true, no_initial_focus = true,
    no_follow_mouse = true, no_anim = true, no_shadow = true,
    move = "monitor_w-window_w-18 monitor_h-window_h-18" })
```

`float` renders it above tiled windows, `pin` keeps it on every workspace,
`no_focus`/`no_follow_mouse` + `WA_TransparentForMouseEvents` make it
click-through. `move` anchors it bottom-right (18 px margin, any scale).

## Firmware

### One-time build environment

The script expects:

- a `vial-qmk` checkout — auto-detected at `../vial-qmk`,
  `~/Documents/Repos/vial-qmk`, or `$QMK_FIRMWARE`
- an ARM toolchain — auto-detected `~/toolchains/xpack-arm-none-eabi-gcc-*/bin`,
  `/opt/arm-none-eabi/bin`, or `arm-none-eabi-gcc` on PATH
  (`sudo pacman -S arm-none-eabi-gcc` also works)
- `$QMK_FIRMWARE/.venv` with the `qmk` CLI:

```bash
cd ~/Documents/Repos/vial-qmk
uv venv .venv --python 3.12
uv pip install --python .venv/bin/python -r requirements.txt qmk
```

### Build / flash

```bash
./firmware/build.sh          # compile → .build/silakka54_viz.uf2
./firmware/build.sh flash    # compile + guide you through UF2 flashing
```

Flashing is per-half (same `.uf2` for both): hold **BOOT**, plug USB, copy the
`.uf2` to the `RPI-RP2` drive that appears, repeat for the other half. The half
with USB becomes the master automatically (`is_keyboard_master()` =
`usb_bus_detected()`), so one binary serves both.

> The `viz` keymap is the stock Vial keymap + the reporter, so Vial/VIA keeps
> working — you can still remap layers from the Vial app.

### Report format (32 bytes, usage page `0xFF60`)

| bytes | content                                        |
|-------|------------------------------------------------|
| 0–1   | magic `0xA5 0x5A`                              |
| 2     | sequence counter                               |
| 3–4   | `layer_state` bitmask, LE                      |
| 5–12  | key bitmap, bit = `row*6 + col`                |
| 13–31 | zero                                           |

Sent from `matrix_scan_user()` on the master only, only on change.

## Troubleshooting

- **Widget shows "keyboard not found"**: firmware not flashed yet, or the KB is
  in a mode without the raw interface. Check `ls -l /dev/hidraw*` and
  `udevadm info` for usage page `0xFF60`.
- **Wrong keys light up**: matrix row order mismatch — regenerate
  `layout.json` and verify against Vial's matrix tester.
- **Widget not bottom-right / not on top**: the Hyprland rule in
  `hyprland.lua` is missing or the class changed (`hyprctl clients`).
- **Auto-regen doesn't fire**: confirm `src.vil`/`src.geom` paths in
  `layout.json` exist; run with `--no-watch` to disable.
