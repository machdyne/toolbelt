/*
 * Toolbelt: what it needs to know about a board. Each board is one file,
 * boards/NAME.cmake (docs/boards.md), which CMakeLists.txt turns into these
 * definitions; the defaults here fit a bare RP2040 board with nothing but a
 * BOOTSEL button. Portable: the host tests use it too.
 */

#ifndef TB_BOARD_H
#define TB_BOARD_H

/* the board's name, in the menu and INFO.TXT */
#ifndef TB_BOARD_NAME
#define TB_BOARD_NAME "RP2040"
#endif

/* the drive's FAT label: up to 11 characters, upper case */
#ifndef TB_DRIVE_LABEL
#define TB_DRIVE_LABEL "TOOLBELT"
#endif

/* The status LED: on while the menu runs, blinks N times when the button
 * shows app N. -1: none. */
#ifndef TB_LED_MENU
#define TB_LED_MENU (-1)
#endif
#ifndef TB_LED_MENU_ACTIVE_LOW
#define TB_LED_MENU_ACTIVE_LOW 0
#endif

/* A second LED: on while an app is copied, steady when Toolbelt cannot run
 * (this build does not fit the flash). -1: none; then the status LED is
 * off while copying and blinks fast when Toolbelt cannot run. */
#ifndef TB_LED_BUSY
#define TB_LED_BUSY (-1)
#endif
#ifndef TB_LED_BUSY_ACTIVE_LOW
#define TB_LED_BUSY_ACTIVE_LOW 0
#endif

/* 1: the BOOTSEL button (the flash chip's select line) picks apps in the
 * menu. Every RP2040 board has one unless it was left off. */
#ifndef TB_BUTTON
#define TB_BUTTON 1
#endif

#endif
