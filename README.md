# Toolbelt

**A boot manager for RP2040 and RP2350 boards.** Toolbelt keeps several firmwares on
the board at once, as `.uf2` files on a USB drive, and starts the one you
choose: from a menu on the USB serial port, with the BOOTSEL button, or by
itself after a countdown.

![The Toolbelt menu in a terminal: a list of apps, the chosen one in blue,
its details, a countdown bar](docs/menu.png)

Without it, switching firmware means holding BOOTSEL, plugging in, and
dropping another UF2. With it, the apps stay on the board; they are the
`.uf2` files their projects publish, unchanged.

**Status: version 1.5 (2026-12). Version 1.1 is tested on the Machdyne
Werkzeug;** 1.2 to 1.4's menu changes in the emulator and against minicom so far,
and the Raspberry Pi Pico build in the emulator only. **The RP2350 (Pico 2,
Pico 2 W) is new in 1.5 and has not yet run on a board:** it is built and
host-tested only, as no emulator runs the RP2350. Also: 4,554 host
checks on every flash size from 1 to 16 MB, the drive checked by Linux's `fsck.fat` and mtools, and the built
firmware run end to end in an RP2040 emulator on every RP2040 board and
flash size below. Bench tests: [docs/hwtest.md](docs/hwtest.md).

## Boards

| Board | File to install | Flash | LEDs |
|---|---|---|---|
| [Machdyne Werkzeug](https://github.com/machdyne/werkzeug) | `toolbelt-werkzeug.uf2` | 1 MB, 4 MB (V3C) | green: menu; red: copying |
| [Raspberry Pi Pico](https://www.raspberrypi.com/products/raspberry-pi-pico/), and Pico-compatible boards with W25Q flash | `toolbelt-pico.uf2` | 2 MB (Pico); 4, 8, 16 MB | GPIO 25: menu |
| [Raspberry Pi Pico 2](https://www.raspberrypi.com/products/raspberry-pi-pico-2/) (RP2350), and Pico 2-compatible boards | `toolbelt-pico2.uf2` | 4 MB (Pico 2); 8, 16 MB | GPIO 25: menu |
| Raspberry Pi Pico 2 W (RP2350) | `toolbelt-pico2_w.uf2` | 4 MB | none (its LED is on the wireless chip) |

On the RP2350, Toolbelt runs apps built for its Arm cores (not RISC-V).
Another board is one file in `boards/`: [docs/boards.md](docs/boards.md).

## Using it

1. **Install:** download your board's `toolbelt-BOARD.uf2` from the
   [releases](https://github.com/machdyne/toolbelt/releases). Hold BOOTSEL
   while plugging the board in (or while pressing RESET) and drop the file
   onto the RPI-RP2 drive (RP2350 on a Pico 2). The installer reads the flash chip's size,
   writes the Toolbelt for it, and restarts into it. Installing again (an
   update) keeps the apps and settings.
2. **Add apps:** open the menu (below); a drive appears (TOOLBELT, or the
   board's own name). Copy `.uf2` files into its `apps/` folder, eject it,
   and type `r` in the menu (or press RESET).
3. **Start one:** after a reset the menu shows for 8 seconds, then starts the
   default app. Or choose one first, from the serial port or with BOOTSEL.

**The menu** is on the USB serial port: `picocom /dev/ttyACM0`, `screen
/dev/ttyACM0`, PuTTY, Windows Terminal, or any terminal of 80x24 or more.
It is a full screen in the colours of the Eurasian jay (five themes:
`theme` in `CONFIG.TXT`), driven by single keys:

| | |
|---|---|
| Up, Down (PgUp, PgDn, Home, End) | choose an app; below the list, what it says it is and its details |
| Enter | start the chosen app (`*`: the default) |
| `1` to `9` | start that app at once (with 10 or more apps, `1` waits for a second digit or Enter) |
| `d` | make the chosen app the default |
| `r` | read `apps/` again (after copying files) |
| `a` | about the chosen app: what it is and how to use it, from its own `.uf2` ([docs/apps.md](docs/apps.md)) |
| `i` | information: board, flash, drive, the app in the active area, the settings |
| `b` | the chip's own bootloader (RPI-RP2; RP2350 on a Pico 2) |
| `?`, `h` | help; `l` or Ctrl-L draws the screen again |

Any key stops the countdown. When a terminal opens the port, the menu is
drawn again and the countdown starts from the beginning, so a terminal that
takes a few seconds to connect still sees it.

Scripts can type commands, ended by Enter: `printf 'start musli\r' >
/dev/ttyACM0` (also `default NAME`, `rescan`, `info`, `bootloader`; a NAME
is a file name, with or without `.uf2`, a program name, or a number).
Letters that arrive together are a command, a letter alone is a key; a line
started with `:` is always a command.

Toolbelt asks the terminal what it can show: modern terminal emulators get
the screen above, minicom and the Linux console the same in 16 colours
with ASCII lines, and a script that does not answer gets lines of text.
`ui full` typed in the menu, or `ui = full` in `CONFIG.TXT`, sets one
instead. More: [docs/menu.md](docs/menu.md).

**BOOTSEL** during the menu:

| | |
|---|---|
| short press | the next app; the status LED blinks its number; the countdown starts again |
| held 2 s | start the app shown, and make it the default |
| RESET twice quickly | the menu, held open (also with `timeout = 0`) |
| BOOTSEL held while plugging in or pressing RESET | the chip's own bootloader, as always |

On a board without a RESET button, unplugging and plugging in is a reset.

**LEDs:** the status LED is on while the menu runs. A board with a second
LED lights it while an app is copied, and steadily when this Toolbelt does
not fit the flash; with one LED, it goes dark while copying and blinks fast
for that error.

## The drive

```
TOOLBELT/        (named after the board on some: WERKZEUG)
  CONFIG.TXT     settings
  INFO.TXT       version, board, flash, the apps found and why any cannot run, the last error
  apps/          one .uf2 (or .bin) per app; the menu lists what is here
  data/          apps' own data, kept by Toolbelt (docs/apps.md)
```

`CONFIG.TXT` (written with comments on a new drive):

```
timeout = 8            # seconds the menu shows; 0: start the default at once
default = dirtyJtag.uf2
drive = menu           # menu: the drive appears only while the menu is held open
                       # always: also during the countdown; off: never
button = on            # BOOTSEL picks apps
keep-data = on         # save and restore apps' own flash data
ui = auto              # the menu: auto (asks the terminal), full (256
                       # colours), basic (16 colours, ASCII lines: minicom),
                       # plain (lines of text)
theme = midnight       # midnight, dusk, feather, wing or fawn
data.someapp.uf2 = 0x0C0000 256K   # an app's data area, if its image does not declare it
```

A default chosen in the menu or with the button is kept by Toolbelt until
`CONFIG.TXT` changes; then its `default` counts again.

The drive is FAT12 (every computer reads FAT; FAT32 needs 32 MB or more),
and Toolbelt keeps it whole: while the computer has the drive, Toolbelt
writes nothing to it; before an app starts, the drive is reported removed
first; a write from the computer stops the countdown. Eject it before
starting an app, as with any USB stick.

## Which apps run

Toolbelt runs an app where it was built to run, at the start of the flash,
in the **active area**: a quarter of the flash (512 KB on a 2 MB Pico, 1 MB
on a 4 MB board). It lists an app as runnable if it is an image for the
board's chip built for the start of flash (on the RP2040 with the Pico
SDK's flash set-up code, boot2; on the RP2350 for its Arm cores), fits
the active area, and keeps any flash data of its own inside it, declared in
its image or in `CONFIG.TXT`. Most Pico SDK apps qualify as they are.

Apps that keep files at the end of the flash (MicroPython's official Pico
build, CircuitPython) do not fit: the drive is there. The menu and
`INFO.TXT` say why an app cannot run.
[docs/apps.md](docs/apps.md) has the rules, the apps known to work, and how
an app can keep data, return to the menu, or find out that Toolbelt
started it.

[Toolbench](https://github.com/machdyne/toolbench) is a set of such apps
made for Toolbelt (a USB-to-UART bridge first), with the same menu: its
terminal side is `lib/tbui` here.

## How it works

The RP2040 and RP2350 run code straight from flash, at the address it was
linked for, so an app cannot be moved. Toolbelt sits at the top of the
flash with the drive below it, and copies the chosen app into the active
area at the start, exactly as built but for what hands control to Toolbelt
at every reset: on the RP2040 its first 256 bytes become Toolbelt's own
flash set-up code; on the RP2350, which has none, Toolbelt adds a boot
block after the app and leads the app's own boot blocks to it. If the app
is to start, Toolbelt's early entry jumps into it before anything else
runs, so the app finds the chip as the boot ROM left it.
[docs/design.md](docs/design.md) has the details: the flash layout for each
size, the early entry, the copy, the state, keeping apps' data.

## Building

```
export PICO_SDK_PATH=/path/to/pico-sdk     # 2.1.0, with lib/tinyusb
cmake -B build/pico -DTB_BOARD=pico        # or werkzeug, or any boards/NAME.cmake
make -C build/pico                         # build/pico/toolbelt-pico.uf2
```

`toolbelt-BOARD.uf2` is the installer, carrying one Toolbelt per flash size
the board lists. `toolbelt-BOARD-NM.uf2` is Toolbelt alone for an N MB
flash: it updates a board that has Toolbelt already (the chip's drive
writes only its own blocks).

## Tests

```
make -C test                       # host: 4,554 checks, no board, no SDK
test/emu/run.sh                    # the built firmware in an emulator, every built board
```

[docs/testing.md](docs/testing.md) says what each covers.
Every push runs both on GitHub, for every board in `boards/`; a release
builds every board and attaches the files ([docs/releasing.md](docs/releasing.md)).

## Documentation

| | |
|---|---|
| [CHANGELOG.md](CHANGELOG.md) | what changed in each version |
| [docs/menu.md](docs/menu.md) | the menu: keys, commands for scripts, terminals, themes, `ui = auto` |
| [docs/design.md](docs/design.md) | how it works: the flash layout, installing, starting, copying, the state |
| [docs/apps.md](docs/apps.md) | which apps run, apps' own data, for app authors |
| [docs/boards.md](docs/boards.md) | the boards, and adding one |
| [docs/testing.md](docs/testing.md) | the host tests, the emulator, the bench tests |
| [docs/hwtest.md](docs/hwtest.md) | bench tests on a real board, and their results |
| [docs/releasing.md](docs/releasing.md) | making a release |
| [lib/tbui/README.md](lib/tbui/README.md) | the menu's terminal side, as a library (Toolbench uses it) |

## Not yet

- **Run on a board** ([docs/hwtest.md](docs/hwtest.md)).
- **RP2350**: its boot ROM has partitions and several images of its own,
  so it needs a different design, not a port.
- **Write protection** of the drive through the flash chip's status
  register, against an app writing where it should not: it depends on each
  board's flash chip. Until then, Toolbelt refuses images that declare data
  outside the active area.
- **A library for apps** (the drive from an app, "restart into app NAME").
- **A factory image** (the installer with apps inside).
- Only the first data area an app declares is kept.

## LLM-generated code

This project makes use of LLMs for code and documentation.

## License

[LICENSE.md](LICENSE.md). Third-party code: FatFs R0.16 by ChaN (`fatfs/`,
its license in `fatfs/LICENSE.txt`; `ffconf.h` changed as its first line
says), the Pico SDK (boot2 and the linker script: BSD-3-Clause), TinyUSB
(through the SDK). The apps in `test/apps/` are used by the tests only
(their sources and licenses: `test/apps/README.md`).

Toolbelt began in [machdyne/werkzeug](https://github.com/machdyne/werkzeug)
as Werkzeug Toolbelt (1.0, 2026-12).
