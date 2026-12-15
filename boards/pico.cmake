# Raspberry Pi Pico (RP2040), and boards built like it: 2 MB (W25Q16JV) on
# the Pico itself; the 4, 8 and 16 MB builds are for Pico-compatible boards
# with a larger W25Q-family flash. One LED, on GPIO 25; the BOOTSEL button.
# (Not the Pico W: GPIO 25 is its wireless chip's select line; docs/boards.md.)

set(TB_BOARD_NAME          "Raspberry Pi Pico")
set(TB_PICO_BOARD          pico)
set(TB_BOOT2               boot2_w25q080)
set(TB_FLASH_SIZES         2 4 8 16)
set(TB_DRIVE_LABEL         "TOOLBELT")
set(TB_LED_MENU            25)
set(TB_LED_MENU_ACTIVE_LOW 0)
set(TB_LED_BUSY            -1)
set(TB_BUTTON              1)
