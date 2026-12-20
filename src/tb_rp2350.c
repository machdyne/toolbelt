/*
 * Toolbelt on the RP2350: an app's block loop, and Toolbelt's block in it
 * (tb_rp2350.h).
 */

#include <string.h>
#include "tb_rp2350.h"

/* items (the Pico SDK's boot/picobin.h) */
#define ITEM_IMAGE_TYPE         0x42
#define ITEM_VECTOR_TABLE       0x03
#define ITEM_ENTRY_POINT        0x44
#define ITEM_ROLLING_WINDOW     0x05
#define ITEM_LOAD_MAP           0x06
#define ITEM_HASH_DEF           0x47
#define ITEM_SIGNATURE          0x09
#define ITEM_PARTITION_TABLE    0x0A
#define ITEM_HASH_VALUE         0x4B
#define ITEM_LAST               0xFF
#define MAX_BLOCK               640         /* the boot ROM's largest block, bytes */
#define TBYB                    0x8000      /* IMAGE_TYPE: "try before you buy" */

static uint32_t le32(const uint8_t *p) {
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* the block at off: its items, checked; *link: the offset of its link word;
 * NULL, or why not */
static const char *block(const struct tb_image *im, uint32_t off, uint32_t *link, int *image_defs) {
	static uint8_t b[MAX_BLOCK];
	uint32_t n = MAX_BLOCK;
	if (off + 16 > im->end) return "its boot blocks lead outside the image";
	if (off + n > im->end) n = (im->end - off) & ~3u;
	if (tb_image_read(im, off, b, n)) return "unreadable";
	if (le32(b) != TB_RP2350_BLOCK_START) return "its boot blocks lead nowhere (no block where one should be)";
	uint32_t at = 4;
	while (at + 4 <= n) {
		uint8_t type = b[at];
		uint32_t size = (type & 0x80) ? (uint32_t)(b[at + 1] | b[at + 2] << 8) : b[at + 1];
		if (type == ITEM_LAST) {
			if (size != at / 4 - 1 || at + 12 > n || le32(b + at + 8) != TB_RP2350_BLOCK_END)
				return "a boot block is malformed";
			*link = off + at + 4;
			return NULL;
		}
		if (!size) return "a boot block is malformed";
		switch (type) {
		case ITEM_IMAGE_TYPE:
			(*image_defs)++;
			if (b[at + 3] & (TBYB >> 8)) return "marked \"try before you buy\" (an update to confirm)";
			break;
		case ITEM_HASH_DEF: case ITEM_HASH_VALUE: case ITEM_SIGNATURE:
			return "hashed or signed (its boot blocks cannot be changed)";
		case ITEM_LOAD_MAP:
			return "loaded into RAM by the boot ROM (a load map)";
		case ITEM_PARTITION_TABLE:
			return "carries a partition table";
		case ITEM_ENTRY_POINT: case ITEM_VECTOR_TABLE:
			return "starts somewhere other than its vector table at 0x10000000";
		case ITEM_ROLLING_WINDOW:
			if (at + 8 <= n && le32(b + at + 4)) return "runs mapped elsewhere (a rolling window)";
			break;
		default:
			break;
		}
		at += 4 * size;
	}
	return "a boot block is malformed";
}

const char *tb_rp2350_loop(const struct tb_image *im, struct tb_rp2350_loop *lp) {
	static uint8_t first4k[4096];
	memset(lp, 0, sizeof *lp);
	uint32_t n = im->end < sizeof first4k ? im->end & ~3u : sizeof first4k;
	if (tb_image_read(im, 0, first4k, n)) return "unreadable";
	uint32_t first = 0xFFFFFFFFu;
	for (uint32_t i = 0; i + 4 <= n; i += 4)
		if (le32(first4k + i) == TB_RP2350_BLOCK_START) { first = i; break; }
	if (first == 0xFFFFFFFFu) return "no RP2350 boot block (IMAGE_DEF) in its first 4 KB: the boot ROM would not run it";

	int image_defs = 0;
	uint32_t off = first;
	for (int k = 0; k < 255; k++) {
		uint32_t link;
		const char *why = block(im, off, &link, &image_defs);
		if (why) return why;
		uint8_t w[4];
		if (tb_image_read(im, link, w, 4)) return "unreadable";
		int32_t rel = (int32_t)le32(w);
		uint32_t next = off + (uint32_t)rel;
		lp->blocks = k + 1;
		if (next == first) {
			if (!image_defs) return "no IMAGE_DEF among its boot blocks";
			lp->first = first;
			lp->last = off;
			lp->link = link;
			lp->block = (im->end + 3) & ~3u;
			return NULL;
		}
		if (rel == 0 || (rel & 3) || next >= im->end) return "its boot blocks do not form a loop";
		off = next;
	}
	return "its boot blocks do not form a loop";
}

void tb_rp2350_block(const struct tb_rp2350_loop *lp, uint32_t vt, uint8_t *out, uint32_t *new_link) {
	tb_rp2350_make_block(out, vt, (int32_t)(lp->first - lp->block));
	*new_link = lp->block - lp->last;
}
