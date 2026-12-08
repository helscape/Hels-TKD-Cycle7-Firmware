# Cycle7 Wired — Custom QMK + VIA Firmware

Custom QMK + VIA firmware for the TKD / Vertex Cycle7 wired PCB (`STM32F103`, single `WS2812B` indicator LED on `PB15`). It keeps the factory keymap behaviour while adding reactive keystroke lighting, a configurable Caps Lock LED, and a VIA definition that matches the PCB's single LED.

## Features

- **Reactive keystroke indicator:** LED stays off at idle, lights with the configured keystroke colour (white by default) while a key is held (`25` ms minimum pulse), and inserts a `35` ms dark gap on overlapping keystrokes so fast typing blinks instead of staying solid.
- **Caps Lock LED (`Lighting -> Capslock LED`):** three modes, persisted across reboots:
  - **Sync with Solid Color** — Caps Lock uses the current underglow colour (factory behaviour).
  - **Custom Color** — independent hue/saturation picker; Caps Lock can be red while Solid Color is white.
  - **Snap Current Effect** — Caps Lock freezes the LED on the colour the active effect is showing at that moment; releasing Caps Lock resumes the effect.
- **VIA Lighting integration (`via` keymap):** exposes `RGB_REAC` (`QK_KB_0`), restricts effects to the single-LED factory modes (`Solid Color`, `Breathing 1–4`, `Rainbow Mood 1–3`, `Rainbow Swirl 1–6`, `Christmas`, `RGB Test`, `Twinkle 1–6`), and integrates **Reactive Mode** into the **Underglow -> Effect** dropdown. Press `Fn + Del` (`RGB_REAC`), cycle with `RGB Mode +/-`, or pick **Reactive Mode** in VIA.
- **Colour picker hygiene:** the `Color` control is only shown for effects that honour hue and saturation (`Solid Color`, `Breathing`, `Twinkle 1–3`). Hue-cycling effects (Rainbow Mood/Swirl, Christmas, Twinkle 4–6) hide it. Selecting one of those effects while the stored colour is white/near-white (`sat < 32`) automatically raises saturation to 255 and restores the original colour when you switch back.
- **VIA Test Matrix:** `VIA_INSECURE = yes` is enabled so QMK reports real matrix rows instead of all zeros. This exposes the physical matrix to the host — see [Notes](#notes).
- **WS2812 SPI stability:** `WS2812_SPI_SYNC` + `WS2812_SPI_DIVISOR 8` (4.5 MHz on the 36 MHz STM32F103 APB1 bus) prevent DMA lockups during rapid reactive updates.
- **Factory keymap defaults:** top-left sends `Esc`, `Fn + Esc` sends `` ` ``, `Fn + 1..=` sends `F1..F12`, `Fn + Home` enters UF2 bootloader (`QK_BOOT`), `Fn + Del` toggles `RGB_REAC`.

## VIA menus

Load `custom/Cycle7-custom.json` to get these menus:

### Lighting -> Underglow

| Control | Shown when | Notes |
| :--- | :--- | :--- |
| Brightness | Effect is not `Reactive Mode` | `id_qmk_rgblight_brightness` |
| Keystroke Brightness | Effect is `Reactive Mode` | `id_reactive_brightness` |
| Effect | always | Includes `Reactive Mode` as value `255` |
| Effect Speed | Effect is not `All Off`, `Solid Color`, `Reactive Mode` | `id_qmk_rgblight_effect_speed` |
| Color | Effect is `Solid Color`, `Breathing 1–4`, or `Twinkle 1–3` | Hue + saturation only |
| Keystroke Color | Effect is `Reactive Mode` | `id_reactive_color` |

### Lighting -> Capslock LED

| Control | Shown when | Notes |
| :--- | :--- | :--- |
| Color Mode | always | `Sync with Solid Color` / `Custom Color` / `Snap Current Effect` |
| Caps Lock Color | Color Mode is `Custom Color` | Hue + saturation for Caps Lock |

Caps Lock settings are stored in the last three bytes of logical EEPROM (`1021–1023`). The dynamic keymap stays at its original address (`46`); VIA macro capacity is reduced by 3 bytes to make room.

## Repository Layout

| Path | Description |
| :--- | :--- |
| `qmk/keyboards/vertex/cycle7/` | QMK keyboard overlay (`keyboard.json` with `RGB_REAC`, `keymaps/via/`, `keymaps/capsreactive/`) |
| `custom/Cycle7-custom.uf2` | Prebuilt QMK + VIA firmware image |
| `custom/Cycle7-custom.json` | VIA V3 definition (menus, keycodes, `RGB_REAC`) |
| `scripts/build.sh` | Syncs `qmk/` into a `qmk_firmware` tree, compiles, and updates `custom/Cycle7-custom.uf2` |
| `Cycle7.uf2`, `Cycle7.json` | Stock factory Vial firmware and definition (restore backup) |
| `Cycle7-Guide_of_firmware_flashing.pdf` | Official flashing instructions |

## Flashing

1. Keep the keyboard connected over USB and quickly double-click the yellow `RESET` button on the back of the PCB until the UF2 storage drive mounts.
2. Copy `custom/Cycle7-custom.uf2` onto the mounted drive (or `Cycle7.uf2` to restore stock Vial firmware).

The firmware signature was bumped to `0xC7010004`, so the **first boot after flashing resets VIA EEPROM** and restores the factory keymap. Re-apply any custom keymap/layout in VIA after that boot. Later flashes keep their keymap as long as the signature is unchanged.

## VIA Configuration

1. On Linux, ensure user permissions exist for `9a94:9f70` in `/etc/udev/rules.d/99-via.rules`:
   ```udev
   KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="9a94", ATTRS{idProduct}=="9f70", MODE="0660", GROUP="input", TAG+="uaccess"
   ```
2. Open [usevia.app](https://usevia.app) in a WebHID-capable browser, enable **Use V3 definitions** in the **Design** tab, and load `custom/Cycle7-custom.json`.
3. Reload the JSON whenever the definition changes (for example after adding the `Capslock LED` menu) — VIA caches definitions in the browser.

## Building from Source

Requires a working QMK environment (`qmk` CLI and `arm-none-eabi-gcc`) and a `qmk/qmk_firmware` checkout (`QMK_HOME`, defaults to `~/qmk_firmware`). The firmware is built from QMK commit `261e936c` (`VIA_PROTOCOL_VERSION 0x000D`).

```bash
QMK_HOME=/path/to/qmk_firmware ./scripts/build.sh via
```

## Notes

- **Security:** `VIA_INSECURE` makes the firmware answer `SWITCH_MATRIX_STATE` with real physical matrix rows. Any process with access to the raw HID interface can reconstruct typing. The stock Vial firmware already ships unlocked, so this matches factory behaviour; remove `VIA_INSECURE` from `keymaps/via/rules.mk` if you need Test Matrix disabled.
- **Keymap corruption:** do not increase `VIA_EEPROM_CUSTOM_CONFIG_SIZE`. `DYNAMIC_KEYMAP_EEPROM_ADDR` is derived from `VIA_EEPROM_CONFIG_END`, so changing it shifts the stored keymap. Keyboard-specific settings belong in the reserved EEPROM tail instead.
- **White effects:** VIA's colour picker can produce a tiny non-zero saturation for "white". Values below 32 are treated as white and temporarily raised to full saturation for hue-cycling effects.
- **Stock firmware:** copy `Cycle7.uf2` back to the UF2 drive to restore the factory Vial firmware.
