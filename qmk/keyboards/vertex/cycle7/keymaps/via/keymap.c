#include QMK_KEYBOARD_H

#define REACTIVE_MIN_ON_MS 25
#define REACTIVE_BLINK_GAP_MS 35
#define CYCLE7_KEYMAP_SIG 0xC7010001UL

typedef struct {
    bool    enable;
    uint8_t mode;
    uint8_t hue;
    uint8_t sat;
    uint8_t val;
} rgb_cfg_snapshot_t;

static rgb_cfg_snapshot_t last_cfg               = {0};
static bool               initialized            = false;
static bool               caps_was_on            = false;
static bool               caps_active            = false;
static bool               reactive_on            = true;
static bool               reactive_flash         = false;
static bool               blink_gap_active       = false;
static bool               overlay_refresh_needed = false;
static uint32_t           reactive_timer         = 0;
static uint16_t           held_mask[MATRIX_ROWS] = {0};

static bool any_key_held(void) {
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        if (held_mask[r] != 0) {
            return true;
        }
    }
    return false;
}

static bool any_switch_closed(void) {
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        if (matrix_get_row(r) != 0) {
            return true;
        }
    }
    return false;
}

static void clear_held_mask(void) {
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        held_mask[r] = 0;
    }
}

static void update_held_mask(keyrecord_t *record, bool pressed) {
    uint8_t r = record->event.key.row;
    uint8_t c = record->event.key.col;
    if (r >= MATRIX_ROWS || c >= MATRIX_COLS || c >= 16) {
        return;
    }
    if (pressed) {
        held_mask[r] |= (uint16_t)(1U << c);
    } else {
        held_mask[r] &= (uint16_t)~(1U << c);
    }
}

static void capture_cfg(rgb_cfg_snapshot_t *cfg) {
    cfg->enable = rgblight_is_enabled();
    cfg->mode   = rgblight_get_mode();
    cfg->hue    = rgblight_get_hue();
    cfg->sat    = rgblight_get_sat();
    cfg->val    = rgblight_get_val();
}

static bool cfg_changed(const rgb_cfg_snapshot_t *prev) {
    return prev->enable != rgblight_is_enabled() ||
           prev->mode   != rgblight_get_mode()   ||
           prev->hue    != rgblight_get_hue()    ||
           prev->sat    != rgblight_get_sat()    ||
           prev->val    != rgblight_get_val();
}

static void apply_led_off(void) {
    rgblight_timer_disable();
    rgblight_setrgb(0, 0, 0);
}

static void apply_flash_white(void) {
    rgblight_timer_disable();
    rgblight_sethsv_at(0, 0, 255, 0);
}

static void maybe_finish_reactive_flash(void) {
    if (!reactive_flash || !reactive_on || caps_active) {
        return;
    }
    if (blink_gap_active) {
        if (!any_key_held()) {
            reactive_flash         = false;
            blink_gap_active       = false;
            overlay_refresh_needed = false;
            capture_cfg(&last_cfg);
            apply_led_off();
        } else if (timer_elapsed32(reactive_timer) >= REACTIVE_BLINK_GAP_MS) {
            blink_gap_active       = false;
            reactive_timer         = timer_read32();
            overlay_refresh_needed = false;
            capture_cfg(&last_cfg);
            apply_flash_white();
        }
        return;
    }
    if (!any_key_held() && timer_elapsed32(reactive_timer) >= REACTIVE_MIN_ON_MS) {
        reactive_flash         = false;
        overlay_refresh_needed = false;
        capture_cfg(&last_cfg);
        apply_led_off();
    }
}

static void apply_caps_color(void) {
    rgblight_timer_disable();
    rgblight_sethsv_at(rgblight_get_hue(), rgblight_get_sat(), rgblight_get_val(), 0);
}

static void restore_normal_lighting(void) {
    if (rgblight_is_enabled()) {
        rgblight_mode_noeeprom(rgblight_get_mode());
    } else {
        rgblight_timer_disable();
        rgblight_set();
    }
}

static void apply_current_overlay(void) {
    if (caps_active) {
        apply_caps_color();
    } else if (reactive_on) {
        if (reactive_flash && !blink_gap_active) {
            apply_flash_white();
        } else {
            apply_led_off();
        }
    } else {
        restore_normal_lighting();
    }
}

static void init_overlay_if_needed(void) {
    if (initialized) {
        return;
    }
    initialized = true;
    caps_was_on = host_keyboard_led_state().caps_lock;
    caps_active = caps_was_on;
    capture_cfg(&last_cfg);
    apply_current_overlay();
}

bool via_command_kb(uint8_t *data, uint8_t length) {
    if (length >= 2 && data[0] == id_custom_set_value && data[1] == id_qmk_rgblight_channel) {
        if (length >= 4 && data[2] == id_qmk_rgblight_effect && data[3] > 1) {
            /* Yield reactive dark override when the user selects a VIA animation. */
            reactive_on      = false;
            reactive_flash   = false;
            blink_gap_active = false;
        }
        overlay_refresh_needed = true;
    }
    return false;
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    init_overlay_if_needed();

    if (!record->event.pressed) {
        update_held_mask(record, false);
    }

    if (keycode == RGB_REAC) {
        if (record->event.pressed) {
            reactive_on      = !reactive_on;
            reactive_flash   = false;
            blink_gap_active = false;
            if (!caps_active) {
                apply_current_overlay();
            }
        }
        return false;
    }

    if (IS_UNDERGLOW_KEYCODE(keycode)) {
        if (record->event.pressed) {
            overlay_refresh_needed = true;
        } else {
            maybe_finish_reactive_flash();
        }
        return true;
    }

    if (keycode == KC_CAPS) {
        if (!record->event.pressed) {
            maybe_finish_reactive_flash();
        }
        return true;
    }

    if (record->event.pressed) {
        update_held_mask(record, true);
        if (reactive_on && !caps_active && rgblight_is_enabled()) {
            if (!reactive_flash) {
                reactive_flash   = true;
                blink_gap_active = false;
                reactive_timer   = timer_read32();
                apply_flash_white();
            } else if (!blink_gap_active) {
                /* Force a dark gap across overlapping keypresses so rapid typing still blinks. */
                blink_gap_active = true;
                reactive_timer   = timer_read32();
                apply_led_off();
            }
        }
    } else {
        maybe_finish_reactive_flash();
    }
    return true;
}

void housekeeping_task_user(void) {
    init_overlay_if_needed();

    if (!any_switch_closed()) {
        clear_held_mask();
    }

    if (caps_active || reactive_on) {
        rgblight_timer_disable();
    }

    bool caps_on = host_keyboard_led_state().caps_lock;
    if (caps_on != caps_was_on) {
        caps_was_on            = caps_on;
        caps_active            = caps_on;
        blink_gap_active       = false;
        reactive_flash         = (!caps_on && reactive_on && any_key_held() && rgblight_is_enabled());
        if (reactive_flash) {
            reactive_timer = timer_read32();
        }
        overlay_refresh_needed = false;
        capture_cfg(&last_cfg);
        apply_current_overlay();
    }

    maybe_finish_reactive_flash();

    if (overlay_refresh_needed || cfg_changed(&last_cfg)) {
        overlay_refresh_needed = false;
        capture_cfg(&last_cfg);
        if (caps_active || reactive_on) {
            apply_current_overlay();
        }
    }
}

void keyboard_post_init_user(void) {
    if (eeconfig_read_user() != CYCLE7_KEYMAP_SIG) {
        eeconfig_init_via();
        eeconfig_update_user(CYCLE7_KEYMAP_SIG);
    }
}

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {

    [0] = LAYOUT_all(
        KC_ESC,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_BSPC, KC_INS,  KC_HOME, KC_PGUP,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_DEL,  KC_END,  KC_PGDN,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_BSLS, KC_ENT,
        KC_LSFT, KC_BSLS, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_RSFT, KC_SLSH, KC_UP,
        KC_LCTL, KC_LGUI, KC_LALT, KC_SPC,  KC_RALT, KC_RGUI, MO(1),   KC_RCTL, KC_LEFT, KC_DOWN, KC_RGHT
    ),

    [1] = LAYOUT_all(
        KC_GRV,  KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  KC_TRNS, KC_TRNS, KC_TRNS, QK_BOOT, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, RGB_REAC,KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS,
        KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS, KC_TRNS
    )
};
