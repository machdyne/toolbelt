/*
 * tbui: the terminal side of Toolbelt's full-screen menu (tbui.h).
 *
 * Only what every terminal since the VT100 knows, plus colour: cursor
 * moves (CUP), erase (ED, EL), attributes (SGR: xterm's 256 colours for
 * ui = full, each after its 16-colour fallback; the 16 ANSI colours for
 * ui = basic) and lines: Unicode's box drawing (or DEC's) for ui = full,
 * ASCII for ui = basic.
 */

#include <stdio.h>
#include <string.h>
#include "tbui.h"

const char *const tbui_uis[4] = { "plain", "full", "basic", "auto" };
const char *const tbui_themes[TBUI_NTHEMES] = {
	[TBUI_MIDNIGHT] = "midnight", [TBUI_DUSK] = "dusk", [TBUI_FEATHER] = "feather",
	[TBUI_WING] = "wing", [TBUI_FAWN] = "fawn",
};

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
static const char *const themes[TBUI_NTHEMES][TBUI_NROLES] = {
	[TBUI_MIDNIGHT] = {             /* black; blue lines; fawn bars */
		P(16, 250), P(16, 27), P(16, 240), P(27, 231) ";1", P(27, 153), P(181, 16),
		P(181, 26) ";1", P(26, 231) ";1", P(16, 203) ";1", P(16, 181) ";1", P(75, 16),
		P(236, 250), P(16, 27) },
	[TBUI_DUSK] = {                 /* near black, fawn text, brown lines; black bars */
		P(234, 181), P(234, 131), P(234, 241), P(26, 231) ";1", P(26, 146), P(16, 181),
		P(16, 75) ";1", P(26, 231) ";1", P(234, 203) ";1", P(234, 223) ";1", P(26, 231),
		P(238, 181), P(234, 27) },
	[TBUI_FEATHER] = {              /* dark grey, brown lines; fawn bars */
		P(235, 252), P(235, 138), P(235, 243), P(26, 231) ";1", P(26, 146), P(181, 235),
		P(181, 26) ";1", P(26, 231) ";1", P(235, 203) ";1", P(235, 181) ";1", P(27, 231),
		P(237, 252), P(235, 27) },
	[TBUI_WING] = {                 /* the wing's deep blue; a fawn bar on the chosen row */
		P(17, 189), P(17, 26), P(17, 61), P(181, 16) ";1", P(181, 131), P(16, 181),
		P(16, 117) ";1", P(181, 16) ";1", P(17, 210) ";1", P(17, 223) ";1", P(181, 16),
		P(18, 189), P(17, 27) },
	[TBUI_FAWN] = {                 /* light: the jay's fawn; black bars */
		P(181, 235), P(181, 131), P(181, 131), P(26, 231) ";1", P(26, 189), P(16, 181),
		P(16, 75) ";1", P(26, 231) ";1", P(181, 124) ";1", P(181, 235) ";1", P(26, 231),
		P(138, 235), P(181, 26) },
};

/* the 16 ANSI colours: ui = basic, and the fallbacks above */
static const char *const pal_dark[TBUI_NROLES] = {
	[TBUI_BODY]   = "40;37",
	[TBUI_BORDER] = "40;34",
	[TBUI_DIM]    = "40;90",
	[TBUI_SEL]    = "44;97;1",
	[TBUI_SELDIM] = "44;37",
	[TBUI_BAR]    = "47;30",
	[TBUI_KEY]    = "47;34;1",
	[TBUI_TAG]    = "44;97;1",
	[TBUI_ERR]    = "40;91;1",
	[TBUI_HEAD]   = "40;97;1",
	[TBUI_ON]     = "46;30",
	[TBUI_OFF]    = "44;37",
	[TBUI_RULE]   = "40;34",
};
static const char *const pal_light[TBUI_NROLES] = {
	[TBUI_BODY]   = "47;30",
	[TBUI_BORDER] = "47;30",
	[TBUI_DIM]    = "47;90",
	[TBUI_SEL]    = "44;97;1",
	[TBUI_SELDIM] = "44;37",
	[TBUI_BAR]    = "40;37",
	[TBUI_KEY]    = "40;96;1",
	[TBUI_TAG]    = "44;97;1",
	[TBUI_ERR]    = "47;31;1",
	[TBUI_HEAD]   = "47;30;1",
	[TBUI_ON]     = "44;97",
	[TBUI_OFF]    = "40;37",
	[TBUI_RULE]   = "47;34",
};

void tbui_init(struct tbui *t, void (*out)(void *ctx, const char *s), void *ctx) {
	memset(t, 0, sizeof *t);
	t->out = out;
	t->ctx = ctx;
	t->utf8 = 1;
	t->role = -1;
}

/* ---- input --------------------------------------------------------------------- */

int tbui_event(struct tbui *t) {
	int e = t->event;
	t->event = TBUI_EV_NONE;
	return e;
}

static void decide(struct tbui *t) {
	t->probe = 0;
	t->ui = t->da2 ? TBUI_FULL : TBUI_BASIC;
	t->event = TBUI_EV_DECIDED;
}

static void ask(struct tbui *t) {
	t->asked++;
	t->ncpr = 0;
	t->probe_ms = t->now;
	tbui_raw(t, "\033[6n\u2500\033[6n\033[>c\033[c");
}

void tbui_probe(struct tbui *t) {
	t->ui = TBUI_PLAIN;
	t->probe = 1;
	t->probe_ms = t->now;
	t->asked = 0;
	t->da2 = t->utf8 = 0;
	t->esc = 0;
}

int tbui_tick(struct tbui *t, uint32_t ms, int *key) {
	t->now += ms;
	if (t->probe == 1) {
		if (!t->asked) {
			if (t->now - t->probe_ms >= TBUI_SETTLE_MS) ask(t);
		} else if (t->now - t->probe_ms >= TBUI_PROBE_MS) {
			if (t->da2) decide(t);
			else if (t->asked < 2) ask(t);
			else {
				t->probe = 2;   /* nobody there to answer (a script, a log): plain */
				t->ui = TBUI_PLAIN;
				t->event = TBUI_EV_SILENT;
			}
		}
	}
	if (t->esc == 1 && t->now - t->esc_ms >= TBUI_ESC_MS) {
		t->esc = 0;
		*key = TBUI_KEY_ESC;
		return 1;
	}
	return 0;
}

int tbui_byte(struct tbui *t, unsigned char c, int keys[2]) {
	int n = 0;
	if (t->esc == 1) {
		if (c == '[' || c == 'O') { t->esc = 2; t->esc_p = t->esc_p2 = t->esc_priv = 0; return 0; }
		t->esc = 0;
		keys[n++] = TBUI_KEY_ESC;       /* then c, below */
	} else if (t->esc >= 2) {
		if (t->esc == 2 && !t->esc_p && !t->esc_priv && (c == '?' || c == '>')) { t->esc_priv = c; return 0; }
		if (c >= '0' && c <= '9') {
			if (t->esc == 2 && t->esc_p < 1000) t->esc_p = t->esc_p * 10 + (c - '0');
			if (t->esc == 3 && t->esc_p2 < 1000) t->esc_p2 = t->esc_p2 * 10 + (c - '0');
			return 0;
		}
		if (c == ';') { t->esc = t->esc == 2 ? 3 : 4; return 0; }
		int p = t->esc_p, k = 0, np = t->esc;  /* np: 2 one parameter (or none), 3 two, 4 more */
		t->esc = 0;
		if (c < 0x40 || c > 0x7E) return 0;
		if (t->probe && (c == 'R' || c == 'c')) {
			/* answers have parameters; the questions echoed back do not */
			if (c == 'R' && np >= 3) {
				if (t->ncpr++ == 0) t->cpr1 = t->esc_p2;
				else t->utf8 = t->esc_p2 - t->cpr1 == 1;   /* the line character took one column */
			} else if (c == 'c' && (p || np >= 3)) {
				if (t->esc_priv == '>') t->da2 = 1;
				else if (t->esc_priv == '?') decide(t);  /* DA1: asked last, so answered last */
			}
			return 0;
		}
		if (t->esc_priv) return 0;
		switch (c) {
		case 'A': k = TBUI_KEY_UP; break;
		case 'B': k = TBUI_KEY_DOWN; break;
		case 'C': k = TBUI_KEY_RIGHT; break;
		case 'D': k = TBUI_KEY_LEFT; break;
		case 'H': k = TBUI_KEY_HOME; break;
		case 'F': k = TBUI_KEY_END; break;
		case '~':
			if (p == 1 || p == 7) k = TBUI_KEY_HOME;
			else if (p == 4 || p == 8) k = TBUI_KEY_END;
			else if (p == 5) k = TBUI_KEY_PGUP;
			else if (p == 6) k = TBUI_KEY_PGDN;
			else if (p == 3) k = TBUI_KEY_DEL;
			break;
		}
		if (k) keys[n++] = k;
		return n;
	}
	if (c == 27) { t->esc = 1; t->esc_ms = t->now; return n; }
	keys[n++] = c;
	return n;
}

/* ---- output -------------------------------------------------------------------- */

void tbui_flush(struct tbui *t) {
	if (t->nob && t->out) { t->ob[t->nob] = 0; t->out(t->ctx, t->ob); }
	t->nob = 0;
}

void tbui_raw(struct tbui *t, const char *s) {
	tbui_flush(t);
	if (t->out) t->out(t->ctx, s);
}

void tbui_putn(struct tbui *t, const char *s, int n) {
	while (n-- > 0) {
		if (t->nob >= (int)sizeof t->ob - 1) tbui_flush(t);
		t->ob[t->nob++] = *s++;
	}
}

void tbui_put(struct tbui *t, const char *s) { tbui_putn(t, s, (int)strlen(s)); }

void tbui_sgr(struct tbui *t, int role) {
	if (role == t->role) return;
	t->role = role;
	int th = t->theme >= 0 && t->theme < TBUI_NTHEMES ? t->theme : 0;
	tbui_put(t, "\033[0;");
	tbui_put(t, (t->ui == TBUI_FULL && th == TBUI_FAWN ? pal_light : pal_dark)[role]);
	tbui_put(t, "m");
	if (t->ui == TBUI_FULL) {
		tbui_put(t, "\033[");
		tbui_put(t, themes[th][role]);
		tbui_put(t, "m\033[25m");
	}
}

void tbui_at(struct tbui *t, int row, int col) {
	char s[16];
	snprintf(s, sizeof s, "\033[%d;%dH", row, col);
	tbui_put(t, s);
}

void tbui_spaces(struct tbui *t, int n) { while (n-- > 0) tbui_put(t, " "); }

/* ui = full: Unicode's box drawing, in UTF-8, or DEC's own set (ESC ( 0)
 * where the terminal is not UTF-8; ui = basic: ASCII (minicom loses both:
 * DEC's set, and UTF-8 characters that its reads cut in two) */
void tbui_lines(struct tbui *t, char c, int n) {
	static const char dec[] = "lkmjqx~";
	static const char *const utf8[] = { "\u250C", "\u2510", "\u2514", "\u2518", "\u2500", "\u2502", "\u00B7" };
	static const char ascii[] = "++++-||";
	const char *p = strchr(dec, c);
	int i = p ? (int)(p - dec) : 4;
	if (t->ui == TBUI_FULL && !t->utf8) {
		tbui_put(t, "\033(0");
		while (n-- > 0) tbui_putn(t, &dec[i], 1);
		tbui_put(t, "\033(B");
		return;
	}
	while (n-- > 0) {
		if (t->ui == TBUI_FULL) tbui_put(t, utf8[i]);
		else tbui_putn(t, &ascii[i], 1);
	}
}

void tbui_field(struct tbui *t, const char *s, int w) {
	int n = 0;
	for (; s && *s && n < w; s++, n++) {
		char c = (*s >= 32 && *s < 127) ? *s : '?';
		tbui_putn(t, &c, 1);
	}
	tbui_spaces(t, w - n);
}

void tbui_begin(struct tbui *t, int clear) {
	t->role = -1;
	tbui_put(t, "\033[?25l");
	if (clear) {
		tbui_put(t, "\033[0m\033(B");
		tbui_sgr(t, TBUI_BODY);
		tbui_put(t, "\033[2J");
	}
}

void tbui_end(struct tbui *t, int row, int col, int show) {
	if (show) {
		tbui_at(t, row, col);
		tbui_sgr(t, TBUI_BODY);
		tbui_put(t, "\033[?25h");
	}
	tbui_flush(t);
}

void tbui_leave(struct tbui *t) {
	tbui_raw(t, "\033[0m\033(B\033[2J\033[H\033[?25h");
}

/* ---- boxes and rows ------------------------------------------------------------ */

void tbui_box_top(struct tbui *t, int row, const char *title) {
	tbui_at(t, row, 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
	tbui_sgr(t, TBUI_BORDER); tbui_lines(t, 'l', 1); tbui_lines(t, 'q', 1);
	int n = 0;
	if (title && *title) {
		char s[TBUI_INNER];
		snprintf(s, sizeof s, " %s ", title);
		n = (int)strlen(s);
		if (n > TBUI_INNER - 2) n = TBUI_INNER - 2;
		tbui_sgr(t, TBUI_HEAD); tbui_field(t, s, n);
	}
	tbui_sgr(t, TBUI_BORDER); tbui_lines(t, 'q', TBUI_INNER - 1 - n); tbui_lines(t, 'k', 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
}

void tbui_box_bottom(struct tbui *t, int row, const char *label) {
	tbui_at(t, row, 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
	tbui_sgr(t, TBUI_BORDER); tbui_lines(t, 'm', 1);
	int n = label ? (int)strlen(label) + 2 : 0;
	if (n > 40) n = 40;
	tbui_lines(t, 'q', TBUI_INNER - n - 1);
	if (n) {
		char s[48];
		snprintf(s, sizeof s, " %s ", label);
		tbui_sgr(t, TBUI_DIM); tbui_field(t, s, n); tbui_sgr(t, TBUI_BORDER);
	}
	tbui_lines(t, 'q', 1);
	tbui_lines(t, 'j', 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
}

void tbui_box_left(struct tbui *t, int row) {
	tbui_at(t, row, 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
	tbui_sgr(t, TBUI_BORDER); tbui_lines(t, 'x', 1);
}

void tbui_box_right(struct tbui *t) {
	tbui_sgr(t, TBUI_BORDER); tbui_lines(t, 'x', 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
}

void tbui_box_text(struct tbui *t, int row, int role, const char *s) {
	tbui_box_left(t, row);
	tbui_sgr(t, role); tbui_put(t, " "); tbui_field(t, s, TBUI_INNER - 1);
	tbui_box_right(t);
}

void tbui_title(struct tbui *t, const char *tag, const char *fields) {
	tbui_at(t, 1, 1);
	tbui_sgr(t, TBUI_BAR); tbui_put(t, " ");
	tbui_sgr(t, TBUI_TAG); tbui_put(t, " "); tbui_put(t, tag); tbui_put(t, " ");
	tbui_sgr(t, TBUI_BAR);
	int col = 2 + (int)strlen(tag) + 2;
	const char *f = fields ? fields : "";
	while (*f && col < TBUI_COLS - 4) {
		const char *e = strchr(f, '\t');
		int n = e ? (int)(e - f) : (int)strlen(f);
		if (n > TBUI_COLS - 1 - col - 2) n = TBUI_COLS - 1 - col - 2;
		tbui_put(t, "  "); tbui_field(t, f, n);
		col += 2 + n;
		f += n;
		if (*f != '\t') break;
		f++;
		if (col + 3 < TBUI_COLS - 4) { tbui_put(t, "  "); tbui_lines(t, '~', 1); col += 3; }
	}
	tbui_spaces(t, TBUI_COLS - col + 1);
	tbui_at(t, 2, 1);
	/* (as wide as the boxes: minicom loses some of a full-width run of
	 * UTF-8 line characters) */
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
	tbui_sgr(t, TBUI_RULE); tbui_lines(t, 'q', TBUI_COLS - 4);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, 2);
	tbui_at(t, 3, 1);
	tbui_sgr(t, TBUI_BODY); tbui_spaces(t, TBUI_COLS);
}

void tbui_footer(struct tbui *t, const char *const *keys) {
	tbui_at(t, TBUI_ROWS, 1);
	tbui_sgr(t, TBUI_BAR);
	int col = 1;
	for (; keys[0]; keys += 2) {
		int n = 1 + (int)strlen(keys[0]) + 1 + (int)strlen(keys[1]) + 1;
		if (col + n > TBUI_COLS) break;
		tbui_put(t, " ");
		tbui_sgr(t, TBUI_KEY); tbui_put(t, keys[0]);
		tbui_sgr(t, TBUI_BAR); tbui_put(t, " "); tbui_put(t, keys[1]); tbui_put(t, " ");
		col += n;
	}
	/* the last column without a wrap: an erase to the end of the line */
	tbui_put(t, "\033[K");
}

void tbui_message(struct tbui *t, int row, const char *msg, int err) {
	tbui_at(t, row, 1);
	tbui_sgr(t, err ? TBUI_ERR : TBUI_HEAD);
	tbui_put(t, "   ");
	tbui_field(t, msg, TBUI_COLS - 3);
}

void tbui_command(struct tbui *t, int row, const char *line, int n) {
	tbui_at(t, row, 1);
	tbui_sgr(t, TBUI_BODY);
	if (n > TBUI_COLS - 6) { line += n - (TBUI_COLS - 6); n = TBUI_COLS - 6; }
	tbui_put(t, "   > ");
	tbui_putn(t, line, n);
	tbui_spaces(t, TBUI_COLS - 5 - n);
}
