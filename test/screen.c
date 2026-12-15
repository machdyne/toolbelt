/*
 * Toolbelt: the full-screen menu, as a terminal gets it, for a look without
 * a board (docs/menu.md):
 *
 *   make -C test screen && test/screen [full|basic|help|info|scroll|bad] [THEME] > s.txt
 *   cat s.txt          in an 80x24 terminal
 */

#include <stdio.h>
#include <string.h>
#include "tb_menu.h"

static void out(void *ctx, const char *s) { (void)ctx; fputs(s, stdout); }

static const char info[] =
	"Toolbelt 1.1 on Werkzeug\r\n\r\n"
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
	int n = 5;
	for (int i = 0; i < 14; i++) {
		struct tb_app *p = &apps[i];
		if (i < 5) {
			strcpy(p->file, a[i].file); strcpy(p->name, a[i].name); strcpy(p->version, a[i].ver);
			strcpy(p->board, a[i].board); p->size = a[i].kb * 1024u; p->ok = !a[i].why; p->why = a[i].why;
			p->data_off = a[i].doff; p->data_size = a[i].dsize;
		} else {
			sprintf(p->file, "tool%02d.uf2", i + 1); sprintf(p->name, "Tool %d", i + 1);
			strcpy(p->version, "0.9"); strcpy(p->board, "machdyne_werkzeug"); p->size = 40000; p->ok = 1;
		}
	}
	if (!strcmp(what, "scroll")) n = 14;
	struct tb_menu m;
	tb_menu_init(&m, apps, n, 1, 8000, 0, "", out, 0);
	int theme = TB_THEME_MIDNIGHT;
	for (int t = 0; argc > 2 && t < TB_THEME_N; t++) if (!strcmp(argv[2], tb_menu_themes[t])) theme = t;
	tb_menu_ui(&m, !strcmp(what, "basic") ? TB_UI_BASIC : TB_UI_FULL, theme,
	           "1.1\tWerkzeug\t4 MB flash\t2168 KB free");
	tb_menu_terminal(&m);
	tb_menu_tick(&m, 2600);
	if (!strcmp(what, "help")) { tb_menu_key(&m, '?'); tb_menu_tick(&m, 200); }
	if (!strcmp(what, "info")) { tb_menu_key(&m, 'i'); tb_menu_tick(&m, 200); tb_menu_page(&m, "Information (also in INFO.TXT on the drive)", info); }
	if (!strcmp(what, "scroll")) { for (int i = 0; i < 12; i++) { tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); } }
	if (!strcmp(what, "bad")) { tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); tb_menu_key(&m, 27); tb_menu_key(&m, '['); tb_menu_key(&m, 'B'); tb_menu_key(&m, '\r'); }
	return 0;
}
