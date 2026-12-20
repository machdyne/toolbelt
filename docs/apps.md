# Apps

An app is any firmware for the board's chip (RP2040 or RP2350) as its
project publishes it: a `.uf2` (or a `.bin` from the start of flash) copied
into the drive's `apps/` folder.

## What Toolbelt checks

Before it lists an app as runnable (`src/tb_image.c`), Toolbelt checks that
it is:

- **for the board's chip**, in a UF2 with that chip's family ID (another
  chip's: "built for the RP2350 (this board has an RP2040)", and the other
  way round);
- **built for the start of flash** (0x10000000), as nearly every app is;
- on the **RP2040**: started by **the Pico SDK's flash set-up code**
  (boot2): a valid one for any flash chip, with its checksum, jumping to the
  app at 0x10000100, followed by **a vector table** (a stack pointer in RAM,
  a reset handler in the image);
- on the **RP2350**: **a vector table** at the start, and the boot ROM's
  **boot blocks** in order: an IMAGE_DEF in the first 4 KB saying "an
  executable for the RP2350's Arm cores" (not RISC-V), its blocks forming a
  loop inside the image, none of them hashed or signed, with no load map,
  partition table, entry point or vector table of its own (Toolbelt adds a
  block to the loop, below). The Pico SDK's apps for `pico2` are like this;
- **not larger than the active area**: a quarter of the flash (256 KB on
  1 MB, 512 KB on 2 MB, 1 MB on 4 MB, 2 MB on 8 MB, 4 MB on 16 MB);
- keeping **any flash data of its own** in whole 4 KB sectors, inside the
  active area, after its own code (on the RP2350 after the 28 bytes
  Toolbelt adds after it, too).

The menu lists an app that fails with the reason in place of its size, and
`INFO.TXT` has the same.

## Saying what an app is

The program name says which app it is; it doesn't say what it does
("machprog", "dev_musli"). An app says that in its own `.uf2`, in the Pico
SDK's binary info, and the menu shows it: the description under the list,
the rest on the app's about page (`A`, or `about NAME`), and all of it in
`INFO.TXT`. `picotool info` shows the same fields.

| Binary info | Set with | Toolbelt shows |
|---|---|---|
| program description | `pico_set_program_description(TARGET "...")` in CMake, or `bi_decl(bi_program_description("..."))` | the line under the list; keep it under 74 characters (the first 95 are kept) |
| program URL | `pico_set_program_url(TARGET "...")`, or `bi_program_url` | the about page |
| program features | `bi_decl(bi_program_feature("..."))`, any number | the about page, a line each: how to use it |

For example, Toolbench's bridge:

```c
#include "pico/binary_info.h"

bi_decl(bi_program_description("USB to UART bridge: up to 4 serial ports, on any pins"));
bi_decl(bi_program_url("https://github.com/machdyne/toolbench (docs/bridge.md)"));
bi_decl(bi_program_feature("The speed and format follow the program that opens the port"));
bi_decl(bi_program_feature("Serial ports 2 to 5 (ACM1 to ACM4): UART ports 1 to 4"));
bi_decl(bi_program_feature("First serial port (ACM0): the settings: pins, speed, format"));
```

Write each feature line so it stands on its own: a short instruction or
fact, under 70 characters. The image lists them in the order the linker
put them, which Toolbelt keeps; with GCC that is the reverse of the order
in one C file (as above, declared bottom up). The SDK adds some itself
("USB stdin / stdout" when an app uses USB stdio), which say something
useful too.

What makes a good description: what the app is, as someone choosing from
the list needs to know it. "USB to UART bridge: up to 4 serial ports" says
it; "Toolbench bridge" doesn't. Apps that declare nothing show "It does not
say what it is" and their name, version and board as before.

## Apps known to work

| App | Notes |
|---|---|
| Pico SDK apps (`blink`, `hello_usb`, ...) | as built: they keep no flash data |
| DirtyJTAG (Machdyne's fork; Pico and Werkzeug builds) | for openFPGALoader |
| Müsli (`dev_musli`) | for ldprog |
| MicroPython, Werkzeug build | its files: 384 KB at 0x0A0000, declared: on flash of 4 MB or more, kept with `keep-data` |
| Machdyne BASIC, Werkzeug (2026-12 and later) | its files right after its code, declared; `-DWZ_FLASH_1MB=ON` builds it for 1 MB boards |

**Not**, because their files are at the end of the flash, where the drive
is: MicroPython's official Pico build (about 1.4 MB of files on a 2 MB
Pico), CircuitPython, and Machdyne BASIC for the Werkzeug before Toolbelt
support (recognized by its program name, `werkzeug`, with no data area
declared). A build of them that keeps its files in the active area and
declares them would run.

The tests use real images of the Werkzeug apps above (`test/apps/`).
Reports of other apps, working or not, are welcome: open an issue with the
app, the board and what `i` says.

## Apps with their own data

An app that writes to the flash must say where, so Toolbelt can check that
it stays out of the drive and keep the data while another app runs. The
Pico SDK's binary info has a declaration for it (any tag; MicroPython uses
its own):

```c
#include "pico/binary_info.h"

// 64 KB of data at 256 KB: inside the active area of a 2 MB board and
// larger, after the app's code
bi_decl(bi_block_device(BINARY_INFO_MAKE_TAG('M', 'Y'), "my data",
                        XIP_BASE + 0x40000, 64 * 1024, NULL,
                        BINARY_INFO_BLOCK_DEV_FLAG_READ |
                        BINARY_INFO_BLOCK_DEV_FLAG_WRITE |
                        BINARY_INFO_BLOCK_DEV_FLAG_PT_NONE));
```

`picotool info -a app.uf2` shows it. For an app that does not declare its
data, `CONFIG.TXT` can: `data.app.uf2 = 0x040000 64K`.

With `keep-data = on` (the default), Toolbelt saves the area to
`data/APP.bin` when another app is started, only if it changed and through
a temporary file, and puts it back when the app returns. With no saved
copy, the area starts erased. Only the first area an app declares is kept.

An app's flash routines work as usual under Toolbelt. On the RP2040 they
call the flash set-up code at the start of the flash to turn fast reads
back on, and Toolbelt's returns exactly as the SDK's does. On the RP2350
the app runs where it was built to, not mapped, so its flash addresses are
the chip's own; its flash routines use what the boot ROM set up, as without
Toolbelt.

**Choosing a place:** right after the app's code, rounded up to 4 KB, and
small enough to fit the active area of the smallest flash the app is meant
for. The flash size the SDK is told (`PICO_FLASH_SIZE_BYTES`) must cover the
area: the SDK's flash routines stop at a write beyond it.

## Going back to the menu

An app can restart into Toolbelt's menu, held open (as RESET twice does):

```c
#include "hardware/structs/watchdog.h"
#include "hardware/regs/watchdog.h"

void back_to_toolbelt(void) {
    watchdog_hw->scratch[0] = 0x544D4E55;     // "UNMT"
    watchdog_hw->scratch[1] = ~0x544D4E55u;
    watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;
    for (;;) ;
}
```

Without Toolbelt the same code just restarts the app.

## Was it started by Toolbelt?

On the RP2040, Toolbelt's flash set-up code jumps to Toolbelt, at the top
of the flash, where the SDK's jumps to the app. An app can look for that
address in the first 256 bytes of the flash:

```c
#include <stdbool.h>
#include "hardware/regs/addressmap.h"

bool toolbelt_present(void) {
    const uint32_t *boot2 = (const uint32_t *)XIP_BASE;
    for (int i = 0; i < 63; i++)
        for (uint32_t mb = 1; mb <= 16; mb *= 2)
            if (boot2[i] == XIP_BASE + (mb << 20) - 0x20000) return true;
    return false;
}
```

On the RP2350, the app's loop of boot blocks leads to Toolbelt's, whose
VECTOR_TABLE item names the same address (Toolbelt's entry table): an app
can follow its loop from the first block in its first 4 KB and look for it.
Toolbench's `lib/tbn/tbn_boot.h` does both, portably.

Machdyne BASIC uses this to keep away from the drive when it finds old
files of its own in the upper half of the flash.
