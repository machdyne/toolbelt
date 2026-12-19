/*
 * Toolbelt: the menu (README.md, "Using it"; docs/design.md), as a
 * state machine with no hardware in it: the firmware feeds it time, keys,
 * button presses, a terminal opening and writes to the drive, and does
 * what it returns. The host tests drive it the same way.
 *
 * Over the serial port the menu takes lines (Enter ends one), so a person
 * and a script use it alike:
 *
 *   (Enter)            start the app shown
 *   3                  start app 3
 *   start NAME         start an app by file or program name
 *   default 3, d NAME  make it the default (kept in Toolbelt's state)
 *   list, l            the menu again
 *   rescan, r          read apps/ again (after copying files)
 *   info, i            versions, the flash, the drive, the active app
 *   about, a [NAME]    what an app says it is (its binary info)
 *   bootloader, b      the RP2040's own bootloader (its USB drive)
 *   help, h, ?         this
 *
 * Any key stops the countdown; so do the button and a write to the drive.
 *
 * That is the plain menu (CONFIG.TXT: ui = plain). The full-screen menu
 * (ui = full, 256 colours; ui = basic, 16 colours) draws an 80x24 VT100
 * screen instead and adds keys (docs/menu.md):
 *
 *   Up, Down, PgUp, PgDn, Home, End    choose an app
 *   Enter                              start the chosen app
 *   1..9                               start that app at once (with 10 or
 *                                      more apps, 1 waits for a second digit)
 *   d r i a b h ? l                    at once, on an empty line: default,
 *                                      rescan, info, about, bootloader,
 *                                      help, redraw
 *   Esc                                clear the line; leave a page
 *
 * The typed commands above still work: letters that come in a burst (a
 * script, a paste) are a line, not hotkeys; so is a line started with `:`.
 */

#ifndef TB_MENU_H
#define TB_MENU_H

#include <stdint.h>
#include "tbui.h"

#define TB_MENU_MAX_APPS 16

struct tb_app {
	char file[64];          /* in apps/ */
	char name[40];          /* program name (or the file's) */
	char version[40];
	uint32_t size;          /* the image's bytes */
	int ok;
	const char *why;        /* if not ok */
	char board[24];         /* the board it was built for (binary info), or "" */
	uint32_t data_off, data_size;   /* its own flash data (size 0: none) */
	char desc[96];          /* what it says it is (binary info), or "" */
	char url[96];
	char feat[400];         /* its feature lines, each ended by '\n' */
};

enum tb_action {
	TB_ACT_NONE,
	TB_ACT_START,           /* start apps[index]; set_default: make it the default too */
	TB_ACT_DEFAULT,         /* make apps[index] the default */
	TB_ACT_BOOTLOADER,
	TB_ACT_RESCAN,
	TB_ACT_INFO,
};

/* the looks and the themes: lib/tbui (shared with Toolbench) */
#define TB_UI_PLAIN TBUI_PLAIN
#define TB_UI_FULL TBUI_FULL
#define TB_UI_BASIC TBUI_BASIC
#define TB_UI_AUTO TBUI_AUTO
#define TB_MENU_SETTLE_MS TBUI_SETTLE_MS
#define TB_MENU_PROBE_MS TBUI_PROBE_MS
#define TB_THEME_MIDNIGHT TBUI_MIDNIGHT
#define TB_THEME_DUSK TBUI_DUSK
#define TB_THEME_FEATHER TBUI_FEATHER
#define TB_THEME_WING TBUI_WING
#define TB_THEME_FAWN TBUI_FAWN
#define TB_THEME_N TBUI_NTHEMES
#define tb_menu_themes tbui_themes

#define TB_MENU_ROWS 10         /* full screen: app rows shown */
#define TB_MENU_BURST_MS 120    /* a hotkey alone for this long acts; else it starts a line */
#define TB_MENU_PAGE_ROWS 19    /* full screen: a page's text rows */

/* keys from escape sequences (tbui) */
#define TB_KEY_UP TBUI_KEY_UP
#define TB_KEY_DOWN TBUI_KEY_DOWN
#define TB_KEY_PGUP TBUI_KEY_PGUP
#define TB_KEY_PGDN TBUI_KEY_PGDN
#define TB_KEY_HOME TBUI_KEY_HOME
#define TB_KEY_END TBUI_KEY_END
#define TB_KEY_ESC TBUI_KEY_ESC

struct tb_menu {
	const struct tb_app *apps;
	int napps;
	int deflt;              /* index, or -1 */
	int shown;              /* the app the countdown and the button are on */
	uint32_t timeout_ms, left_ms;
	int held;               /* countdown stopped */
	char line[80];
	int nline;
	int last_s;             /* the second last shown */
	const char *header;     /* the first line (version, flash, free space) */
	void (*out)(void *ctx, const char *s);
	void *ctx;
	/* results */
	int index;              /* for START and DEFAULT */
	int set_default;        /* START: also make it the default */
	int blink;              /* LED: blink this many times (the shown app's number), then 0 */
	/* the full-screen menu */
	struct tbui t;          /* the terminal: t.ui is what is drawn now (never TB_UI_AUTO),
	                         * t.probe says whether ui = auto is asking */
	int want;               /* enum tb_ui: what is wanted now (CONFIG.TXT's, or the ui command's) */
	int cfg_want;           /* enum tb_ui: what CONFIG.TXT asked for */
	int session;            /* the ui command chose: until the port closes */
	const char *title;      /* the title bar's fields, separated by tabs */
	int top;                /* the first app row on the screen */
	int pending;            /* a hotkey waiting to see if more keys follow */
	uint32_t pending_ms;
	int prev;               /* the last key (CR LF is one Enter) */
	char msg[100];
	int msg_err;
	const char *page_title, *page;  /* a page over the list (help, info, about) */
	char about[1600];       /* the about page's text */
	char about_title[80];
	int page_top;
	int bar;                /* countdown cells shown */
	unsigned dirty;
};

void tb_menu_init(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt,
                  uint32_t timeout_ms, int held, const char *header,
                  void (*out)(void *ctx, const char *s), void *ctx);
/* new app list (after a rescan); keeps the countdown stopped */
void tb_menu_apps(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt);
void tb_menu_draw(struct tb_menu *m);
enum tb_action tb_menu_tick(struct tb_menu *m, uint32_t ms);
enum tb_action tb_menu_key(struct tb_menu *m, char c);
enum tb_action tb_menu_button(struct tb_menu *m, int long_press);
/* the button went down: the countdown starts again, so a 2 s hold always
 * ends before it does */
void tb_menu_button_down(struct tb_menu *m);
void tb_menu_terminal(struct tb_menu *m);   /* a terminal opened the port */
void tb_menu_drive_write(struct tb_menu *m);
void tb_menu_hold(struct tb_menu *m);
/* the full-screen menu: TB_UI_FULL, TB_UI_BASIC or TB_UI_AUTO (the default
 * after init: TB_UI_PLAIN); theme: enum tb_theme, for TB_UI_FULL; title: the
 * title bar, tab-separated fields (kept, not copied).
 *
 * TB_UI_AUTO asks the terminal soon after it opens the port: the cursor
 * position before and after a UTF-8 line character (CPR), then the secondary
 * and primary device attributes (DA2, DA1); answers without parameters (the
 * questions echoed back) do not count. An answer to DA2 (xterm, VTE, PuTTY, Windows
 * Terminal, iTerm2, Terminal.app, tmux, ...): ui = full, with Unicode lines
 * if the line character took one column, else DEC's. DA1 alone (minicom, the
 * Linux console): ui = basic. No answer, asked twice: plain, until one
 * comes. The command `ui full|basic|plain|auto` changes it for the session. */
void tb_menu_ui(struct tb_menu *m, int ui, int theme, const char *title);
/* a line for the person: plain, printed as it is (with \r\n); full screen,
 * the message line (err: in the error colour) */
void tb_menu_message(struct tb_menu *m, const char *text, int err);
/* a page of text (lines end with \r\n; kept, not copied): plain, printed
 * then the prompt; full screen, over the list until a key */
void tb_menu_page(struct tb_menu *m, const char *title, const char *text);
/* full screen: back to the terminal's own colours, a clear screen, the
 * cursor shown (before an app or the bootloader takes over) */
void tb_menu_leave(struct tb_menu *m);
/* the index of the app a name means (file with or without extension, or
 * program name; not case sensitive), or -1 */
int tb_menu_find(const struct tb_menu *m, const char *name);

#endif
