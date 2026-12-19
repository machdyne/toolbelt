# tbui

The terminal side of Toolbelt's full-screen menu, as a library: the 80x24
screen in the Eurasian jay's colours (five themes, each 256-colour code over
a 16-colour fallback), lines in Unicode, DEC's set or ASCII, boxes, the
title bar and the key footer; keys from escape sequences; and `ui = auto`,
which asks the terminal what it can show (`docs/menu.md`).

Toolbelt's menu (`src/tb_menu.c`, `src/tb_menu_vt.c`) is built on it, and
so are the [Toolbench](https://github.com/machdyne/toolbench) apps, which
include Toolbelt as a git submodule for it. It has no hardware in it: give
it an output function, the time and the bytes that come in (`tbui.h`).
