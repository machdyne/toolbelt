# Changes

## 1.5 (2026-12)

- **The RP2350**: the Raspberry Pi Pico 2 and Pico 2 W (`toolbelt-pico2.uf2`,
  `toolbelt-pico2_w.uf2`), and any RP2350 board (`TB_PICO_PLATFORM
  rp2350-arm-s` in its board file). The same layout, the same drive, the
  same menu and the same rules for apps as on the RP2040: an app runs at
  the start of the flash exactly as built, so apps that keep data in flash
  (MicroPython, Machdyne BASIC) work unchanged. The RP2350 has no boot2:
  Toolbelt adds a boot block after each app it copies and leads the app's
  loop of boot blocks to it, so the boot ROM enters Toolbelt first
  (docs/design.md, "The RP2350"). Arm apps only; Toolbelt says why it
  cannot start a RISC-V app, a hashed or signed one, or another chip's.
  Built and host-tested; not yet run on a board (rp2040js has no RP2350).
- Apps for the other chip are named as such ("built for the RP2350 (this
  board has an RP2040)") rather than "no RP2040 code".
- The menu's `b`: "the chip's bootloader".

## 1.4 (2026-12)

- Apps say what they are: the menu shows an app's program description
  (from its own `.uf2`, the Pico SDK's binary info) under the list, so
  "machprog" or "dev_musli" comes with a line saying what it does. `A`
  (or `about NAME`) shows its about page: the description, its URL and its
  feature lines (how to use it). `INFO.TXT` and the plain menu have them
  too. Nothing else to copy: an app sets them when it is built
  (docs/apps.md, "Saying what an app is").
- The details box is a line shorter for the facts: program and version,
  size, board, data area.

## 1.3 (2026-12)

- `lib/tbui`: the menu's terminal side (the screen, themes, lines, keys and
  `ui = auto`'s questions to the terminal) is now a library, shared with
  [Toolbench](https://github.com/machdyne/toolbench)'s tools, which include
  Toolbelt as a git submodule. Toolbelt's menu is built on it and behaves
  as in 1.2.
- `lib/tbui` also reads the Left, Right and Delete keys, for the tools;
  Toolbelt's menu ignores them, as before.

## 1.2 (2026-12)

- `r` (read `apps/` again) no longer drops the full-screen menu to plain
  text: the look the terminal got, or that `ui ...` chose, stays, and so
  does the chosen app. A change to `ui` in `CONFIG.TXT` takes effect at `r`.
- Releases: a release drafted on GitHub is published when the workflow adds
  its files; CI no longer fails when the runners' Microsoft package
  repository does.

## 1.1 (2026-12)

The first release from its own repository: Toolbelt for any RP2040 board.

- Boards: the Machdyne Werkzeug (1 and 4 MB) and the Raspberry Pi Pico
  (2, 4, 8 and 16 MB); a new board is one file in `boards/`. One installer
  per board picks the Toolbelt for the flash it finds.
- A full-screen menu: arrow keys, Enter, `1`-`9`, single-key commands, the
  chosen app's details, a countdown bar; five themes in the Eurasian jay's
  colours (`theme = midnight` by default). `ui = auto` asks the terminal
  what it can show: 256 colours and Unicode lines, 16 colours and ASCII
  lines (minicom, the Linux console), or the plain text menu (scripts).
  Typed commands still work.
- USB ID 2E8A:1025 on every board (bcdDevice 0x1Mmm for Toolbelt M.mm).
- The drive's label is in its boot sector too (`fsck.fat` is clean).
- Tests on a computer and in an RP2040 emulator; releases built by GitHub
  Actions.

## 1.0

Werkzeug Toolbelt, in [machdyne/werkzeug](https://github.com/machdyne/werkzeug).
