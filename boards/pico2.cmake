# Raspberry Pi Pico 2 (RP2350A, Arm), and boards built like it: 4 MB
# (W25Q32RV) on the Pico 2 itself; the 8 and 16 MB builds are for
# Pico 2-compatible boards with a larger flash. One LED, on GPIO 25; the
# BOOTSEL button. (The Pico 2 W: boards/pico2_w.cmake.)

set(TB_BOARD_NAME          "Raspberry Pi Pico 2")
set(TB_PICO_BOARD          pico2)
set(TB_PICO_PLATFORM       rp2350-arm-s)
set(TB_FLASH_SIZES         4 8 16)
set(TB_DRIVE_LABEL         "TOOLBELT")
set(TB_LED_MENU            25)
set(TB_LED_MENU_ACTIVE_LOW 0)
set(TB_LED_BUSY            -1)
set(TB_BUTTON              1)
