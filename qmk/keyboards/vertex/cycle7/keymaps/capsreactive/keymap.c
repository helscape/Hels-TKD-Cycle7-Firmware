#include QMK_KEYBOARD_H

#define REACTIVE_TIMEOUT_MS 180

typedef struct {
    bool     active;
    uint8_t  mode;
    uint8_t  hue;
    uint8_t  sat;
    uint8_t  val;
    uint32_t timer;
} rgb_snapshot_t;

static rgb_snapshot_t caps_snap     = {0};
static rgb_snapshot_t reactive_snap = {0};
static bool           caps_was_on   = false;

static void snapshot_current(rgb_snapshot_t *snap) {
    snap->mode  = rgblight_get_mode();
    snap->hue   = rgblight_get_hue();
    snap->sat   = rgblight_get_sat();
    snap->val   = rgblight_get_val();
    snap->timer = 0;
}

static void restore_snapshot(const rgb_snapshot_t *snap) {
    rgblight_sethsv_noeeprom(snap->hue, snap->sat, snap->val);
    rgblight_mode_noeeprom(snap->mode);
}

static void freeze_on_current_colour(void) {
    rgblight_mode_noeeprom(RGBLIGHT_MODE_STATIC_LIGHT);
    rgblight_sethsv_noeeprom(caps_snap.hue, caps_snap.sat, caps_snap.val);
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed && !caps_snap.active && rgblight_is_enabled()) {
        if (!reactive_snap.active) {
            snapshot_current(&reactive_snap);
        }
        reactive_snap.active = true;
        reactive_snap.timer  = timer_read32();
        rgblight_mode_noeeprom(RGBLIGHT_MODE_STATIC_LIGHT);
        rgblight_sethsv_noeeprom(0, 0, 255);
    }
    return true;
}

void housekeeping_task_user(void) {
    bool caps_on = host_keyboard_led_state().caps_lock;

    if (caps_on != caps_was_on) {
        caps_was_on = caps_on;
        if (caps_on) {
            /* Do not snapshot an active white reactive flash as the Caps Lock colour. */
            if (reactive_snap.active) {
                restore_snapshot(&reactive_snap);
                reactive_snap.active = false;
            }
            if (!caps_snap.active) {
                snapshot_current(&caps_snap);
                caps_snap.active = true;
            }
            freeze_on_current_colour();
        } else if (caps_snap.active) {
            restore_snapshot(&caps_snap);
            caps_snap.active = false;
        }
    }

    if (reactive_snap.active && !caps_snap.active && timer_elapsed32(reactive_snap.timer) >= REACTIVE_TIMEOUT_MS) {
        restore_snapshot(&reactive_snap);
        reactive_snap.active = false;
    }
}

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {

    [0] = LAYOUT_all(
        KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_1,    KC_INS,  KC_HOME, KC_PGUP,
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_BSLS, KC_DEL,  KC_END,  KC_PGDN,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_NUHS, KC_ENT,
        KC_LSFT, KC_NUBS, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_LSFT, KC_SLSH, KC_UP,
        KC_LCTL, KC_LGUI, KC_LALT, KC_SPC,  KC_LALT, KC_LGUI, KC_MENU, KC_LCTL, KC_LEFT, KC_DOWN, KC_RGHT
    )
};
