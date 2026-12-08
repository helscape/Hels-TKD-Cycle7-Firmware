#pragma once

#define VIA_EEPROM_CUSTOM_CONFIG_SIZE 5

/* Keep the dynamic keymap at its original address. Reserve the last three
 * logical EEPROM bytes for Caps Lock LED settings instead of growing VIA's
 * custom config, which would shift DYNAMIC_KEYMAP_EEPROM_ADDR. */
#define DYNAMIC_KEYMAP_EEPROM_MAX_ADDR (TOTAL_EEPROM_BYTE_COUNT - 4)
#define CAPS_CFG_EEPROM_ADDR (TOTAL_EEPROM_BYTE_COUNT - 3)

#define WS2812_SPI_SYNC
#define WS2812_SPI_DIVISOR 8
