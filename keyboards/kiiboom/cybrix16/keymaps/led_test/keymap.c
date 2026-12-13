/* Firmware de TEST : localiser la 17e LED et identifier les encodeurs.
 * N'envoie aucun MIDI.
 *
 * Hypothese : la 17e LED est une LED RGB a anode commune sur B6/B7/B8
 * (broche a 0 = couleur allumee). Le firmware d'origine met les trois a 0,
 * d'ou le blanc fixe.
 *
 * Rangee 2 : K5 = B6 seule allumee, K6 = B7 seule, K7 = B8 seule, K8 = tout eteint
 * Rangee 3 : K9 / K10 / K11 = inverse B12 / B13 / B14, K12 = retour a l'etat d'origine
 * Encodeurs : tourner l'encodeur QMK 0 / 1 / 2 allume en blanc la touche FX 1 / 2 / 3
 * Les touches testees s'allument en jaune.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include QMK_KEYBOARD_H

enum custom_keycodes { T_B6 = SAFE_RANGE, T_B7, T_B8, T_OFF, T_B12, T_B13, T_B14, T_RESET };

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT(
        KC_NO, KC_NO, KC_NO, KC_NO,
        T_B6,  T_B7,  T_B8,  T_OFF,
        T_B12, T_B13, T_B14, T_RESET,
        KC_NO, KC_NO, KC_NO, KC_NO,
        KC_NO, KC_NO, KC_NO, KC_NO
    ),
};
// clang-format on

static uint16_t last_key       = 0;
static int8_t   last_encoder   = -1;
static uint32_t encoder_time   = 0;

static void rgb_pins(bool b6_on, bool b7_on, bool b8_on) {
    gpio_write_pin(B6, !b6_on); /* 0 = allume (anode commune supposee) */
    gpio_write_pin(B7, !b7_on);
    gpio_write_pin(B8, !b8_on);
}

static void restore_original(void) {
    rgb_pins(true, true, true);
    gpio_write_pin_low(B12);
    gpio_write_pin_low(B13);
    gpio_write_pin_high(B14);
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (keycode < T_B6 || keycode > T_RESET) {
        return true;
    }
    if (!record->event.pressed) {
        return false;
    }
    last_key = keycode;
    switch (keycode) {
        case T_B6:
            rgb_pins(true, false, false);
            break;
        case T_B7:
            rgb_pins(false, true, false);
            break;
        case T_B8:
            rgb_pins(false, false, true);
            break;
        case T_OFF:
            rgb_pins(false, false, false);
            break;
        case T_B12:
            gpio_toggle_pin(B12);
            break;
        case T_B13:
            gpio_toggle_pin(B13);
            break;
        case T_B14:
            gpio_toggle_pin(B14);
            break;
        case T_RESET:
            restore_original();
            break;
    }
    return false;
}

bool encoder_update_user(uint8_t index, bool clockwise) {
    last_encoder = index;
    encoder_time = timer_read32();
    return false;
}

void keyboard_post_init_user(void) {
    rgb_matrix_enable_noeeprom();
    rgb_matrix_mode_noeeprom(RGB_MATRIX_SOLID_COLOR);
    rgb_matrix_sethsv_noeeprom(0, 0, 0);
}

static void key_color(uint8_t row, uint8_t col, uint8_t r, uint8_t g, uint8_t b) {
    uint8_t led = g_led_config.matrix_co[row][col];
    if (led != NO_LED) rgb_matrix_set_color(led, r, g, b);
}

bool rgb_matrix_indicators_user(void) {
    /* touches de test en bleu faible, la derniere pressee en jaune */
    const uint16_t codes[2][4] = {{T_B6, T_B7, T_B8, T_OFF}, {T_B12, T_B13, T_B14, T_RESET}};
    for (uint8_t r = 0; r < 2; r++) {
        for (uint8_t c = 0; c < 4; c++) {
            if (codes[r][c] == last_key) {
                key_color(1 + r, c, 120, 120, 0);
            } else {
                key_color(1 + r, c, 0, 0, 30);
            }
        }
    }
    if (last_encoder >= 0 && last_encoder < 3 && timer_elapsed32(encoder_time) < 400) {
        key_color(0, last_encoder, 120, 120, 120);
    }
    return false;
}
