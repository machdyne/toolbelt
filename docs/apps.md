# Apps

An app is any RP2040 firmware as its project publishes it: a `.uf2` (or a
`.bin` from the start of flash) copied into the drive's `apps/` folder.

## What Toolbelt checks

Before it lists an app as runnable (`src/tb_image.c`), Toolbelt checks that
it is:

- **RP2040 code**, in a UF2 with the RP2040's family ID (an RP2350 UF2: "no
  RP2040 code in it");
- **built for the start of flash** (0x10000000), as nearly every app is;
- started by **the Pico SDK's flash set-up code** (boot2): a valid one for
  any flash chip, with its checksum, jumping to the app at 0x10000100;
- followed by **a vector table** (a stack pointer in RAM, a reset handler
  in the image);
- **not larger than the active area**: a quarter of the flash (256 KB on
  1 MB, 512 KB on 2 MB, 1 MB on 4 MB, 2 MB on 8 MB, 4 MB on 16 MB);
- keeping **any flash data of its own** in whole 4 KB sectors, inside the
  active area, after its own code.

The menu lists an app that fails with the reason in place of its size, and
`INFO.TXT` has the same.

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

An app's flash routines work as usual under Toolbelt: they call the flash
set-up code at the start of the flash to turn fast reads back on, and
Toolbelt's returns exactly as the SDK's does.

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

Toolbelt's flash set-up code jumps to Toolbelt, at the top of the flash,
where the SDK's jumps to the app. An app can look for that address in the
first 256 bytes of the flash:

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

Machdyne BASIC uses this to keep away from the drive when it finds old
files of its own in the upper half of the flash.
