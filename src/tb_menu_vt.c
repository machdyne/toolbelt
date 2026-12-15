/*
 * Toolbelt: the full-screen menu's screen (tb_menu.h; docs/menu.md).
 *
 * An 80x24 VT100 screen in the colours of the Eurasian jay (Garrulus
 * glandarius): its fawn-pink, the black of its tail and moustache, the
 * blues of its wing. Five themes (CONFIG.TXT: theme = midnight, the
 * default; dusk, feather, wing, fawn). Only what every terminal
 * since the VT100 knows, plus colour: cursor moves (CUP), erase (ED, EL),
 * attributes (SGR: xterm's 256 colours for ui = full, each after its 16
 * colour fallback; the 16 ANSI colours for ui = basic) and lines: Unicode's
 * box drawing (or DEC's) for ui = full, ASCII for ui = basic.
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

#define COLS 80
#define INNER 74            /* a box's inside: columns 4 to 77 */
#define BARW 30             /* the countdown bar */

enum { C_BODY, C_BORDER, C_DIM, C_SEL, C_SELDIM, C_BAR, C_KEY, C_TAG, C_ERR, C_HEAD, C_ON, C_OFF, C_RULE, C_N };

/* the themes, in xterm's 256 colours: background, then foreground. The
 * jay's colours: 181 fawn-pink, 16 black, 27/26/75 the wing's blues.
 *
 * Each is sent after its 16-colour fallback (pal_dark, pal_light), in a
 * sequence of its own, then blink off: a terminal without 256 colours
 * (minicom) ignores the 38 and 48 but reads the 5 in "38;5;N" as blink,
 * and every N as an attribute of its own. So no N here is one that means
 * something alone: none of 1-9 (bold ... crossed out), 21, 22 (bold off),
 * 30-49 (colours), 90-107 (bright colours). */
#define P(bg, fg) "48;5;" #bg ";38;5;" #fg
static const char *const themes[TB_THEME_N][C_N] = {
	[TB_THEME_MIDNIGHT] = {         /* black; blue lines; fawn bars */
		P(16, 250), P(16, 27), P(16, 240), P(27, 231) ";1", P(27, 153), P(181, 16),
		P(181, 26) ";1", P(26, 231) ";1", P(16, 203) ";1", P(16, 181) ";1", P(75, 16),
		P(236, 250), P(16, 27) },
	[TB_THEME_DUSK] = {             /* near black, fawn text, brown lines; black bars */
		P(234, 181), P(234, 131), P(234, 241), P(26, 231) ";1", P(26, 146), P(16, 181),
		P(16, 75) ";1", P(26, 231) ";1", P(234, 203) ";1", P(234, 223) ";1", P(26, 231),
		P(238, 181), P(234, 27) },
	[TB_THEME_FEATHER] = {          /* dark grey, brown lines; fawn bars */
		P(235, 252), P(235, 138), P(235, 243), P(26, 231) ";1", P(26, 146), P(181, 235),
		P(181, 26) ";1", P(26, 231) ";1", P(235, 203) ";1", P(235, 181) ";1", P(27, 231),
		P(237, 252), P(235, 27) },
	[TB_THEME_WING] = {             /* the wing's deep blue; a fawn bar on the chosen app */
		P(17, 189), P(17, 26), P(17, 61), P(181, 16) ";1", P(181, 131), P(16, 181),
		P(16, 117) ";1", P(181, 16) ";1", P(17, 210) ";1", P(17, 223) ";1", P(181, 16),
		P(18, 189), P(17, 27) },
	[TB_THEME_FAWN] = {             /* light: the jay's fawn; black bars */
		P(181, 235), P(181, 131), P(181, 131), P(26, 231) ";1", P(26, 189), P(16, 181),
		P(16, 75) ";1", P(26, 231) ";1", P(181, 124) ";1", P(181, 235) ";1", P(26, 231),
		P(138, 235), P(181, 26) },
};

/* the 16 ANSI colours: ui = basic, and the fallbacks above */
static const char *const pal_dark[C_N] = {
	[C_BODY]   = "40;37",
	[C_BORDER] = "40;34",
	[C_DIM]    = "40;90",
	[C_SEL]    = "44;97;1",
	[C_SELDIM] = "44;37",
	[C_BAR]    = "47;30",
	[C_KEY]    = "47;34;1",
	[C_TAG]    = "44;97;1",
	[C_ERR]    = "40;91;1",
	[C_HEAD]   = "40;97;1",
	[C_ON]     = "46;30",
	[C_OFF]    = "44;37",
	[C_RULE]   = "40;34",
};
static const char *const pal_light[C_N] = {
	[C_BODY]   = "47;30",
	[C_BORDER] = "47;30",
	[C_DIM]    = "47;90",
	[C_SEL]    = "44;97;1",
	[C_SELDIM] = "44;37",
	[C_BAR]    = "40;37",
	[C_KEY]    = "40;96;1",
	[C_TAG]    = "44;97;1",
	[C_ERR]    = "47;31;1",
	[C_HEAD]   = "47;30;1",
	[C_ON]     = "44;97",
	[C_OFF]    = "40;37",
	[C_RULE]   = "47;34",
};

const char *const tb_menu_themes[TB_THEME_N] = {
	[TB_THEME_MIDNIGHT] = "midnight", [TB_THEME_DUSK] = "dusk", [TB_THEME_FEATHER] = "feather",
	[TB_THEME_WING] = "wing", [TB_THEME_FAWN] = "fawn",
};

/* ---- output ------------------------------------------------------------------ */

static void flush(struct tb_menu *m) {
	if (m->nob && m->out) { m->ob[m->nob] = 0; m->out(m->ctx, m->ob); }
	m->nob = 0;
}

static void putn(struct tb_menu *m, const char *s, int n) {
	while (n-- > 0) {
		if (m->nob >= (int)sizeof m->ob - 1) flush(m);
		m->ob[m->nob++] = *s++;
	}
}

static void put(struct tb_menu *m, const char *s) { putn(m, s, (int)strlen(s)); }

static void sgr(struct tb_menu *m, int role) {
	if (role == m->role) return;
	m->role = role;
	int t = m->theme < TB_THEME_N ? m->theme : 0;
	put(m, "\033[0;");
	put(m, (m->ui == TB_UI_FULL && t == TB_THEME_FAWN ? pal_light : pal_dark)[role]);
	put(m, "m");
	if (m->ui == TB_UI_FULL) {
		put(m, "\033[");
		put(m, themes[t][role]);
		put(m, "m\033[25m");
	}
}

static void at(struct tb_menu *m, int row, int col) {
	char s[16];
	snprintf(s, sizeof s, "\033[%d;%dH", row, col);
	put(m, s);
}

static void spaces(struct tb_menu *m, int n) { while (n-- > 0) put(m, " "); }

/* lines, named by their DEC line-drawing letters: l k m j corners, q
 * horizontal, x vertical, ~ a dot. ui = full: Unicode's box drawing, in
 * UTF-8, or DEC's own set (ESC ( 0) where the terminal is not UTF-8;
 * ui = basic: ASCII (minicom loses both: DEC's set, and UTF-8 characters
 * that its reads cut in two) */
static void line_chars(struct tb_menu *m, char c, int n) {
	static const char dec[] = "lkmjqx~";
	static const char *const utf8[] = { "\u250C", "\u2510", "\u2514", "\u2518", "\u2500", "\u2502", "\u00B7" };
	static const char ascii[] = "++++-||";
	const char *p = strchr(dec, c);
	int i = p ? (int)(p - dec) : 4;
	if (m->ui == TB_UI_FULL && !m->utf8) {     /* a terminal that is not UTF-8: DEC's */
		put(m, "\033(0");
		while (n-- > 0) putn(m, &dec[i], 1);
		put(m, "\033(B");
		return;
	}
	while (n-- > 0) {
		if (m->ui == TB_UI_FULL) put(m, utf8[i]);
		else putn(m, &ascii[i], 1);
	}
}

/* text in exactly w columns: cut or padded; anything but printable ASCII as ? */
static void field(struct tb_menu *m, const char *s, int w) {
	int n = 0;
	for (; s && *s && n < w; s++, n++) {
		char c = (*s >= 32 && *s < 127) ? *s : '?';
		putn(m, &c, 1);
	}
	spaces(m, w - n);
}

/* ---- boxes ------------------------------------------------------------------- */

static void box_top(struct tb_menu *m, int row, const char *title) {
	at(m, row, 1);
	sgr(m, C_BODY); spaces(m, 2);
	sgr(m, C_BORDER); line_chars(m, 'l', 1); line_chars(m, 'q', 1);
	int n = 0;
	if (title && *title) {
		char t[INNER];
		snprintf(t, sizeof t, " %s ", title);
		n = (int)strlen(t);
		if (n > INNER - 2) n = INNER - 2;
		sgr(m, C_HEAD); field(m, t, n);
	}
	sgr(m, C_BORDER); line_chars(m, 'q', INNER - 1 - n); line_chars(m, 'k', 1);
	sgr(m, C_BODY); spaces(m, 2);
}

static void box_bottom(struct tb_menu *m, int row, const char *label) {
	at(m, row, 1);
	sgr(m, C_BODY); spaces(m, 2);
	sgr(m, C_BORDER); line_chars(m, 'm', 1);
	int n = label ? (int)strlen(label) + 2 : 0;
	line_chars(m, 'q', INNER - n - 1);
	if (n) { char t[40]; snprintf(t, sizeof t, " %s ", label); sgr(m, C_DIM); field(m, t, n); sgr(m, C_BORDER); }
	line_chars(m, 'q', 1);
	line_chars(m, 'j', 1);
	sgr(m, C_BODY); spaces(m, 2);
}

/* a box row: the left border; the caller writes INNER columns, then box_right */
static void box_left(struct tb_menu *m, int row) {
	at(m, row, 1);
	sgr(m, C_BODY); spaces(m, 2);
	sgr(m, C_BORDER); line_chars(m, 'x', 1);
}

static void box_right(struct tb_menu *m) {
	sgr(m, C_BORDER); line_chars(m, 'x', 1);
	sgr(m, C_BODY); spaces(m, 2);
}

static void box_text(struct tb_menu *m, int row, int role, const char *s) {
	box_left(m, row);
	sgr(m, role); put(m, " "); field(m, s, INNER - 1);
	box_right(m);
}

/* ---- the regions ------------------------------------------------------------- */

static void draw_title(struct tb_menu *m) {
	at(m, 1, 1);
	sgr(m, C_BAR); put(m, " ");
	sgr(m, C_TAG); put(m, " TOOLBELT ");
	sgr(m, C_BAR);
	int col = 12;
	const char *t = m->title ? m->title : "";
	while (*t && col < COLS - 4) {
		const char *e = strchr(t, '\t');
		int n = e ? (int)(e - t) : (int)strlen(t);
		if (n > COLS - 1 - col - 2) n = COLS - 1 - col - 2;
		put(m, "  "); field(m, t, n);
		col += 2 + n;
		t += n;
		if (*t != '\t') break;
		t++;
		if (col + 3 < COLS - 4) { put(m, "  "); line_chars(m, '~', 1); col += 3; }
	}
	spaces(m, COLS - col + 1);
	at(m, 2, 1);
	/* (as wide as the boxes: minicom loses some of a full-width run of
	 * UTF-8 line characters) */
	sgr(m, C_BODY); spaces(m, 2);
	sgr(m, C_RULE); line_chars(m, 'q', COLS - 4);
	sgr(m, C_BODY); spaces(m, 2);
	at(m, 3, 1);
	sgr(m, C_BODY); spaces(m, COLS);
}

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
		char size[16];
		kb(size, sizeof size, a->size);
		snprintf(s, sizeof s, "Program  %-34.34s Version  %s", a->name, a->version[0] ? a->version : "-");
		box_text(m, 17, C_BODY, s);
		snprintf(s, sizeof s, "Board    %-34.34s Size     %s", a->board[0] ? a->board : "-", size);
		box_text(m, 18, C_BODY, s);
		if (a->data_size)
			snprintf(s, sizeof s, "Data     0x%06lX, %lu KB: kept on the drive while other apps run",
			         (unsigned long)a->data_off, (unsigned long)(a->data_size / 1024));
		else
			snprintf(s, sizeof s, "Data     none declared");
		box_text(m, 19, C_BODY, s);
	}
	box_bottom(m, 20, 0);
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

static void draw_msg(struct tb_menu *m) {
	at(m, 22, 1);
	sgr(m, m->msg_err ? C_ERR : C_HEAD);
	put(m, "   ");
	field(m, m->msg, COLS - 3);
}

static void draw_cmd(struct tb_menu *m) {
	at(m, 23, 1);
	sgr(m, C_BODY);
	int n = m->nline;
	const char *l = m->line;
	if (n > COLS - 6) { l += n - (COLS - 6); n = COLS - 6; }
	put(m, "   > ");
	putn(m, l, n);
	spaces(m, COLS - 5 - n);
}

static void footer(struct tb_menu *m, const char *const *keys) {
	at(m, 24, 1);
	sgr(m, C_BAR);
	int col = 1;
	for (; keys[0]; keys += 2) {
		int n = 1 + (int)strlen(keys[0]) + 1 + (int)strlen(keys[1]) + 1;
		if (col + n > COLS) break;
		put(m, " ");
		sgr(m, C_KEY); put(m, keys[0]);
		sgr(m, C_BAR); put(m, " "); put(m, keys[1]); put(m, " ");
		col += n;
	}
	/* the last column without a wrap: an erase to the end of the line */
	put(m, "\033[K");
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
	unsigned d = m->dirty;
	m->dirty = 0;
	m->role = -1;
	put(m, "\033[?25l");
	if (d & D_CLEAR) {
		put(m, "\033[0m\033(B");
		sgr(m, C_BODY);
		put(m, "\033[2J");
	}
	if (d & D_TITLE) draw_title(m);
	if (m->page) {
		if (d & (D_LIST | D_DETAIL | D_COUNT | D_MSG | D_CMD | D_CLEAR)) draw_page(m);
		if (d & (D_FOOT | D_CLEAR)) footer(m, keys_page);
		flush(m);
		return;
	}
	if (d & D_LIST) draw_list(m);
	if (d & D_DETAIL) draw_detail(m);
	if (d & D_COUNT) draw_count(m);
	if (d & D_MSG) draw_msg(m);
	if (d & D_CMD) draw_cmd(m);
	if (d & D_FOOT) footer(m, keys_menu);
	/* the cursor where typing goes */
	int n = m->nline > COLS - 6 ? COLS - 6 : m->nline;
	at(m, 23, 6 + n);
	sgr(m, C_BODY);
	put(m, "\033[?25h");
	flush(m);
}
