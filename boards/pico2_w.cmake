# Raspberry Pi Pico 2 W (RP2350A, Arm): 4 MB of flash, the BOOTSEL button.
# Its LED is on the wireless chip (GPIO 23, 24, 25 and 29 drive it), which
# Toolbelt does not start: no LED.

set(TB_BOARD_NAME          "Raspberry Pi Pico 2 W")
set(TB_PICO_BOARD          pico2_w)
set(TB_PICO_PLATFORM       rp2350-arm-s)
set(TB_FLASH_SIZES         4)
set(TB_DRIVE_LABEL         "TOOLBELT")
set(TB_LED_MENU            -1)
set(TB_LED_BUSY            -1)
set(TB_BUTTON              1)
