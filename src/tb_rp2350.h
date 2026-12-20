/*
 * Toolbelt on the RP2350: the boot ROM's blocks (docs/design.md, "The
 * RP2350"). Portable: no Pico SDK, so the host tests use it too.
 *
 * The RP2350 has no boot2. Its boot ROM looks in the first 4 KB of the flash
 * for a block, follows the loop of blocks it links to, and boots the last
 * valid IMAGE_DEF in the loop. An app keeps its own loop (the Pico SDK's:
 * one block near the start, often one at the end). Toolbelt copies the app
 * unchanged and appends one block after it, an IMAGE_DEF whose VECTOR_TABLE
 * item names Toolbelt's entry table: the last block of the app's loop links
 * to it, and it links back to the first. The boot ROM then enters Toolbelt
 * (the stack and start address from that table), and Toolbelt starts the
 * app as the boot ROM would have: its vector table at 0x10000000.
 *
 * The entry table is at the start of Toolbelt's area, the same for every
 * Toolbelt version, so an app copied by one still boots after Toolbelt is
 * updated (the RP2040's boot2 jumps to the same place).
 */

#ifndef TB_RP2350_H
#define TB_RP2350_H

#include <stdint.h>
#include "tb_image.h"
#include "tb_layout.h"

#define TB_RP2350_BLOCK_START   0xFFFFDED3u
#define TB_RP2350_BLOCK_END     0xAB123579u
#define TB_RP2350_BLOCK_SIZE    28u         /* Toolbelt's block, bytes (7 words) */
/* the image type of Toolbelt's block: an executable, Secure, Arm, RP2350 */
#define TB_RP2350_IMAGE_TYPE    0x1021u

/* Toolbelt's entry table (stack pointer, entry address), from the start of
 * the flash: the start of Toolbelt's area (tb_layout.h) */
#define TB_RP2350_ENTRY_OFF(flash)  ((flash) - TB_TOP)

/* where an app's loop is, and where Toolbelt's block goes */
struct tb_rp2350_loop {
	uint32_t first;         /* offset of the loop's first block (in the first 4 KB) */
	uint32_t last;          /* offset of its last (the one that links back to the first) */
	uint32_t link;          /* offset of the last block's link word */
	uint32_t block;         /* where Toolbelt's block goes: after the image, word aligned */
	int blocks;             /* in the app's loop */
};

/* Check an RP2350 app's block loop and plan Toolbelt's block; NULL, or why
 * it cannot be started this way (static text). */
const char *tb_rp2350_loop(const struct tb_image *im, struct tb_rp2350_loop *lp);

/* Toolbelt's block for this loop (TB_RP2350_BLOCK_SIZE bytes), its entry
 * table at XIP address `vt`; and the last app block's new link word. */
void tb_rp2350_block(const struct tb_rp2350_loop *lp, uint32_t vt, uint8_t *out, uint32_t *new_link);

/* A block: START, IMAGE_TYPE, VECTOR_TABLE (vt), LAST, link, END; little-endian */
static inline void tb_rp2350_make_block(uint8_t *o, uint32_t vt, int32_t link) {
	const uint32_t w[7] = {
		TB_RP2350_BLOCK_START,
		0x42u | 1u << 8 | TB_RP2350_IMAGE_TYPE << 16,  /* IMAGE_TYPE, 1 word */
		0x03u | 2u << 8, vt,                            /* VECTOR_TABLE, 2 words */
		0xFFu | 3u << 8,                                /* LAST: 3 words of items */
		(uint32_t)link,
		TB_RP2350_BLOCK_END,
	};
	for (int i = 0; i < 7; i++)
		for (int k = 0; k < 4; k++) o[4 * i + k] = (uint8_t)(w[i] >> (8 * k));
}

/* A boot block alone, for sector 0 when no app is there (the installer's,
 * and Toolbelt's while it copies an app): a loop of one block entering
 * Toolbelt. TB_RP2350_BLOCK_SIZE bytes. */
static inline void tb_rp2350_stub(uint32_t vt, uint8_t *out) { tb_rp2350_make_block(out, vt, 0); }

#endif
