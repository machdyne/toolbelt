/*
 * Toolbelt: where everything is in the flash (docs/design.md, "Flash
 * layout"). One rule for every flash size from 1 MB to 16 MB:
 *
 *   active area        0 .. flash/4               the app that runs
 *   the drive (FAT12)  flash/4 .. flash - 128 KB  the apps' files
 *   Toolbelt           flash - 128 KB, 124 KB
 *   Toolbelt's state   flash - 4 KB, one sector
 *
 *              1 MB      2 MB      4 MB      8 MB      16 MB
 *   active     256 KB    512 KB    1 MB      2 MB      4 MB
 *   drive      640 KB    1.4 MB    2.9 MB    5.9 MB    11.9 MB
 *   Toolbelt   0x0E0000  0x1E0000  0x3E0000  0x7E0000  0xFE0000
 *
 * (The 1 MB and 4 MB layouts are the ones Toolbelt 1.0 used on Werkzeug.)
 *
 * Offsets are from the start of the flash (the XIP address minus
 * TB_XIP_BASE). Portable: no Pico SDK, so the host tests use it too.
 */

#ifndef TB_LAYOUT_H
#define TB_LAYOUT_H

#include <stdint.h>

#define TB_XIP_BASE     0x10000000u
#define TB_SECTOR       4096u       /* the flash's erase sector */
#define TB_PAGE         256u        /* the flash's program page */

#define TB_FLASH_MIN    (1u << 20)
#define TB_FLASH_MAX    (16u << 20) /* the RP2040's XIP window */
#define TB_TOP          0x20000u    /* Toolbelt and its state, at the top */
#define TB_SIZE         0x1F000u    /* Toolbelt's code, 124 KB */

/* the layout of a flash of f bytes (a power of two, 1 to 16 MB) as an
 * initializer, so a build for one size has it as constants */
#define TB_LAYOUT_INIT(f) {                                                 \
	(f), (f) / 4, (f) / 4, (f) - TB_TOP - (f) / 4, (f) - TB_TOP, TB_SIZE,   \
	(f) - TB_SECTOR }

struct tb_layout {
	uint32_t flash;         /* bytes */
	uint32_t active;        /* the active area: 0 .. active */
	uint32_t drive_off, drive_size;
	uint32_t tb_off, tb_size;
	uint32_t state_off;     /* one sector */
};

/* the flash size from the JEDEC ID's capacity byte (2^cap bytes); 0 if
 * not one Toolbelt has a layout for */
static inline uint32_t tb_flash_from_cap(uint8_t cap) {
	if (cap < 20 || cap > 24) return 0;
	return 1u << cap;
}

/* the layout for a flash of the given size; 0, or -1 if not a size
 * Toolbelt knows */
static inline int tb_layout_for(uint32_t flash, struct tb_layout *l) {
	if (flash < TB_FLASH_MIN || flash > TB_FLASH_MAX || (flash & (flash - 1))) return -1;
	const struct tb_layout r = TB_LAYOUT_INIT(flash);
	*l = r;
	return 0;
}

/* "4 MB" */
static inline const char *tb_layout_name(const struct tb_layout *l) {
	switch (l->flash >> 20) {
	case 1: return "1 MB";
	case 2: return "2 MB";
	case 4: return "4 MB";
	case 8: return "8 MB";
	case 16: return "16 MB";
	default: return "?";
	}
}

#endif
