/*
 * Toolbelt: the full-screen menu, as a terminal gets it, for a look without
 * a board (docs/menu.md):
 *
 *   make -C test screen && test/screen [full|basic|help|info|scroll|bad] [THEME] > s.txt
 *   cat s.txt          in an 80x24 terminal
 *
 * or to try it: test/screen live [auto|full|basic|plain] [THEME] (below)
 */

#define _DEFAULT_SOURCE
#include <stdio.h>
#include <string.h>
#include <poll.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "tb_menu.h"

static void out(void *ctx, const char *s) { (void)ctx; fputs(s, stdout); fflush(stdout); }

static uint32_t ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static const char info[] =
	"Toolbelt 1.4 on Werkzeug\r\n\r\n"
	"flash         4 MB (JEDEC ID EF4016)\r\n"
	"active area   1024 KB\r\n"
	"drive         2944 KB, 2168 KB free\r\n"
	"in the active area: micropython.uf2, 324 KB, its data at 0x0A0000, 384 KB\r\n"
	"default       micropython.uf2\r\n"
	"settings      timeout 8 s, drive menu, button on, keep-data on,\r\n"
	"              ui full, theme midnight\r\n\r\n"
	"apps/\r\n"
	"  machprog.uf2             machprog 1.0, 43 KB\r\n"
	"  micropython.uf2          MicroPython v1.24.1, 324 KB, data at 0x0A0000 384 KB\r\n"
	"  dirtyJtag.uf2            DirtyJTAG 1.0.2, 29 KB\r\n"
	"  musli.uf2                dev_musli , 27 KB\r\n"
	"  basic-old.uf2            cannot run: Machdyne BASIC without Toolbelt support\r\n";

/* live: the menu on stdin and stdout, as on a board's serial port (with
 * ui = auto: it asks the terminal). Try it in a terminal: test/screen live;
 * or behind a pty for minicom:
 *   socat pty,raw,echo=0,link=/tmp/tb exec:"test/screen live",pty,raw,echo=0
 *   minicom -D /tmp/tb */
static int live(struct tb_menu *m, int ui, int theme, const char *title, const char *info) {
	struct termios t0, t;
	int tty = isatty(0) && tcgetattr(0, &t0) == 0;
	if (tty) { t = t0; cfmakeraw(&t); tcsetattr(0, TCSANOW, &t); }
	tb_menu_ui(m, ui, theme, title);
	tb_menu_terminal(m);
	uint32_t last = ms();
	for (;;) {
		struct pollfd p = { 0, POLLIN, 0 };
		enum tb_action a = TB_ACT_NONE;
		if (poll(&p, 1, 10) > 0) {
			char c;
			if (read(0, &c, 1) != 1) break;
			a = tb_menu_key(m, c);
		}
		uint32_t now = ms();
		if (a == TB_ACT_NONE) a = tb_menu_tick(m, now - last);
		last = now;
		if (a == TB_ACT_START || a == TB_ACT_BOOTLOADER) {
			tb_menu_leave(m);
			printf(a == TB_ACT_START ? "(would start %s)\r\n" : "(would start the bootloader%s)\r\n",
			       a == TB_ACT_START ? m->apps[m->index].name : "");
			break;
		}
		if (a == TB_ACT_INFO) tb_menu_page(m, "Information (also in INFO.TXT on the drive)", info);
		if (a == TB_ACT_DEFAULT) tb_menu_message(m, "The default is set.", 0);
		if (a == TB_ACT_RESCAN) { tb_menu_draw(m); tb_menu_message(m, "Read apps/ again: 5 apps.", 0); }
	}
	if (tty) tcsetattr(0, TCSANOW, &t0);
	return 0;
}

int main(int argc, char **argv) {
	const char *what = argc > 1 ? argv[1] : "full";
	static struct tb_app apps[14];
	static const struct { const char *file, *name, *ver, *board; int kb; const char *why; uint32_t doff, dsize; } a[] = {
		{ "machprog.uf2", "machprog", "1.0", "machdyne_werkzeug", 43, 0, 0, 0 },
		{ "micropython.uf2", "MicroPython", "v1.24.1", "machdyne_werkzeug", 324, 0, 0x0A0000, 384 * 1024 },
		{ "dirtyJtag.uf2", "DirtyJTAG", "1.0.2", "machdyne_werkzeug", 29, 0, 0, 0 },
		{ "musli.uf2", "dev_musli", "", "machdyne_werkzeug", 27, 0, 0, 0 },
		{ "basic-old.uf2", "werkzeug", "", "", 120, "Machdyne BASIC without Toolbelt support", 0, 0 },
	};
	/* what they say about themselves (binary info); MicroPython: only features */
	static const struct { const char *desc, *url, *feat; } says[] = {
		{ "Programmer for MMODs, Sechs and CH32V003, and I2C, SPI, GPIO for machctl",
		  "https://github.com/machdyne/machprog",
		  "the machprog protocol over USB (HID)\nmachctl: I2C, SPI, 1-Wire, GPIO, ADC\n"
		  "JTAG for openFPGALoader-style tools\n" },
		{ "", "", "USB REPL\n" },
		{ "", "", "" }, { "", "", "UART stdin / stdout\n" }, { "", "", "" },
	};
	int n = 5;
	for (int i = 0; i < 14; i++) {
		struct tb_app *p = &apps[i];
		if (i < 5) {
			strcpy(p->file, a[i].file); strcpy(p->name, a[i].name); strcpy(p->version, a[i].ver);
			strcpy(p->board, a[i].board); p->size = a[i].kb * 1024u; p->ok = !a[i].why; p->why = a[i].why;
			p->data_off = a[i].doff; p->data_size = a[i].dsize;
			strcpy(p->desc, says[i].desc); strcpy(p->url, says[i].url); strcpy(p->feat, says[i].feat);
		} else {
			sprintf(p->file, "tool%02d.uf2", i + 1); sprintf(p->name, "Tool %d", i + 1);
			strcpy(p->version, "0.9"); strcpy(p->board, "machdyne_werkzeug"); p->size = 40000; p->ok = 1;
		}
	}
	if (!strcmp(what, "scroll")) n = 14;
	struct tb_menu m;
	tb_menu_init(&m, apps, n, 0, 8000, 0, "Toolbelt 1.4 on Werkzeug    4 MB flash, 2168 KB free on the drive", out, 0);
	if (!strcmp(what, "live")) {
		int ui = TB_UI_AUTO, theme = TB_THEME_MIDNIGHT;
		static const char *const uis[] = { "plain", "full", "basic", "auto" };
		for (int i = 2; i < argc; i++) {
			for (int u = 0; u < 4; u++) if (!strcmp(argv[i], uis[u])) ui = u;
			for (int t = 0; t < TB_THEME_N; t++) if (!strcmp(argv[i], tb_menu_themes[t])) theme = t;
		}
		m.held = 0;
		return live(&m, ui, theme, "1.4\tWerkzeug\t4 MB flash\t2168 KB free", info);
	}
	int theme = TB_THEME_MIDNIGHT;
	for (int t = 0; argc > 2 && t < TB_THEME_N; t++) if (!strcmp(argv[2], tb_menu_themes[t])) theme = t;
	tb_menu_ui(&m, !strcmp(what, "basic") ? TB_UI_BASIC : TB_UI_FULL, theme,
	           "1.4\tWerkzeug\t4 MB flash\t2168 KB free");
	tb_menu_terminal(&m);
	tb_menu_tick(&m, 2600);
	if (!strcmp(what, "help")) { tb_menu_key(&m, '?'); tb_menu_tick(&m, 200); }
	if (!strcmp(what, "about")) { tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'A'); tb_menu_key(&m, 'a'); tb_menu_tick(&m, 200); }
	if (!strcmp(what, "machprog")) { tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'A'); }
	if (!strcmp(what, "info")) { tb_menu_key(&m, 'i'); tb_menu_tick(&m, 200); tb_menu_page(&m, "Information (also in INFO.TXT on the drive)", info); }
	if (!strcmp(what, "scroll")) { for (int i = 0; i < 12; i++) { tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); } }
	if (!strcmp(what, "bad")) { tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); tb_menu_key(&m, '\r'); }
	return 0;
}
