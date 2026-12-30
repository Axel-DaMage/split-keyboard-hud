#!/usr/bin/env bash
# Build (and optionally flash) the "viz" keymap for the Silakka54.
#
# Layout of expectations:
#   $QMK_FIRMWARE  or ../vial-qmk or ~/Documents/Repos/vial-qmk  -> vial-qmk checkout
#   ~/toolchains/xpack-arm-none-eabi-gcc-*/bin                  -> ARM toolchain (auto-detected)
#   $QMK_FIRMWARE/.venv                                         -> python env with `qmk` CLI
#
# Usage:
#   ./firmware/build.sh            # compile only
#   ./firmware/build.sh flash      # compile, then flash both halves via UF2
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# --- locate vial-qmk ---------------------------------------------------------
QMK_FIRMWARE="${QMK_FIRMWARE:-}"
for candidate in "$QMK_FIRMWARE" \
                 "$REPO_ROOT/../vial-qmk" \
                 "$HOME/Documents/Repos/vial-qmk" \
                 "$HOME/Repos/vial-qmk"; do
    if [[ -n "$candidate" && -f "$candidate/Makefile" && -d "$candidate/keyboards/silakka54" ]]; then
        QMK_FIRMWARE="$candidate"
        break
    fi
done
if [[ -z "${QMK_FIRMWARE:-}" || ! -f "$QMK_FIRMWARE/Makefile" ]]; then
    echo "error: vial-qmk checkout not found. Clone https://github.com/vial-kb/vial-qmk" >&2
    echo "       and set QMK_FIRMWARE=/path/to/vial-qmk" >&2
    exit 1
fi
QMK_FIRMWARE="$(cd "$QMK_FIRMWARE" && pwd)"
echo "==> vial-qmk: $QMK_FIRMWARE"

# --- locate ARM toolchain ----------------------------------------------------
TOOLCHAIN_BIN=""
for candidate in "${ARM_GCC_BIN:-}" \
                 "$HOME"/toolchains/xpack-arm-none-eabi-gcc-*/bin \
                 /opt/arm-none-eabi/bin \
                 /usr/bin; do
    for dir in $candidate; do
        if [[ -x "$dir/arm-none-eabi-gcc" ]]; then
            TOOLCHAIN_BIN="$dir"
            break 2
        fi
    done
done
if [[ -z "$TOOLCHAIN_BIN" ]]; then
    echo "error: arm-none-eabi-gcc not found." >&2
    echo "       Install it (e.g. 'sudo pacman -S arm-none-eabi-gcc') or unpack" >&2
    echo "       xpack-arm-none-eabi-gcc-*-linux-x64.tar.gz into ~/toolchains/" >&2
    exit 1
fi
echo "==> toolchain: $TOOLCHAIN_BIN"

# --- python env with qmk CLI -------------------------------------------------
QMK_VENV="$QMK_FIRMWARE/.venv"
if [[ ! -x "$QMK_VENV/bin/qmk" ]]; then
    echo "error: '$QMK_VENV/bin/qmk' not found." >&2
    echo "       Create it with:" >&2
    echo "         cd $QMK_FIRMWARE && uv venv .venv --python 3.12" >&2
    echo "         uv pip install --python .venv/bin/python -r requirements.txt qmk" >&2
    exit 1
fi

# --- sync keymap into the keyboard tree --------------------------------------
KEYMAP_SRC="$REPO_ROOT/firmware/keymaps/viz"
KEYMAP_DST="$QMK_FIRMWARE/keyboards/silakka54/keymaps/viz"
mkdir -p "$KEYMAP_DST"
cp "$KEYMAP_SRC"/keymap.c "$KEYMAP_SRC"/rules.mk "$KEYMAP_SRC"/config.h \
   "$KEYMAP_SRC"/vial.json "$KEYMAP_DST/"
echo "==> keymap synced -> $KEYMAP_DST"

# --- build --------------------------------------------------------------------
export PATH="$TOOLCHAIN_BIN:$QMK_VENV/bin:$PATH"
cd "$QMK_FIRMWARE"

echo "==> building silakka54:viz ..."
make silakka54:viz -j"$(nproc)"

BUILD_DIR="$QMK_FIRMWARE/.build"
UF2="$(ls "$BUILD_DIR"/silakka54_viz.uf2 "$QMK_FIRMWARE"/silakka54_viz.uf2 2>/dev/null | head -1 || true)"
HEX="$(ls "$BUILD_DIR"/silakka54_viz.hex 2>/dev/null | head -1 || true)"

echo
echo "==> artifacts:"
ls -lh "$BUILD_DIR" | grep -E "\.(uf2|hex|elf)$" || true

if [[ "${1:-}" != "flash" ]]; then
    echo
    echo "Compile OK. To flash:"
    echo "  1. Put EACH half in bootloader mode (hold BOOT, plug USB)"
    echo "  2. Copy the .uf2 to the appearing drive — same file for both halves"
    echo "  or re-run: $0 flash"
    exit 0
fi

# --- flash --------------------------------------------------------------------
if [[ -z "$UF2" ]]; then
    echo "error: no .uf2 produced (check build output above)" >&2
    exit 1
fi

# picotool talks to the RP2040 bootrom directly over USB — no mount/udisks2
# needed. Build it once: github.com/raspberrypi/picotool (needs pico-sdk >= 2.1).
PICOOTOOL="${PICOOTOOL:-$HOME/.local/bin/picotool}"
if [[ ! -x "$PICOOTOOL" ]]; then
    echo "error: picotool not found at $PICOOTOOL" >&2
    echo "       Build it: git clone --depth 1 https://github.com/raspberrypi/picotool" >&2
    echo "       git clone --depth 1 -b 2.2.0 https://github.com/raspberrypi/pico-sdk" >&2
    echo "       cd picotool/build && PICO_SDK_PATH=../pico-sdk cmake .. && make -j" >&2
    echo "       cp picotool ~/.local/bin/" >&2
    echo "       (or flash manually: hold BOOT + plug USB, copy $UF2 to RPI-RP2)" >&2
    exit 1
fi

flash_half() {
    local label="$1"
    echo
    echo "=== $label ==="
    echo "Hold the BOOT button on the $label half and plug in its USB cable."
    echo "(picotool flashes directly — no drive mounting needed)"
    # picotool -u waits briefly for the device; retry until it succeeds.
    for attempt in 1 2 3 4 5; do
        if "$PICOOTOOL" load -u -f "$UF2"; then
            echo "Flashed $label. Unplug/replug to boot normally."
            return 0
        fi
        echo "Device not found — is the half in BOOTSEL mode? retrying in 3s..."
        sleep 3
    done
    echo "error: $label did not flash after 5 attempts" >&2
    return 1
}

flash_half "left (USB/master)"
sleep 2
flash_half "right (slave)"

echo
echo "Done. Both halves flashed — the widget should pick up raw HID reports."
