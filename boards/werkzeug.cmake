# Machdyne Werkzeug: github.com/machdyne/werkzeug
#
# 1 MB on early boards, 4 MB (W25Q32) on V3C; a green and a red LED on
# GPIO 20 and 21 (active low); a BOOT button (V3 and later).

set(TB_BOARD_NAME          "Werkzeug")
set(TB_PICO_BOARD          machdyne_werkzeug)
set(TB_BOOT2               boot2_w25q080)
set(TB_FLASH_SIZES         1 4)
set(TB_DRIVE_LABEL         "WERKZEUG")
set(TB_LED_MENU            20)
set(TB_LED_MENU_ACTIVE_LOW 1)
set(TB_LED_BUSY            21)
set(TB_LED_BUSY_ACTIVE_LOW 1)
set(TB_BUTTON              1)
