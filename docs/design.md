# How Toolbelt works

## The problem

The RP2040 and the RP2350 run code straight from flash (XIP), at the
address it was linked for, and nearly every app is linked for the start of
the flash. A `.uf2`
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
4. last, from RAM: over the first sector of the flash, where the installer
   itself runs from, what enters Toolbelt: on the RP2040 Toolbelt's flash
   set-up code, on the RP2350 a boot block naming Toolbelt's entry table
   (below, "The RP2350");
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

## The RP2350

The RP2350 has no boot2. Its boot ROM looks in the first 4 KB of the flash
for a block (a marker, items, a link, an end marker), follows the links
round the loop of blocks back to the first, and boots the **last valid
IMAGE_DEF** in the loop (in the boot ROM's source,
[pico-bootrom-rp2350](https://github.com/raspberrypi/pico-bootrom-rp2350),
`varm_flash_boot.c`; the same rule lets picotool seal or sign an image by
adding a block). An IMAGE_DEF may name a VECTOR_TABLE: the boot ROM then
takes the stack pointer and start address from that table, sets VTOR to it,
the stack limit to 0, and jumps. A Pico SDK app has a loop of two blocks:
an IMAGE_DEF near its start (at 0x138) and an end block at its very end.

So Toolbelt copies an app exactly as built and adds one block of its own
(28 bytes, `src/tb_rp2350.c`) right after it: an IMAGE_DEF ("executable,
Arm, RP2350") whose VECTOR_TABLE is **Toolbelt's entry table**, linking back
to the app's first block. The app's last block, which linked back to the
first, links to Toolbelt's instead: four bytes of the app change. The boot
ROM now enters Toolbelt's early entry; if the app is to start, the early
entry does what the boot ROM would have done with the app's own IMAGE_DEF
(VTOR and the stack from the app's vector table at 0x10000000, the stack
limit 0) and jumps. The app runs where it was built to run, unmapped: its
flash addresses, its data areas and its flash routines are as without
Toolbelt.

The entry table is at the start of Toolbelt's area (flash − 128 KB), the
same for every Toolbelt version, so an app copied by one Toolbelt still
boots after an update; Toolbelt's own vector table follows 512 bytes in,
as the Cortex-M33 needs it aligned (`src/toolbelt_rp2350.ld.in`).

While Toolbelt copies an app, the app's blocks are spread over the image,
so sector 0 first gets a block of Toolbelt's alone (a loop of one, the
installer's too), and the app's first sector comes last, as on the
RP2040. A power cut can stop the board booting only during those two
sector-0 writes, one erase and one write each; the drive and Toolbelt are
never touched, and the BOOTSEL drive (and the installer) always recover it.

Toolbelt says why it cannot start an RP2350 app (`src/tb_rp2350.c`): built
for the RISC-V cores, or for the RP2040; hashed or signed (its blocks cannot
change); loaded into RAM by the boot ROM (a load map); carrying a partition
table; starting somewhere other than its vector table; its blocks not
forming a loop inside the image.

## Copying an app

Starting another app copies its file into the active area, exactly as
built except its first 256 bytes (Toolbelt's boot2; on the RP2350 its last
boot block's link, and Toolbelt's block after it), then restarts into it.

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
tells the two apart by bcdDevice, `0x1Mmm` for Toolbelt M.mm (0x1104 for
1.4; Müsli's are below 0x1000; Toolbench's tools `0x2Mmm`), or by the product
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
| `src/tb_image.c` | reading an app's `.uf2` or `.bin`, its binary info, the checks (for the board's chip) |
| `src/tb_rp2350.c` | the RP2350's boot blocks: an app's loop, Toolbelt's block in it |
| `src/tb_copy.c` | copying an image into the active area |
| `src/tb_disk.c` | the drive's 512-byte sectors on flash, with the 4 KB write cache |
| `src/tb_sys.c`, `diskio.c` | the drive on FatFs: making it, `CONFIG.TXT`, `apps/`, switching, keep-data, `INFO.TXT` |
| `src/tb_state.c` | the state sector |
| `src/tb_config.c` | `CONFIG.TXT` |
| `src/tb_menu.c` | the menu, as a state machine (docs/menu.md) |
| `src/tb_menu_vt.c` | the full-screen menu's layout |
| `lib/tbui/` | the terminal side: colours, themes, lines, boxes, keys, `ui = auto` (shared with Toolbench) |
| `src/tb_boot.c`, `tb_early.c` | the decision at a reset, and the entry before the C runtime |
| `src/main.c`, `usb.c`, `tb_flash_rp2040.c` | the firmware: the loop, LEDs, BOOTSEL, USB serial and drive, flash (both chips) |
| `src/toolbelt.ld.in`, `toolbelt_rp2350.ld.in` | Toolbelt linked at the top of the flash, its entry table first |
| `boot2/` | Toolbelt's boot2 on the RP2040 (the SDK's, with another jump) |
| `installer/` | `toolbelt-BOARD.uf2` |
| `boards/` | one file per board |

Everything but the last three rows of `src/` is portable C, built and
tested on a computer (`test/`).
