/*
 * tbui: the terminal side of Toolbelt's full-screen menu, for Toolbelt and
 * for the apps that look and work like it (Toolbench). No hardware in it:
 * the caller gives it an output function, time and the bytes that came in.
 *
 * Output: an 80x24 VT100 screen in the colours of the Eurasian jay (five
 * themes), each 256-colour code after a 16-colour fallback, lines in
 * Unicode, DEC's set or ASCII, boxes, a title bar, a key footer.
 *
 * Input: bytes to keys (arrows, PgUp/PgDn, Home/End in their CSI, SS3 and
 * VT220 forms; a lone Esc after TBUI_ESC_MS), and ui = auto: asking the
 * terminal what it can show (docs/menu.md in Toolbelt):
 *
 *   tbui_probe()       start asking, TBUI_SETTLE_MS after the port opened:
 *                      the cursor position around a UTF-8 line character
 *                      (CPR), then DA2 and DA1
 *   TBUI_EV_DECIDED    answered: ui is TBUI_FULL (DA2) or TBUI_BASIC (DA1
 *                      only); utf8 says how lines are drawn
 *   TBUI_EV_SILENT     no answer, asked twice: ui is TBUI_PLAIN (answers
 *                      that come later still decide)
 */

#ifndef TBUI_H
#define TBUI_H

#include <stdint.h>

enum tbui_ui { TBUI_PLAIN, TBUI_FULL, TBUI_BASIC, TBUI_AUTO };
enum tbui_theme { TBUI_MIDNIGHT, TBUI_DUSK, TBUI_FEATHER, TBUI_WING, TBUI_FAWN, TBUI_NTHEMES };
extern const char *const tbui_themes[TBUI_NTHEMES];     /* their names */
extern const char *const tbui_uis[4];                   /* "plain", "full", "basic", "auto" */

#define TBUI_SETTLE_MS 250      /* from the port opening to the questions (the terminal
                                 * program sets its port up: no echo, no flush) */
#define TBUI_PROBE_MS 500       /* how long to wait for the answers (asked twice) */
#define TBUI_ESC_MS 30          /* an Esc with nothing after it for this long is the Esc key */

#define TBUI_COLS 80
#define TBUI_ROWS 24
#define TBUI_INNER 74           /* a box's inside: columns 4 to 77 */

/* keys beyond bytes */
enum {
	TBUI_KEY_UP = 0x100, TBUI_KEY_DOWN, TBUI_KEY_PGUP, TBUI_KEY_PGDN, TBUI_KEY_HOME, TBUI_KEY_END,
	TBUI_KEY_ESC, TBUI_KEY_RIGHT, TBUI_KEY_LEFT, TBUI_KEY_DEL,
};

/* colour roles */
enum {
	TBUI_BODY, TBUI_BORDER, TBUI_DIM, TBUI_SEL, TBUI_SELDIM, TBUI_BAR, TBUI_KEY, TBUI_TAG,
	TBUI_ERR, TBUI_HEAD, TBUI_ON, TBUI_OFF, TBUI_RULE, TBUI_NROLES
};

/* events, from tbui_byte and tbui_tick */
enum { TBUI_EV_NONE, TBUI_EV_DECIDED, TBUI_EV_SILENT };

struct tbui {
	void (*out)(void *ctx, const char *s);
	void *ctx;
	int ui;                 /* enum tbui_ui being drawn (never TBUI_AUTO) */
	int theme;              /* enum tbui_theme, for TBUI_FULL */
	int utf8;               /* TBUI_FULL: Unicode lines (else DEC's) */
	uint32_t now;           /* ms, from tbui_tick */
	int event;              /* the last TBUI_EV_, until read with tbui_event */
	/* escape sequences coming in: 1 ESC, 2 CSI or SS3, 3 second parameter, 4 more */
	int esc, esc_p, esc_p2, esc_priv;
	uint32_t esc_ms;
	/* ui = auto: 1 asking, 2 not answered */
	int probe, asked, ncpr, cpr1, da2;
	uint32_t probe_ms;
	/* output */
	int role;               /* the colours last set (-1: none) */
	char ob[512];
	int nob;
};

void tbui_init(struct tbui *t, void (*out)(void *ctx, const char *s), void *ctx);

/* ---- input ---- */
/* a byte from the terminal: the keys it completes, in keys[0..1] (an Esc
 * followed by a byte that starts no sequence is two keys); 0 if none */
int tbui_byte(struct tbui *t, unsigned char c, int keys[2]);
/* time: a lone Esc becomes a key (in *key, returns 1); ui = auto asks */
int tbui_tick(struct tbui *t, uint32_t ms, int *key);
/* what happened (TBUI_EV_...), once */
int tbui_event(struct tbui *t);
/* ui = auto: ask the terminal (TBUI_SETTLE_MS from now); ui is TBUI_PLAIN
 * meanwhile, and nothing should be drawn while t->probe == 1 */
void tbui_probe(struct tbui *t);

/* ---- output (buffered; tbui_flush sends it) ---- */
void tbui_raw(struct tbui *t, const char *s);           /* unbuffered, after what is buffered */
void tbui_put(struct tbui *t, const char *s);
void tbui_putn(struct tbui *t, const char *s, int n);
void tbui_flush(struct tbui *t);
void tbui_sgr(struct tbui *t, int role);
void tbui_at(struct tbui *t, int row, int col);
void tbui_spaces(struct tbui *t, int n);
/* text in exactly w columns: cut or padded; anything but printable ASCII as ? */
void tbui_field(struct tbui *t, const char *s, int w);
/* lines, named by their DEC letters: l k m j corners, q horizontal, x vertical, ~ a dot */
void tbui_lines(struct tbui *t, char c, int n);

/* a screen update: begin (cursor hidden; clear: the whole screen erased),
 * then regions, then end (the cursor at row, col, shown if show) */
void tbui_begin(struct tbui *t, int clear);
void tbui_end(struct tbui *t, int row, int col, int show);
/* back to the terminal's own colours, a clear screen, the cursor shown */
void tbui_leave(struct tbui *t);

/* boxes: columns 3 to 78, the inside TBUI_INNER wide */
void tbui_box_top(struct tbui *t, int row, const char *title);
void tbui_box_bottom(struct tbui *t, int row, const char *label);
void tbui_box_left(struct tbui *t, int row);    /* then TBUI_INNER columns, then box_right */
void tbui_box_right(struct tbui *t);
void tbui_box_text(struct tbui *t, int row, int role, const char *s);
/* rows 1 to 3: the bar with a tag (" TOOLBELT "), tab-separated fields, a rule */
void tbui_title(struct tbui *t, const char *tag, const char *fields);
/* row 24: keys and what they do: { "Enter", "start", ..., 0, 0 } */
void tbui_footer(struct tbui *t, const char *const *keys);
/* a message row (err: the error colour), a command row ("> " and a line) */
void tbui_message(struct tbui *t, int row, const char *msg, int err);
void tbui_command(struct tbui *t, int row, const char *line, int n);

#endif
