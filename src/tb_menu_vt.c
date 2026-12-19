/*
 * Toolbelt: the full-screen menu's screen (tb_menu.h; docs/menu.md).
 *
 * An 80x24 VT100 screen in the colours of the Eurasian jay (Garrulus
 * glandarius): its fawn-pink, the black of its tail and moustache, the
 * blues of its wing. Five themes (CONFIG.TXT: theme = midnight, the
 * default; dusk, feather, wing, fawn). The colours, lines, boxes and rows
 * are lib/tbui's (shared with Toolbench); this file is the menu's layout.
 *
 *    1  TOOLBELT  1.2 · Raspberry Pi Pico · 4 MB flash · 1530 KB free
 *    2  ───────────────────────────────────────────── (a blue rule)
 *    4  ┌ Apps ──────────────────────────────────────────────────────┐
 *    5  │ * 1  DirtyJTAG          1.0.0     dirtyJtag.uf2     52 KB  │   10 rows,
 *   ..  │   2  dev_musli          ...                                │   scrolling
 *   15  └────────────────────────────────────────────────────────────┘
 *   16  ┌ apps/dirtyJtag.uf2 ────────────────────────────────────────┐
 *   ..  │ Program, version, board, size, data area or why it can't run│
 *   20  └────────────────────────────────────────────────────────────┘
 *   21  Starting DirtyJTAG in 5 s ████████████░░░░░░
 *   22  (messages)
 *   23  > (typed commands)
 *   24  Up/Dn choose  Enter start  D default  ...
 *
 * A page (help, info) takes rows 3 to 23 until a key.
 */

#include <stdio.h>
#include <string.h>
#include "tb_menu.h"

#define D_TITLE  0x01u
#define D_LIST   0x02u
#define D_DETAIL 0x04u
#define D_COUNT  0x08u
#define D_MSG    0x10u
#define D_CMD    0x20u
#define D_FOOT   0x40u
#define D_CLEAR  0x80u

#define COLS TBUI_COLS
#define INNER TBUI_INNER
#define BARW 30             /* the countdown bar */

/* the screen code below, in the names it had before lib/tbui */
#define C_BODY TBUI_BODY
#define C_BORDER TBUI_BORDER
#define C_DIM TBUI_DIM
#define C_SEL TBUI_SEL
#define C_SELDIM TBUI_SELDIM
#define C_ERR TBUI_ERR
#define C_HEAD TBUI_HEAD
#define C_ON TBUI_ON
#define C_OFF TBUI_OFF
#define sgr(m, r) tbui_sgr(&(m)->t, r)
#define at(m, r, c) tbui_at(&(m)->t, r, c)
#define put(m, s) tbui_put(&(m)->t, s)
#define spaces(m, n) tbui_spaces(&(m)->t, n)
#define field(m, s, w) tbui_field(&(m)->t, s, w)
#define box_top(m, r, s) tbui_box_top(&(m)->t, r, s)
#define box_bottom(m, r, s) tbui_box_bottom(&(m)->t, r, s)
#define box_left(m, r) tbui_box_left(&(m)->t, r)
#define box_right(m) tbui_box_right(&(m)->t)
#define box_text(m, r, c, s) tbui_box_text(&(m)->t, r, c, s)

/* ---- the regions ------------------------------------------------------------- */

static void kb(char *s, size_t n, uint32_t bytes) {
	snprintf(s, n, "%lu KB", (unsigned long)((bytes + 1023) / 1024));
}

static void scroll_to_shown(struct tb_menu *m) {
	if (m->shown >= 0) {
		if (m->shown < m->top) m->top = m->shown;
		if (m->shown >= m->top + TB_MENU_ROWS) m->top = m->shown - TB_MENU_ROWS + 1;
	}
	if (m->top > m->napps - TB_MENU_ROWS) m->top = m->napps - TB_MENU_ROWS;
	if (m->top < 0) m->top = 0;
}

static void draw_list(struct tb_menu *m) {
	char t[24], s[160];
	scroll_to_shown(m);
	snprintf(t, sizeof t, m->napps == 1 ? "Apps (1)" : "Apps (%d)", m->napps);
	box_top(m, 4, t);
	for (int r = 0; r < TB_MENU_ROWS; r++) {
		int i = m->top + r;
		box_left(m, 5 + r);
		if (i >= m->napps) {
			sgr(m, C_BODY);
			if (!m->napps && r == 1) field(m, "   No apps yet: copy .uf2 files into apps/ on the drive, then press R.", INNER);
			else spaces(m, INNER);
			box_right(m);
			continue;
		}
		const struct tb_app *a = &m->apps[i];
		int sel = i == m->shown;
		sgr(m, sel ? (a->ok ? C_SEL : C_SELDIM) : (a->ok ? C_BODY : C_DIM));
		if (a->ok) {
			char size[16];
			kb(size, sizeof size, a->size);
			snprintf(s, sizeof s, " %c%2d  %-23.23s %-14.14s %-20.20s %8s",
			         i == m->deflt ? '*' : ' ', i + 1, a->name, a->version, a->file, size);
		} else {
			snprintf(s, sizeof s, "  %2d  %-23.23s %-44.44s", i + 1, a->file,
			         a->why ? a->why : "cannot run");
		}
		field(m, s, INNER);
		box_right(m);
	}
	char more[48] = "";
	int above = m->top, below = m->napps - m->top - TB_MENU_ROWS;
	if (above > 0 && below > 0) snprintf(more, sizeof more, "%d above, %d below", above, below);
	else if (above > 0) snprintf(more, sizeof more, "%d more above", above);
	else if (below > 0) snprintf(more, sizeof more, "%d more below", below);
	box_bottom(m, 15, more[0] ? more : 0);
}

static void draw_detail(struct tb_menu *m) {
	char s[160], t[96];
	const struct tb_app *a = m->shown >= 0 && m->shown < m->napps ? &m->apps[m->shown] : 0;
	if (!a) {
		box_top(m, 16, "");
		box_text(m, 17, C_BODY, "The board's drive is on your computer: put apps (.uf2 files) in apps/,");
		box_text(m, 18, C_BODY, "then press R. CONFIG.TXT has the settings, INFO.TXT what is here.");
		box_text(m, 19, C_BODY, "");
		box_bottom(m, 20, 0);
		return;
	}
	snprintf(t, sizeof t, "apps/%s%s", a->file, m->shown == m->deflt ? "  (the default)" : "");
	box_top(m, 16, t);
	if (!a->ok) {
		snprintf(s, sizeof s, "Cannot run: %s", a->why ? a->why : "not an app for this board");
		box_text(m, 17, C_ERR, s);
		snprintf(s, sizeof s, "Program  %s %s", a->name, a->version);
		box_text(m, 18, C_BODY, s);
		box_text(m, 19, C_DIM, "Fix it or remove it on the drive, then press R.");
	} else {
		char size[16], pv[64], data[32];
		kb(size, sizeof size, a->size);
		/* what it says it is (binary info), then the facts */
		if (a->desc[0]) box_text(m, 17, C_HEAD, a->desc);
		else box_text(m, 17, C_DIM, "It does not say what it is (A: what it does say).");
		snprintf(pv, sizeof pv, "%s%s%s", a->name, a->version[0] ? " " : "", a->version);
		snprintf(s, sizeof s, "Program  %-36.36s Size  %s", pv, size);
		box_text(m, 18, C_BODY, s);
		if (a->data_size)
			snprintf(data, sizeof data, "%lu KB at 0x%06lX", (unsigned long)(a->data_size / 1024),
			         (unsigned long)a->data_off);
		else
			snprintf(data, sizeof data, "none");
		snprintf(s, sizeof s, "Board    %-36.36s Data  %s", a->board[0] ? a->board : "-", data);
		box_text(m, 19, C_BODY, s);
	}
	box_bottom(m, 20, a->ok ? "A: about" : 0);
}

int tb_menu_vt_bar(const struct tb_menu *m) {
	if (m->held || m->shown < 0 || !m->timeout_ms) return 0;
	return (int)(((uint64_t)m->left_ms * BARW + m->timeout_ms - 1) / m->timeout_ms);
}

static void draw_count(struct tb_menu *m) {
	char s[120];
	at(m, 21, 1);
	sgr(m, C_BODY);
	if (m->held || m->shown < 0) {
		sgr(m, C_DIM);
		field(m, m->napps ? "   Countdown stopped. Enter starts the chosen app." : "", COLS);
		m->bar = 0;
		return;
	}
	int secs = (int)((m->left_ms + 999) / 1000);
	snprintf(s, sizeof s, "   Starting %.24s in %d s ", m->apps[m->shown].name, secs);
	int n = (int)strlen(s);
	sgr(m, C_HEAD); field(m, s, n);
	int bar = tb_menu_vt_bar(m);
	m->bar = bar;
	sgr(m, C_ON); spaces(m, bar);
	sgr(m, C_OFF); spaces(m, BARW - bar);
	sgr(m, C_DIM); field(m, "  any key stops it", COLS - n - BARW);
}

static const char *const keys_menu[] = {
	"Up/Dn", "choose", "Enter", "start", "D", "default", "R", "rescan",
	"I", "info", "B", "bootloader", "?", "help", 0, 0
};
static const char *const keys_page[] = { "Up/Dn", "scroll", "any other key", "back", 0, 0 };

static void draw_page(struct tb_menu *m) {
	char line[INNER + 1];
	const char *t = m->page;
	int total = 0;
	for (const char *p = t; *p; p++) if (*p == '\n') total++;
	for (int skip = m->page_top; skip > 0 && *t; t++) if (*t == '\n') skip--;
	box_top(m, 3, m->page_title);
	for (int r = 0; r < TB_MENU_PAGE_ROWS; r++) {
		int n = 0;
		while (*t && *t != '\n') {
			if (*t != '\r' && n < INNER - 2) line[n++] = *t;
			t++;
		}
		if (*t == '\n') t++;
		line[n] = 0;
		box_left(m, 4 + r);
		sgr(m, C_BODY); put(m, " "); field(m, line, INNER - 1);
		box_right(m);
	}
	char more[24] = "";
	if (m->page_top + TB_MENU_PAGE_ROWS < total)
		snprintf(more, sizeof more, "%d more below", total - m->page_top - TB_MENU_PAGE_ROWS);
	box_bottom(m, 23, more[0] ? more : 0);
}

void tb_menu_vt_refresh(struct tb_menu *m) {
	struct tbui *t = &m->t;
	unsigned d = m->dirty;
	m->dirty = 0;
	tbui_begin(t, d & D_CLEAR);
	if (d & D_TITLE) tbui_title(t, "TOOLBELT", m->title);
	if (m->page) {
		if (d & (D_LIST | D_DETAIL | D_COUNT | D_MSG | D_CMD | D_CLEAR)) draw_page(m);
		if (d & (D_FOOT | D_CLEAR)) tbui_footer(t, keys_page);
		tbui_end(t, 0, 0, 0);
		return;
	}
	if (d & D_LIST) draw_list(m);
	if (d & D_DETAIL) draw_detail(m);
	if (d & D_COUNT) draw_count(m);
	if (d & D_MSG) tbui_message(t, 22, m->msg, m->msg_err);
	if (d & D_CMD) tbui_command(t, 23, m->line, m->nline);
	if (d & D_FOOT) tbui_footer(t, keys_menu);
	/* the cursor where typing goes */
	int n = m->nline > COLS - 6 ? COLS - 6 : m->nline;
	tbui_end(t, 23, 6 + n, 1);
}
