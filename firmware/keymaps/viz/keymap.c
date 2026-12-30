// Copyright 2023 QMK
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Silakka54 "viz" keymap: stock Vial layout + raw-HID key-state reporter
// consumed by the split-keyboard HUD widget (see widget/ in this repo).
//
// Raw HID report (RAW_EPSIZE = 32 bytes):
//   [0..1]   magic 0xA5 0x5A
//   [2]      sequence counter (increments per report)
//   [3..4]   layer_state bitmask, little-endian
//   [5..12]  pressed-key bitmap: bit (row*MATRIX_COLS + col)
//   [13..31] reserved, zero

#include QMK_KEYBOARD_H
#include "quantum/raw_hid.h"
#include "protocol/usb_descriptor.h"
#include "via.h"

#define VIZ_MAGIC 0xA5

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {

    [0] = LAYOUT(
        KC_ESC,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,
         KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,
         KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_BSPC,
        KC_LCTL, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,
         KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,
         KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT,
                                            KC_LGUI, MO(1), KC_SPC,           KC_ENT,  KC_RCTL,  KC_RALT
    ),
    [1] = LAYOUT(
        KC_GRV,   KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,
          KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,
        KC_TRNS,  KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
          KC_PGUP, KC_PGDN, KC_HOME, KC_END,  KC_DEL,  KC_F12,
        KC_TRNS,  KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
          KC_LEFT, KC_DOWN, KC_UP,   KC_RGHT, KC_LBRC, KC_RBRC,
        KC_TRNS,  KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
          KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
                                            KC_TRNS, KC_TRNS, KC_TRNS,
 KC_TRNS,  KC_TRNS,  KC_TRNS
    )
};

// ---------------------------------------------------------------------------
// Key-state reporter
// ---------------------------------------------------------------------------

#define VIZ_BITMAP_BYTES 8  // 60 matrix positions -> 8 bytes (64 bits)

static uint8_t  viz_seq;
static uint8_t  viz_last_keys[VIZ_BITMAP_BYTES];
static uint16_t viz_last_layers = 0xFFFF;

static void viz_send_state(const uint8_t *keys, uint16_t layers) {
    uint8_t data[RAW_EPSIZE];
    memset(data, 0, sizeof(data));

    data[0] = VIZ_MAGIC;
    data[1] = 0x5A;
    data[2] = viz_seq++;
    data[3] = (uint8_t)(layers & 0xFF);
    data[4] = (uint8_t)(layers >> 8);
    memcpy(&data[5], keys, VIZ_BITMAP_BYTES);

    raw_hid_send(data, RAW_EPSIZE);
}

static void viz_build_keys(uint8_t *keys) {
    memset(keys, 0, VIZ_BITMAP_BYTES);
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        const matrix_row_t row = matrix_get_row(r);
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            if (row & ((matrix_row_t)1 << c)) {
                const uint8_t idx = (uint8_t)(r * MATRIX_COLS + c);
                keys[idx >> 3] |= (uint8_t)(1u << (idx & 7));
            }
        }
    }
}

void matrix_scan_user(void) {
    // Only the USB master has the merged matrix (both hands) and raw HID.
    if (!is_keyboard_master()) return;

    uint8_t keys[VIZ_BITMAP_BYTES];
    viz_build_keys(keys);

    // layer_state = momentary layers only; the base/default layer lives in
    // default_layer_state. QMK resolves keys with layer_state | default_layer_state,
    // so the HUD must see the union (e.g. TO()/layer-lock keys move the default).
    const uint16_t layers = (uint16_t)(layer_state | default_layer_state);
    if (layers != viz_last_layers || memcmp(keys, viz_last_keys, sizeof(keys)) != 0) {
        viz_last_layers = layers;
        memcpy(viz_last_keys, keys, sizeof(keys));
        viz_send_state(keys, layers);
    }
}

// Host poll: the widget writes {0xA5,0x5A} on (re)connect to request the
// current state immediately, instead of waiting for the next key change.
// VIA owns raw_hid_receive(), so we hook its keyboard-level weak callback;
// unhandled command ids are echoed back with id_unhandled (0xFF) which the
// widget ignores (its magic check requires 0xA5 0x5A at offset 0).
void raw_hid_receive_kb(uint8_t *data, uint8_t length) {
    if (length >= 2 && data[0] == VIZ_MAGIC && data[1] == 0x5A &&
        is_keyboard_master()) {
        uint8_t keys[VIZ_BITMAP_BYTES];
        viz_build_keys(keys);
        viz_send_state(keys, (uint16_t)(layer_state | default_layer_state));
    }
    data[0] = id_unhandled;
}
