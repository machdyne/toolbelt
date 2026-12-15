# Pico SDK board files

A board the Pico SDK does not know yet gets its SDK board file here, as
`NAME.h` (the format of the SDK's own, in `src/boards/include/boards/`),
and `set(TB_PICO_BOARD NAME)` in its `boards/NAME.cmake`. CMake looks here
before the SDK's own directory. See [docs/boards.md](../../docs/boards.md).

The boards in `boards/` today use the SDK's own files (`pico`,
`machdyne_werkzeug`), so this directory is empty.
