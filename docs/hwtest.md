# Bench tests

What the computer and the emulator cannot show (docs/testing.md): real USB
on Windows, macOS and Linux, real flash chips and their timing, the button,
power cuts. Run them on each board, and on each flash size you have at
hand; record the results at the end with the date, the board and revision,
and the flash chip (`i` in the menu shows its JEDEC ID).

You need the board's `toolbelt-BOARD.uf2`, a terminal (`picocom
/dev/ttyACM0`, PuTTY, ...), and some apps:

- **any board:** two or three Pico SDK examples (`blink` and `hello_usb`
  are enough: one shows on the LED, one on the serial port); DirtyJTAG;
- **Werkzeug:** DirtyJTAG, Müsli and MicroPython from machdyne/werkzeug's
  `firmware/`; openFPGALoader with an FPGA board and ldprog with an MMOD
  for T3;
- **Pico:** MicroPython's official Pico UF2 for T11 (it should be refused);
- **Pico 2, Pico 2 W:** Pico SDK examples built for `pico2` (`blink`,
  `hello_usb`), Toolbench's `-pico2` tools (they keep settings in flash: T4),
  an RP2040 UF2 and a RISC-V build for T11, and the RP2350 tests below.

"The status LED" and "the second LED" are the board's (docs/boards.md):
Werkzeug green and red, Pico GPIO 25 only.

| # | Test | Expected |
|---|---|---|
| T1 | **Install.** Hold BOOTSEL while plugging in (or pressing RESET), drop `toolbelt-BOARD.uf2` on RPI-RP2 (RP2350 on a Pico 2). | The second LED on (Pico: the LED off), then the LEDs blink in turn 3 times and the board restarts. A serial port appears; in it, the menu with "no apps". The drive appears (WERKZEUG, TOOLBELT), with `CONFIG.TXT`, `INFO.TXT`, `apps/`, `data/`. `i`: the board, the flash size, the JEDEC ID. |
| T2 | **The drive** on Linux, macOS and Windows. Copy the apps into `apps/`, eject, `r`. | The drive mounts without complaint (no "repair"); `r` lists the apps by name, and any that cannot run with the reason. |
| T3 | **Each app.** Start each from the menu (`1`, `2`, ...). Time from Enter to the app running (its USB device, or `blink` blinking). | Each app works as it does without Toolbelt (Werkzeug: `openFPGALoader --detect -c dirtyJtag` finds the FPGA, `ldprog -w -d dump.bin 0 1000` reads an MMOD, MicroPython's REPL). The time, for each. |
| T4 | **An app's own data** (Werkzeug, 4 MB: MicroPython). In MicroPython: `open('t.txt','w').write('x')`. Reset into the menu, start another app, back to the menu, start MicroPython. | `t.txt` is still there (`data/micropython.bin` on the drive while it was away). MicroPython's own flash writes work at all (they go through Toolbelt's boot2). |
| T5 | **The countdown.** Unplug, plug in, open the terminal 3 s later. Press a key during a countdown. | The menu is drawn when the terminal opens, with the whole countdown. A key stops it; the drive appears. |
| T6 | **BOOTSEL** during the menu: short presses, then a 2 s hold. | Each short press: the status LED blinks the next app's number, the countdown starts again, that app starts after it. A hold: that app starts and is the default (`*`) after the next reset. The button is never seen pressed when it is not (watch for apps starting by themselves). |
| T7 | **RESET twice quickly** (or unplug and plug in twice, on a board without RESET), from a running app, with `timeout = 8` and with `timeout = 0`. | The menu, held open (no countdown). With `timeout = 0`, a single reset starts the app at once (about 0.3 s later: the window for the second press). |
| T8 | **`b`** in the menu. | RPI-RP2 appears. Unplugging and plugging in (or RESET): back to Toolbelt. |
| T9 | **An update.** With apps installed and one active, install `toolbelt-BOARD.uf2` again. | The apps, `CONFIG.TXT`, `data/` and the default are kept. The active app is copied again before it starts (its first sector was overwritten). |
| T10 | **A power cut while copying.** Start the largest app and unplug within a second. Plug in again. | The menu (the state says no app is in the active area), and the app starts normally when chosen. If the cut hit sector 0's erase, the board comes up as RPI-RP2 instead: install `toolbelt-BOARD.uf2`, everything else is kept. |
| T11 | **Refusals.** Copy a UF2 for the other chip, and an app too large or with data outside the active area (Pico: MicroPython's official UF2; Werkzeug: BASIC's `werkzeug.uf2` from before 2026-12), into `apps/`, `r`. | Listed with the reason ("built for the RP2350 (this board has an RP2040)", "keeps data outside the active area", "Machdyne BASIC without Toolbelt support"); none can be started. |
| T12 | **`drive = always`** and **`drive = off`** in `CONFIG.TXT`. | always: the drive is there during the countdown too. off: never. |
| T13 | **The wrong build.** Drop a `toolbelt-BOARD-NM.uf2` for another size than the board's on RPI-RP2. | The second LED steady (Pico: the LED blinking fast); the menu says which size this Toolbelt is for and to install `toolbelt-BOARD.uf2`; nothing is written. Then reinstall with `toolbelt-BOARD.uf2`. |
| T14 | **Terminals.** The menu (`ui = auto`, the default) in at least: a Linux terminal (GNOME Terminal, Konsole or xterm) with `picocom` or `screen`; PuTTY or Windows Terminal on Windows; Terminal or iTerm2 on macOS. Each `theme` once. Then minicom (in a window of 25 rows or more) and the Linux console, which should get `basic` by themselves. Then `ui = plain`, and a script (`cat /dev/ttyACM0`), which should get plain text. | full: the screen as in [docs/menu.md](menu.md): with `midnight`, black body, blue bar on the chosen app, a blue rule under the title, boxes with lines (not `lqqk`). Up, Down, PgUp, PgDn, Home, End move; `3` starts app 3 at once; `d`, `i`, `?` act at once; Esc leaves a page at once (no second press); `printf 'start NAME\r' > /dev/ttyACM0` starts it. basic: the same in 16 colours with `+-|` lines, nothing blinking. plain: lines of text, no stray escape codes. After an app starts, the terminal has its own colours back. |

### The RP2350 (Pico 2, Pico 2 W)

All of the above, and these, which only the RP2350 has (docs/design.md,
"The RP2350"). `picotool info -a` (with the board in BOOTSEL mode) shows
the blocks the boot ROM sees.

| # | Test | Expected |
|---|---|---|
| R1 | **The first boot.** After T1, `picotool info -a`. | A boot block at the start of the flash naming Toolbelt's entry table (0x103E0000 on 4 MB). Toolbelt's menu comes up at every reset. |
| R2 | **An app, then a reset.** Start `blink`; press RESET (or unplug and plug in) with `timeout = 0`, then with `timeout = 8`. `picotool info -a` once. | `blink` starts at once (timeout 0) or after the countdown, every time. picotool: blink's own blocks, then Toolbelt's after its end; the image boots Toolbelt's. |
| R3 | **Toolbench settings** (T4 for the RP2350). In a Toolbench tool (`gen-pico2.uf2`), change a setting, `S`, reset, start it again. `T` in the tool. | The setting is kept. `T` goes back to Toolbelt's menu (the tool knows Toolbelt started it). |
| R4 | **A power cut while copying** (T10): unplug at different moments while a large app is copied, several times. | The menu, or the app, every time; at worst (a cut during sector 0's erase) the RP2350 drive: install again, everything else kept. |
| R5 | **Refusals** (T11): an RP2040 UF2, a RISC-V build (`-DPICO_PLATFORM=rp2350-riscv`), an image signed or hashed with picotool (`picotool seal --hash`). | "built for the RP2040 (this board has an RP2350)", "built for the RP2350's RISC-V cores", "hashed or signed". |
| R6 | **An update of Toolbelt alone**, with an app active: drop `toolbelt-BOARD-4m.uf2` (another build of it will do) on the RP2350 drive. | The board restarts into Toolbelt, and the app starts without being copied again: its boot blocks still lead to Toolbelt's entry table, which does not move. (The installer, T9, copies it again, as on the RP2040.) |

## Results

(none yet)
