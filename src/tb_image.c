/*
 * Toolbelt: an app's image (tb_image.h).
 */

#include <string.h>
#include "tb_image.h"
#include "tb_rp2350.h"
#include "tb_layout.h"
#include "tb_crc.h"

#define UF2_MAGIC0      0x0A324655u
#define UF2_MAGIC1      0x9E5D5157u
#define UF2_MAGIC_END   0x0AB16F30u
#define UF2_NOT_FLASH   0x00000001u
#define UF2_FAMILY      0x00002000u

#define BI_MARKER_START 0x7188EBF2u
#define BI_MARKER_END   0xE71AA390u
#define BI_TAG_RP       0x5052u
#define BI_ID_AND_STRING 6
#define BI_BLOCK_DEVICE  7
#define BI_ID_NAME      0x02031C86u
#define BI_ID_VERSION   0x11A9BC3Au
#define BI_ID_BOARD     0xB63CFFBBu
#define BI_ID_URL       0x1856239Au
#define BI_ID_DESC      0xB6A07C19u
#define BI_ID_FEATURE   0xA1F4B453u

#define MAX_IMAGE       (16u << 20)     /* the flash window */

#if defined(PICO_RP2350) && PICO_RP2350
enum tb_chip tb_chip = TB_CHIP_RP2350;
#else
enum tb_chip tb_chip = TB_CHIP_RP2040;
#endif

/* the RP2350 boot ROM's blocks (picobin.h): a block in the image's first 4 KB
 * with an IMAGE_TYPE item saying what the image is for */
#define BLOCK_START     0xFFFFDED3u
#define BLOCK_END       0xAB123579u
#define ITEM_IMAGE_TYPE 0x42
#define ITEM_LAST       0xFF
#define IMAGE_TYPE_EXE  0x0001
#define IMAGE_CPU(t)    (((t) >> 8) & 7)        /* 0 Arm, 1 RISC-V */
#define IMAGE_CHIP(t)   (((t) >> 12) & 7)       /* 0 RP2040, 1 RP2350 */

static uint32_t chip_family(void) {
	return tb_chip == TB_CHIP_RP2350 ? TB_UF2_FAMILY_RP2350_ARM_S : TB_UF2_FAMILY_RP2040;
}

static uint32_t le32(const uint8_t *p) {
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* a UF2 block that holds bytes for this chip's flash: its flash offset
 * and payload; 0 if it is such a block, 1 if not, -1 read error */
static int uf2_block(const struct tb_file *f, uint32_t i, uint8_t *hdr,
                     uint32_t *off, uint32_t *len) {
	uint8_t end[4];
	if (f->read(f->ctx, i * 512, hdr, 32) || f->read(f->ctx, i * 512 + 508, end, 4))
		return -1;
	if (le32(hdr) != UF2_MAGIC0 || le32(hdr + 4) != UF2_MAGIC1 || le32(end) != UF2_MAGIC_END)
		return 1;
	uint32_t flags = le32(hdr + 8), addr = le32(hdr + 12), n = le32(hdr + 16);
	if (flags & UF2_NOT_FLASH) return 1;
	if ((flags & UF2_FAMILY) && le32(hdr + 28) != chip_family()) return 1;
	if (n == 0 || n > 476 || addr < TB_XIP_BASE || addr - TB_XIP_BASE + n > MAX_IMAGE)
		return 1;
	*off = addr - TB_XIP_BASE;
	*len = n;
	return 0;
}

static int read_bin(const struct tb_image *im, uint32_t off, uint8_t *buf, uint32_t len) {
	const struct tb_file *f = im->f;
	if (off >= f->size) { memset(buf, 0xFF, len); return 0; }
	uint32_t n = f->size - off < len ? f->size - off : len;
	if (f->read(f->ctx, off, buf, n)) return -1;
	memset(buf + n, 0xFF, len - n);
	return 0;
}

int tb_image_read(const struct tb_image *im, uint32_t off, void *out, uint32_t len) {
	uint8_t *buf = out;
	if (im->kind == TB_KIND_BIN) return read_bin(im, off, buf, len);
	const struct tb_file *f = im->f;
	while (len) {
		uint32_t in = off % 256, n = 256 - in < len ? 256 - in : len;
		int found = 0;
		if (im->sequential) {
			uint32_t i = im->first + off / 256;
			uint8_t hdr[32];
			uint32_t boff, blen;
			if (i < im->first + im->blocks) {
				int r = uf2_block(f, i, hdr, &boff, &blen);
				if (r < 0) return -1;
				if (r == 0 && boff == off - in) {
					uint32_t have = blen > in ? blen - in : 0;
					uint32_t take = have < n ? have : n;
					if (take && f->read(f->ctx, i * 512 + 32 + in, buf, take)) return -1;
					memset(buf + take, 0xFF, n - take);
					found = 1;
				}
			}
		} else {
			/* any order: look through every block (rare: the Pico SDK
			 * writes UF2s in address order) */
			uint32_t nb = f->size / 512;
			for (uint32_t i = 0; i < nb && !found; i++) {
				uint8_t hdr[32];
				uint32_t boff, blen;
				int r = uf2_block(f, i, hdr, &boff, &blen);
				if (r < 0) return -1;
				if (r == 0 && off >= boff && off < boff + blen) {
					uint32_t take = boff + blen - off < n ? boff + blen - off : n;
					if (f->read(f->ctx, i * 512 + 32 + (off - boff), buf, take)) return -1;
					n = take;
					found = 1;
				}
			}
		}
		if (!found) memset(buf, 0xFF, n);
		buf += n; off += n; len -= n;
	}
	return 0;
}

int tb_image_each(const struct tb_image *im,
                  int (*fn)(void *ctx, uint32_t off, const uint8_t *buf, uint32_t len),
                  void *ctx) {
	const struct tb_file *f = im->f;
	uint8_t data[476];
	if (im->kind == TB_KIND_BIN) {
		for (uint32_t off = 0; off < f->size; off += 256) {
			uint32_t n = f->size - off < 256 ? f->size - off : 256;
			if (f->read(f->ctx, off, data, n)) return -1;
			int r = fn(ctx, off, data, n);
			if (r) return r;
		}
		return 0;
	}
	uint32_t nb = f->size / 512;
	for (uint32_t i = 0; i < nb; i++) {
		uint8_t hdr[32];
		uint32_t off, len;
		int r = uf2_block(f, i, hdr, &off, &len);
		if (r < 0) return -1;
		if (r) continue;
		if (f->read(f->ctx, i * 512 + 32, data, len)) return -1;
		r = fn(ctx, off, data, len);
		if (r) return r;
	}
	return 0;
}

/* ---- binary info -------------------------------------------------------- */

struct bimap { uint32_t src, dst, dst_end; };

/* an address in the image (flash, or RAM that a copy table fills from
 * flash) as a flash offset; -1 if neither */
static int64_t bi_addr(uint32_t a, const struct bimap *m, int nm) {
	if (a >= TB_XIP_BASE && a < TB_XIP_BASE + MAX_IMAGE) return a - TB_XIP_BASE;
	for (int i = 0; i < nm; i++)
		if (a >= m[i].dst && a < m[i].dst_end) {
			uint32_t s = m[i].src + (a - m[i].dst);
			if (s >= TB_XIP_BASE && s < TB_XIP_BASE + MAX_IMAGE) return s - TB_XIP_BASE;
		}
	return -1;
}

static void bi_string(const struct tb_image *im, uint32_t a, const struct bimap *m, int nm,
                      char *out, int max) {
	int64_t off = bi_addr(a, m, nm);
	out[0] = 0;
	if (off < 0) return;
	char buf[128];
	if (tb_image_read(im, (uint32_t)off, buf, sizeof buf)) return;
	int i;
	/* one line of printable ASCII: a tab or a line break becomes a space */
	for (i = 0; i < max - 1 && i < (int)sizeof buf && buf[i]; i++)
		out[i] = (buf[i] >= 32 && buf[i] < 127) ? buf[i] :
		         (buf[i] == '\t' || buf[i] == '\n' || buf[i] == '\r') ? ' ' : '?';
	out[i] = 0;
	while (i > 0 && out[i - 1] == ' ') out[--i] = 0;
}

static void binary_info(struct tb_image *im) {
	/* the header: in the 256 bytes after boot2 (RP2040), after the vector
	 * table (RP2350: the first 1 KB) */
	uint8_t head[1024];
	uint32_t from = tb_chip == TB_CHIP_RP2350 ? 0 : 0x100, len = tb_chip == TB_CHIP_RP2350 ? 1024 : 256;
	if (tb_image_read(im, from, head, len)) return;
	int at = -1;
	for (int i = 0; i + 20 <= (int)len; i += 4)
		if (le32(head + i) == BI_MARKER_START && le32(head + i + 16) == BI_MARKER_END) { at = i; break; }
	if (at < 0) return;
	uint32_t start = le32(head + at + 4), end = le32(head + at + 8), map = le32(head + at + 12);

	struct bimap m[8];
	int nm = 0;
	if (map >= TB_XIP_BASE && map < TB_XIP_BASE + MAX_IMAGE) {
		for (; nm < 8; nm++) {
			uint8_t e[12];
			if (tb_image_read(im, map - TB_XIP_BASE + 12 * nm, e, 12)) return;
			if (le32(e) == 0) break;
			m[nm].src = le32(e); m[nm].dst = le32(e + 4); m[nm].dst_end = le32(e + 8);
		}
	}
	int64_t s = bi_addr(start, m, nm), e = bi_addr(end, m, nm);
	if (s < 0 || e < s || e - s > 4 * 512) return;
	for (int64_t p = s; p < e; p += 4) {
		uint8_t w[4], ent[20];
		if (tb_image_read(im, (uint32_t)p, w, 4)) return;
		int64_t eo = bi_addr(le32(w), m, nm);
		if (eo < 0 || tb_image_read(im, (uint32_t)eo, ent, sizeof ent)) continue;
		uint16_t type = ent[0] | ent[1] << 8, tag = ent[2] | ent[3] << 8;
		/* names: the Pico SDK's ids ("RP"); block devices: any tag
		 * (MicroPython declares its filesystem with its own, "MP") */
		if (type == BI_ID_AND_STRING && tag == BI_TAG_RP) {
			uint32_t id = le32(ent + 4), str = le32(ent + 8);
			if (id == BI_ID_NAME) bi_string(im, str, m, nm, im->name, sizeof im->name);
			else if (id == BI_ID_VERSION) bi_string(im, str, m, nm, im->version, sizeof im->version);
			else if (id == BI_ID_BOARD) bi_string(im, str, m, nm, im->board, sizeof im->board);
			else if (id == BI_ID_DESC) bi_string(im, str, m, nm, im->desc, sizeof im->desc);
			else if (id == BI_ID_URL) bi_string(im, str, m, nm, im->url, sizeof im->url);
			else if (id == BI_ID_FEATURE) {
				/* any number of them: as many whole lines as fit */
				char f[TB_DESC_MAX];
				bi_string(im, str, m, nm, f, sizeof f);
				size_t n = strlen(im->feat), k = strlen(f);
				if (k && n + k + 2 <= sizeof im->feat) { memcpy(im->feat + n, f, k); im->feat[n + k] = '\n'; im->feat[n + k + 1] = 0; }
			}
		} else if (type == BI_BLOCK_DEVICE && im->ndata < TB_MAX_AREAS) {
			uint32_t addr = le32(ent + 8), size = le32(ent + 12);
			if (addr >= TB_XIP_BASE && size) {
				im->data[im->ndata].off = addr - TB_XIP_BASE;
				im->data[im->ndata].size = size;
				im->ndata++;
			}
		}
	}
}

/* ---- the checks --------------------------------------------------------- */

static int bad(struct tb_image *im, const char *why) {
	im->ok = 0;
	im->why = why;
	return 0;
}

/* the RP2350's boot block: in the first 4 KB, an IMAGE_TYPE saying "an
 * executable for the RP2350's Arm cores"; NULL, or why not */
static const char *rp2350_image_def(const struct tb_image *im) {
	static uint8_t b[4096];
	if (tb_image_read(im, 0, b, sizeof b)) return "unreadable";
	for (uint32_t i = 0; i + 16 <= sizeof b; i += 4) {
		if (le32(b + i) != BLOCK_START) continue;
		/* its items, to the LAST item; then a link and the end marker */
		uint32_t at = i + 4;
		while (at + 4 <= sizeof b) {
			uint8_t type = b[at];
			uint32_t size = (type & 0x80) ? (uint32_t)(b[at + 1] | b[at + 2] << 8) : b[at + 1];
			if (type == ITEM_LAST) break;
			if (!size) break;
			if (type == ITEM_IMAGE_TYPE) {
				uint32_t t = b[at + 2] | (uint32_t)b[at + 3] << 8;
				if ((t & 0xF) != IMAGE_TYPE_EXE) return "not an executable (the RP2350's boot block says data)";
				if (IMAGE_CHIP(t) != 1) return "built for the RP2040 (this board has an RP2350)";
				if (IMAGE_CPU(t) == 1) return "built for the RP2350's RISC-V cores: Toolbelt runs Arm apps";
				if (IMAGE_CPU(t) != 0) return "built for an unknown CPU";
				return NULL;
			}
			at += 4 * size;
		}
	}
	/* no boot block: an RP2040 image (boot2 first) or none the boot ROM runs */
	uint8_t b2[256];
	memcpy(b2, b, sizeof b2);
	if (tb_boot2_valid(b2)) return "built for the RP2040 (this board has an RP2350)";
	return "no RP2350 boot block (IMAGE_DEF) in its first 4 KB: the boot ROM would not run it";
}

int tb_image_open(struct tb_image *im, const struct tb_file *f, enum tb_kind kind,
                  uint32_t active_size, const struct tb_area *extra) {
	memset(im, 0, sizeof *im);
	im->f = f;
	im->kind = kind;

	if (kind == TB_KIND_BIN) {
		if (f->size == 0) return bad(im, "empty file");
		im->end = f->size;
	} else {
		uint32_t nb = f->size / 512, lo = 0xFFFFFFFFu, hi = 0, n = 0, first = 0;
		uint32_t rp2040 = 0, rp2350 = 0, riscv = 0;
		int seq = 1;
		if (f->size % 512) return bad(im, "not a UF2 file (its size is not a multiple of 512)");
		for (uint32_t i = 0; i < nb; i++) {
			uint8_t hdr[32];
			uint32_t off, len;
			int r = uf2_block(f, i, hdr, &off, &len);
			if (r < 0) return -1;
			if (r) {
				/* another chip's, or another family's (the RP2350's
				 * first block): before the image, it keeps the rest in order */
				if (le32(hdr + 8) & UF2_FAMILY) {
					uint32_t fam = le32(hdr + 28);
					rp2040 += fam == TB_UF2_FAMILY_RP2040;
					rp2350 += fam == TB_UF2_FAMILY_RP2350_ARM_S || fam == TB_UF2_FAMILY_RP2350_ARM_NS;
					riscv += fam == TB_UF2_FAMILY_RP2350_RISCV;
				}
				if (n) seq = 0; else first = i + 1;
				continue;
			}
			if (off < lo) lo = off;
			if (off + len > hi) hi = off + len;
			if (off != 256 * n || len != 256 || first + n != i) seq = 0;
			n++;
		}
		if (n == 0) {
			if (riscv) return bad(im, "built for the RP2350's RISC-V cores: Toolbelt runs Arm apps");
			if (rp2350) return bad(im, "built for the RP2350 (this board has an RP2040)");
			if (rp2040) return bad(im, "built for the RP2040 (this board has an RP2350)");
			return bad(im, tb_chip == TB_CHIP_RP2350 ? "no RP2350 code in it (another chip's UF2?)"
			                                         : "no RP2040 code in it (another chip's UF2?)");
		}
		im->first = first;
		if (lo != 0) return bad(im, "not built for the start of flash");
		im->blocks = n;
		im->sequential = seq;
		im->end = hi;
	}
	if (im->end > active_size) return bad(im, "larger than the active area");

	uint32_t vt_off;
	if (tb_chip == TB_CHIP_RP2350) {
		const char *why = rp2350_image_def(im);
		if (why) return bad(im, why);
		vt_off = 0;
	} else {
		uint8_t b2[256];
		if (tb_image_read(im, 0, b2, sizeof b2)) return -1;
		int exit_ok = 0;
		for (int i = 0; i + 4 <= 252; i += 4)
			if (le32(b2 + i) == TB_XIP_BASE + 0x100) exit_ok = 1;
		if (!tb_boot2_valid(b2) || !exit_ok) {
			if (le32(b2) >= 0x20000000u && le32(b2) <= 0x20082000u)
				return bad(im, "built for the RP2350 (this board has an RP2040)");
			return bad(im, "not the Pico SDK's standard flash set-up code");
		}
		vt_off = 0x100;
	}

	/* the Arm start-up table: the stack in RAM, the start in the image */
	uint8_t vt[8];
	if (tb_image_read(im, vt_off, vt, sizeof vt)) return -1;
	uint32_t sp = le32(vt), pc = le32(vt + 4);
	uint32_t ram_end = tb_chip == TB_CHIP_RP2350 ? 0x20082000u : 0x20042000u;
	if (sp < 0x20000000u || sp > ram_end || !(pc & 1) ||
	    pc - TB_XIP_BASE < vt_off + 8 || pc - TB_XIP_BASE >= im->end)
		return bad(im, tb_chip == TB_CHIP_RP2350 ? "no start-up table at its start"
		                                         : "no start-up table after the flash set-up code");

	im->span = im->end;
	if (tb_chip == TB_CHIP_RP2350) {
		/* Toolbelt's block goes after the image (tb_rp2350.h) */
		struct tb_rp2350_loop lp;
		const char *why = tb_rp2350_loop(im, &lp);
		if (why) return bad(im, why);
		im->span = lp.block + TB_RP2350_BLOCK_SIZE;
		if (im->span > active_size) return bad(im, "larger than the active area");
	}

	binary_info(im);
	if (extra && extra->size && im->ndata < TB_MAX_AREAS)
		im->data[im->ndata++] = *extra;

	uint32_t code_end = (im->span + TB_SECTOR - 1) & ~(TB_SECTOR - 1);
	for (int i = 0; i < im->ndata; i++) {
		const struct tb_area *a = &im->data[i];
		if (a->off + a->size > active_size || a->off + a->size < a->off)
			return bad(im, "keeps data outside the active area, where the drive is");
		if (a->off < code_end)
			return bad(im, a->off >= ((im->end + TB_SECTOR - 1) & ~(TB_SECTOR - 1))
			               ? "no room for Toolbelt's boot block between its code and its data area"
			               : "its data area overlaps its code");
		if (a->off % TB_SECTOR || a->size % TB_SECTOR)
			return bad(im, "its data area is not in whole 4 KB sectors");
	}
	/* Machdyne BASIC before Toolbelt support keeps its files in the upper
	 * half of the flash without declaring them: where the drive is */
	if (!strcmp(im->name, "werkzeug") && im->ndata == 0)
		return bad(im, "Machdyne BASIC without Toolbelt support: its files would overwrite the drive");

	im->ok = 1;
	im->why = 0;
	return 0;
}
