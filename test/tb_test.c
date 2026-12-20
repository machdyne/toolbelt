/*
 * Toolbelt: host tests of everything that does not need a board (make -C
 * test). The images are real apps as published (test/apps/: DirtyJTAG,
 * Müsli and MicroPython for Machdyne's Werkzeug; README.md there).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "simflash.h"
#include "tb_layout.h"
#include "tb_crc.h"
#include "tb_image.h"
#include "tb_rp2350.h"
#include "tb_copy.h"
#include "tb_disk.h"
#include "tb_state.h"
#include "tb_config.h"
#include "tb_menu.h"
#include "vt.h"
#include "tb_boot.h"
#include "tb_sys.h"
#include "tb_board.h"

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKF(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- files in memory ------------------------------------------------------ */

struct mem { uint8_t *p; uint32_t n; };

static struct mem load(const char *path) {
	struct mem m = { 0, 0 };
	FILE *f = fopen(path, "rb");
	if (!f) { printf("cannot open %s\n", path); exit(2); }
	fseek(f, 0, SEEK_END);
	m.n = (uint32_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	m.p = malloc(m.n);
	if (fread(m.p, 1, m.n, f) != m.n) exit(2);
	fclose(f);
	return m;
}

static int mem_read(void *ctx, uint32_t off, void *buf, uint32_t len) {
	struct mem *m = ctx;
	if (off + len > m->n) return -1;
	memcpy(buf, m->p + off, len);
	return 0;
}

static struct tb_file memfile(struct mem *m) {
	struct tb_file f = { m, m->n, mem_read };
	return f;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* the image of a UF2 as a .bin (from the start of flash) */
static struct mem uf2_to_bin(struct mem u) {
	uint32_t end = 0;
	for (uint32_t i = 0; i < u.n; i += 512) {
		uint32_t a = le32(u.p + i + 12) - TB_XIP_BASE, n = le32(u.p + i + 16);
		if (a + n > end) end = a + n;
	}
	struct mem b = { malloc(end), end };
	memset(b.p, 0xFF, end);
	for (uint32_t i = 0; i < u.n; i += 512)
		memcpy(b.p + le32(u.p + i + 12) - TB_XIP_BASE, u.p + i + 32, le32(u.p + i + 16));
	return b;
}

static struct mem copy_mem(struct mem m) {
	struct mem c = { malloc(m.n), m.n };
	memcpy(c.p, m.p, m.n);
	return c;
}

/* Toolbelt's flash set-up code for a test: a stock one whose exit goes to
 * Toolbelt (as the real one does), its CRC fixed */
static void make_boot2(const struct mem *stock, uint32_t tb_off, uint8_t out[256]) {
	memcpy(out, stock->p + 32, 256);
	for (int i = 0; i + 4 <= 252; i += 4)
		if (le32(out + i) == TB_XIP_BASE + 0x100) put32(out + i, TB_XIP_BASE + tb_off);
	put32(out + 252, tb_boot2_crc(out));
}

#define FW "apps/"

/* the 4 MB and 1 MB layouts, where the tests need one (main() sets them) */
static struct tb_layout tb_layout_4m, tb_layout_1m;
static const char *images[] = { "dirtyJtag.uf2", "dirtyJtag_alt.uf2", "dirtyJtag_orig.uf2",
                                 "musli.uf2", "micropython.uf2" };
#define NIMG 5

/* ---- CRCs ---------------------------------------------------------------- */

static void test_crc(void) {
	CHECK(tb_crc32(0, "123456789", 9) == 0xCBF43926u);
	CHECK(tb_crc32(tb_crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);
	for (int i = 0; i < NIMG; i++) {
		char p[64];
		snprintf(p, sizeof p, FW "%s", images[i]);
		struct mem u = load(p);
		CHECKF(tb_boot2_valid(u.p + 32), "%s: its boot2's CRC", images[i]);
		u.p[32 + 10] ^= 1;
		CHECK(!tb_boot2_valid(u.p + 32));
		free(u.p);
	}
}

/* ---- images --------------------------------------------------------------- */

static void test_images(void) {
	static const uint32_t kb[NIMG] = { 29, 28, 24, 27, 324 };
	for (int i = 0; i < NIMG; i++) {
		char p[64];
		snprintf(p, sizeof p, FW "%s", images[i]);
		struct mem u = load(p), b = uf2_to_bin(u);
		struct tb_file fu = memfile(&u), fb = memfile(&b);
		struct tb_image iu, ib;
		CHECK(tb_image_open(&iu, &fu, TB_KIND_UF2, tb_layout_4m.active, 0) == 0);
		CHECKF(iu.ok, "%s: %s", images[i], iu.why);
		CHECK(iu.sequential);
		CHECKF(iu.end / 1024 == kb[i], "%s: %u KB", images[i], (unsigned)(iu.end / 1024));
		CHECKF(iu.name[0], "%s: no name", images[i]);
		printf("  %-20s %-12s %-44s %-20s %4u KB", images[i], iu.name, iu.version, iu.board,
		       (unsigned)(iu.end / 1024));
		for (int k = 0; k < iu.ndata; k++)
			printf("  data 0x%06X %u KB", (unsigned)iu.data[k].off, (unsigned)(iu.data[k].size / 1024));
		printf("\n");
		if (iu.desc[0] || iu.url[0] || iu.feat[0])
			printf("    says: \"%s\" %s | %s\n", iu.desc, iu.url, iu.feat);
		/* what they say about themselves: the SDK's feature lines */
		if (!strcmp(images[i], "musli.uf2")) CHECK(!strcmp(iu.feat, "UART stdin / stdout\n"));
		if (!strcmp(images[i], "micropython.uf2")) CHECK(strstr(iu.feat, "USB REPL\n") != 0);
		if (!strcmp(images[i], "dirtyJtag.uf2")) CHECK(!iu.desc[0] && !iu.url[0] && !iu.feat[0]);
		CHECK(tb_image_open(&ib, &fb, TB_KIND_BIN, tb_layout_4m.active, 0) == 0);
		CHECK(ib.ok && ib.end == b.n && !strcmp(ib.name, iu.name) && ib.ndata == iu.ndata);
		/* reading the image: the same through both */
		uint8_t x[1000], y[1000];
		for (uint32_t off = 0; off < iu.end; off += 997) {
			CHECK(tb_image_read(&iu, off, x, sizeof x) == 0);
			CHECK(tb_image_read(&ib, off, y, sizeof y) == 0);
			if (memcmp(x, y, sizeof x)) { CHECK(0); break; }
		}
		/* on a 1 MB board */
		struct tb_image i1;
		CHECK(tb_image_open(&i1, &fu, TB_KIND_UF2, tb_layout_1m.active, 0) == 0);
		if (iu.end > tb_layout_1m.active) CHECK(!i1.ok && strstr(i1.why, "larger"));
		else CHECK(i1.ok);
		free(u.p); free(b.p);
	}

	struct mem mp = load(FW "micropython.uf2");
	struct tb_file f = memfile(&mp);
	struct tb_image im;
	tb_image_open(&im, &f, TB_KIND_UF2, tb_layout_4m.active, 0);
	CHECK(!strcmp(im.name, "MicroPython"));
	CHECK(im.ndata == 1 && im.data[0].off == 0x0A0000 && im.data[0].size == 384 * 1024);
	CHECK(!strcmp(im.board, "machdyne_werkzeug"));

	/* shuffled blocks: the same image, read the slow way */
	struct mem d = load(FW "dirtyJtag.uf2"), s = copy_mem(d);
	uint32_t nb = s.n / 512;
	srand(1);
	for (uint32_t i = nb - 1; i > 0; i--) {
		uint32_t j = (uint32_t)rand() % (i + 1);
		uint8_t t[512];
		memcpy(t, s.p + 512 * i, 512); memcpy(s.p + 512 * i, s.p + 512 * j, 512); memcpy(s.p + 512 * j, t, 512);
	}
	struct tb_file fd = memfile(&d), fs = memfile(&s);
	struct tb_image id, is;
	tb_image_open(&id, &fd, TB_KIND_UF2, tb_layout_4m.active, 0);
	tb_image_open(&is, &fs, TB_KIND_UF2, tb_layout_4m.active, 0);
	CHECK(is.ok && !is.sequential && is.end == id.end && !strcmp(is.name, id.name));

	/* refusals */
	struct mem m;
	struct tb_file fm;
	struct tb_image r;
#define REFUSE(prep, text) do { m = copy_mem(d); prep; fm = memfile(&m); \
	CHECK(tb_image_open(&r, &fm, TB_KIND_UF2, tb_layout_4m.active, 0) == 0); \
	CHECKF(!r.ok && r.why && strstr(r.why, text), "%s", r.why ? r.why : "accepted"); free(m.p); } while (0)
	REFUSE(for (uint32_t i = 0; i < m.n; i += 512) put32(m.p + i + 28, 0xE48BFF59u), "built for the RP2350");
	REFUSE(for (uint32_t i = 0; i < m.n; i += 512) put32(m.p + i + 28, 0x12345678u), "no RP2040 code");
	REFUSE(for (uint32_t i = 0; i < m.n; i += 512) put32(m.p + i + 12, le32(m.p + i + 12) + 0x10000), "start of flash");
	REFUSE(m.p[32 + 20] ^= 0x40, "set-up code");
	REFUSE(put32(m.p + 512 + 32 + 4, 0x10000001u), "start-up table");      /* reset vector before 0x100 */
	REFUSE(m.n = 1000, "not a UF2");
	REFUSE({   /* Machdyne BASIC's stock name, no data area declared */
		for (uint32_t i = 0; i < m.n; i++)
			if (!memcmp(m.p + i, "dirtyJtag", 10)) { memcpy(m.p + i, "werkzeug", 9); }
	}, "Machdyne BASIC");
	/* data areas: CONFIG.TXT's, checked like the image's */
	struct tb_area over = { 0x4000, 0x4000 }, out = { 0xF0000, 0x20000 }, fine = { 0xC0000, 0x10000 };
	CHECK(tb_image_open(&r, &fd, TB_KIND_UF2, tb_layout_4m.active, &over) == 0 && !r.ok && strstr(r.why, "overlaps"));
	CHECK(tb_image_open(&r, &fd, TB_KIND_UF2, tb_layout_4m.active, &out) == 0 && !r.ok && strstr(r.why, "outside"));
	CHECK(tb_image_open(&r, &fd, TB_KIND_UF2, tb_layout_4m.active, &fine) == 0 && r.ok && r.ndata == 1);
	free(d.p); free(s.p); free(mp.p);
}

/* ---- copying into the active area ------------------------------------------ */


/* the RP2350's images: its UF2 family, the boot ROM's block, no boot2 */
static struct mem uf2_family_bin(struct mem u, uint32_t family) {
	uint32_t end = 0;
	for (uint32_t i = 0; i < u.n; i += 512) {
		if (le32(u.p + i + 28) != family) continue;
		uint32_t a = le32(u.p + i + 12) - TB_XIP_BASE, n = le32(u.p + i + 16);
		if (a + n > end) end = a + n;
	}
	struct mem b = { malloc(end), end };
	memset(b.p, 0xFF, end);
	for (uint32_t i = 0; i < u.n; i += 512)
		if (le32(u.p + i + 28) == family)
			memcpy(b.p + le32(u.p + i + 12) - TB_XIP_BASE, u.p + i + 32, le32(u.p + i + 16));
	return b;
}

static void test_images_rp2350(void) {
	struct mem u = load("apps/blink_pico2.uf2"), j = load("apps/dirtyJtag.uf2");
	struct mem b = uf2_family_bin(u, TB_UF2_FAMILY_RP2350_ARM_S);
	struct tb_file fu = memfile(&u), fb = memfile(&b), fj = memfile(&j);
	struct tb_image im, ib, r;
	uint8_t x[8];
	tb_chip = TB_CHIP_RP2350;
	/* the SDK's UF2: first the erratum block (another family), then the image in order */
	CHECK(le32(u.p + 28) == TB_UF2_FAMILY_ABSOLUTE);
	CHECK(tb_image_open(&im, &fu, TB_KIND_UF2, tb_layout_4m.active, 0) == 0);
	CHECKF(im.ok, "%s", im.why ? im.why : "");
	CHECK(im.first == 1 && im.sequential && im.blocks == u.n / 512 - 1 && im.end == b.n);
	CHECK(!strcmp(im.name, "blink") && !strcmp(im.desc, "Blinks the LED") && !strcmp(im.board, "pico2"));
	/* its start-up table at the very start */
	CHECK(tb_image_read(&im, 0, x, 8) == 0 && le32(x) == 0x20082000u && (le32(x + 4) & 1));
	/* every byte as the .bin has it */
	uint8_t *all = malloc(b.n);
	CHECK(tb_image_read(&im, 0, all, b.n) == 0 && !memcmp(all, b.p, b.n));
	free(all);
	/* the .bin: the same */
	CHECK(tb_image_open(&ib, &fb, TB_KIND_BIN, tb_layout_4m.active, 0) == 0 && ib.ok && !strcmp(ib.name, "blink"));
	/* the UF2 without its first block, and shuffled: the same image */
	struct mem s = copy_mem(u);
	memmove(s.p, s.p + 512, s.n - 512);
	s.n -= 512;
	for (uint32_t i = 0; i + 1024 <= s.n; i += 1024) {
		uint8_t t[512];
		memcpy(t, s.p + i, 512); memcpy(s.p + i, s.p + i + 512, 512); memcpy(s.p + i + 512, t, 512);
	}
	struct tb_file fs = memfile(&s);
	CHECK(tb_image_open(&r, &fs, TB_KIND_UF2, tb_layout_4m.active, 0) == 0 && r.ok && !r.sequential && r.end == im.end);
	free(s.p);
	/* refusals */
	struct mem m;
	struct tb_file fm;
#define REFUSE2(src, kind, prep, text) do { m = copy_mem(src); prep; fm = memfile(&m); \
	CHECK(tb_image_open(&r, &fm, kind, tb_layout_4m.active, 0) == 0); \
	CHECKF(!r.ok && r.why && strstr(r.why, text), "%s", r.why ? r.why : "accepted"); free(m.p); } while (0)
	/* an RP2040 app on the RP2350, as a UF2 and as a .bin */
	CHECK(tb_image_open(&r, &fj, TB_KIND_UF2, tb_layout_4m.active, 0) == 0 && !r.ok && strstr(r.why, "built for the RP2040"));
	struct mem jb = uf2_to_bin(j);
	REFUSE2(jb, TB_KIND_BIN, (void)0, "built for the RP2040");
	free(jb.p);
	/* RISC-V: by its UF2 family, by its boot block */
	REFUSE2(u, TB_KIND_UF2, for (uint32_t i = 512; i < m.n; i += 512) put32(m.p + i + 28, TB_UF2_FAMILY_RP2350_RISCV), "RISC-V");
	uint32_t blk = 0;
	for (uint32_t i = 0; i < 4096; i += 4) if (le32(b.p + i) == 0xFFFFDED3u) { blk = i; break; }
	CHECK(blk && b.p[blk + 4] == 0x42);
	REFUSE2(b, TB_KIND_BIN, m.p[blk + 7] = (uint8_t)((m.p[blk + 7] & ~7) | 1), "RISC-V");
	REFUSE2(b, TB_KIND_BIN, m.p[blk + 7] &= (uint8_t)~0x70, "built for the RP2040");     /* chip: RP2040 */
	REFUSE2(b, TB_KIND_BIN, m.p[blk + 6] = (uint8_t)((m.p[blk + 6] & ~0xF) | 2), "not an executable");
	REFUSE2(b, TB_KIND_BIN, put32(m.p + blk, 0), "no RP2350 boot block");
	REFUSE2(b, TB_KIND_BIN, put32(m.p, 0x30000000u), "no start-up table");
	/* an RP2350 app on the RP2040 */
	tb_chip = TB_CHIP_RP2040;
	CHECK(tb_image_open(&r, &fu, TB_KIND_UF2, tb_layout_4m.active, 0) == 0 && !r.ok && strstr(r.why, "built for the RP2350"));
	CHECK(tb_image_open(&r, &fb, TB_KIND_BIN, tb_layout_4m.active, 0) == 0 && !r.ok && strstr(r.why, "built for the RP2350"));
	free(u.p); free(b.p); free(j.p);
}

/* the boot ROM's choice, as it makes it (its varm_flash_boot.c): from the
 * first block in the first 4 KB, round the loop; the last IMAGE_DEF wins.
 * Returns its offset (or -1: no valid loop), its VECTOR_TABLE item in *vt
 * (0: none). */
static int64_t rom_choice(const uint8_t *img, uint32_t n, uint32_t *vt) {
	uint32_t first = 0xFFFFFFFFu;
	for (uint32_t i = 0; i + 4 <= 4096 && i + 4 <= n; i += 4)
		if (le32(img + i) == 0xFFFFDED3u) { first = i; break; }
	if (first == 0xFFFFFFFFu) return -1;
	int64_t best = -1;
	uint32_t off = first;
	for (int k = 0; k < 256; k++) {
		if (off + 16 > n || le32(img + off) != 0xFFFFDED3u) return -1;
		uint32_t at = off + 4, v = 0;
		int is_def = img[at] == 0x42 && img[at + 1] == 1;
		while (img[at] != 0xFF) {
			uint32_t sz = (img[at] & 0x80) ? (uint32_t)(img[at + 1] | img[at + 2] << 8) : img[at + 1];
			if (!sz || at + 4 * sz > n) return -1;
			if (img[at] == 0x03 && sz == 2) v = le32(img + at + 4);
			at += 4 * sz;
		}
		uint32_t size = (uint32_t)(img[at + 1] | img[at + 2] << 8);
		if (size != (at - off) / 4 - 1 || le32(img + at + 8) != 0xAB123579u) return -1;
		if (is_def) { best = off; *vt = v; }
		int32_t rel = (int32_t)le32(img + at + 4);
		if (off + (uint32_t)rel == first) return best;
		if (!rel && k) return -1;
		off += (uint32_t)rel;
	}
	return -1;
}

static void test_rp2350_loop(void) {
	struct mem u = load("apps/blink_pico2.uf2");
	struct mem b = uf2_family_bin(u, TB_UF2_FAMILY_RP2350_ARM_S);
	struct tb_file fb = memfile(&b);
	struct tb_image im;
	struct tb_rp2350_loop lp;
	uint32_t vt = 0;
	tb_chip = TB_CHIP_RP2350;
	CHECK(tb_image_open(&im, &fb, TB_KIND_BIN, tb_layout_4m.active, 0) == 0 && im.ok);
	/* the SDK's loop: its IMAGE_DEF near the start, an end block at the end */
	CHECK(tb_rp2350_loop(&im, &lp) == NULL);
	CHECK(lp.blocks == 2 && lp.first == 0x138 && lp.last == 0x1790 && lp.link == lp.last + 12);  /* the end block (the UF2 pads to 256) */
	const uint32_t end_block = lp.last;
	CHECK(lp.block == ((b.n + 3) & ~3u) && im.span == lp.block + TB_RP2350_BLOCK_SIZE);
	/* as built, the boot ROM runs the app's own IMAGE_DEF */
	CHECK(rom_choice(b.p, b.n, &vt) == 0x138 && vt == 0);

	/* patched as Toolbelt writes it: the ROM enters Toolbelt's entry table */
	uint32_t entry = TB_XIP_BASE + TB_RP2350_ENTRY_OFF(4u << 20), link;
	uint32_t n = lp.block + TB_RP2350_BLOCK_SIZE;
	uint8_t *p = malloc(n);
	memset(p, 0xFF, n);
	memcpy(p, b.p, b.n);
	tb_rp2350_block(&lp, entry, p + lp.block, &link);
	put32(p + lp.link, link);
	CHECK(rom_choice(p, n, &vt) == (int64_t)lp.block && vt == entry && entry == 0x103E0000u);
	/* the app's code itself unchanged: only its last block's link */
	int diff = 0;
	for (uint32_t i = 0; i < b.n; i++) diff += p[i] != b.p[i];
	CHECK(diff >= 1 && diff <= 4 && memcmp(p, b.p, lp.link) == 0);

	/* a loop of one block (as the SDK makes without the end block) */
	struct mem one = copy_mem(b);
	put32(one.p + 0x138 + 12, 0);        /* its link: to itself */
	struct tb_file fo = memfile(&one);
	CHECK(tb_image_open(&im, &fo, TB_KIND_BIN, tb_layout_4m.active, 0) == 0 && im.ok);
	CHECK(tb_rp2350_loop(&im, &lp) == NULL && lp.blocks == 1 && lp.last == 0x138 && lp.link == 0x138 + 12);
	n = lp.block + TB_RP2350_BLOCK_SIZE;
	p = realloc(p, n);
	memset(p, 0xFF, n);
	memcpy(p, one.p, one.n);
	tb_rp2350_block(&lp, entry, p + lp.block, &link);
	put32(p + lp.link, link);
	CHECK(rom_choice(p, n, &vt) == (int64_t)lp.block && vt == entry);
	free(one.p);

	/* the stub alone in sector 0: a loop of one, entering Toolbelt */
	uint8_t s0[4096];
	memset(s0, 0xFF, sizeof s0);
	tb_rp2350_stub(entry, s0);
	CHECK(rom_choice(s0, sizeof s0, &vt) == 0 && vt == entry);

	/* what Toolbelt cannot start this way */
	struct mem m;
	struct tb_file fm;
	struct tb_image r;
#define REFUSE3(prep, text) do { m = copy_mem(b); prep; fm = memfile(&m); \
	CHECK(tb_image_open(&r, &fm, TB_KIND_BIN, tb_layout_4m.active, 0) == 0); \
	CHECKF(!r.ok && r.why && strstr(r.why, text), "%s", r.why ? r.why : "accepted"); free(m.p); } while (0)
	REFUSE3(m.p[0x138 + 7] |= 0x80, "try before you buy");
	REFUSE3(m.p[end_block + 4] = 0x47, "hashed or signed");          /* the end block's item: a HASH_DEF */
	REFUSE3(m.p[end_block + 4] = 0x09, "hashed or signed");
	REFUSE3(m.p[end_block + 4] = 0x06, "load map");
	REFUSE3(m.p[end_block + 4] = 0x0A, "partition table");
	REFUSE3(m.p[end_block + 4] = 0x03, "starts somewhere other");
	REFUSE3(put32(m.p + 0x138 + 12, 8), "lead nowhere");            /* a link to no block */
	REFUSE3(put32(m.p + 0x138 + 12, 0x100000), "do not form a loop");  /* beyond the image */
	REFUSE3(put32(m.p + 0x138 + 12, b.n - 0x138 - 8), "outside the image");     /* a block too close to the end */
	REFUSE3(m.p[0x138 + 9] = 5, "malformed");                        /* LAST's size wrong */
	/* data right after the code: Toolbelt's block needs room before it */
	tb_chip = TB_CHIP_RP2350;
	{
		uint32_t code_end = (b.n + TB_SECTOR - 1) & ~(TB_SECTOR - 1);
		struct tb_area right = { code_end, 0x1000 };
		CHECK(tb_image_open(&r, &fb, TB_KIND_BIN, tb_layout_4m.active, &right) == 0 && r.ok);
		/* an image that ends 8 bytes before its sector does: the block spills over */
		struct mem big = { malloc(code_end - 8), code_end - 8 };
		memset(big.p, 0, big.n);
		memcpy(big.p, b.p, b.n);
		/* move the end block to the new end */
		struct tb_rp2350_loop l2;
		CHECK(tb_image_open(&r, &fb, TB_KIND_BIN, tb_layout_4m.active, 0) == 0 && tb_rp2350_loop(&r, &l2) == NULL);
		uint32_t newlast = big.n - 20;
		memcpy(big.p + newlast, b.p + l2.last, 20);
		memset(big.p + l2.last, 0, 20);
		put32(big.p + 0x138 + 12, newlast - 0x138);
		put32(big.p + newlast + 12, (uint32_t)(0x138 - (int32_t)newlast));
		struct tb_file fbig = memfile(&big);
		CHECK(tb_image_open(&r, &fbig, TB_KIND_BIN, tb_layout_4m.active, 0) == 0 && r.ok && r.span > code_end);
		CHECK(tb_image_open(&r, &fbig, TB_KIND_BIN, tb_layout_4m.active, &right) == 0 && !r.ok && strstr(r.why, "no room for Toolbelt's boot block"));
		free(big.p);
	}
	free(p); free(u.p); free(b.p);
	tb_chip = TB_CHIP_RP2040;
}

static void test_copy(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 4u << 20);
	for (uint32_t i = 0; i < (1u << 20); i++) sf.mem[i] = (uint8_t)(i * 7 + 3);   /* the last app */

	struct mem u = load(FW "dirtyJtag.uf2"), b = uf2_to_bin(u);
	uint8_t boot2[256], sec[8192];
	make_boot2(&u, tb_layout_4m.tb_off, boot2);
	const struct tb_hook hook = { boot2, 0 };
	struct tb_file f = memfile(&u);
	struct tb_image im;
	tb_image_open(&im, &f, TB_KIND_UF2, tb_layout_4m.active, 0);
	struct tb_copied c;
	CHECK(tb_copy(&im, &fl, &hook, sec, &c) == 0);
	CHECK(sf.violations == 0);
	CHECK(!memcmp(sf.mem, boot2, 256));
	CHECK(!memcmp(sf.mem + 256, b.p + 256, b.n - 256));
	CHECK(c.end == ((b.n + 4095) & ~4095u));
	for (uint32_t i = b.n; i < c.end; i++) if (sf.mem[i] != 0xFF) { CHECK(0); break; }
	CHECK(sf.mem[c.end] == (uint8_t)(c.end * 7 + 3));      /* beyond the image: untouched */
	CHECK(c.crc == tb_crc32(0, sf.mem, c.end));
	CHECK(c.crc0 == tb_crc32(0, sf.mem, 4096));
	int once = 1;
	for (uint32_t s = 0; s < c.end / 4096; s++) once &= sf.erases[s] == 1;
	CHECK(once);
	uint8_t first[4096];
	memcpy(first, sf.mem, 4096);

	/* shuffled blocks: the same result */
	struct mem s = copy_mem(u);
	srand(7);
	uint32_t nb = s.n / 512;
	for (uint32_t i = nb - 1; i > 0; i--) {
		uint32_t j = (uint32_t)rand() % (i + 1);
		uint8_t t[512];
		memcpy(t, s.p + 512 * i, 512); memcpy(s.p + 512 * i, s.p + 512 * j, 512); memcpy(s.p + 512 * j, t, 512);
	}
	for (uint32_t i = 0; i < (1u << 20); i++) sf.mem[i] = (uint8_t)(i * 5);
	struct tb_file fs = memfile(&s);
	struct tb_image is;
	tb_image_open(&is, &fs, TB_KIND_UF2, tb_layout_4m.active, 0);
	struct tb_copied c2;
	CHECK(tb_copy(&is, &fl, &hook, sec, &c2) == 0 && sf.violations == 0);
	CHECK(c2.crc == c.crc && c2.end == c.end && !memcmp(sf.mem, first, 4096));

	/* a .bin: the same */
	struct tb_file fb = memfile(&b);
	struct tb_image ib;
	tb_image_open(&ib, &fb, TB_KIND_BIN, tb_layout_4m.active, 0);
	struct tb_copied c3;
	CHECK(tb_copy(&ib, &fl, &hook, sec, &c3) == 0 && c3.crc == c.crc);

	/* a flash failure halfway: an error, never a half-written success */
	sf.fail_after = 5;
	struct tb_copied c4;
	CHECK(tb_copy(&im, &fl, &hook, sec, &c4) == -1);
	sf.fail_after = 0;
	free(u.p); free(b.p); free(s.p); free(sf.mem); free(sf.erases);
}

/* ---- the drive's block layer ------------------------------------------------ */

/* copying an RP2350 app: as built, plus Toolbelt's block; a power cut at
 * any point after the first sector-0 write still boots into Toolbelt */
static void test_copy_rp2350(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 4u << 20);
	struct mem u = load("apps/blink_pico2.uf2");
	struct mem b = uf2_family_bin(u, TB_UF2_FAMILY_RP2350_ARM_S);
	uint8_t sec[8192];
	const uint32_t entry = TB_XIP_BASE + TB_RP2350_ENTRY_OFF(4u << 20);
	const struct tb_hook hook = { NULL, entry };
	struct tb_file f = memfile(&u);
	struct tb_image im;
	struct tb_rp2350_loop lp;
	struct tb_copied c;
	uint32_t vt = 0;
	tb_chip = TB_CHIP_RP2350;
	CHECK(tb_image_open(&im, &f, TB_KIND_UF2, tb_layout_4m.active, 0) == 0 && im.ok);
	CHECK(tb_rp2350_loop(&im, &lp) == NULL);
	for (uint32_t i = 0; i < (1u << 20); i++) sf.mem[i] = (uint8_t)(i * 7 + 3);   /* the last app */
	CHECK(tb_copy(&im, &fl, &hook, sec, &c) == 0 && sf.violations == 0);
	/* the app as built but for its last block's link; then Toolbelt's block; then erased */
	CHECK(!memcmp(sf.mem, b.p, lp.link) && !memcmp(sf.mem + lp.link + 4, b.p + lp.link + 4, b.n - lp.link - 4));
	CHECK(c.end == ((im.span + 4095) & ~4095u) && c.crc == tb_crc32(0, sf.mem, c.end));
	for (uint32_t i = im.span; i < c.end; i++) if (sf.mem[i] != 0xFF) { CHECK(0); break; }
	CHECK(rom_choice(sf.mem, c.end, &vt) == (int64_t)lp.block && vt == entry);
	/* sector 0 twice (Toolbelt's stub first), the rest once */
	CHECK(sf.erases[0] == 2 && sf.erases[1] == 1);
	uint8_t good[8192];
	memcpy(good, sf.mem, c.end);

	/* a power cut at every erase or write of a copy over that app */
	struct mem other = copy_mem(u);
	for (uint32_t i = 0; i < other.n; i += 512)        /* another app: its code changed a little */
		if (le32(other.p + i + 12) == TB_XIP_BASE + 0x1000) other.p[i + 32 + 100] ^= 0x55;
	struct tb_file fo = memfile(&other);
	struct tb_image io;
	CHECK(tb_image_open(&io, &fo, TB_KIND_UF2, tb_layout_4m.active, 0) == 0 && io.ok);
	/* the cut at the k-th operation: the ROM must enter Toolbelt, except
	 * while sector 0 itself is being written (Toolbelt's stub at the start,
	 * the app's first sector at the end: one erase and one write each) */
	int ops = 0, fails[40], nf = 0;
	for (int k = 1; k < 40; k++) {
		memcpy(sf.mem, good, c.end);
		sf.fail_after = k;
		struct tb_copied c2;
		int r = tb_copy(&io, &fl, &hook, sec, &c2);
		sf.fail_after = 0;
		if (r == 0) { ops = k - 1; break; }
		if (!(rom_choice(sf.mem, c.end, &vt) >= 0 && vt == entry)) fails[nf++] = k;
	}
	/* the last sector-0 write: its erase and as many page writes as it has */
	int s0_ops = 1;
	for (uint32_t pg = 0; pg < 4096; pg += 256) {
		int blank = 1;
		for (uint32_t i = 0; i < 256; i++) blank &= sf.mem[pg + i] == 0xFF;
		s0_ops += !blank;
	}
	int ok = ops > 4;
	for (int i = 0; i < nf; i++) ok &= fails[i] <= 2 || fails[i] > ops - s0_ops;
	CHECKF(ok && nf <= 2 + s0_ops, "%d operations, %d cut points without a boot", ops, nf);
	CHECK(rom_choice(sf.mem, c.end, &vt) == (int64_t)lp.block && vt == entry);

	/* the RP2040's hook on an RP2350 image is not what Toolbelt does: the
	 * firmware passes the right one; the stub alone in an erased flash */
	memset(sf.mem, 0xFF, 1u << 20);
	free(other.p); free(u.p); free(b.p);
	free(sf.mem); free(sf.erases);
	tb_chip = TB_CHIP_RP2040;
}

static void test_disk(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 1u << 20);
	struct tb_disk d;
	tb_disk_init(&d, &fl, 0x40000, 0xA0000);
	CHECK(tb_disk_sectors(&d) == 0xA0000 / 512);
	uint32_t n = tb_disk_sectors(&d);
	uint8_t *model = malloc(n * 512);
	memset(model, 0xFF, n * 512);
	srand(3);
	uint8_t buf[8 * 512];
	for (int k = 0; k < 3000; k++) {
		uint32_t cnt = 1 + (uint32_t)rand() % 8, lba = (uint32_t)rand() % (n - cnt);
		if (k % 3 == 0) {   /* writes that stay near each other, as a filesystem's do */
			lba = (uint32_t)(k / 3 % 40) * 8 + (uint32_t)rand() % 8;
		}
		if (rand() % 3) {
			for (uint32_t i = 0; i < cnt * 512; i++) buf[i] = (uint8_t)rand();
			CHECK(tb_disk_write(&d, lba, buf, cnt) == 0);
			memcpy(model + lba * 512, buf, cnt * 512);
		} else {
			CHECK(tb_disk_read(&d, lba, buf, cnt) == 0);
			if (memcmp(buf, model + lba * 512, cnt * 512)) { CHECK(0); break; }
		}
		if (k % 500 == 0) CHECK(tb_disk_flush(&d) == 0);
	}
	CHECK(tb_disk_flush(&d) == 0);
	CHECK(!memcmp(sf.mem + 0x40000, model, n * 512));
	CHECK(sf.violations == 0);
	/* only the drive's area was touched */
	int outside = 0;
	for (uint32_t s = 0; s < 256; s++) if ((s < 0x40 || s >= 0xE0) && sf.erases[s]) outside = 1;
	CHECK(!outside);
	/* the same data again: no erase */
	simflash_counts_reset(&sf);
	CHECK(tb_disk_write(&d, 100, model + 100 * 512, 8) == 0 && tb_disk_flush(&d) == 0 && sf.total_erases == 0);
	/* 8 sectors of one erase sector, written one by one: one erase */
	memset(buf, 0x5A, 512);
	for (int i = 0; i < 8; i++) tb_disk_write(&d, 800 + i, buf, 1);
	tb_disk_flush(&d);
	CHECK(sf.total_erases == 1);
	CHECK(tb_disk_read(&d, n - 1, buf, 2) == -1 && tb_disk_write(&d, n, buf, 1) == -1);
	free(model); free(sf.mem); free(sf.erases);
}

/* ---- state, config, boot decision ------------------------------------------- */

static void test_state_config_boot(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 1u << 20);
	struct tb_state s, r;
	CHECK(tb_state_read(&fl, 0xFF000, &r) == 0);
	memset(&s, 0, sizeof s);
	strcpy(s.app, "dirtyJtag.uf2");
	s.flags = TB_STATE_ACTIVE;
	s.crc0 = 0x1234;
	CHECK(tb_state_write(&fl, 0xFF000, &s) == 0 && tb_state_read(&fl, 0xFF000, &r) == 1);
	CHECK(!strcmp(r.app, "dirtyJtag.uf2") && r.seq == 1 && r.crc0 == 0x1234);
	sf.mem[0xFF000 + 20] ^= 1;
	CHECK(tb_state_read(&fl, 0xFF000, &r) == 0);

	/* the boot decision */
	struct tb_state st;
	memset(&st, 0, sizeof st);
	st.flags = TB_STATE_ACTIVE;
	st.crc0 = 77;
	st.magic = TB_STATE_MAGIC;
	st.crc_self = tb_crc32(0, &st, sizeof st - 4);
	struct tb_boot_in in = { 0, 0, 0, &st, 77 };
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);                         /* timeout > 0: the menu */
	in.scratch0 = TB_REQ_START; in.scratch1 = ~TB_REQ_START;
	CHECK(tb_boot_decide(&in) == TB_BOOT_APP);                          /* the menu chose */
	in.crc0 = 78;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);                         /* sector 0 changed: copy again */
	in.crc0 = 77; in.double_reset = 1;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU_HELD);
	in.double_reset = 0; in.scratch0 = TB_REQ_MENU; in.scratch1 = ~TB_REQ_MENU;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU_HELD);
	in.scratch0 = in.scratch1 = 0;
	st.flags |= TB_STATE_TIMEOUT0;
	st.crc_self = tb_crc32(0, &st, sizeof st - 4);
	CHECK(tb_boot_decide(&in) == TB_BOOT_APP);                          /* timeout 0 */
	st.crc_self ^= 1;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);                         /* damaged state */
	in.scratch0 = TB_REQ_START; in.scratch1 = 0;                        /* half a message */
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);

	/* CONFIG.TXT */
	struct tb_config c;
	tb_config_defaults(&c);
	tb_config_parse(&c, tb_config_template, (uint32_t)strlen(tb_config_template));
	CHECK(c.timeout_s == 8 && c.drive == TB_DRIVE_MENU && c.button && c.keep_data && !c.bad_lines);
	const char *t = "Timeout=0\r\ndefault = micropython.uf2  # the usual\n  drive = ALWAYS\nbutton=off\n"
	                "keep-data = no\ndata.basic.uf2 = 0x080000 512K\nnonsense\ntimeout = lots\n";
	tb_config_defaults(&c);
	tb_config_parse(&c, t, (uint32_t)strlen(t));
	CHECK(c.timeout_s == 0 && !strcmp(c.deflt, "micropython.uf2") && c.drive == TB_DRIVE_ALWAYS);
	CHECK(!c.button && !c.keep_data && c.bad_lines == 2 && !strcmp(c.first_bad, "nonsense"));
	const struct tb_area *a = tb_config_data(&c, "BASIC.UF2");
	CHECK(a && a->off == 0x80000 && a->size == 512 * 1024);
	free(sf.mem); free(sf.erases);
}

/* ---- the menu ---------------------------------------------------------------- */

static char outbuf[8192];
static void out(void *ctx, const char *s) {
	(void)ctx;
	if (strlen(outbuf) + strlen(s) < sizeof outbuf) strcat(outbuf, s);
}

static enum tb_action keys(struct tb_menu *m, const char *s) {
	enum tb_action a = TB_ACT_NONE;
	for (; *s; s++) { enum tb_action r = tb_menu_key(m, *s); if (r != TB_ACT_NONE) a = r; }
	return a;
}

static void test_menu(void) {
	struct tb_app apps[4];
	memset(apps, 0, sizeof apps);
	const char *files[] = { "dirtyJtag.uf2", "micropython.uf2", "werkzeug.uf2", "musli.uf2" };
	const char *names[] = { "DirtyJTAG", "MicroPython", "werkzeug", "dev_musli" };
	for (int i = 0; i < 4; i++) {
		strcpy(apps[i].file, files[i]); strcpy(apps[i].name, names[i]);
		apps[i].ok = i != 2; apps[i].size = 30000;
		apps[i].why = i == 2 ? "Machdyne BASIC without Toolbelt support" : 0;
	}
	struct tb_menu m;
	outbuf[0] = 0;
	tb_menu_init(&m, apps, 4, 1, 8000, 0, "Toolbelt", out, 0);
	tb_menu_draw(&m);
	CHECK(strstr(outbuf, "MicroPython") && strstr(outbuf, "Machdyne BASIC"));
	CHECK(tb_menu_tick(&m, 3000) == TB_ACT_NONE && strstr(outbuf, "in 5 s"));
	CHECK(tb_menu_tick(&m, 5000) == TB_ACT_START && m.index == 1 && !m.set_default);

	/* a key stops it; a line starts app 1; the LF of CR LF does nothing */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	CHECK(tb_menu_key(&m, '\r') == TB_ACT_NONE && m.held);
	CHECK(tb_menu_key(&m, '\n') == TB_ACT_NONE);
	CHECK(tb_menu_tick(&m, 60000) == TB_ACT_NONE);
	CHECK(keys(&m, "1\r\n") == TB_ACT_START && m.index == 0);
	CHECK(keys(&m, "3\r") == TB_ACT_NONE);                          /* cannot run */
	CHECK(keys(&m, "start musli\r") == TB_ACT_START && m.index == 3);
	CHECK(keys(&m, "s MICROPYTHON\r") == TB_ACT_START && m.index == 1);
	CHECK(keys(&m, "d dirtyjtag.uf2\r") == TB_ACT_DEFAULT && m.index == 0 && m.deflt == 0);
	CHECK(keys(&m, "\r") == TB_ACT_START && m.index == 0);           /* Enter: the shown one */
	CHECK(keys(&m, "b\r") == TB_ACT_BOOTLOADER);
	CHECK(keys(&m, "r\r") == TB_ACT_RESCAN);
	CHECK(keys(&m, "xyz\r") == TB_ACT_NONE && strstr(outbuf, "unknown"));
	CHECK(keys(&m, "9\r") == TB_ACT_NONE);
	CHECK(keys(&m, "musx\b\bli\r") == TB_ACT_NONE);                  /* "musli" alone is not a command */
	/* a script: no stopping key wasted */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	CHECK(keys(&m, "start dirtyJtag\r\n") == TB_ACT_START && m.index == 0);

	/* the button: next app (skipping the one that cannot run), the countdown again */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	tb_menu_tick(&m, 6000);
	CHECK(tb_menu_button(&m, 0) == TB_ACT_NONE && m.shown == 3 && m.blink == 4 && m.left_ms == 8000);
	CHECK(tb_menu_button(&m, 0) == TB_ACT_NONE && m.shown == 0 && m.blink == 1);
	CHECK(tb_menu_tick(&m, 8000) == TB_ACT_START && m.index == 0);
	CHECK(tb_menu_button(&m, 1) == TB_ACT_START && m.index == 0 && m.set_default);
	/* held down: the countdown waits long enough for the 2 s hold */
	tb_menu_init(&m, apps, 4, 1, 2000, 0, 0, out, 0);
	tb_menu_tick(&m, 1500);
	tb_menu_button_down(&m);
	CHECK(tb_menu_tick(&m, 2000) == TB_ACT_NONE);
	CHECK(tb_menu_button(&m, 1) == TB_ACT_START && m.index == 1 && m.set_default);
	/* the button restarts a stopped countdown */
	tb_menu_init(&m, apps, 4, 1, 8000, 1, 0, out, 0);
	CHECK(tb_menu_tick(&m, 9000) == TB_ACT_NONE);
	tb_menu_button(&m, 0);
	CHECK(!m.held && tb_menu_tick(&m, 9000) == TB_ACT_START && m.index == 3);

	/* a terminal opening shows the whole countdown; a drive write stops it */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	tb_menu_tick(&m, 7000);
	tb_menu_terminal(&m);
	CHECK(m.left_ms == 8000);
	tb_menu_drive_write(&m);
	CHECK(m.held && tb_menu_tick(&m, 60000) == TB_ACT_NONE);

	/* nothing that can run: no countdown */
	struct tb_app bad = apps[2];
	tb_menu_init(&m, &bad, 1, 0, 8000, 0, 0, out, 0);
	CHECK(m.held && tb_menu_tick(&m, 60000) == TB_ACT_NONE && keys(&m, "\r") == TB_ACT_NONE);
	tb_menu_init(&m, apps, 0, -1, 8000, 0, 0, out, 0);
	outbuf[0] = 0;
	tb_menu_draw(&m);
	CHECK(strstr(outbuf, "no apps"));
}

/* ---- the full-screen menu, on a model terminal (vt.h) ------------------------- */

static struct vt vt;
static size_t vt_bytes;
static char vt_raw[16384];
static void vt_out(void *ctx, const char *s) {
	(void)ctx;
	size_t n = strlen(vt_raw);
	if (n + strlen(s) < sizeof vt_raw) strcat(vt_raw, s);
	vt_bytes += strlen(s);
	vt_feed(&vt, s);
}

/* a terminal without 256 colours (minicom) reads "48;5;N" as 48, 5 (blink),
 * N: so every N must mean nothing alone, and blink must be turned off after */
static int safe_256(const char *raw) {
	int ext = 0, off = 0;
	for (const char *p = raw; (p = strstr(p, "8;5;")); p += 4) {
		int n = atoi(p + 4);
		if ((n >= 1 && n <= 9) || n == 21 || n == 22 || (n >= 30 && n <= 49) || (n >= 90 && n <= 107)) return 0;
	}
	for (const char *p = raw; (p = strstr(p, "\033[48;5;")); p++) ext++;
	for (const char *p = raw; (p = strstr(p, "m\033[25m")); p++) off++;
	return ext > 0 && ext == off;
}

static int row_has(int r, const char *s) { return strstr(vt_row(&vt, r), s) != 0; }

/* keys, then time for a lone hotkey or Esc to act */
static enum tb_action vkeys(struct tb_menu *m, const char *s, uint32_t ms) {
	enum tb_action a = keys(m, s);
	if (ms) { enum tb_action r = tb_menu_tick(m, ms); if (r != TB_ACT_NONE) a = r; }
	return a;
}

static int vt_theme = TB_THEME_MIDNIGHT;

static void vt_menu(struct tb_menu *m, struct tb_app *apps, int n, int deflt, int held, int ui) {
	vt_init(&vt);
	tb_menu_init(m, apps, n, deflt, 8000, held, "Toolbelt", vt_out, 0);
	tb_menu_ui(m, ui, vt_theme, "1.1\tRaspberry Pi Pico\t4 MB flash\t2861 KB free");
	tb_menu_terminal(m);
}

static void test_vt(void) {
	struct tb_app apps[12];
	memset(apps, 0, sizeof apps);
	const char *files[] = { "dirtyJtag.uf2", "micropython.uf2", "werkzeug.uf2", "musli.uf2" };
	const char *names[] = { "DirtyJTAG", "MicroPython", "werkzeug", "dev_musli" };
	for (int i = 0; i < 12; i++) {
		if (i < 4) { strcpy(apps[i].file, files[i]); strcpy(apps[i].name, names[i]); }
		else { sprintf(apps[i].file, "app%02d.uf2", i + 1); sprintf(apps[i].name, "App %d", i + 1); }
		apps[i].ok = i != 2; apps[i].size = 30000;
		apps[i].why = i == 2 ? "Machdyne BASIC without Toolbelt support" : 0;
	}
	strcpy(apps[1].version, "v1.24.1");
	strcpy(apps[1].board, "machdyne_werkzeug");
	apps[1].data_off = 0x0A0000; apps[1].data_size = 384 * 1024;
	strcpy(apps[1].desc, "Python for microcontrollers, with a REPL on the USB serial port");
	strcpy(apps[1].url, "https://micropython.org");
	strcpy(apps[1].feat, "USB stdin / stdout\nfiles: 384 KB in the flash, kept by Toolbelt when other apps run, which is a long line to wrap\n");
	struct tb_menu m;

	/* the screen: every cell painted, nothing past an edge, the jay's colours */
	vt_menu(&m, apps, 4, 1, 0, TB_UI_FULL);
	CHECK(vt.bad == 0 && vt.used256 && vt.used_utf8);
	CHECKF(vt_unpainted(&vt) == 0, "%d cells", vt_unpainted(&vt));
	CHECK(row_has(1, "TOOLBELT") && row_has(1, "Raspberry Pi Pico") && row_has(1, "2861 KB free"));
	CHECK(vt_at(&vt, 1, 1)->bg == 181 && vt_at(&vt, 1, 3)->bg == 26);        /* fawn bar, blue tag */
	CHECK(vt_at(&vt, 2, 3)->acs && vt_at(&vt, 2, 3)->ch == 'q' && vt_at(&vt, 2, 78)->ch == 'q');
	CHECK(vt_at(&vt, 2, 40)->fg == 27 && vt_count_bg(&vt, 2, 16) == 80);      /* a blue rule */
	CHECK(vt_at(&vt, 3, 40)->bg == 16);                                        /* midnight: black */
	CHECK(row_has(4, "Apps (4)") && vt_at(&vt, 4, 3)->acs && vt_at(&vt, 4, 3)->ch == 'l');
	CHECK(row_has(5, "DirtyJTAG") && row_has(6, "* 2  MicroPython") && row_has(6, "micropython.uf2"));
	CHECK(vt_count_bg(&vt, 6, 27) == 74 && vt_at(&vt, 6, 10)->fg == 231);    /* the chosen app */
	CHECK(vt_count_bg(&vt, 5, 27) == 0 && vt_at(&vt, 5, 3)->fg == 27);
	CHECK(row_has(7, "werkzeug.uf2") && row_has(7, "without Toolbelt") && vt_at(&vt, 7, 10)->fg == 240);
	CHECK(row_has(16, "apps/micropython.uf2") && row_has(16, "(the default)"));
	CHECK(row_has(17, "Python for microcontrollers, with a REPL"));
	CHECK(row_has(18, "MicroPython v1.24.1") && row_has(18, "Size  30 KB") && row_has(19, "machdyne_werkzeug"));
	CHECK(row_has(19, "384 KB at 0x0A0000") && row_has(20, "A: about"));
	CHECK(row_has(21, "Starting MicroPython in 8 s") && vt_count_bg(&vt, 21, 75) == 30);
	CHECK(row_has(24, "Enter") && row_has(24, "default") && vt_at(&vt, 24, 80)->bg == 181);
	CHECK(vt.cursor && vt.row == 22 && vt.col == 5);

	/* the countdown */
	CHECK(tb_menu_tick(&m, 3000) == TB_ACT_NONE && row_has(21, "in 5 s"));
	CHECK(vt_count_bg(&vt, 21, 75) == 19);                     /* 5 of 8 s: 19 of 30 cells */
	/* Down: the next app, the countdown stopped; it cannot run: Enter says why */
	CHECK(vkeys(&m, "\033[B", 0) == TB_ACT_NONE && m.held && m.shown == 2);
	CHECK(vt_count_bg(&vt, 7, 27) == 74 && vt_count_bg(&vt, 6, 27) == 0);
	CHECK(row_has(21, "Countdown stopped") && row_has(16, "apps/werkzeug.uf2") && row_has(17, "Cannot run"));
	CHECK(tb_menu_tick(&m, 60000) == TB_ACT_NONE);
	CHECK(vkeys(&m, "\r", 0) == TB_ACT_NONE && row_has(22, "without Toolbelt"));
	CHECK(vkeys(&m, "d", 200) == TB_ACT_NONE && m.deflt == 1);           /* nor the default */
	/* Up (SS3 form), Enter: it starts; the LF of CR LF is not another Enter */
	CHECK(vkeys(&m, "\033OA", 0) == TB_ACT_NONE && m.shown == 1 && !row_has(22, "without"));
	CHECK(tb_menu_key(&m, '\r') == TB_ACT_START && m.index == 1 && !m.set_default);
	CHECK(tb_menu_key(&m, '\n') == TB_ACT_NONE);
	CHECK(vkeys(&m, "\033[F", 0) == TB_ACT_NONE && m.shown == 3);          /* End */
	CHECK(vkeys(&m, "\033[1~", 0) == TB_ACT_NONE && m.shown == 0);         /* Home */
	CHECK(vkeys(&m, "\033[6~", 0) == TB_ACT_NONE && m.shown == 3);         /* PgDn */
	CHECK(vkeys(&m, "\033[1;5A", 0) == TB_ACT_NONE && m.shown == 2);       /* Ctrl-Up */
	CHECK(vt.bad == 0);

	/* digits: at once when no other app's number starts with it */
	vt_menu(&m, apps, 4, 1, 0, TB_UI_FULL);
	CHECK(tb_menu_key(&m, '4') == TB_ACT_START && m.index == 3);
	CHECK(tb_menu_key(&m, '3') == TB_ACT_NONE && row_has(22, "without Toolbelt"));
	CHECK(tb_menu_key(&m, '9') == TB_ACT_NONE && row_has(22, "no such app"));
	CHECK(tb_menu_key(&m, '1') == TB_ACT_START && m.index == 0);

	/* hotkeys act alone, after a moment; the same letters in a burst are a command */
	vt_menu(&m, apps, 4, 1, 1, TB_UI_FULL);
	CHECK(vkeys(&m, "d", 50) == TB_ACT_NONE && m.pending);
	CHECK(tb_menu_tick(&m, 100) == TB_ACT_DEFAULT && m.index == 1);
	CHECK(vkeys(&m, "r", 200) == TB_ACT_RESCAN);
	CHECK(vkeys(&m, "I", 200) == TB_ACT_INFO);
	CHECK(vkeys(&m, "b", 200) == TB_ACT_BOOTLOADER);
	CHECK(vkeys(&m, "default 4\r", 0) == TB_ACT_DEFAULT && m.index == 3 && m.deflt == 3);
	CHECK(row_has(8, "* 4") && !row_has(6, "* 2"));
	CHECK(vkeys(&m, "r\r", 0) == TB_ACT_RESCAN && !m.pending);
	CHECK(vkeys(&m, "start micropython\r", 0) == TB_ACT_START && m.index == 1);
	CHECK(vkeys(&m, "info\r", 0) == TB_ACT_INFO);
	CHECK(vkeys(&m, "xyzzy\r", 0) == TB_ACT_NONE && row_has(22, "unknown command"));
	CHECK(vkeys(&m, ":", 0) == TB_ACT_NONE && row_has(23, "> :"));
	CHECK(vkeys(&m, "default dirtyJtag\r", 0) == TB_ACT_DEFAULT && m.index == 0);
	CHECK(vkeys(&m, ":s\r", 0) == TB_ACT_START && m.index == 0);       /* start: the chosen app */
	/* Esc clears a line, alone or as the start of a key */
	CHECK(vkeys(&m, ":sta", 0) == TB_ACT_NONE && m.nline == 4);
	CHECK(vkeys(&m, "\033", 10) == TB_ACT_NONE && m.nline == 4 && m.t.esc == 1);
	CHECK(tb_menu_tick(&m, 40) == TB_ACT_NONE && m.nline == 0 && !m.t.esc && row_has(23, ">  "));
	CHECK(vkeys(&m, ":st\b\bx", 0) == TB_ACT_NONE && !strcmp(m.line, ":x"));
	CHECK(vt.bad == 0);

	/* help: a page over the list until a key, which does nothing else */
	vkeys(&m, "\033", 40);
	CHECK(m.nline == 0);
	CHECK(vkeys(&m, "?", 200) == TB_ACT_NONE && m.page && row_has(3, "Keys") && row_has(4, "Up, Down"));
	CHECK(row_has(24, "any other key") && !vt.cursor);
	CHECK(vkeys(&m, "\r", 0) == TB_ACT_NONE && !m.page && row_has(5, "DirtyJTAG") && row_has(24, "rescan"));
	CHECK(vt_unpainted(&vt) == 0);
	/* about: what an app says it is (its binary info), as a page */
	CHECK(vkeys(&m, "about 2\r", 0) == TB_ACT_NONE && m.page && row_has(3, "About MicroPython"));
	CHECK(row_has(4, "Python for microcontrollers, with a REPL") && row_has(5, "https://micropython.org"));
	CHECK(row_has(7, "- USB stdin / stdout") && row_has(8, "- files: 384 KB") && row_has(9, "x   which is a long line to wrap"));
	CHECK(row_has(11, "Program  MicroPython v1.24.1") && row_has(12, "apps/micropython.uf2, 30 KB"));
	CHECK(row_has(13, "Board    machdyne_werkzeug") && row_has(14, "0x0A0000, 384 KB: kept"));
	CHECK(vkeys(&m, "\r", 0) == TB_ACT_NONE && !m.page);
	CHECK(vkeys(&m, "about dirtyjtag\r", 0) == TB_ACT_NONE && row_has(3, "About DirtyJTAG"));
	CHECK(row_has(4, "It does not say what it is") && row_has(10, "program description, URL and feature"));
	CHECK(vkeys(&m, "\r", 0) == TB_ACT_NONE && !m.page);
	CHECK(vkeys(&m, "about 9\r", 0) == TB_ACT_NONE && !m.page && row_has(22, "no such app"));
	CHECK(vkeys(&m, "\033[B", 0) == TB_ACT_NONE && m.shown == 1);
	CHECK(vkeys(&m, "a", 200) == TB_ACT_NONE && m.page && row_has(3, "About MicroPython"));
	CHECK(vkeys(&m, "\r", 0) == TB_ACT_NONE && !m.page && vt_unpainted(&vt) == 0);
	CHECK(vt.bad == 0);
	/* a long page scrolls */
	static char text[2048];
	text[0] = 0;
	for (int i = 1; i <= 30; i++) sprintf(text + strlen(text), "line %d\r\n", i);
	tb_menu_page(&m, "Information", text);
	CHECK(row_has(4, "line 1 ") && row_has(22, "line 19") && row_has(23, "11 more below"));
	CHECK(vkeys(&m, "\033[B", 0) == TB_ACT_NONE && m.page && row_has(4, "line 2 ") && row_has(23, "10 more below"));
	CHECK(vkeys(&m, "\033[F", 0) == TB_ACT_NONE && row_has(22, "line 30") && !row_has(23, "more"));
	CHECK(vkeys(&m, "q", 0) == TB_ACT_NONE && !m.page && !m.pending && m.nline == 0);
	/* a message from the firmware */
	tb_menu_message(&m, "Error: the flash would not erase", 1);
	CHECK(row_has(22, "the flash would not erase") && vt_at(&vt, 22, 4)->fg == 203);
	CHECK(vt.bad == 0);

	/* 12 apps: the list scrolls; 1 waits for a second digit */
	vt_menu(&m, apps, 12, 0, 1, TB_UI_FULL);
	CHECK(row_has(4, "Apps (12)") && row_has(14, "app10.uf2") && row_has(15, "2 more below"));
	CHECK(tb_menu_key(&m, '1') == TB_ACT_NONE && m.shown == 0 && row_has(23, "> 1"));
	CHECK(tb_menu_key(&m, '2') == TB_ACT_START && m.index == 11);
	CHECK(vkeys(&m, "1\r", 0) == TB_ACT_START && m.index == 0);
	CHECK(vkeys(&m, "\033[F", 0) == TB_ACT_NONE && m.shown == 11 && m.top == 2);
	CHECK(row_has(5, "  3  ") && row_has(14, "App 12") && vt_count_bg(&vt, 14, 27) == 74);
	CHECK(row_has(15, "2 more above"));
	CHECK(vkeys(&m, "\033[5~\033[A", 0) == TB_ACT_NONE && m.shown == 0 && m.top == 0 && row_has(15, "2 more below"));
	CHECK(vt.bad == 0 && vt_unpainted(&vt) == 0);

	/* the button: the next app, the countdown running again */
	vt_menu(&m, apps, 4, 1, 1, TB_UI_FULL);
	CHECK(tb_menu_button(&m, 0) == TB_ACT_NONE && m.shown == 3 && !m.held);
	CHECK(vt_count_bg(&vt, 8, 27) == 74 && row_has(21, "Starting dev_musli in 8 s"));
	tb_menu_drive_write(&m);
	CHECK(m.held && row_has(22, "The drive was written") && row_has(21, "Countdown stopped"));
	vkeys(&m, "?", 200);
	CHECK(m.page && tb_menu_button(&m, 0) == TB_ACT_NONE && !m.page && m.shown == 0 && row_has(5, "DirtyJTAG"));

	/* no apps */
	vt_menu(&m, apps, 0, -1, 1, TB_UI_FULL);
	CHECK(row_has(4, "Apps (0)") && row_has(6, "No apps yet") && row_has(17, "put apps"));
	CHECK(tb_menu_key(&m, '\r') == TB_ACT_NONE && vt.bad == 0 && vt_unpainted(&vt) == 0);

	/* ui = basic: the 16 colours only */
	vt_menu(&m, apps, 4, 1, 0, TB_UI_BASIC);
	tb_menu_tick(&m, 1000);
	vkeys(&m, "\033[B?", 200);
	vkeys(&m, "x", 0);
	CHECK(vt.bad == 0 && !vt.used256 && vt_unpainted(&vt) == 0);
	CHECK(vt_at(&vt, 3, 40)->bg == 0 && vt_count_bg(&vt, 7, 4) == 74 && vt_at(&vt, 1, 1)->bg == 7);
	CHECK(!vt.used_utf8 && vt_at(&vt, 4, 3)->ch == '+' && vt_at(&vt, 5, 3)->ch == '|');   /* ASCII lines */
	/* leaving: the terminal's own colours, the cursor back */
	tb_menu_leave(&m);
	CHECK(vt.fg == -1 && vt.bg == -1 && !vt.acs && vt.cursor && vt.row == 0 && vt.col == 0);

	/* the other themes: the same screen, their own colours */
	static const int body[TB_THEME_N] = { 16, 234, 235, 17, 181 }, sel[TB_THEME_N] = { 27, 26, 26, 181, 26 };
	for (int t = 0; t < TB_THEME_N; t++) {
		vt_theme = t;
		vt_raw[0] = 0;
		vt_menu(&m, apps, 4, 1, 0, TB_UI_FULL);
		CHECKF(safe_256(vt_raw), "theme %s: 256 colours safe without them", tb_menu_themes[t]);
		vkeys(&m, "?", 200);
		vkeys(&m, "x", 0);
		CHECKF(vt.bad == 0 && vt_unpainted(&vt) == 0 && vt_at(&vt, 3, 40)->bg == body[t] &&
		       vt_count_bg(&vt, 6, sel[t]) == 74 && row_has(6, "MicroPython"), "theme %s", tb_menu_themes[t]);
	}
	vt_theme = TB_THEME_MIDNIGHT;

	/* ui = auto: the terminal's answers decide */
	vt_raw[0] = 0;
	vt_menu(&m, apps, 4, 1, 1, TB_UI_AUTO);
	CHECK(!vt.asked && !vt_raw[0]);                                    /* nothing yet: the port settles */
	CHECK(tb_menu_tick(&m, TB_MENU_SETTLE_MS) == TB_ACT_NONE && vt.asked == 4 && vt.bad == 0 && !row_has(4, "Apps"));
	vt.used_utf8 = 0;
	/* the questions echoed back (a tty still in cooked mode) are not answers */
	CHECK(vkeys(&m, "\033[6n\342\224\200\033[6n\033[>c\033[c", 0) == TB_ACT_NONE && m.t.probe == 1 && !m.t.da2 && !m.t.ncpr);
	CHECK(vkeys(&m, "\033[5;1R\033[5;2R\033[>41;390;0c", 0) == TB_ACT_NONE && m.t.probe == 1 && m.t.da2 && m.t.utf8);
	CHECK(vkeys(&m, "\033[?64;1;2;6;22c", 0) == TB_ACT_NONE && !m.t.probe && m.t.ui == TB_UI_FULL);
	CHECK(row_has(4, "Apps (4)") && vt.used256 && vt.used_utf8 && vt.bad == 0 && vt_unpainted(&vt) == 0);
	CHECK(vkeys(&m, "\033[B", 0) == TB_ACT_NONE && m.shown == 2);      /* keys as usual */
	/* minicom: DA1, no DA2: basic, ASCII lines */
	vt_menu(&m, apps, 4, 1, 1, TB_UI_AUTO);
	tb_menu_tick(&m, TB_MENU_SETTLE_MS);
	vt.used_utf8 = 0;
	CHECK(vkeys(&m, "\033[3;7R\033[3;8R\033[?1;2c", 0) == TB_ACT_NONE && m.t.ui == TB_UI_BASIC);
	CHECK(row_has(4, "+- Apps (4)") && !vt.used256 && !vt.used_utf8 && vt.bad == 0);
	/* DA2 but not UTF-8 (PuTTY set to Latin-1), and no DA1: full, DEC lines, after the wait */
	vt_menu(&m, apps, 4, 1, 1, TB_UI_AUTO);
	tb_menu_tick(&m, TB_MENU_SETTLE_MS);
	vt.used_utf8 = 0;
	CHECK(vkeys(&m, "\033[1;1R\033[1;4R\033[>0;136;0c", 0) == TB_ACT_NONE && m.t.probe == 1);
	CHECK(tb_menu_tick(&m, TB_MENU_PROBE_MS) == TB_ACT_NONE && m.t.ui == TB_UI_FULL && !m.t.utf8);
	CHECK(row_has(4, "lq Apps (4)") && vt_at(&vt, 4, 3)->acs && !vt.used_utf8 && vt.bad == 0);
	/* the first questions lost (flushed by the terminal program): asked again */
	vt_menu(&m, apps, 4, 1, 1, TB_UI_AUTO);
	tb_menu_tick(&m, TB_MENU_SETTLE_MS);
	CHECK(tb_menu_tick(&m, TB_MENU_PROBE_MS) == TB_ACT_NONE && m.t.asked == 2 && m.t.probe == 1 && vt.asked == 8);
	CHECK(vkeys(&m, "\033[1;1R\033[1;2R\033[>1;95;0c\033[?1;2c", 0) == TB_ACT_NONE && m.t.ui == TB_UI_FULL);
	/* nobody answers (a script): plain, the countdown running; an answer later: the screen */
	vt_raw[0] = 0;
	vt_menu(&m, apps, 4, 1, 0, TB_UI_AUTO);
	CHECK(tb_menu_tick(&m, TB_MENU_SETTLE_MS) == TB_ACT_NONE && tb_menu_tick(&m, TB_MENU_PROBE_MS) == TB_ACT_NONE);
	CHECK(!strstr(vt_raw, "starting") && m.t.probe == 1);                 /* quiet while asking */
	CHECK(tb_menu_tick(&m, TB_MENU_PROBE_MS) == TB_ACT_NONE && m.t.ui == TB_UI_PLAIN && m.t.probe == 2);
	CHECK(strstr(vt_raw, "did not answer") && strstr(vt_raw, "Toolbelt") && strstr(vt_raw, "starting MicroPython in"));
	CHECK(vkeys(&m, "start 1\r", 0) == TB_ACT_START && m.index == 0);               /* a script's command */
	CHECK(vkeys(&m, "\033[1;1R\033[1;2R\033[>1;95;0c\033[?1;2c", 0) == TB_ACT_NONE && m.t.ui == TB_UI_FULL);
	CHECK(row_has(4, "Apps (4)") && vt_unpainted(&vt) == 0);
	/* a key that ends in R or c, when nothing was asked, is still a key */
	CHECK(vkeys(&m, "\033[1;2R", 0) == TB_ACT_NONE && m.t.ui == TB_UI_FULL && vt.bad == 0);
	/* apps/ read again (r): the look the terminal got stays (it went plain) */
	vt_menu(&m, apps, 4, 1, 1, TB_UI_AUTO);
	tb_menu_tick(&m, TB_MENU_SETTLE_MS);
	vkeys(&m, "\033[1;1R\033[1;2R\033[>41;390;0c\033[?64c", 0);
	CHECK(m.t.ui == TB_UI_FULL);
	int asked = vt.asked;
	vt_raw[0] = 0;
	tb_menu_ui(&m, TB_UI_AUTO, TB_THEME_MIDNIGHT, "1.1\tRaspberry Pi Pico\t4 MB flash\t2861 KB free");
	tb_menu_apps(&m, apps, 4, 1);
	tb_menu_draw(&m);
	tb_menu_message(&m, "Read apps/ again: 4 apps.", 0);
	CHECK(m.t.ui == TB_UI_FULL && !m.t.probe && vt.asked == asked && row_has(4, "Apps (4)") && row_has(22, "Read apps/ again"));
	CHECK(!strstr(vt_raw, "starting MicroPython") && vt_unpainted(&vt) == 0);
	/* CONFIG.TXT changed between: its new look */
	tb_menu_ui(&m, TB_UI_PLAIN, TB_THEME_MIDNIGHT, "");
	CHECK(m.t.ui == TB_UI_PLAIN && vt.fg == -1 && vt.cursor);       /* the terminal put back first */
	tb_menu_ui(&m, TB_UI_AUTO, TB_THEME_MIDNIGHT, "");
	CHECK(m.t.probe == 1 && !m.t.asked);
	tb_menu_draw(&m);
	CHECK(m.t.ui == TB_UI_PLAIN && m.t.probe == 1);                    /* nothing drawn while asking */
	CHECK(tb_menu_tick(&m, TB_MENU_SETTLE_MS) == TB_ACT_NONE && m.t.asked == 1);
	vkeys(&m, "\033[1;1R\033[1;2R\033[?1;2c", 0);
	CHECK(m.t.ui == TB_UI_BASIC);

	/* the ui command: the look for the session */
	CHECK(vkeys(&m, ":ui plain\r", 0) == TB_ACT_NONE && m.t.ui == TB_UI_PLAIN && !m.t.probe);
	vt_raw[0] = 0;
	CHECK(vkeys(&m, "ui basic\r", 0) == TB_ACT_NONE && m.t.ui == TB_UI_BASIC && row_has(4, "+- Apps (4)"));
	CHECK(vkeys(&m, ":ui full\r", 0) == TB_ACT_NONE && m.t.ui == TB_UI_FULL && m.t.utf8 && row_has(4, "Apps (4)"));
	CHECK(vkeys(&m, ":ui auto\r", 0) == TB_ACT_NONE && m.t.probe == 1 && m.want == TB_UI_AUTO);
	CHECK(vkeys(&m, ":ui purple\r", 0) == TB_ACT_NONE && m.t.probe == 1);
	tb_menu_tick(&m, TB_MENU_SETTLE_MS);
	vkeys(&m, "\033[1;1R\033[1;2R\033[>41;390;0c\033[?64c", 0);
	CHECK(vkeys(&m, ":ui basic\r", 0) == TB_ACT_NONE && m.t.ui == TB_UI_BASIC && m.session);
	tb_menu_ui(&m, TB_UI_AUTO, TB_THEME_MIDNIGHT, "");             /* apps/ read again */
	CHECK(m.t.ui == TB_UI_BASIC && m.session);
	tb_menu_terminal(&m);                                          /* a new terminal */
	CHECK(!m.session && m.want == TB_UI_AUTO && m.t.probe == 1);

	/* ui = plain: no escape sequences at all */
	vt_menu(&m, apps, 4, 1, 0, TB_UI_PLAIN);
	tb_menu_tick(&m, 1000);
	keys(&m, "x\b?\r\033[A");
	keys(&m, "about 2\r");
	tb_menu_page(&m, "Information", "plain text\r\n");
	tb_menu_message(&m, "default set", 0);
	CHECK(!vt.esc_seen);

	/* a whole screen is a few KB: it goes out over USB in a moment */
	vt_bytes = 0;
	vt_menu(&m, apps, 12, 0, 0, TB_UI_FULL);
	CHECKF(vt_bytes < 10000, "%lu bytes", (unsigned long)vt_bytes);
	vt_bytes = 0;
	tb_menu_tick(&m, 1000);
	CHECKF(vt_bytes < 600, "a countdown step: %lu bytes", (unsigned long)vt_bytes);
}

/* ---- the whole: drive, apps, switching, keep-data ------------------------------- */

static int put_file(const char *path, const struct mem *m) {
	FIL f;
	UINT n;
	if (f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return -1;
	FRESULT r = f_write(&f, m->p, m->n, &n);
	f_close(&f);
	return r == FR_OK && n == m->n ? 0 : -1;
}

static int find(struct tb_sys *s, const char *file) {
	for (int i = 0; i < s->napps; i++) if (!strcmp(s->apps[i].file, file)) return i;
	return -1;
}

static struct tb_sys sys;

static void test_sys(const struct tb_layout *lay) {
	printf("  %s layout\n", tb_layout_name(lay));
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, lay->flash);
	struct mem dj = load(FW "dirtyJtag.uf2"), mu = load(FW "musli.uf2"), mp = load(FW "micropython.uf2");
	uint8_t boot2[256];
	make_boot2(&dj, lay->tb_off, boot2);
	const struct tb_hook hook = { boot2, 0 };

	uint8_t cap = 0;
	while ((1u << cap) < lay->flash) cap++;
	sys.jedec = 0xEF4000u | cap;
	CHECK(tb_sys_init(&sys, lay, &fl, &hook) == 0);
	CHECK(sys.formatted && sys.cfg.timeout_s == 8);
	CHECK(sys.fs.fs_type == FS_FAT12 && sys.fs.csize == 8 && sys.fs.database % 8 == 0);
	CHECK(sys.fs.volbase == 0);    /* no partition table */
	char label[24];
	CHECK(f_getlabel("", label, 0) == FR_OK && !strcmp(label, TB_DRIVE_LABEL));
	/* the same label in the boot sector (fsck.fat 4.2 checks they match) */
	char bs[12] = "           ";
	memcpy(bs, TB_DRIVE_LABEL, strlen(TB_DRIVE_LABEL));
	CHECK(!memcmp(sf.mem + lay->drive_off + 43, bs, 11));
	/* only the drive's area and the state were written */
	int outside = 0;
	for (uint32_t s = 0; s < lay->flash / 4096; s++) {
		uint32_t o = s * 4096;
		if (sf.erases[s] && (o < lay->drive_off || o >= lay->drive_off + lay->drive_size) && o != lay->state_off) outside = 1;
	}
	CHECK(!outside);

	/* the computer copies apps in */
	CHECK(put_file("apps/dirtyJtag.uf2", &dj) == 0);
	CHECK(put_file("apps/musli.uf2", &mu) == 0);
	/* MicroPython (650 KB as .uf2) where it can run: its data area ends at
	 * 1 MB, so on flash of 4 MB and more */
	int mp_runs = lay->active >= 0x100000;
	if (mp_runs) CHECK(put_file("apps/micropython.uf2", &mp) == 0);
	struct mem junk = { (uint8_t *)"not an image", 12 };
	put_file("apps/README.txt", &junk);
	put_file("apps/._musli.uf2", &junk);     /* macOS's companion file */
	put_file("apps/broken.uf2", &junk);
	tb_disk_flush(&sys.disk);
	CHECK(tb_sys_scan(&sys) == 0);
	int want = mp_runs ? 4 : 3;
	CHECKF(sys.napps == want, "%d apps", sys.napps);
	int idj = find(&sys, "dirtyJtag.uf2"), imu = find(&sys, "musli.uf2"), imp = find(&sys, "micropython.uf2"),
	    ibr = find(&sys, "broken.uf2");
	CHECK(idj >= 0 && imu >= 0 && ibr >= 0 && (imp >= 0) == mp_runs);
	CHECK(sys.apps[idj].ok && sys.apps[imu].ok && !sys.apps[ibr].ok);
	if (imp >= 0) CHECK(sys.apps[imp].ok);
	CHECK(sys.deflt == find(&sys, "dirtyJtag.uf2"));      /* the first that can run (sorted: broken, dirtyJtag, ...) */

	/* start DirtyJTAG */
	simflash_counts_reset(&sf);
	CHECK(tb_sys_prepare(&sys, idj) == 0);
	CHECK(sf.violations == 0);
	CHECK(!memcmp(sf.mem, boot2, 256));
	struct tb_state st;
	CHECK(tb_state_read(&fl, lay->state_off, &st) && (st.flags & TB_STATE_ACTIVE) && !strcmp(st.app, "dirtyJtag.uf2"));
	CHECK(st.crc0 == tb_crc32(0, sf.mem, 4096) && st.crc == tb_crc32(0, sf.mem, st.end));
	/* again: nothing copied */
	simflash_counts_reset(&sf);
	CHECK(tb_sys_prepare(&sys, idj) == 0 && sf.total_erases == 0);
	/* the installer (or a UF2 dropped on the RP2040's drive) wrote over sector 0: copied again */
	sf.mem[300] ^= 0xFF;
	CHECK(tb_sys_prepare(&sys, idj) == 0 && sf.total_erases > 0 && tb_crc32(0, sf.mem, st.end) == st.crc);
	/* the file was replaced (same name): copied again */
	struct mem dj2 = copy_mem(dj);
	dj2.p[512 * 20 + 32 + 7] ^= 1;          /* a byte of code */
	put_file("apps/dirtyJtag.uf2", &dj2);
	tb_disk_flush(&sys.disk);
	tb_sys_scan(&sys);
	idj = find(&sys, "dirtyJtag.uf2");
	simflash_counts_reset(&sf);
	CHECK(tb_sys_prepare(&sys, idj) == 0 && sf.total_erases > 0);
	CHECK(sf.mem[20 * 256 + 7] == dj2.p[512 * 20 + 32 + 7]);

	/* the default from the menu: kept in the state while CONFIG.TXT stays */
	CHECK(tb_sys_set_default(&sys, find(&sys, "musli.uf2")) == 0);
	tb_sys_scan(&sys);
	CHECK(sys.deflt == find(&sys, "musli.uf2"));

	if (mp_runs) {
		/* MicroPython: its data area */
		imp = find(&sys, "micropython.uf2");
		CHECK(sys.app_data[imp].off == 0x0A0000 && sys.app_data[imp].size == 384 * 1024);
		CHECK(tb_sys_prepare(&sys, imp) == 0 && sf.violations == 0);
		/* its data area starts erased (it formats its filesystem) */
		int erased = 1;
		for (uint32_t i = 0x0A0000; i < 0x100000; i++) if (sf.mem[i] != 0xFF) { erased = 0; break; }
		CHECK(erased);
		/* MicroPython writes files */
		for (uint32_t i = 0x0A0000; i < 0x0A0000 + 8192; i++) sf.mem[i] = (uint8_t)(i * 13);
		sf.mem[0x0FFFFF] = 0x42;
		/* to DirtyJTAG: its data saved */
		CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == 0);
		FIL f;
		CHECK(f_open(&f, "data/micropython.bin", FA_READ) == FR_OK && f_size(&f) == 384 * 1024);
		f_close(&f);
		/* DirtyJTAG writes over MicroPython's area (as any app might, if it were bigger) */
		memset(sf.mem + 0x0A0000, 0, 4096);
		/* back to MicroPython: its files are back */
		CHECK(tb_sys_prepare(&sys, find(&sys, "micropython.uf2")) == 0);
		int back = sf.mem[0x0FFFFF] == 0x42;
		for (uint32_t i = 0x0A0000; i < 0x0A0000 + 8192 && back; i++) back = sf.mem[i] == (uint8_t)(i * 13);
		CHECK(back);
		/* away and back without a change: the saved copy is not rewritten */
		uint32_t before = sys.disk.erases;
		CHECK(tb_sys_prepare(&sys, find(&sys, "musli.uf2")) == 0);
		CHECK(sys.disk.erases == before);
		CHECK(tb_sys_prepare(&sys, find(&sys, "micropython.uf2")) == 0);
		CHECK(sf.mem[0x0FFFFF] == 0x42);
		/* keep-data off: a fresh area */
		sys.cfg.keep_data = 0;
		CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == 0);
		CHECK(tb_sys_prepare(&sys, find(&sys, "micropython.uf2")) == 0);
		CHECK(sf.mem[0x0FFFFF] == 0xFF);
		sys.cfg.keep_data = 1;
	}

	/* a power cut while copying: the next start finds no app in the active area */
	sf.fail_after = 3;
	CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == -1 || 1);
	sf.fail_after = 0;
	struct tb_state after;
	if (tb_state_read(&fl, lay->state_off, &after) && (after.flags & TB_STATE_ACTIVE))
		CHECK(tb_crc32(0, sf.mem, after.end) == after.crc);   /* if it says an app is there, it is whole */
	CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == 0);

	/* INFO.TXT */
	CHECK(tb_sys_write_info(&sys) == 0);
	static char info[TB_INFO_MAX];
	tb_sys_info(&sys, info, sizeof info);
	CHECK(strstr(info, "dirtyJtag.uf2") && strstr(info, "broken.uf2") && strstr(info, "cannot run"));
	CHECK(tb_sys_write_info(&sys) == 0);       /* its free space changed with the first write */
	simflash_counts_reset(&sf);
	CHECK(tb_sys_write_info(&sys) == 0 && sf.total_erases == 0);       /* unchanged: not rewritten */

	/* a restart: the drive is mounted, not made again; the state is kept */
	CHECK(tb_sys_init(&sys, lay, &fl, &hook) == 0 && !sys.formatted && sys.state_ok);
	tb_sys_scan(&sys);
	CHECK(sys.napps == want && sys.deflt == find(&sys, "musli.uf2"));
	/* CONFIG.TXT changed: its default wins over the menu's */
	struct mem cfg = { (uint8_t *)"default = dirtyJtag.uf2\r\ntimeout = 0\r\n", 39 };
	put_file("CONFIG.TXT", &cfg);
	tb_disk_flush(&sys.disk);
	CHECK(tb_sys_init(&sys, lay, &fl, &hook) == 0 && (sys.st.flags & TB_STATE_TIMEOUT0));
	tb_sys_scan(&sys);
	CHECK(sys.deflt == find(&sys, "dirtyJtag.uf2"));
	CHECK(sf.violations == 0);
	free(dj.p); free(dj2.p); free(mu.p); free(mp.p); free(sf.mem); free(sf.erases);
}

/* the layout rule (tb_layout.h), for every size */
static void test_layouts(void) {
	struct tb_layout l = { 0 };
	CHECK(tb_layout_for(3u << 20, &l) == -1 && tb_layout_for(512u << 10, &l) == -1 &&
	      tb_layout_for(32u << 20, &l) == -1);
	CHECK(tb_flash_from_cap(0x14) == 1u << 20 && tb_flash_from_cap(0x18) == 16u << 20 &&
	      tb_flash_from_cap(0x13) == 0 && tb_flash_from_cap(0x19) == 0);
	for (uint32_t mb = 1; mb <= 16; mb *= 2) {
		uint32_t f = mb << 20;
		CHECK(tb_layout_for(f, &l) == 0);
		CHECK(l.flash == f && l.active == f / 4 && l.drive_off == l.active);
		CHECK(l.drive_off + l.drive_size == l.tb_off && l.tb_off + TB_TOP == f);
		CHECK(l.tb_off + l.tb_size <= l.state_off && l.state_off == f - TB_SECTOR);
		CHECK(l.active % TB_SECTOR == 0 && l.drive_off % TB_SECTOR == 0 && l.tb_off % TB_SECTOR == 0);
		/* FAT12 with 4 KB clusters: fewer than 4085 of them */
		CHECK(l.drive_size / 4096 < 4085);
		CHECK(strcmp(tb_layout_name(&l), "?") != 0);
	}
	/* Toolbelt 1.0's two layouts are unchanged */
	CHECK(tb_layout_for(4u << 20, &l) == 0 && l.active == 0x100000 && l.drive_off == 0x100000 &&
	      l.drive_size == 0x2E0000 && l.tb_off == 0x3E0000 && l.state_off == 0x3FF000);
	CHECK(tb_layout_for(1u << 20, &l) == 0 && l.active == 0x40000 && l.drive_off == 0x40000 &&
	      l.drive_size == 0xA0000 && l.tb_off == 0x0E0000 && l.state_off == 0x0FF000);
}

int main(void) {
	tb_layout_for(4u << 20, &tb_layout_4m);
	tb_layout_for(1u << 20, &tb_layout_1m);
	test_layouts();
	test_crc();
	printf("images:\n");
	test_images();
	test_images_rp2350();
	test_rp2350_loop();
	test_copy();
	test_copy_rp2350();
	test_disk();
	test_state_config_boot();
	test_menu();
	test_vt();
	printf("drive and apps:\n");
	for (uint32_t mb = 1; mb <= 16; mb *= 2) {
		struct tb_layout l = { 0 };
		CHECK(tb_layout_for(mb << 20, &l) == 0);
		test_sys(&l);
	}
	printf("toolbelt tests: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
