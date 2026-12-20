# Apps for the tests

Real app images, used by the host tests (`test/tb_test.c`) and the
emulator tests (`test/emu/`) only. They are not part of Toolbelt and are not
in its releases.

They are copies of the files in
[machdyne/werkzeug](https://github.com/machdyne/werkzeug)'s `firmware/` at
commit 4efe796, where Toolbelt began:

| File | What | Built for | Source |
|---|---|---|---|
| `dirtyJtag.uf2` | DirtyJTAG, a USB JTAG adapter (Machdyne's pins) | `pico` | [machdyne/pico-dirtyJtag](https://github.com/machdyne/pico-dirtyJtag) |
| `dirtyJtag_alt.uf2` | the same, for a straight-through cable on the GPIO header | `machdyne_werkzeug` | as above |
| `dirtyJtag_orig.uf2` | an earlier build | `pico` | as above |
| `musli.uf2` | dev_musli, for using the Werkzeug with ldprog | `machdyne_werkzeug` | [machdyne/musli](https://github.com/machdyne/musli/tree/main/firmware/dev_musli) |
| `micropython.uf2` | MicroPython for the Werkzeug, with a data area declared | `machdyne_werkzeug` | [micropython.org](https://micropython.org/) |

And one built for these tests, the RP2350's (Toolbelt on the Pico 2):

| File | What | Built for | Source |
|---|---|---|---|
| `blink_pico2.uf2` | a blinking LED, the Pico SDK 2.1.0 | `pico2` (`rp2350-arm-s`) | `blink_pico2/` (here; the same license as Toolbelt) |

Each is under its own project's license. The tests use them for what is in
them (binary info, sizes, data areas, how their blocks are laid out), not
for what they do; the emulator starts DirtyJTAG and Müsli and checks only
that they run.
