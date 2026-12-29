#!/usr/bin/env python3
"""Generate layout.json for the split-keyboard HUD widget.

Inputs:
  - a Vial .vil keymap export (layout + tap dance table)
  - the keyboard's vial.json geometry (KLE-serial "keymap" board)

Output: layout.json consumed by the Qt widget.

Usage:
  python3 tools/generate_layout.py \
      --vil layout/silakka54.vil \
      --geometry layout/silakka54.vial.json \
      --output layout/layout.json
"""

import argparse
import json
import os
import re
import sys

# ---------------------------------------------------------------------------
# Compact display labels for QMK keycodes (KC_* names as they appear in .vil)
# ---------------------------------------------------------------------------

KC_LABELS = {
    # row above / numbers
    "KC_GRAVE": "`", "KC_1": "1", "KC_2": "2", "KC_3": "3", "KC_4": "4",
    "KC_5": "5", "KC_6": "6", "KC_7": "7", "KC_8": "8", "KC_9": "9",
    "KC_0": "0", "KC_MINUS": "-", "KC_EQUAL": "=",
    # qwerty row
    "KC_Q": "Q", "KC_W": "W", "KC_E": "E", "KC_R": "R", "KC_T": "T",
    "KC_Y": "Y", "KC_U": "U", "KC_I": "I", "KC_O": "O", "KC_P": "P",
    "KC_LBRACKET": "[", "KC_RBRACKET": "]", "KC_BSLASH": "\\",
    # home row
    "KC_A": "A", "KC_S": "S", "KC_D": "D", "KC_F": "F", "KC_G": "G",
    "KC_H": "H", "KC_J": "J", "KC_K": "K", "KC_L": "L", "KC_SCOLON": ";",
    "KC_QUOTE": "'",
    # bottom row
    "KC_Z": "Z", "KC_X": "X", "KC_C": "C", "KC_V": "V", "KC_B": "B",
    "KC_N": "N", "KC_M": "M", "KC_COMMA": ",", "KC_DOT": ".", "KC_SLASH": "/",
    # modifiers
    "KC_LSHIFT": "LShift", "KC_LCTL": "LCtrl", "KC_LALT": "LAlt",
    "KC_LGUI": "LGui", "KC_RSHIFT": "RShift", "KC_RCTL": "RCtrl",
    "KC_RALT": "RAlt", "KC_RGUI": "RGui",
    "KC_CAPSLOCK": "Caps", "KC_TAB": "Tab", "KC_ESCAPE": "Esc",
    "KC_SPACE": "Space", "KC_BSPACE": "Bksp", "KC_BSPC": "Bksp",
    "KC_ENTER": "Enter", "KC_DELETE": "Del", "KC_INSERT": "Ins",
    "KC_HOME": "Home", "KC_END": "End", "KC_PGUP": "PgUp",
    "KC_PGDOWN": "PgDn", "KC_PSCREEN": "PrtSc",
    "KC_LEFT": "Left", "KC_RIGHT": "Right", "KC_UP": "Up", "KC_DOWN": "Down",
    # function keys
    "KC_F1": "F1", "KC_F2": "F2", "KC_F3": "F3", "KC_F4": "F4",
    "KC_F5": "F5", "KC_F6": "F6", "KC_F7": "F7", "KC_F8": "F8",
    "KC_F9": "F9", "KC_F10": "F10", "KC_F11": "F11", "KC_F12": "F12",
    # numpad
    "KC_KP_0": "Num0", "KC_KP_1": "Num1", "KC_KP_2": "Num2", "KC_KP_3": "Num3",
    "KC_KP_4": "Num4", "KC_KP_5": "Num5", "KC_KP_6": "Num6", "KC_KP_7": "Num7",
    "KC_KP_8": "Num8", "KC_KP_9": "Num9", "KC_KP_MINUS": "Num-",
    "KC_KP_PLUS": "Num+", "KC_KP_ASTERISK": "Num*", "KC_KP_SLASH": "Num/",
    "KC_KP_EQUAL": "Num=",
    # media / consumer
    "KC_MUTE": "Mute", "KC_VOLD": "Vol-", "KC_VOLU": "Vol+",
    "KC_BRID": "Bri-", "KC_BRIU": "Bri+", "KC_MPRV": "M-Prev",
    "KC_MPLY": "M-Play", "KC_MNXT": "M-Next", "KC_WH_U": "WhUp",
    "KC_WH_D": "WhDn", "KC_WH_L": "WhLeft", "KC_WH_R": "WhRight",
    "KC_BTN1": "Mouse1", "KC_BTN2": "Mouse2", "KC_BTN3": "Mouse3",
    # special
    "KC_NO": "", "KC_TRNS": "TRNS", "KC_TRANSPARENT": "TRNS",
}

# Modifier names used inside compound keycodes (LSFT(...), LCG(...), OSM(...))
MOD_NAMES = {
    "LSFT": "LSFT", "LCTL": "LCTL", "LALT": "LALT", "LGUI": "LGUI",
    "RSFT": "RSFT", "RCTL": "RCTL", "RALT": "RALT", "RGUI": "RGUI",
    "C_S": ["LCTL", "LSFT"], "LCA": ["LCTL", "LALT"],
    "LSA": ["LALT", "LSFT"], "LCG": ["LCTL", "LGUI"],
    "RCG": ["RCTL", "RGUI"], "SGUI": ["LSFT", "LGUI"],
    "LCAG": ["LCTL", "LALT", "LGUI"], "RCAG": ["RCTL", "RALT", "RGUI"],
    "MEH": ["LCTL", "LSFT", "LALT"], "HYPR": ["LCTL", "LSFT", "LGUI"],
    "ALL": ["LCTL", "LSFT", "LALT", "LGUI"],
}

OSM_MODS = {
    "MOD_LSFT": ["LSFT"], "MOD_LCTL": ["LCTL"], "MOD_LALT": ["LALT"],
    "MOD_LGUI": ["LGUI"], "MOD_RSFT": ["RSFT"], "MOD_RCTL": ["RCTL"],
    "MOD_RALT": ["RALT"], "MOD_RGUI": ["RGUI"],
    "MOD_LCTL|MOD_LSFT": ["LCTL", "LSFT"],
    "MOD_LCTL|MOD_LALT": ["LCTL", "LALT"],
    "MOD_LCTL|MOD_LGUI": ["LCTL", "LGUI"],
    "MOD_LSFT|MOD_LALT": ["LSFT", "LALT"],
    "MOD_LSFT|MOD_LGUI": ["LSFT", "LGUI"],
    "MOD_LALT|MOD_LGUI": ["LALT", "LGUI"],
    "MOD_LCTL|MOD_LSFT|MOD_LGUI": ["LCTL", "LSFT", "LGUI"],
    "MOD_LCTL|MOD_LALT|MOD_LGUI": ["LCTL", "LALT", "LGUI"],
    "MOD_LSFT|MOD_LALT|MOD_LGUI": ["LSFT", "LALT", "LGUI"],
    "MOD_MEH": ["LCTL", "LSFT", "LALT"], "MOD_HYPR": ["LCTL", "LSFT", "LGUI"],
    "MOD_RCTL|MOD_RSFT": ["RCTL", "RSFT"], "MOD_RCTL|MOD_RALT": ["RCTL", "RALT"],
    "MOD_RCTL|MOD_RGUI": ["RCTL", "RGUI"], "MOD_RSFT|MOD_RALT": ["RSFT", "RALT"],
    "MOD_RSFT|MOD_RGUI": ["RSFT", "RGUI"], "MOD_RALT|MOD_RGUI": ["RALT", "RGUI"],
}

LAYER_NAMES = {
    0: "Base", 1: "Numbers", 2: "Numpad", 3: "Media/Nav",
    4: "GUI Nav", 5: "Apps", 6: "Workspaces", 7: "Reset",
}


# ---------------------------------------------------------------------------
# KLE-serial parser (port of vial-gui kle_serial.py, reduced to geometry)
# ---------------------------------------------------------------------------

class KleKey:
    __slots__ = ("label", "x", "y", "w", "h")

    def __init__(self, label, x, y, w, h):
        self.label = label
        self.x, self.y, self.w, self.h = x, y, w, h


def parse_kle(rows):
    """Return {(row,col): KleKey} for labels of the form 'r,c'."""
    keys = {}
    cx = cy = 0.0
    cw = ch = 1.0
    rx = ry = 0.0  # rotation origin resets x at row end

    for row in rows:
        if not isinstance(row, list):
            continue
        for item in row:
            if isinstance(item, str):
                keys[item] = KleKey(item, cx, cy, cw, ch)
                cx += cw
                cw = ch = 1.0
            elif isinstance(item, dict):
                if "rx" in item:
                    rx = item["rx"]
                    cx = rx
                if "ry" in item:
                    ry = item["ry"]
                    cy = ry
                if "x" in item:
                    cx += item["x"]
                if "y" in item:
                    cy += item["y"]
                if "w" in item:
                    cw = item["w"]
                if "h" in item:
                    ch = item["h"]
        cy += 1.0
        cx = rx
    return keys


# ---------------------------------------------------------------------------
# .vil keycode expression parser
# ---------------------------------------------------------------------------

_EXPR_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_|]*)(?:\((.*)\))?$")


def parse_expr(expr, tap_dances):
    """Parse a Vial keycode expression into a display spec dict."""
    if not isinstance(expr, str):
        return {"k": "absent"}
    expr = expr.strip()
    if expr == "-1":
        return {"k": "absent"}
    if expr == "KC_TRNS" or expr == "KC_TRANSPARENT":
        return {"k": "trns"}
    if expr == "KC_NO":
        return {"k": "none"}

    m = _EXPR_RE.match(expr)
    if not m:
        return {"k": "raw", "l": expr}
    name, arg = m.group(1), m.group(2)

    if name.startswith("LT") and name[2:].isdigit() and arg:
        return {"k": "layertap", "t": label_of(arg), "l": int(name[2:])}
    if name == "TD" and arg is not None:
        slots = tap_dances[int(arg)]
        return {
            "k": "td",
            "slots": [label_of(s) for s in slots[:4] if s != "KC_NO"],
            "ms": slots[4] if len(slots) > 4 else None,
        }
    if name == "TO" and arg is not None:
        return {"k": "to", "l": int(arg)}
    if name == "OSM" and arg is not None:
        mods = OSM_MODS.get(arg, [arg])
        return {"k": "osm", "m": mods if isinstance(mods, list) else [mods]}
    if name in MOD_NAMES and arg is not None:
        mods = MOD_NAMES[name]
        return {"k": "modtap", "t": label_of(arg),
                "m": mods if isinstance(mods, list) else [mods]}
    # plain keycode
    return {"k": "key", "l": KC_LABELS.get(name, name.replace("KC_", ""))}


def label_of(expr):
    """Display label for a (possibly compound) inner expression."""
    spec = parse_expr(expr, CURRENT_TAP_DANCES)
    if spec["k"] == "key":
        return spec["l"]
    if spec["k"] == "modtap":
        return spec["t"]
    if spec["k"] == "layertap":
        return spec["t"]
    if spec["k"] == "td" and spec["slots"]:
        return spec["slots"][0]
    if spec["k"] == "osm":
        return "+".join(spec["m"])
    if spec["k"] == "to":
        return f"TO{spec['l']}"
    return spec.get("l", "")


CURRENT_TAP_DANCES = []


def base_keycode(expr):
    """The physical keycode a layer-0 cell resolves to: the expression itself
    for plain keycodes, or the tap slot (index 0) for TD(n) home-row mods."""
    if not isinstance(expr, str):
        return None
    expr = expr.strip()
    m = _EXPR_RE.match(expr)
    if m and m.group(1) == "TD" and m.group(2) is not None:
        slots = CURRENT_TAP_DANCES[int(m.group(2))]
        return slots[0] if slots else None
    return expr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vil", required=True)
    ap.add_argument("--geometry", required=True)
    ap.add_argument("--output", required=True)
    args = ap.parse_args()

    vil = json.load(open(args.vil))
    geom = json.load(open(args.geometry))

    global CURRENT_TAP_DANCES
    CURRENT_TAP_DANCES = vil.get("tap_dance", [])

    # --- geometry: KLE "r,c" -> position
    kle_rows = geom["layouts"]["keymap"]
    positions = {}
    for label, key in parse_kle(kle_rows).items():
        r, c = (int(v) for v in label.split(","))
        positions[(r, c)] = {"x": key.x, "y": key.y, "w": key.w, "h": key.h}

    # --- keymap: .vil layout[layer][row][col], row 0-4 left, 5-9 right
    layout = vil["layout"]
    n_layers = len(layout)
    n_rows = len(layout[0])
    n_cols = len(layout[0][0])

    keys = []
    for r in range(n_rows):
        for c in range(n_cols):
            # a matrix position is absent only if EVERY layer marks it -1
            if all(layout[L][r][c] == -1 for L in range(n_layers)):
                continue  # no switch at this matrix position
            pos = positions.get((r, c))
            if pos is None:
                print(f"warning: no geometry for matrix {r},{c} "
                      f"(vil0={layout[0][r][c]!r})", file=sys.stderr)
                continue
            layers = [parse_expr(layout[L][r][c], CURRENT_TAP_DANCES)
                      for L in range(n_layers)]
            # Skip positions dead on every layer (KC_NO / -1 / TRNS): they can
            # never emit a keycode, so drawing them would show ghost keycaps
            # (e.g. the removed top row of the Silakka54).
            if all(s["k"] in ("none", "absent", "trns") for s in layers):
                continue
            key = {
                "id": f"{r},{c}", "row": r, "col": c,
                "x": pos["x"], "y": pos["y"], "w": pos["w"], "h": pos["h"],
                "layers": layers,
            }
            # home-row anchor markers: layer-0 KC_F / KC_J get tinted keycaps
            base = base_keycode(layout[0][r][c])
            if base == "KC_F":
                key["anchor"] = "f"
            elif base == "KC_J":
                key["anchor"] = "j"
            keys.append(key)

    # sanity: live keys must all have geometry; dead cells are skipped by design
    vil_cells = {(k["row"], k["col"]) for k in keys}
    geom_cells = set(positions.keys())
    if vil_cells - geom_cells:
        print(f"warning: keys without geometry {sorted(vil_cells - geom_cells)}",
              file=sys.stderr)

    out = {
        "name": "silakka54",
        "unit": "u",
        "src": {"vil": os.path.abspath(args.vil),
                "geom": os.path.abspath(args.geometry)},
        "layers": [{"id": i, "name": LAYER_NAMES.get(i, f"Layer {i}")}
                   for i in range(n_layers)],
        "keys": keys,
    }
    with open(args.output, "w") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print(f"wrote {args.output}: {len(keys)} keys, {n_layers} layers, "
          f"bounds x=[{min(k['x'] for k in keys):.2f},{max(k['x']+k['w'] for k in keys):.2f}] "
          f"y=[{min(k['y'] for k in keys):.2f},{max(k['y']+k['h'] for k in keys):.2f}]")


if __name__ == "__main__":
    main()
