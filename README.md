# Hel's TKD Cycle7 Custom Firmware

> **Do at your own risk (DWYOR).** I'm not responsible for bricked devices, dead SD cards, thermonuclear war, or you getting fired because the alarm app failed (like it did for me...). YOU are choosing to make these modifications, and if you point the finger at me for messing up your device, I will laugh at you. Your warranty will be void if you tamper with any part of your device/software.

Unofficial QMK + VIA firmware for the TKD / Vertex Cycle7 wired PCB (`STM32F103`, single `WS2812B` indicator LED on `PB15`), by Hel. It keeps the factory keymap behaviour while adding reactive keystroke lighting, a configurable Caps Lock LED, and a VIA definition that matches the PCB's single LED. Not affiliated with TKD or the QMK project.

## Why flash this instead of stock

The stock firmware is a Vial build whose indicator LED only runs its fixed effect modes (Solid Color, Breathing 1–4, Rainbow Mood 1–3, Rainbow Swirl 1–6, Twinkle 1–6, Christmas, RGB Test). This firmware keeps the factory keymap and adds lighting behaviour the stock build does not offer:

- **Reactive typing indicator.** The LED stays off at idle and lights in your chosen colour (white by default) while a key is held. Fast typing blinks instead of the LED staying solid: overlapping keystrokes get a 35 ms dark gap, and every press has a 25 ms minimum pulse. Keystroke colour and brightness are adjustable in VIA.
- **Caps Lock LED with its own colour.** Stock ties the Caps Lock LED to the Solid Color effect. This firmware gives you three modes: stay synced with Solid Color (the factory behaviour), pick an independent colour (Caps Lock can be red while the underglow is white), or freeze the LED on whatever colour the active effect is showing at the moment you turn Caps Lock on. Your choice survives reboots.
- **A VIA definition that matches the hardware.** The PCB has one LED, and the definition offers only the effects it can actually run, hides the colour picker for effects that ignore hue and saturation, and adds Reactive Mode to the effect dropdown.
- **Typing behaviour you already know.** The keymap keeps its factory defaults: top-left is `Esc`, `Fn + Esc` is backtick, `Fn + 1..=` are `F1..F12`, `Fn + Home` enters the bootloader, and `Fn + Del` toggles Reactive Mode.
- **Easy to reverse.** Copy `Cycle7.uf2` back onto the keyboard to restore the stock Vial firmware.

## Flashing

1. Keep the keyboard connected over USB and quickly double-click the yellow `RESET` button on the back of the PCB until the UF2 storage drive mounts.
2. Copy `custom/Cycle7-custom.uf2` onto the mounted drive. To go back to stock, copy `Cycle7.uf2` instead.

The firmware signature was bumped to `0xC7010004`, so the first boot after flashing resets the VIA EEPROM and restores the factory keymap. Re-apply any custom keymap or layout in VIA after that boot. Later flashes keep the keymap as long as the signature stays unchanged.

## Configuring in VIA

1. On Linux, grant your user access to the board in `/etc/udev/rules.d/99-via.rules`:
   ```udev
   KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="9a94", ATTRS{idProduct}=="9f70", MODE="0660", GROUP="input", TAG+="uaccess"
   ```
2. Open [usevia.app](https://usevia.app) in a WebHID-capable browser, enable **Use V3 definitions** in the Design tab, and load `custom/Cycle7-custom.json`.
3. Reload the JSON whenever the definition changes (for example after adding the Capslock LED menu). VIA caches definitions in the browser.

## VIA menus

Load `custom/Cycle7-custom.json` to get these menus.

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

## Technical notes

- **Reactive Mode wiring.** Reactive Mode is exposed as the `RGB_REAC` keycode (`QK_KB_0`) and appears in the Underglow -> Effect dropdown. Press `Fn + Del`, cycle effects with `RGB Mode +/-`, or pick Reactive Mode in VIA.
- **WS2812 SPI stability.** `WS2812_SPI_SYNC` plus `WS2812_SPI_DIVISOR 8` (4.5 MHz on the 36 MHz STM32F103 APB1 bus) prevent DMA lockups during rapid reactive updates.
- **Colour picker hygiene.** VIA's picker can emit a tiny non-zero saturation for "white". Values below 32 are treated as white and temporarily raised to full saturation for hue-cycling effects (Rainbow Mood/Swirl, Christmas, Twinkle 4–6); the original colour returns when you switch back. The Color control only shows for effects that honour hue and saturation (Solid Color, Breathing 1–4, Twinkle 1–3).
- **EEPROM layout.** Do not increase `VIA_EEPROM_CUSTOM_CONFIG_SIZE`. `DYNAMIC_KEYMAP_EEPROM_ADDR` is derived from `VIA_EEPROM_CONFIG_END`, so changing it shifts the stored keymap. Keyboard-specific settings belong in the reserved EEPROM tail instead.
- **Security.** `VIA_INSECURE = yes` is enabled so the VIA Test Matrix reports real physical matrix rows instead of all zeros. Any process with access to the raw HID interface can reconstruct typing. The stock Vial firmware already ships unlocked, so this matches factory behaviour; remove `VIA_INSECURE` from `keymaps/via/rules.mk` if you need the Test Matrix disabled.

## Repository layout

| Path | Description |
| :--- | :--- |
| `qmk/keyboards/vertex/cycle7/` | QMK keyboard overlay (`keyboard.json` with `RGB_REAC`, `keymaps/via/`, `keymaps/capsreactive/`) |
| `custom/Cycle7-custom.uf2` | Prebuilt QMK + VIA firmware image |
| `custom/Cycle7-custom.json` | VIA V3 definition (menus, keycodes, `RGB_REAC`) |
| `scripts/build.sh` | Syncs `qmk/` into a `qmk_firmware` tree, compiles, and updates `custom/Cycle7-custom.uf2` |
| `Cycle7.uf2`, `Cycle7.json` | Stock factory Vial firmware and definition (restore backup) |
| `Cycle7-Guide_of_firmware_flashing.pdf` | Official flashing instructions |

## Building from source

Requires a working QMK environment (`qmk` CLI and `arm-none-eabi-gcc`) and a `qmk/qmk_firmware` checkout (`QMK_HOME`, defaults to `~/qmk_firmware`). The firmware is built from [QMK](https://github.com/qmk/qmk_firmware) commit `261e936c` (`VIA_PROTOCOL_VERSION 0x000D`).

```bash
QMK_HOME=/path/to/qmk_firmware ./scripts/build.sh via
```

## License and attribution

This firmware is based on [QMK](https://github.com/qmk/qmk_firmware), which is licensed under the GPL, and QMK's license requires the source to rebuild any distributed binary to be available. The keyboard overlay, VIA definition, and build script in this repository, together with the pinned QMK commit above, are what you need to rebuild `Cycle7-custom.uf2`. "QMK Firmware" and its logo are trademarks of the QMK project; this project uses the name descriptively and is not affiliated with QMK or TKD.
