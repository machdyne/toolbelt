# Testing

Three levels: the host tests (the core, on a computer), the emulator (the
built firmware, end to end), and bench tests on real boards. GitHub runs the
first two on every push, for every board (`.github/workflows/ci.yml`).

## Host tests

```
make -C test            # 4,441 checks; no board, no Pico SDK
```

`test/tb_test.c` runs Toolbelt's core on a simulated NOR flash
(`test/simflash.h`), which fails any write to flash that was not erased
first and counts erases per sector. The apps are real images
(`test/apps/`). It covers:

- the flash layout rule for every size from 1 to 16 MB (sizes, alignment,
  FAT12's cluster limit), and that 1 and 4 MB are Toolbelt 1.0's layouts;
- reading UF2 and `.bin`, program names and data areas from binary info,
  and every refusal (other chips, another start address, non-standard
  boot2, no vector table, too large, data outside the active area or over
  the code, BASIC without Toolbelt support);
- copying into the active area, also with the UF2's blocks shuffled and
  with the flash failing halfway;
- the drive's sector cache against a model; making the drive; scanning
  `apps/` (macOS's `._` files skipped); switching apps; keeping
  MicroPython's data across a switch; the state; `CONFIG.TXT`; the decision
  at a reset; the plain menu;
- the full-screen menu on a model VT100 (`test/vt.h`), which fails any
  sequence it does not know and any line past the right edge: every cell
  of the screen painted, the jay's colours where they belong (the 16
  colours only with `ui = basic`, no escape sequence at all with `ui =
  plain`; a 16-colour fallback under every 256-colour code, with no
  palette number that means something alone, and blink turned off after),
  `ui = auto` deciding from the terminal's answers (or their absence), the
  chosen row, scrolling past 10 apps, the countdown bar, arrow
  keys in their CSI and SS3 forms, digits (at once, or waiting for a second
  one), hotkeys alone against the same letters typed in a burst, Esc alone
  against Esc starting a key, pages, and how many bytes a screen takes;
- all of the drive and app tests on every flash size.

`make -C test screen` builds `test/screen`, which prints the full-screen
menu as a terminal gets it (`test/screen full|basic|help|info|scroll|bad`):
`cat` its output in an 80x24 terminal to see a change without a board. CI
keeps all six with each run (the `menu-screens` artifact). `test/screen
live` runs the menu itself in your terminal, `ui = auto` included; behind
a pty (`socat`, see `test/screen.c`) minicom and picocom can open it.

`test/mkimage` makes a flash image with a drive and files on it, as
Toolbelt makes it: for the emulator, and for looking at a drive with mtools
or a loop mount. CI also checks the drive of every size with Linux's
`fsck.fat` and reads it back with mtools.

## The emulator

```
test/emu/run.sh                 # every board that is built in build/NAME
test/emu/run.sh pico            # one board
```

The built firmware in [rp2040js](https://github.com/wokwi/rp2040js) (fetched
at a fixed commit), with the real boot ROM's flash routines and a
Winbond-like flash model (JEDEC ID, write enable, status, erase, page
program, unique ID, chip select through IO_QSPI as the ROM and the SDK drive
it), restarts through the watchdog that keep the flash, RESET that keeps
the RAM, BOOTSEL, and a USB serial terminal. For each board, on each flash
size its board file lists:

- the installer writes the right Toolbelt and its boot2, and restarts;
- Toolbelt comes up through its boot2 and early entry, mounts the drive,
  shows the menu over USB, and lights the board's status LED;
- a key stops the countdown; `i`; starting Müsli copies it byte for byte
  and restarts into it; after a reset the countdown starts the default;
- with `timeout = 0` the early entry starts the app itself and nothing is
  written; RESET twice holds the menu open; the app already there is not
  copied again;
- BOOTSEL's short press and 2 s hold;
- the full-screen menu (`ui = auto`, answered as xterm would; the other
  scenarios use `ui = plain`): the questions before anything is drawn, the
  screen, Down, `i` alone and back, Enter starting the chosen app with
  the terminal put back first. `TB_SCREEN=file` keeps what the terminal
  got.

Not covered there: the USB drive (the emulator has no USB storage host),
apps' own flash writes, other flash chips than Winbond's, real timing.
With `BASIC_UF2` (and `BASIC_1M_UF2`, `BASIC_UPPER_UF2`), it also runs
Machdyne BASIC as an app on the Werkzeug.

## Bench tests

[docs/hwtest.md](hwtest.md): what only a real board shows, with a table for
the results. A board counts as tested once its results are there.
