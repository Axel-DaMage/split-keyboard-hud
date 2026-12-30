# split-keyboard-hud

Real-time, layer-aware HUD for split keyboards — a monkeytype-style,
always-on-top, translucent overlay that mirrors your custom firmware layers in
real time. Built for and tested on the **Silakka54** (2× RP2040, QMK/Vial,
54 keys), but the pipeline (.vil → layout.json → hidraw reports) works for any
QMK/Vial split keyboard.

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
./build/split-keyboard-hud --theme cyan --opacity 60
./build/split-keyboard-hud --no-watch           # disable auto-regen
./build/split-keyboard-hud --interactive        # accept mouse input
```

Options: `-l/--layout`, `-s/--scale` (px per key unit, default 26),
`-m/--margin`, `--theme` (`amber`|`cyan`|`green`|`pink`|`mono`|`rgb` —
`rgb` cycles the accent hue while keys are held),
`--opacity` (panel %, default 80), `--vid`/`--pid` (default `feed:0000`),
`--demo`, `--interactive`, `--no-watch`.

### Configuration file

Persistent settings live in `~/.config/split-keyboard-hud/config.json`
(see `widget/config.example.json`). Explicit CLI flags override it:

| key            | type   | default | meaning                              |
|----------------|--------|---------|--------------------------------------|
| `scale`        | number | 26      | pixels per key unit                  |
| `margin`       | int    | 18      | screen-edge margin (px)              |
| `opacity`      | int    | 80      | panel opacity, 40–100 %              |
| `theme`        | string | amber   | accent color theme                   |
| `interactive`  | bool   | false   | accept mouse input (else click-through) |
| `watch`        | bool   | true    | auto-regen layout.json on .vil save  |

### Auto-update on keymap changes

The widget watches the `.vil` and `vial.json` recorded inside `layout.json`
(`src` field) and re-runs `tools/generate_layout.py` ~400 ms after they change,
then reloads in place. **In Vial, always "Save as" to
`layout/silakka54.vil`** — that is the file being watched.

### Opening / closing it

The HUD does **not** autostart. Launch it on demand any of these ways:

- **rofi** (`SUPER+CTRL+RETURN` → type "keyboard hud") — desktop entry at
  `~/.local/share/applications/split-keyboard-hud.desktop`
- **`SUPER+CTRL+K`** or the **⌨** module at the far right of the ironbar top
  bar — **left click** opens a popup with theme buttons (live preview via
  IPC); **right click** toggles it (label shows `⌨ •` while running).
  Toggle script: `~/.config/ironbar/scripts/split_kb_hud.sh`, IPC helper:
  `split_kb_hud_ipc.sh <cmd>` (`theme|opacity|scale|regen`)

To make it autostart again, add an `exec-once` line to your Hyprland config
(e.g. `~/.config/hypr/conf/autostart.conf`):

```ini
exec-once = /path/to/widget/build/split-keyboard-hud --layout /path/to/layout/layout.json
```

## Hyprland integration

Window rules live in `~/.config/hypr/conf/windowrules.conf` (see
`deploy/hyprland/windowrules.conf.snippet`). The HUD rule matches by
**title** — not class — so the settings dialog (same class) escapes the
click-through props:

```ini
windowrule = match:title ^split-keyboard-hud( .*)?$, float on
windowrule = match:title ^split-keyboard-hud( .*)?$, pin on
windowrule = match:title ^split-keyboard-hud( .*)?$, no_focus on
windowrule = match:title ^split-keyboard-hud( .*)?$, no_initial_focus on
windowrule = match:title ^split-keyboard-hud-settings( .*)?$, float on
windowrule = match:title ^split-keyboard-hud-settings( .*)?$, center on
```

`float` renders it above tiled windows, `pin` keeps it on every workspace,
`no_focus` + `WA_TransparentForMouseEvents` make it click-through. Bottom-
right placement (18 px margin, any scale) is done in-app via `placeView()`.

## Settings dialog

`--settings` opens a small settings window with **live preview** — theme
swatches, opacity and key-size sliders apply instantly and persist to
`config.json`. The app is single-instance (QLocalServer IPC): a second
launch forwards `settings`/`theme <name>`/`opacity <n>`/`scale <n>`/`regen`
commands to the running instance. The ironbar ⌨ **left click** launches
`--settings`; **right click** toggles the HUD.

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
./firmware/build.sh flash    # compile + flash both halves via picotool
```

Flashing is per-half (same `.uf2` for both): hold **BOOT**, plug that half's
USB-C, `picotool` writes it directly over USB — **no drive mounting required**
(works even without udisks2). The half with USB becomes the master
automatically (`is_keyboard_master()` = `usb_bus_detected()`), so one binary
serves both. **Only the master half needs the flash for the HUD to work** —
the slave's matrix reaches the master over the normal split serial link
regardless of its keymap. Flash both halves anyway if you ever move the USB
cable to the other side.

`picotool` lives at `~/.local/bin/picotool` (or `$PICOOTOOL`); a udev rule
`/etc/udev/rules.d/99-rp2040-bootsel.rules` grants user access to the
`2e8a:0003` bootloader interface. Manual fallback: hold BOOT + plug USB and
copy the `.uf2` to the `RPI-RP2` drive.

#### Is flashing safe?

Yes — verified against the vial-qmk/RP2040 sources:

- **Cannot brick**: the UF2 bootloader is mask ROM. Worst case is a failed
  copy → hold BOOT, replug, retry. There is no permanent failure mode.
- **Keymap survives**: Vial stores your layout in QMK's emulated EEPROM, which
  lives in the **last 8 KB of the 2 MB flash** (`WEAR_LEVELING_RP2040_FLASH_BASE
  = PICO_FLASH_SIZE_BYTES - 8192`). The UF2 only writes the ~60 KB of blocks it
  contains at the start of flash — the EEPROM region is never touched, and the
  wear-leveling format is unchanged. If it ever did reset, re-importing
  `layout/silakka54.vil` in Vial takes 30 s.
- **Vial/VIA unaffected**: the reporter only *adds* a raw-HID interface
  (usage page `0xFF60`) next to the normal keyboard + VIA interfaces.
  `raw_hid_receive_kb()` intercepts only our poll magic `0xA5 0x5A`; every VIA
  command id falls through to `id_unhandled` exactly as before.
- **Typing unaffected**: the keymap is the stock Vial layout + a passive
  observer; HID report descriptors for the keyboard interface are untouched.

> The `viz` keymap is the stock Vial keymap + the reporter, so Vial/VIA keeps
> working — you can still remap layers from the Vial app.

> **Layer count**: QMK defaults `DYNAMIC_KEYMAP_LAYER_COUNT` to 4. The `viz`
> keymap sets it to **8** in `config.h` — raise it there if your `.vil` uses
> more layers, then rebuild + reflash both halves. Note that enlarging the
> count shifts the EEPROM addresses of encoders/QMK settings; keymap data for
> layers below the old limit survives, higher layers may need re-saving from
> Vial afterwards.

### Report format (32 bytes, usage page `0xFF60`)

| bytes | content                                        |
|-------|------------------------------------------------|
| 0–1   | magic `0xA5 0x5A`                              |
| 2     | sequence counter                               |
| 3–4   | `layer_state` bitmask, LE                      |
| 5–12  | key bitmap, bit = `row*6 + col`                |
| 13–31 | zero                                           |

Sent from `matrix_scan_user()` on the master only, on change **and** on host
poll: the widget writes `{0xA5,0x5A}` when it (re)connects so the HUD is never
stale while a key is held.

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

## License

MIT — see [LICENSE](LICENSE).
