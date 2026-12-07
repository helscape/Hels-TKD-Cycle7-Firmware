# Cycle7 Wired — Custom QMK + VIA Firmware

Custom QMK and VIA firmware for the TKD / Vertex Cycle7 wired PCB (`STM32F103`, single `WS2812B` indicator LED on `PB15`).

## Features

- **Reactive keystroke indicator:** LED remains off at idle, illuminates with the configured keystroke colour (white by default) while a key is held (`25` ms minimum pulse), and inserts a `35` ms dark blink gap on overlapping keystrokes so rapid typing blinks instead of staying solid.
- **Caps Lock colour freeze:** Holds the current VIA-configured underglow colour while Caps Lock is active and restores the previous reactive or lighting state on release.
- **VIA Lighting integration (`via` keymap):** Exposes `RGB_REAC` (`QK_KB_0`), restricts firmware and VIA effects to well-supported single-LED factory modes from `Cycle7.uf2` (`Solid Color`, `Breathing`, `Rainbow Mood`, `Rainbow Swirl`, `Christmas`, `RGB Test`, `Twinkle`), and integrates **Reactive Mode** directly into the **Underglow -> Effect** dropdown with conditional **Keystroke Brightness** and **Keystroke Color** controls inside **Underglow** (no separate Reactive Keystroke menu). Press `Fn + Del` (`RGB_REAC`), cycle with `RGB Mode +/-`, or pick **Reactive Mode** in VIA to switch modes.
- **Factory keymap defaults:** Top-left sends `Esc`, `Fn + Esc` sends `` ` ``, `Fn + 1..=` sends `F1..F12`, `Fn + Home` enters UF2 bootloader (`QK_BOOT`), and `Fn + Del` toggles `RGB_REAC`.

## Repository Layout

| Path | Description |
| :--- | :--- |
| `qmk/keyboards/vertex/cycle7/` | QMK keyboard overlay (`keyboard.json` with `RGB_REAC`, `keymaps/via/`, `keymaps/capsreactive/`) |
| `custom/Cycle7-custom.uf2` | Prebuilt QMK + VIA firmware image |
| `custom/Cycle7-custom.json` | VIA V3 definition (includes `qmk_rgblight` menus/keycodes and `RGB_REAC`) |
| `scripts/build.sh` | Syncs `qmk/` into a `qmk_firmware` tree, compiles, and updates `custom/Cycle7-custom.uf2` |
| `Cycle7.uf2`, `Cycle7.json` | Stock factory Vial firmware and definition (restore backup) |
| `Cycle7-Guide_of_firmware_flashing.pdf` | Official flashing instructions |

## Flashing

1. Keep the keyboard connected over USB and quickly double-click the yellow `RESET` button on the back of the PCB until the UF2 storage drive mounts.
2. Copy `custom/Cycle7-custom.uf2` onto the mounted drive (or `Cycle7.uf2` to restore stock Vial firmware).

## VIA Configuration

1. On Linux, ensure user permissions exist for `9a94:9f70` in `/etc/udev/rules.d/99-via.rules`:
   ```udev
   KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="9a94", ATTRS{idProduct}=="9f70", MODE="0660", GROUP="input", TAG+="uaccess"
   ```
2. Open [usevia.app](https://usevia.app) in a WebHID-capable browser, enable **Use V3 definitions** in the **Design** tab, and load `custom/Cycle7-custom.json`.

## Building from Source

Requires a working QMK environment (`qmk` CLI and `arm-none-eabi-gcc`) and a `qmk/qmk_firmware` checkout (`QMK_HOME`, defaults to `~/qmk_firmware`):

```bash
QMK_HOME=/path/to/qmk_firmware ./scripts/build.sh via
```
