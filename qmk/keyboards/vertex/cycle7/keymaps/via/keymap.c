#include QMK_KEYBOARD_H
#include "raw_hid.h"
#include "eeprom.h"

#define REACTIVE_MIN_ON_MS 25
#define REACTIVE_BLINK_GAP_MS 35
#define CYCLE7_KEYMAP_SIG 0xC7010004UL
#define REACTIVE_CFG_MAGIC 0xA5
#define REACTIVE_EFFECT_VALUE 255
/* VIA's colour picker can produce a small non-zero sat for "white". */
#define WHITE_SAT_THRESHOLD 32

enum {
    id_reactive_enable     = 1,
    id_reactive_color      = 2,
    id_reactive_brightness = 3,
    id_caps_mode           = 4,
    id_caps_color          = 5,
};

enum {
    CAPS_MODE_SYNC   = 0,
    CAPS_MODE_CUSTOM = 1,
    CAPS_MODE_SNAP   = 2,
};

typedef struct {
    uint8_t magic;
    uint8_t enable;
    uint8_t hue;
    uint8_t sat;
    uint8_t val;
} reactive_cfg_t;

typedef struct {
    bool    enable;
    uint8_t mode;
    uint8_t hue;
    uint8_t sat;
    uint8_t val;
} rgb_cfg_snapshot_t;

static reactive_cfg_t reactive_cfg = {
    .magic  = REACTIVE_CFG_MAGIC,
    .enable = 1,
    .hue    = 0,
    .sat    = 0,
    .val    = 255,
};

/* Caps Lock settings are stored in the last three logical EEPROM bytes,
 * outside VIA's regions, so the dynamic keymap address stays unchanged. */
static uint8_t caps_mode = CAPS_MODE_SYNC;
static uint8_t caps_hue  = 0;
static uint8_t caps_sat  = 255;

static void save_caps_config(void) {
    void *addr = (void *)(uintptr_t)CAPS_CFG_EEPROM_ADDR;
    eeprom_update_byte(addr + 0, caps_mode);
    eeprom_update_byte(addr + 1, caps_hue);
    eeprom_update_byte(addr + 2, caps_sat);
}

static void load_caps_config(void) {
    void *addr = (void *)(uintptr_t)CAPS_CFG_EEPROM_ADDR;
    caps_mode = eeprom_read_byte(addr + 0);
    caps_hue  = eeprom_read_byte(addr + 1);
    caps_sat  = eeprom_read_byte(addr + 2);
    if (caps_mode > CAPS_MODE_SNAP) {
        /* Erased/uninitialised EEPROM. */
        caps_mode = CAPS_MODE_SYNC;
        caps_hue  = 0;
        caps_sat  = 255;
        save_caps_config();
    }
}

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
static bool               restore_white_sat      = false;
static uint8_t            restore_white_hue      = 0;
static uint8_t            restore_white_sat_val  = 0;

static void save_reactive_config(void) {
    reactive_cfg.magic  = REACTIVE_CFG_MAGIC;
    reactive_cfg.enable = reactive_on ? 1 : 0;
    via_update_custom_config(&reactive_cfg, 0, sizeof(reactive_cfg));
}

static void load_reactive_config(void) {
    reactive_cfg_t stored;
    via_read_custom_config(&stored, 0, sizeof(stored));
    if (stored.magic != REACTIVE_CFG_MAGIC) {
        reactive_cfg = (reactive_cfg_t){
            .magic  = REACTIVE_CFG_MAGIC,
            .enable = 1,
            .hue    = 0,
            .sat    = 0,
            .val    = 255,
        };
        reactive_on = true;
        save_reactive_config();
        return;
    }
    reactive_cfg = stored;
    reactive_on  = (reactive_cfg.enable != 0);
}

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
    overlay_refresh_needed = false;
    rgblight_timer_disable();
    rgblight_setrgb(0, 0, 0);
}

static void apply_reactive_flash(void) {
    overlay_refresh_needed = false;
    rgblight_timer_disable();
    rgblight_sethsv_at(reactive_cfg.hue, reactive_cfg.sat, reactive_cfg.val, 0);
}

static bool maybe_finish_reactive_flash(void) {
    if (!reactive_flash || !reactive_on || caps_active) {
        return false;
    }
    if (blink_gap_active) {
        if (!any_key_held()) {
            reactive_flash   = false;
            blink_gap_active = false;
            capture_cfg(&last_cfg);
            apply_led_off();
            return true;
        } else if (timer_elapsed32(reactive_timer) >= REACTIVE_BLINK_GAP_MS) {
            blink_gap_active = false;
            reactive_timer   = timer_read32();
            capture_cfg(&last_cfg);
            apply_reactive_flash();
            return true;
        }
        return false;
    }
    if (!any_key_held() && timer_elapsed32(reactive_timer) >= REACTIVE_MIN_ON_MS) {
        reactive_flash = false;
        capture_cfg(&last_cfg);
        apply_led_off();
        return true;
    }
    return false;
}

static void apply_caps_color(void) {
    overlay_refresh_needed = false;
    /* Stopping the timer leaves the LED at the colour the effect last drew. */
    rgblight_timer_disable();
    if (caps_mode == CAPS_MODE_CUSTOM) {
        rgblight_sethsv_at(caps_hue, caps_sat, rgblight_get_val(), 0);
    } else if (caps_mode != CAPS_MODE_SNAP) {
        rgblight_sethsv_at(rgblight_get_hue(), rgblight_get_sat(), rgblight_get_val(), 0);
    }
}

static void restore_normal_lighting(void) {
    overlay_refresh_needed = false;
    if (rgblight_is_enabled()) {
        rgblight_mode_noeeprom(rgblight_get_mode());
    } else {
        rgblight_timer_disable();
        rgblight_set();
    }
}

static void apply_current_overlay(void);

static void set_reactive_mode(bool enable) {
    reactive_on      = enable;
    reactive_flash   = false;
    blink_gap_active = false;
    save_reactive_config();
    if (enable && !rgblight_is_enabled()) {
        rgblight_enable();
    }
    if (!caps_active) {
        apply_current_overlay();
    }
}

static uint8_t mode_for_rgb_keycode(uint16_t keycode) {
    switch (keycode) {
        case RGB_MODE_PLAIN:
            return RGBLIGHT_MODE_STATIC_LIGHT;
        case RGB_MODE_BREATHE:
            return RGBLIGHT_MODE_BREATHING;
        case RGB_MODE_RAINBOW:
            return RGBLIGHT_MODE_RAINBOW_MOOD;
        case RGB_MODE_SWIRL:
            return RGBLIGHT_MODE_RAINBOW_SWIRL;
        case RGB_MODE_XMAS:
            return RGBLIGHT_MODE_CHRISTMAS;
        case RGB_MODE_RGBTEST:
            return RGBLIGHT_MODE_RGB_TEST;
        case RGB_MODE_TWINKLE:
            return RGBLIGHT_MODE_TWINKLE;
        default:
            return 0;
    }
}

/*
 * Rainbow Mood/Swirl and Christmas drive their own hue, and Twinkle 4-6 pick a
 * random hue. They all still read the configured saturation, so a white Solid
 * Color (sat near zero) leaves them stuck on white until another colour is
 * selected.
 */
static bool effect_cycles_hue(uint8_t mode) {
    if (mode >= RGBLIGHT_MODE_RAINBOW_MOOD && mode <= RGBLIGHT_MODE_CHRISTMAS) {
        return true;
    }
    return mode >= RGBLIGHT_MODE_TWINKLE + 3 && mode <= RGBLIGHT_MODE_TWINKLE_end;
}

/* Give hue-cycling effects a usable saturation when the stored colour is white
 * or near-white, then put the original colour back when a static effect is
 * selected again. Runs in housekeeping, so it also covers keycode changes. */
static bool ensure_color_effect_saturation(void) {
    if (!rgblight_is_enabled()) {
        return false;
    }
    uint8_t mode = rgblight_get_mode();

    if (effect_cycles_hue(mode)) {
        if (rgblight_get_sat() < WHITE_SAT_THRESHOLD) {
            restore_white_sat     = true;
            restore_white_hue     = rgblight_get_hue();
            restore_white_sat_val = rgblight_get_sat();
            rgblight_sethsv_noeeprom(restore_white_hue, 255, rgblight_get_val());
            return true;
        }
        if (restore_white_sat && (rgblight_get_sat() != 255 || rgblight_get_hue() != restore_white_hue)) {
            /* The user adjusted the colour while the effect was running. */
            restore_white_sat = false;
        }
        return false;
    }

    if (restore_white_sat) {
        restore_white_sat = false;
        rgblight_sethsv_noeeprom(rgblight_get_hue(), restore_white_sat_val, rgblight_get_val());
        return true;
    }
    return false;
}

static void apply_current_overlay(void) {
    if (caps_active) {
        apply_caps_color();
    } else if (reactive_on) {
        if (reactive_flash && !blink_gap_active) {
            apply_reactive_flash();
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
    if (length < 4 || data[1] != id_qmk_rgblight_channel || data[2] != id_qmk_rgblight_effect) {
        return false;
    }

    if (data[0] == id_custom_set_value) {
        if (data[3] == REACTIVE_EFFECT_VALUE) {
            /* Reactive Mode is an Effect dropdown choice, not a separate VIA menu. */
            if (!reactive_on || !rgblight_is_enabled()) {
                set_reactive_mode(true);
            }
            raw_hid_send(data, length);
            return true;
        }
        if (reactive_on) {
            /* Yield the reactive dark override when a factory effect is chosen. */
            reactive_on      = false;
            reactive_flash   = false;
            blink_gap_active = false;
            save_reactive_config();
        }
        overlay_refresh_needed = true;
        return false;
    }

    if (data[0] == id_custom_get_value && reactive_on && rgblight_is_enabled()) {
        /* Keep the Effect dropdown in sync with Fn + Del toggles. */
        data[3] = REACTIVE_EFFECT_VALUE;
        raw_hid_send(data, length);
        return true;
    }

    return false;
}

void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    if (length < 3 || data[1] != id_custom_channel) {
        data[0] = id_unhandled;
        return;
    }

    switch (data[0]) {
        case id_custom_set_value: {
            switch (data[2]) {
                case id_reactive_enable:
                    if (length >= 4) {
                        reactive_on      = (data[3] != 0);
                        reactive_flash   = false;
                        blink_gap_active = false;
                        if (!caps_active) {
                            apply_current_overlay();
                        }
                    }
                    break;
                case id_reactive_color:
                    if (length >= 5) {
                        reactive_cfg.hue = data[3];
                        reactive_cfg.sat = data[4];
                        if (reactive_flash && reactive_on && !caps_active && !blink_gap_active) {
                            apply_reactive_flash();
                        }
                    }
                    break;
                case id_reactive_brightness:
                    if (length >= 4) {
                        reactive_cfg.val = data[3];
                        if (reactive_flash && reactive_on && !caps_active && !blink_gap_active) {
                            apply_reactive_flash();
                        }
                    }
                    break;
                case id_caps_mode:
                    if (length >= 4) {
                        caps_mode = data[3];
                        save_caps_config();
                        if (caps_active) {
                            apply_current_overlay();
                        }
                    }
                    break;
                case id_caps_color:
                    if (length >= 5) {
                        caps_hue = data[3];
                        caps_sat = data[4];
                        save_caps_config();
                        if (caps_active && caps_mode == CAPS_MODE_CUSTOM) {
                            apply_current_overlay();
                        }
                    }
                    break;
                default:
                    data[0] = id_unhandled;
                    break;
            }
            break;
        }
        case id_custom_get_value: {
            switch (data[2]) {
                case id_reactive_enable:
                    if (length >= 4) {
                        data[3] = reactive_on ? 1 : 0;
                    }
                    break;
                case id_reactive_color:
                    if (length >= 5) {
                        data[3] = reactive_cfg.hue;
                        data[4] = reactive_cfg.sat;
                    }
                    break;
                case id_reactive_brightness:
                    if (length >= 4) {
                        data[3] = reactive_cfg.val;
                    }
                    break;
                case id_caps_mode:
                    if (length >= 4) {
                        data[3] = caps_mode;
                    }
                    break;
                case id_caps_color:
                    if (length >= 5) {
                        data[3] = caps_hue;
                        data[4] = caps_sat;
                    }
                    break;
                default:
                    data[0] = id_unhandled;
                    break;
            }
            break;
        }
        case id_custom_save: {
            save_reactive_config();
            break;
        }
        default: {
            data[0] = id_unhandled;
            break;
        }
    }
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    init_overlay_if_needed();

    if (!record->event.pressed) {
        update_held_mask(record, false);
    }

    if (keycode == RGB_REAC) {
        if (record->event.pressed) {
            set_reactive_mode(!reactive_on);
        }
        return false;
    }

    if (keycode == QK_UNDERGLOW_MODE_NEXT || keycode == QK_UNDERGLOW_MODE_PREVIOUS) {
        if (record->event.pressed) {
            bool forward = (keycode == QK_UNDERGLOW_MODE_NEXT) != ((get_mods() & MOD_MASK_SHIFT) != 0);
            if (reactive_on) {
                reactive_on      = false;
                reactive_flash   = false;
                blink_gap_active = false;
                save_reactive_config();
                if (!rgblight_is_enabled()) {
                    rgblight_enable();
                }
                rgblight_mode(forward ? RGBLIGHT_MODE_STATIC_LIGHT : RGBLIGHT_MODES);
                overlay_refresh_needed = true;
                if (!caps_active) {
                    apply_current_overlay();
                }
                return false;
            }
            if (rgblight_is_enabled() && (forward ? rgblight_get_mode() >= RGBLIGHT_MODES : rgblight_get_mode() <= RGBLIGHT_MODE_STATIC_LIGHT)) {
                set_reactive_mode(true);
                return false;
            }
            overlay_refresh_needed = true;
        } else {
            maybe_finish_reactive_flash();
        }
        return true;
    }

    uint8_t direct_mode = mode_for_rgb_keycode(keycode);
    if (direct_mode != 0) {
        if (record->event.pressed) {
            reactive_on      = false;
            reactive_flash   = false;
            blink_gap_active = false;
            save_reactive_config();
            if (!rgblight_is_enabled()) {
                rgblight_enable();
            }
            rgblight_mode(direct_mode);
            overlay_refresh_needed = true;
            if (!caps_active) {
                apply_current_overlay();
            }
        } else {
            maybe_finish_reactive_flash();
        }
        return false;
    }

    if (IS_UNDERGLOW_KEYCODE(keycode)) {
        if (record->event.pressed) {
            reactive_flash         = false;
            blink_gap_active       = false;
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
                apply_reactive_flash();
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

    if (ensure_color_effect_saturation()) {
        capture_cfg(&last_cfg);
    }

    bool did_overlay_update = false;
    bool caps_on            = host_keyboard_led_state().caps_lock;
    if (caps_on != caps_was_on) {
        caps_was_on      = caps_on;
        caps_active      = caps_on;
        blink_gap_active = false;
        reactive_flash   = (!caps_on && reactive_on && any_key_held() && rgblight_is_enabled());
        if (reactive_flash) {
            reactive_timer = timer_read32();
        }
        overlay_refresh_needed = false;
        capture_cfg(&last_cfg);
        apply_current_overlay();
        did_overlay_update = true;
    }

    if (!did_overlay_update) {
        did_overlay_update = maybe_finish_reactive_flash();
    }

    if (!did_overlay_update && (overlay_refresh_needed || cfg_changed(&last_cfg))) {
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
    load_reactive_config();
    load_caps_config();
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
