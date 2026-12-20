# Boards

| Board | `TB_BOARD` | Flash sizes | Status |
|---|---|---|---|
| [Machdyne Werkzeug](https://github.com/machdyne/werkzeug) | `werkzeug` | 1 MB, 4 MB | emulator; bench tests next |
| [Raspberry Pi Pico](https://www.raspberrypi.com/products/raspberry-pi-pico/) and Pico-compatible boards with W25Q flash | `pico` | 2 MB; 4, 8, 16 MB | emulator; bench tests next |
| [Raspberry Pi Pico 2](https://www.raspberrypi.com/products/raspberry-pi-pico-2/) (RP2350) and Pico 2-compatible boards | `pico2` | 4 MB; 8, 16 MB | host tests only; not yet run on a board |
| Raspberry Pi Pico 2 W (RP2350) | `pico2_w` | 4 MB | host tests only; not yet run on a board |

"Emulator" means the built firmware passed the emulator tests on every
flash size listed (docs/testing.md); a board is called **tested** once its
bench tests (docs/hwtest.md) have results.

**Other RP2040 boards** with a W25Q-family flash chip (most of them) and
2, 4, 8 or 16 MB need little more than a board file. Do not just use the
`pico` build: it drives GPIO 25 as its LED, and on another board that pin
may be wired to something else.

**RP2350 boards** (Arm): a board file with `TB_PICO_PLATFORM rp2350-arm-s`
and no `TB_BOOT2` (the RP2350 has none). The emulator does not run the
RP2350, so such a board goes straight from its build to the bench tests.

**Pico W**: not yet. Its LED is on the wireless chip, and GPIO 25, the
Pico's LED, is the wireless chip's select line there. A `pico_w` board
file (`TB_PICO_BOARD pico_w`, `TB_LED_MENU -1`) is the way, once tested.

## Adding a board

A board is one file, `boards/NAME.cmake`. Nothing else in the code changes,
and CI builds and tests every board file it finds.

1. **Copy the template:** `cp boards/TEMPLATE.cmake.txt boards/myboard.cmake`.
   `NAME` is lower case: it is the build's `-DTB_BOARD=NAME` and part of the
   file names (`toolbelt-NAME.uf2`).
2. **Fill it in:**

   | Setting | |
   |---|---|
   | `TB_BOARD_NAME` | the name in the menu and `INFO.TXT` |
   | `TB_PICO_BOARD` | the Pico SDK's board file: one of the SDK's (`src/boards/include/boards/`), or your own `.h` in `boards/sdk/` |
   | `TB_PICO_PLATFORM` | the chip: `rp2040` (the default) or `rp2350-arm-s` |
   | `TB_BOOT2` | RP2040 only: the SDK's flash set-up code for the board's flash chip: `boot2_w25q080` (Winbond W25Q and most others), `boot2_is25lp080`, `boot2_w25x10cl`, `boot2_at25sf128a`, or `boot2_generic_03h` (any chip, slower). Usually what the SDK's board file says in `PICO_BOOT_STAGE2_CHOOSE_*` |
   | `TB_FLASH_SIZES` | the sizes it comes with, in MB: any of 1 2 4 8 16. One Toolbelt per size goes into the installer |
   | `TB_DRIVE_LABEL` | the drive's name on the computer, up to 11 characters, upper case |
   | `TB_LED_MENU`, `TB_LED_MENU_ACTIVE_LOW` | the status LED's GPIO (or -1), and whether it lights when low |
   | `TB_LED_BUSY`, `TB_LED_BUSY_ACTIVE_LOW` | a second LED (or -1) |
   | `TB_BUTTON` | 1 if the board has a BOOTSEL button |

3. **Build it:** `cmake -B build/myboard -DTB_BOARD=myboard && make -C build/myboard`.
4. **Test it in the emulator:** `test/emu/run.sh myboard`. This runs the
   installer, the menu, starting apps, resets and the button on every flash
   size you listed, and checks that the status LED lights in the menu. The
   emulator's flash is Winbond-like, so it does not test `TB_BOOT2` for
   another chip.
5. **Test it on the board:** docs/hwtest.md. Install first with the
   `toolbelt-myboard.uf2` of this build: if the board does not come up (no
   serial port, no LED), hold BOOTSEL while plugging it in: the chip's own
   bootloader is always there.
6. **Send a pull request** with the board file, a line in the table above,
   and the bench test results.

**A board of your own** (not in the SDK): put its SDK board header in
`boards/sdk/myboard.h` and set `TB_PICO_BOARD myboard`; CMake looks there
first. It needs at least `PICO_BOOT_STAGE2_CHOOSE_...` and
`PICO_FLASH_SIZE_BYTES`, as the SDK's own board files do.

## What a board file does not change

The flash layout is the same rule on every board (docs/design.md), so apps,
drives and `CONFIG.TXT` behave the same everywhere. Each chip's USB, boot
ROM and BOOTSEL work the same on every board with that chip, which is why
the rest needs no porting. The RP2040 and the RP2350 differ only in how the
chip enters Toolbelt (docs/design.md, "The RP2350").
