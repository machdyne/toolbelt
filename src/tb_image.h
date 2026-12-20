/*
 * Toolbelt: an app's image, read from its file on the drive (a
 * .uf2 or a .bin), and whether Toolbelt can run it (docs/apps.md).
 *
 * A .uf2 is a series of 512-byte blocks, each carrying up to 256 bytes for
 * one flash address; a .bin is the image itself, from the start of flash.
 * The image must be built for the chip Toolbelt runs on and for the start
 * of flash (0x10000000): on the RP2040 with the Pico SDK's standard flash
 * set-up code (boot2), on the RP2350 for its Arm cores (the boot ROM's
 * IMAGE_DEF says so). It must fit the active area and keep any data of its
 * own inside the active area. Its name, version and
 * data areas come from the Pico SDK's binary info in the image (what
 * `picotool info` shows).
 */

#ifndef TB_IMAGE_H
#define TB_IMAGE_H

#include <stdint.h>

/* a file: read len bytes at off; returns 0, or -1 */
struct tb_file {
	void *ctx;
	uint32_t size;
	int (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
};

enum tb_kind { TB_KIND_UF2, TB_KIND_BIN };

/* the chip Toolbelt runs on: its apps' UF2 family, its checks (tb_image.c:
 * the build's own chip; the host tests set it) */
enum tb_chip { TB_CHIP_RP2040, TB_CHIP_RP2350 };
extern enum tb_chip tb_chip;

#define TB_UF2_FAMILY_RP2040    0xE48BFF56u
#define TB_UF2_FAMILY_ABSOLUTE  0xE48BFF57u     /* the RP2350's: an image's first block (erratum E10) */
#define TB_UF2_FAMILY_RP2350_ARM_S 0xE48BFF59u
#define TB_UF2_FAMILY_RP2350_RISCV 0xE48BFF5Au
#define TB_UF2_FAMILY_RP2350_ARM_NS 0xE48BFF5Bu
#define TB_MAX_AREAS            2

struct tb_area { uint32_t off, size; };   /* flash offsets */

/* what an app says about itself, in the Pico SDK's binary info (docs/apps.md,
 * "Saying what an app is"): pico_set_program_description, _url, and
 * bi_program_feature lines */
#define TB_DESC_MAX 96
#define TB_URL_MAX 96
#define TB_FEAT_MAX 400

struct tb_image {
	const struct tb_file *f;
	enum tb_kind kind;
	uint32_t end;               /* flash offset after the last byte of the image */
	uint32_t span;              /* ... and of what Toolbelt adds (RP2350: its boot block) */
	uint32_t blocks;            /* UF2: blocks for the chip's flash */
	uint32_t first;             /* UF2: the file's block index of the first of them */
	int sequential;             /* UF2: block first + i holds address 0x10000000 + 256 i */
	char name[40];              /* program name (or the file's name, set by the caller) */
	char version[40];
	char board[32];
	char desc[TB_DESC_MAX];     /* what it is: the program description (one line) */
	char url[TB_URL_MAX];       /* the program URL */
	char feat[TB_FEAT_MAX];     /* the program features, one a line ('\n' after each) */
	struct tb_area data[TB_MAX_AREAS];  /* declared data areas (block devices) */
	int ndata;
	int ok;                     /* 1: Toolbelt can run it */
	const char *why;            /* if not: why (static text) */
};

/* Open and check an image; data areas the image does not declare can be
 * given (from CONFIG.TXT). Returns 0 if the file was readable (then
 * im->ok says whether it can run, im->why why not), or -1. */
int tb_image_open(struct tb_image *im, const struct tb_file *f, enum tb_kind kind,
                  uint32_t active_size, const struct tb_area *extra);

/* read len bytes of the image at flash offset off (bytes the file does not
 * hold read as 0xFF); returns 0, or -1 */
int tb_image_read(const struct tb_image *im, uint32_t off, void *buf, uint32_t len);

/* every piece of the image in file order: fn(ctx, flash offset, bytes, len);
 * stops at the first non-zero return of fn and returns it; -1: read error */
int tb_image_each(const struct tb_image *im,
                  int (*fn)(void *ctx, uint32_t off, const uint8_t *buf, uint32_t len),
                  void *ctx);

#endif
