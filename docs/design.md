# How Toolbelt works

## The problem

The RP2040 runs code straight from flash (XIP), at the address it was linked
for, and nearly every app is linked for the start of the flash. A `.uf2`
says where each 256-byte block goes, not which code refers to which
address, so an app cannot be moved. Toolbelt therefore runs every app where
it was built to run, at the start of the flash, and keeps the apps
themselves as files on a drive.

## Flash layout

One rule for every flash size (`src/tb_layout.h`):

| | Where | Size |
|---|---|---|
| active area: the app that runs | 0 | a quarter of the flash |
| the drive (FAT12): the apps' files, settings, data | after the active area | up to the last 128 KB |
| Toolbelt | flash − 128 KB | 124 KB (about 78 KB used) |
| Toolbelt's state | flash − 4 KB | one sector |

| Flash | Active area | Drive | Toolbelt at |
|---|---|---|---|
| 1 MB | 256 KB | 640 KB | 0x0E0000 |
| 2 MB | 512 KB | 1,408 KB | 0x1E0000 |
| 4 MB | 1 MB | 2,944 KB | 0x3E0000 |
| 8 MB | 2 MB | 6,016 KB | 0x7E0000 |
| 16 MB | 4 MB | 12,160 KB | 0xFE0000 |

(1 MB and 4 MB are the layouts of Werkzeug Toolbelt 1.0, unchanged.)

Toolbelt is linked for the top of one flash size, so it is built once per
size a board comes with, and the installer carries them all. At every start
Toolbelt reads the flash chip's JEDEC ID; a build for another size than the
chip's stops with an error (on the LEDs, in the menu) and writes nothing.
Toolbelt never erases or writes its own area.

## Installing

`toolbelt-BOARD.uf2` is an ordinary app at the start of the flash
(`installer/`). Dropped onto the RP2040's own drive, it:

1. reads the flash chip's size, and picks the Toolbelt built for it (none:
   it blinks and writes nothing);
2. writes that Toolbelt at the top of the flash, and verifies it;
3. writes Toolbelt's state: no app in the active area (a default chosen
   earlier is kept);
4. last, from RAM: Toolbelt's flash set-up code over the first 256 bytes of
   the flash, where the installer itself runs from;
5. restarts.

The drive is not touched: an existing one, with its apps and settings, is
kept; Toolbelt makes one if there is none.

## Starting: boot2 and the early entry

After a reset the boot ROM runs the first 256 bytes of the flash, the flash
set-up code ("boot2"), which configures the flash for fast reads and jumps
to the app's vector table at 0x10000100. In the active area those 256 bytes
are always Toolbelt's: the Pico SDK's own boot2 for the board's flash chip
(`TB_BOOT2` in the board file), built unchanged except that it jumps to
Toolbelt at the top of the flash (`boot2/boot2_helpers/exit_from_boot2.S`).
Called as a function, by an app's flash routines that turn fast reads back
on, it returns exactly as the SDK's does, so apps that write flash work.

Toolbelt's **early entry** (`src/tb_early.c`) runs first, before Toolbelt's
C runtime. It reads the state, the watchdog's scratch registers (a request
for the menu) and a mark in RAM (RESET twice), and decides
(`src/tb_boot.c`):

- **the app**: the state says the app in the active area is whole and is to
  start now (the menu chose it and restarted, or `timeout = 0`). The early
  entry jumps into the app's vector table exactly as the original boot2
  would have: the app finds the chip untouched.
- **the menu**: everything else. Toolbelt's runtime starts, the drive is
  mounted, the menu runs.

## Copying an app

Starting another app copies its file into the active area, exactly as
built except its first 256 bytes (Toolbelt's boot2), then restarts into it.

- Sectors are assembled in RAM and written once; a sector that already holds
  what it should is not erased again. Starting the same app as last time
  writes nothing.
- Sector 0 is written last, so the board cannot be left unable to boot for
  longer than one erase and one write.
- The active area is a **cache** of a file on the drive: the state records
  which file it holds (name, size, CRCs), and Toolbelt checks it before
  starting; if anything damaged it, or the file changed, it is copied again.
- A UF2's blocks may come in any order; a `.bin` is the image from its
  start.
- About 100,000 erases per sector: switching apps many times a day for
  years.

## The state

The last sector of the flash holds one 256-byte record (`src/tb_state.h`):
which app is in the active area and its CRCs, the default chosen in the
menu, the CRC of `CONFIG.TXT` when that default was chosen (a changed
`CONFIG.TXT` wins), and flags (start at once). It has its own CRC; a damaged
record counts as "no app in the active area".

## The drive

The drive is a FAT12 volume (no partition table, 4 KB clusters aligned to
the flash's 4 KB erase sectors), served over USB as a mass storage device,
and used by Toolbelt through FatFs. The computer writes 512-byte sectors and
the flash erases 4 KB: writes are collected per erase sector in RAM and
written once (`src/tb_disk.c`).

- One writer at a time: while the computer has the drive, Toolbelt writes
  nothing to it. Before an app starts, the drive is reported removed (like a
  card pulled from a reader) so the computer lets go first.
- A write from the computer stops the countdown, so a copy is never cut off.
- With `drive = menu` (the default) the drive shows "no medium" during the
  countdown and appears when the menu is held open; otherwise every reset
  would mount it for seconds and pull it away.

## Apps' own data

An app may keep data in flash, in an area it declares (docs/apps.md).
Toolbelt checks that the area is inside the active area, after the app's
code; with `keep-data`, it saves the area to `data/APP.bin` when another app
starts (only if it changed; through a temporary file, so a failed save keeps
the old copy) and puts it back when the app returns.

## USB

Toolbelt is a composite device: a serial port (CDC) for the menu and a mass
storage device (MSC) for the drive. On every board it has Machdyne's USB
ID, 2E8A:1025 (under Raspberry Pi's vendor ID), the one Müsli has; a host
tells the two apart by bcdDevice, `0x1Mmm` for Toolbelt M.mm (0x1103 for
1.3; Müsli's are below 0x1000; Toolbench's tools `0x2Mmm`), or by the product
string "Toolbelt". The
serial number is the flash chip's unique ID.

## BOOTSEL

The BOOTSEL button pulls the flash chip's select line low. Toolbelt reads it
the way the Pico SDK's example does: from RAM, with interrupts off, by
briefly releasing the line and reading its level, about every 20 ms.

## Source

| | |
|---|---|
| `src/tb_layout.h` | the flash layout rule |
| `src/tb_board.h` | what Toolbelt knows about a board (from `boards/NAME.cmake`) |
| `src/tb_image.c` | reading an app's `.uf2` or `.bin`, its binary info, the checks |
| `src/tb_copy.c` | copying an image into the active area |
| `src/tb_disk.c` | the drive's 512-byte sectors on flash, with the 4 KB write cache |
| `src/tb_sys.c`, `diskio.c` | the drive on FatFs: making it, `CONFIG.TXT`, `apps/`, switching, keep-data, `INFO.TXT` |
| `src/tb_state.c` | the state sector |
| `src/tb_config.c` | `CONFIG.TXT` |
| `src/tb_menu.c` | the menu, as a state machine (docs/menu.md) |
| `src/tb_menu_vt.c` | the full-screen menu's layout |
| `lib/tbui/` | the terminal side: colours, themes, lines, boxes, keys, `ui = auto` (shared with Toolbench) |
| `src/tb_boot.c`, `tb_early.c` | the decision at a reset, and the entry before the C runtime |
| `src/main.c`, `usb.c`, `tb_flash_rp2040.c` | the firmware: the loop, LEDs, BOOTSEL, USB serial and drive, flash |
| `boot2/` | Toolbelt's boot2 (the SDK's, with another jump) |
| `installer/` | `toolbelt-BOARD.uf2` |
| `boards/` | one file per board |

Everything but the last three rows of `src/` is portable C, built and
tested on a computer (`test/`).
