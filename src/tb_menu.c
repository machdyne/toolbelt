/*
 * Toolbelt: the menu (tb_menu.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "tb_menu.h"

/* the full screen's regions (tb_menu_vt.c draws them, with lib/tbui) */
#define D_TITLE  0x01u
#define D_LIST   0x02u
#define D_DETAIL 0x04u
#define D_COUNT  0x08u
#define D_MSG    0x10u
#define D_CMD    0x20u
#define D_FOOT   0x40u
#define D_CLEAR  0x80u
#define D_ALL    0xFFu
void tb_menu_vt_refresh(struct tb_menu *m);
int tb_menu_vt_bar(const struct tb_menu *m);

static void raw(struct tb_menu *m, const char *s) { if (m->out) m->out(m->ctx, s); }

/* plain: printed; full screen: added to the message line (without line ends
 * and prompts) */
static void say(struct tb_menu *m, const char *s) {
	if (!m->t.ui) { raw(m, s); return; }
	size_t n = strlen(m->msg);
	for (; *s && n < sizeof m->msg - 1; s++) {
		if (*s == '\r' || *s == '\n') continue;
		if (*s == '>' && s[1] == ' ') { s++; continue; }
		m->msg[n++] = *s;
	}
	m->msg[n] = 0;
	m->dirty |= D_MSG;
}

static void refresh(struct tb_menu *m) { if (m->t.ui && m->dirty) tb_menu_vt_refresh(m); }

static int ieq(const char *a, const char *b) {
	while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
	return *a == 0 && *b == 0;
}

/* a file name without its extension equals name? */
static int ieq_stem(const char *file, const char *name) {
	const char *dot = strrchr(file, '.');
	size_t n = dot ? (size_t)(dot - file) : strlen(file);
	if (strlen(name) != n) return 0;
	for (size_t i = 0; i < n; i++)
		if (tolower((unsigned char)file[i]) != tolower((unsigned char)name[i])) return 0;
	return 1;
}

int tb_menu_find(const struct tb_menu *m, const char *name) {
	for (int i = 0; i < m->napps; i++)
		if (ieq(m->apps[i].file, name) || ieq_stem(m->apps[i].file, name)) return i;
	for (int i = 0; i < m->napps; i++)
		if (ieq(m->apps[i].name, name)) return i;
	return -1;
}

static int first_ok(const struct tb_menu *m) {
	for (int i = 0; i < m->napps; i++) if (m->apps[i].ok) return i;
	return -1;
}

static void settle(struct tb_menu *m) {
	if (m->deflt < 0 || m->deflt >= m->napps || !m->apps[m->deflt].ok) m->deflt = first_ok(m);
	if (m->shown < 0 || m->shown >= m->napps || !m->apps[m->shown].ok) m->shown = m->deflt;
	if (m->shown < 0) m->held = 1;         /* nothing to start */
	m->dirty |= D_ALL;
}

void tb_menu_init(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt,
                  uint32_t timeout_ms, int held, const char *header,
                  void (*out)(void *ctx, const char *s), void *ctx) {
	memset(m, 0, sizeof *m);
	m->apps = apps;
	m->napps = napps;
	m->deflt = deflt;
	m->shown = deflt;
	m->timeout_ms = m->left_ms = timeout_ms;
	m->held = held;
	m->header = header;
	m->out = out;
	m->ctx = ctx;
	tbui_init(&m->t, out, ctx);
	m->last_s = -1;
	settle(m);
}

void tb_menu_apps(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt) {
	m->apps = apps;
	m->napps = napps;
	m->deflt = deflt;
	m->shown = deflt;
	m->held = 1;
	m->top = 0;
	m->page = 0;
	settle(m);
}

void tb_menu_hold(struct tb_menu *m) {
	if (!m->held) {
		m->held = 1;
		if (m->t.ui) { m->dirty |= D_COUNT; refresh(m); }
		else say(m, "\r\ncountdown stopped (h: help)\r\n> ");
	}
}

void tb_menu_draw(struct tb_menu *m) {
	char s[160];
	if (m->t.probe == 1) return;      /* asking the terminal: drawn once it answers */
	if (m->t.ui) {
		m->dirty |= D_ALL;
		m->last_s = -1;
		refresh(m);
		return;
	}
	say(m, "\r\n");
	if (m->header) { say(m, m->header); say(m, "\r\n"); }
	if (!m->napps) say(m, "  no apps: copy .uf2 files into apps/ on the drive, then r\r\n");
	for (int i = 0; i < m->napps; i++) {
		const struct tb_app *a = &m->apps[i];
		if (a->ok)
			snprintf(s, sizeof s, "%c %2d  %-28.28s %-20.20s %5lu KB\r\n",
			         i == m->deflt ? '*' : ' ', i + 1, a->name, a->file,
			         (unsigned long)((a->size + 1023) / 1024));
		else
			snprintf(s, sizeof s, "  %2d  %-28.28s %s\r\n", i + 1, a->file,
			         a->why ? a->why : "cannot run");
		say(m, s);
		if (a->desc[0]) {
			snprintf(s, sizeof s, "      %.72s\r\n", a->desc);
			say(m, s);
		}
	}
	if (m->held) say(m, "> ");
	m->last_s = -1;
}

static void countdown_line(struct tb_menu *m) {
	int s = (int)((m->left_ms + 999) / 1000);
	if (m->t.ui) {
		int bar = tb_menu_vt_bar(m);
		if (s != m->last_s || bar != m->bar) m->dirty |= D_COUNT;
		m->last_s = s;
		return;
	}
	if (s == m->last_s) return;
	m->last_s = s;
	char buf[120];
	snprintf(buf, sizeof buf, "\rstarting %s in %d s  (any key stops; h: help) ",
	         m->apps[m->shown].name, s);
	say(m, buf);
}

static enum tb_action press(struct tb_menu *m, int k);
static enum tb_action hotkey(struct tb_menu *m, int c);

static void events(struct tb_menu *m);

enum tb_action tb_menu_tick(struct tb_menu *m, uint32_t ms) {
	int k;
	int esc = tbui_tick(&m->t, ms, &k);
	events(m);
	if (m->t.ui) {
		enum tb_action a = TB_ACT_NONE;
		if (esc) a = press(m, k);
		if (m->pending && m->t.now - m->pending_ms >= TB_MENU_BURST_MS) {
			int c = m->pending;
			m->pending = 0;
			a = hotkey(m, c);
			refresh(m);
		}
		if (a != TB_ACT_NONE) return a;
	}
	if (m->held || m->shown < 0) { refresh(m); return TB_ACT_NONE; }
	if (!m->apps[m->shown].ok) { m->held = 1; m->dirty |= D_COUNT; refresh(m); return TB_ACT_NONE; }
	if (ms >= m->left_ms) {
		m->left_ms = 0;
		m->index = m->shown;
		m->set_default = 0;
		if (!m->t.ui) say(m, "\r\n");
		return TB_ACT_START;
	}
	m->left_ms -= ms;
	if (m->t.probe != 1) countdown_line(m);
	refresh(m);
	return TB_ACT_NONE;
}

/* what the terminal side (tbui) says happened */
static void events(struct tb_menu *m) {
	switch (tbui_event(&m->t)) {
	case TBUI_EV_DECIDED:           /* ui = auto: answered */
		tb_menu_draw(m);
		break;
	case TBUI_EV_SILENT:            /* nobody there to answer (a script, a log): plain */
		raw(m, "\r\n(the terminal did not answer: the plain menu; `ui full` or `ui basic`\r\n"
		       "for the full screen, `ui = ...` in CONFIG.TXT for good)\r\n");
		tb_menu_draw(m);
		break;
	}
}

static void set_want(struct tb_menu *m, int want);

/* the menu for a terminal that just came: drawn, or (ui = auto) asked first */
static void start(struct tb_menu *m) {
	if (!m->held) m->left_ms = m->timeout_ms;   /* show the whole countdown */
	if (m->want == TB_UI_AUTO) { set_want(m, TB_UI_AUTO); return; }
	tb_menu_draw(m);
}

void tb_menu_terminal(struct tb_menu *m) {
	if (m->session) {               /* a new terminal: CONFIG.TXT's look again */
		m->session = 0;
		m->want = m->cfg_want;
		m->t.ui = m->want == TB_UI_AUTO ? TB_UI_PLAIN : m->want;
	}
	start(m);
}

void tb_menu_drive_write(struct tb_menu *m) {
	if (!m->held) {
		m->held = 1;
		if (m->t.ui) {
			m->msg[0] = 0;
			say(m, "The drive was written: the countdown stopped. R reads apps/ again.");
			m->msg_err = 0;
			m->dirty |= D_COUNT;
			refresh(m);
		} else {
			say(m, "\r\nthe drive was written: countdown stopped (r: read apps/ again)\r\n> ");
		}
	}
}

void tb_menu_button_down(struct tb_menu *m) {
	if (!m->held) {
		m->left_ms = m->timeout_ms < 3000 ? 3000 : m->timeout_ms;
		m->last_s = -1;
	}
}

enum tb_action tb_menu_button(struct tb_menu *m, int long_press) {
	if (m->shown < 0 || first_ok(m) < 0) return TB_ACT_NONE;
	if (long_press) {
		if (!m->apps[m->shown].ok) return TB_ACT_NONE;
		m->index = m->shown;
		m->set_default = 1;
		if (m->t.ui) { m->msg[0] = 0; m->msg_err = 0; }
		say(m, m->t.ui ? "Button: start it and make it the default" : "\r\nbutton: start and make default\r\n");
		refresh(m);
		return TB_ACT_START;
	}
	/* short: the next app that can run, and the countdown again */
	for (int k = 1; k <= m->napps; k++) {
		int i = (m->shown + k) % m->napps;
		if (m->apps[i].ok) { m->shown = i; break; }
	}
	m->blink = m->shown + 1;
	if (m->page) { m->page = 0; m->dirty |= D_ALL; }   /* the list, to see what the button chose */
	if (m->held) {
		m->held = 0;   /* the button picks: the countdown runs again */
		if (!m->t.ui) say(m, "\r\n");
	}
	m->left_ms = m->timeout_ms;
	m->last_s = -1;
	m->dirty |= D_LIST | D_DETAIL | D_COUNT;
	refresh(m);
	return TB_ACT_NONE;
}

static const char help[] =
	"\r\n  Enter         start the app shown (*: the default)\r\n"
	"  3             start app 3\r\n"
	"  start NAME    start an app by name\r\n"
	"  d 3, d NAME   make it the default\r\n"
	"  l             the list again\r\n"
	"  r             read apps/ again (after copying files)\r\n"
	"  i             information\r\n"
	"  a 3, a NAME   about an app: what it says it is\r\n"
	"  b             the chip's bootloader (its own USB drive)\r\n"
	"  ui full       the full screen (ui basic: 16 colours; ui plain: this)\r\n"
	"  BOOTSEL       next app; held 2 s: start it and make it the default\r\n"
	"  RESET twice   this menu, held open\r\n";

static const char help_full[] =
	"Up, Down        choose an app (PgUp, PgDn, Home and End too)\r\n"
	"Enter           start the chosen app\r\n"
	"1 to 9          start that app (with 10 or more: 12 starts app 12,\r\n"
	"                1 then Enter starts app 1)\r\n"
	"D               make the chosen app the default (marked *)\r\n"
	"R               read apps/ again, after copying files to the drive\r\n"
	"A               about the chosen app: what it is, how to use it\r\n"
	"I               information: the flash, the drive, the settings\r\n"
	"B               the chip's bootloader (its USB drive: RPI-RP2, RP2350)\r\n"
	"L, Ctrl-L       draw the screen again\r\n"
	"?, H            this page\r\n"
	":start NAME     a typed command (also :default NAME, :help ...)\r\n"
	":ui plain       lines of text (:ui basic, :ui full, :ui auto)\r\n"
	"\r\n"
	"BOOTSEL button  the next app; held 2 s: start it, make it the default\r\n"
	"RESET twice     this menu, with the countdown stopped\r\n"
	"\r\n"
	"CONFIG.TXT on the drive: ui = basic for 16 colours (minicom and the\r\n"
	"like), ui = plain for lines of text.\r\n";

static int app_arg(struct tb_menu *m, const char *arg) {
	char *end;
	long n = strtol(arg, &end, 10);
	int i = (*arg && !*end) ? (int)n - 1 : tb_menu_find(m, arg);
	if (i < 0 || i >= m->napps) { say(m, "no such app\r\n"); return -1; }
	if (!m->apps[i].ok) {
		say(m, m->apps[i].file); say(m, ": ");
		say(m, m->apps[i].why ? m->apps[i].why : "cannot run");
		say(m, "\r\n");
		return -1;
	}
	return i;
}

/* ---- about an app: what its binary info says ------------------------------ */

/* text, wrapped at w columns: the first line after `first`, the others
 * under it */
static void wrap(char *out, size_t max, size_t *n, const char *text, const char *first, int w) {
	const char *p = text;
	int indent = (int)strlen(first);
	for (int line = 0; *p; line++) {
		int len = (int)strlen(p), cut = len;
		if (len > w) {
			for (cut = w; cut > 0 && p[cut] != ' '; cut--) ;
			if (!cut) cut = w;
		}
		if (*n < max) *n += (size_t)snprintf(out + *n, max - *n, "%s%*s%.*s\r\n",
		                                      line ? "" : first, line ? indent : 0, "", cut, p);
		p += cut;
		while (*p == ' ') p++;
	}
}

static void about(struct tb_menu *m, int i) {
	const struct tb_app *a = &m->apps[i];
	char *o = m->about;
	size_t max = sizeof m->about, n = 0;
#define ADD(...) do { if (n < max) n += (size_t)snprintf(o + n, max - n, __VA_ARGS__); } while (0)
	o[0] = 0;
	if (a->desc[0]) wrap(o, max, &n, a->desc, "", 72);
	else ADD("It does not say what it is.\r\n");
	if (a->url[0]) wrap(o, max, &n, a->url, "", 72);
	if (a->feat[0]) {
		ADD("\r\n");
		for (const char *f = a->feat; *f; ) {
			const char *e = strchr(f, '\n');
			char line[100];
			int k = e ? (int)(e - f) : (int)strlen(f);
			snprintf(line, sizeof line, "%.*s", k, f);
			wrap(o, max, &n, line, "- ", 70);
			f += k + (e != 0);
		}
	}
	ADD("\r\n");
	ADD("Program  %s%s%s\r\n", a->name, a->version[0] ? " " : "", a->version);
	ADD("File     apps/%s, %lu KB%s\r\n", a->file, (unsigned long)((a->size + 1023) / 1024),
	    i == m->deflt ? " (the default)" : "");
	if (a->board[0]) ADD("Board    %s\r\n", a->board);
	if (a->data_size)
		ADD("Data     0x%06lX, %lu KB: kept on the drive while other apps run\r\n",
		    (unsigned long)a->data_off, (unsigned long)(a->data_size / 1024));
	if (!a->ok) ADD("Cannot run: %s\r\n", a->why ? a->why : "not an app for this board");
	if (!a->desc[0] && !a->url[0] && !a->feat[0])
		ADD("\r\nAn app tells Toolbelt what it is in its own .uf2: the Pico SDK's\r\n"
		    "program description, URL and feature lines (docs/apps.md).\r\n");
#undef ADD
	snprintf(m->about_title, sizeof m->about_title, "About %.40s", a->name);
	tb_menu_page(m, m->about_title, m->about);
}

static enum tb_action command(struct tb_menu *m, char *cmd) {
	while (*cmd == ' ' || (m->t.ui && *cmd == ':')) cmd++;
	char *e = cmd + strlen(cmd);
	while (e > cmd && e[-1] == ' ') *--e = 0;
	char *arg = strchr(cmd, ' ');
	if (arg) { *arg++ = 0; while (*arg == ' ') arg++; } else arg = cmd + strlen(cmd);
	int i;
	char num[12];

	if (m->t.ui && !*arg && (ieq(cmd, "start") || ieq(cmd, "s") || ieq(cmd, "default") || ieq(cmd, "d"))) {
		/* full screen: no name means the chosen app */
		if (m->shown < 0) { say(m, "no app chosen"); return TB_ACT_NONE; }
		snprintf(num, sizeof num, "%d", m->shown + 1);
		arg = num;
	}
	if (!*cmd) {
		if (m->shown < 0) { say(m, "nothing to start\r\n"); return TB_ACT_NONE; }
		if (!m->apps[m->shown].ok) { app_arg(m, m->apps[m->shown].file); return TB_ACT_NONE; }
		m->index = m->shown; m->set_default = 0;
		return TB_ACT_START;
	}
	if (isdigit((unsigned char)*cmd) && !*arg) {
		if ((i = app_arg(m, cmd)) < 0) return TB_ACT_NONE;
		m->index = i; m->set_default = 0;
		return TB_ACT_START;
	}
	if (ieq(cmd, "start") || ieq(cmd, "s")) {
		if ((i = app_arg(m, arg)) < 0) return TB_ACT_NONE;
		m->index = i; m->set_default = 0;
		return TB_ACT_START;
	}
	if (ieq(cmd, "default") || ieq(cmd, "d")) {
		if ((i = app_arg(m, arg)) < 0) return TB_ACT_NONE;
		m->index = i;
		m->deflt = m->shown = i;
		m->dirty |= D_LIST | D_DETAIL;
		return TB_ACT_DEFAULT;
	}
	if (ieq(cmd, "list") || ieq(cmd, "l")) { tb_menu_draw(m); return TB_ACT_NONE; }
	if (m->t.ui && (ieq(cmd, "help") || ieq(cmd, "h") || ieq(cmd, "?"))) {
		tb_menu_page(m, "Keys", help_full);
		return TB_ACT_NONE;
	}
	if (ieq(cmd, "rescan") || ieq(cmd, "r")) return TB_ACT_RESCAN;
	if (ieq(cmd, "info") || ieq(cmd, "i")) return TB_ACT_INFO;
	if (ieq(cmd, "about") || ieq(cmd, "a")) {
		char *end;
		long k = strtol(arg, &end, 10);
		i = !*arg ? m->shown : (!*end) ? (int)k - 1 : tb_menu_find(m, arg);
		if (i < 0 || i >= m->napps) { say(m, *arg ? "no such app\r\n" : "no app chosen\r\n"); return TB_ACT_NONE; }
		about(m, i);
		return TB_ACT_NONE;
	}
	if (ieq(cmd, "ui")) {
		/* the look, for this session (CONFIG.TXT's ui = ... for good) */
		int ui = ieq(arg, "full") ? TB_UI_FULL : ieq(arg, "basic") ? TB_UI_BASIC :
		         ieq(arg, "plain") ? TB_UI_PLAIN : ieq(arg, "auto") ? TB_UI_AUTO : -1;
		if (ui < 0) { say(m, "ui full, ui basic, ui plain or ui auto\r\n"); return TB_ACT_NONE; }
		if (m->t.ui) tb_menu_leave(m);
		m->msg[0] = 0;
		set_want(m, ui);
		m->session = 1;
		if (ui != TB_UI_AUTO) start(m);
		return TB_ACT_NONE;
	}
	if (ieq(cmd, "bootloader") || ieq(cmd, "b")) return TB_ACT_BOOTLOADER;
	if (ieq(cmd, "help") || ieq(cmd, "h") || ieq(cmd, "?")) { say(m, help); return TB_ACT_NONE; }
	say(m, "unknown command (h: help)\r\n");
	return TB_ACT_NONE;
}

/* ---- the full-screen menu's keys ------------------------------------------ */

static void choose(struct tb_menu *m, int i) {
	if (!m->napps) return;
	if (i < 0) i = 0;
	if (i >= m->napps) i = m->napps - 1;
	if (i != m->shown) m->dirty |= D_LIST | D_DETAIL;
	m->shown = i;
}

static void clear_line(struct tb_menu *m) {
	if (m->nline) m->dirty |= D_CMD;
	m->nline = 0;
	m->line[0] = 0;
}

/* a command; what it says, if it does nothing, is an error */
static enum tb_action run(struct tb_menu *m, char *cmd) {
	enum tb_action a = command(m, cmd);
	if (a == TB_ACT_NONE && m->msg[0]) m->msg_err = 1;
	return a;
}

static enum tb_action run_line(struct tb_menu *m) {
	char cmd[sizeof m->line];
	m->line[m->nline] = 0;
	strcpy(cmd, m->line);
	clear_line(m);
	m->dirty |= D_CMD;
	return run(m, cmd);
}

static int all_digits(const char *s, int n) {
	if (!n) return 0;
	for (int i = 0; i < n; i++) if (!isdigit((unsigned char)s[i])) return 0;
	return 1;
}

static int is_hotkey(int c) { return c < 128 && c && strchr("dDrRiIaAbBhHlL?", c); }

static enum tb_action hotkey(struct tb_menu *m, int c) {
	char cmd[8] = { (char)c, 0 };
	switch (tolower(c)) {
	case 'd':
		if (m->shown < 0) { say(m, "no app chosen"); m->msg_err = 1; return TB_ACT_NONE; }
		return run(m, cmd);
	case 'l': m->dirty |= D_ALL; return TB_ACT_NONE;
	default: return run(m, cmd);
	}
}

static int page_lines(const char *t) {
	int n = 0;
	for (; *t; t++) if (*t == '\n') n++;
	return n;
}

static enum tb_action press(struct tb_menu *m, int k) {
	enum tb_action a = TB_ACT_NONE;
	int enter = k == '\r' || k == '\n';
	if (k == '\n' && m->prev == '\r') { m->prev = k; return TB_ACT_NONE; }
	m->prev = k;
	if (!m->held) { m->held = 1; m->dirty |= D_COUNT; }
	if (m->msg[0]) { m->msg[0] = 0; m->dirty |= D_MSG; }
	m->msg_err = 0;

	if (m->page) {
		int last = page_lines(m->page) - (TB_MENU_PAGE_ROWS);
		int top = m->page_top;
		if (last < 0) last = 0;
		if (k == TB_KEY_UP) top--;
		else if (k == TB_KEY_DOWN) top++;
		else if (k == TB_KEY_PGUP) top -= TB_MENU_PAGE_ROWS;
		else if (k == TB_KEY_PGDN) top += TB_MENU_PAGE_ROWS;
		else if (k == TB_KEY_HOME) top = 0;
		else if (k == TB_KEY_END) top = last;
		else { m->page = 0; m->dirty |= D_ALL; refresh(m); return TB_ACT_NONE; }
		if (top > last) top = last;
		if (top < 0) top = 0;
		if (top != m->page_top) { m->page_top = top; m->dirty |= D_LIST; }
		refresh(m);
		return TB_ACT_NONE;
	}

	if (m->pending) {
		int p = m->pending;
		m->pending = 0;
		if (enter || k == 8 || k == 127 || (k >= 32 && k < 127)) {
			/* more keys in a burst: a typed command */
			m->line[m->nline++] = (char)p;
			m->line[m->nline] = 0;
			m->dirty |= D_CMD;
		} else if ((a = hotkey(m, p)) != TB_ACT_NONE) {
			refresh(m);
			return a;
		}
	}

	switch (k) {
	case TB_KEY_UP:   clear_line(m); choose(m, m->shown - 1); break;
	case TB_KEY_DOWN: clear_line(m); choose(m, m->shown + 1); break;
	case TB_KEY_PGUP: clear_line(m); choose(m, m->shown - TB_MENU_ROWS); break;
	case TB_KEY_PGDN: clear_line(m); choose(m, m->shown + TB_MENU_ROWS); break;
	case TB_KEY_HOME: clear_line(m); choose(m, 0); break;
	case TB_KEY_END:  clear_line(m); choose(m, m->napps - 1); break;
	case TB_KEY_ESC:  clear_line(m); break;
	case 12:          m->dirty |= D_ALL; break;          /* Ctrl-L */
	case 8: case 127:
		if (m->nline) { m->nline--; m->line[m->nline] = 0; m->dirty |= D_CMD; }
		break;
	default:
		if (enter) { a = run_line(m); break; }
		if (k < 32 || k >= 127) break;
		if (!m->nline && is_hotkey(k)) {
			m->pending = k;
			m->pending_ms = m->t.now;
			break;
		}
		if (m->nline >= (int)sizeof m->line - 1) break;
		m->line[m->nline++] = (char)k;
		m->line[m->nline] = 0;
		m->dirty |= D_CMD;
		if (all_digits(m->line, m->nline)) {
			/* a number: the app it names is chosen; it starts once no
			 * further digit could make another app's number */
			int n = atoi(m->line);
			if (n >= 1 && n <= m->napps) choose(m, n - 1);
			if (n * 10 > m->napps) a = run_line(m);
		}
		break;
	}
	refresh(m);
	return a;
}

/* bytes to keys: CSI and SS3 sequences (ESC [ A, ESC O A, ESC [ 5 ~ ...) */
static enum tb_action plain_key(struct tb_menu *m, char c);

/* a key: to the menu being drawn */
static enum tb_action key(struct tb_menu *m, int k) {
	if (m->t.ui) return press(m, k);
	return k < 256 ? plain_key(m, (char)k) : TB_ACT_NONE;
}

/* bytes to keys (tbui: CSI and SS3 sequences, ESC [ A, ESC O A, ESC [ 5 ~
 * ...; and the terminal's answers to ui = auto's questions) */
static enum tb_action key_full(struct tb_menu *m, unsigned char c) {
	int keys[2];
	enum tb_action a = TB_ACT_NONE;
	int n = tbui_byte(&m->t, c, keys);
	events(m);
	for (int i = 0; i < n; i++) {
		if (keys[i] == TB_KEY_ESC && !m->t.ui) continue;
		enum tb_action r = key(m, keys[i]);
		if (r != TB_ACT_NONE) a = r;
	}
	return a;
}

/* the look to use from now: ui = auto asks the terminal (in tick) */
static void set_want(struct tb_menu *m, int want) {
	if (m->t.ui && want != TB_UI_FULL && want != TB_UI_BASIC) tb_menu_leave(m);
	m->want = want;
	m->t.ui = want == TB_UI_AUTO ? TB_UI_PLAIN : want;
	m->t.utf8 = 1;          /* ui = full: Unicode lines */
	m->t.probe = 0;
	if (want == TB_UI_AUTO) tbui_probe(&m->t);
}

void tb_menu_ui(struct tb_menu *m, int ui, int theme, const char *title) {
	ui = ui == TB_UI_FULL || ui == TB_UI_BASIC || ui == TB_UI_AUTO ? ui : TB_UI_PLAIN;
	m->t.theme = theme >= 0 && theme < TB_THEME_N ? theme : TB_THEME_MIDNIGHT;
	m->title = title;
	m->dirty = D_ALL;
	/* the same setting again (apps/ read again): what the terminal answered,
	 * or the ui command chose, stays */
	if (ui == m->cfg_want && (m->want == ui || m->session)) return;
	m->cfg_want = ui;
	m->session = 0;
	if (ui == TB_UI_AUTO && m->want != TB_UI_AUTO && !m->t.ui && !m->t.now) {
		/* the first setting, before any terminal: asked when one opens the port */
		m->want = ui;
		return;
	}
	set_want(m, ui);
}

void tb_menu_message(struct tb_menu *m, const char *text, int err) {
	if (!m->t.ui) { raw(m, text); raw(m, "\r\n"); return; }
	m->msg[0] = 0;
	say(m, text);
	m->msg_err = err;
	refresh(m);
}

void tb_menu_page(struct tb_menu *m, const char *title, const char *text) {
	if (!m->t.ui) { raw(m, "\r\n"); raw(m, text); raw(m, "> "); return; }
	m->page_title = title;
	m->page = text;
	m->page_top = 0;
	m->dirty |= D_ALL;
	refresh(m);
}

void tb_menu_leave(struct tb_menu *m) {
	if (!m->t.ui) return;
	tbui_leave(&m->t);
}

enum tb_action tb_menu_key(struct tb_menu *m, char c) {
	if (m->t.ui || m->want == TB_UI_AUTO) return key_full(m, (unsigned char)c);
	return plain_key(m, c);
}

static enum tb_action plain_key(struct tb_menu *m, char c) {
	if (!m->held) {
		m->held = 1;
		say(m, "\r\ncountdown stopped (h: help)\r\n> ");
		if (c == '\r' || c == '\n') {          /* the stopping key itself */
			m->nline = 0;
			m->line[0] = (char)c;           /* so the LF of a CR LF is not an Enter */
			return TB_ACT_NONE;
		}
	}
	if (c == '\r' || c == '\n') {
		if (c == '\n' && m->nline == 0 && m->line[0] == '\r') return TB_ACT_NONE;
		m->line[m->nline] = 0;
		say(m, "\r\n");
		char cmd[sizeof m->line];
		strcpy(cmd, m->line);
		m->nline = 0;
		m->line[0] = (char)c;   /* remembers a CR, so a following LF is not a second Enter */
		enum tb_action a = command(m, cmd);
		if (a == TB_ACT_NONE || a == TB_ACT_DEFAULT) say(m, "> ");
		return a;
	}
	if (c == 8 || c == 127) {
		if (m->nline) { m->nline--; say(m, "\b \b"); }
		return TB_ACT_NONE;
	}
	if (c >= 32 && c < 127 && m->nline < (int)sizeof m->line - 1) {
		char s[2] = { c, 0 };
		m->line[m->nline++] = c;
		m->line[m->nline] = 0;
		say(m, s);
	}
	return TB_ACT_NONE;
}
