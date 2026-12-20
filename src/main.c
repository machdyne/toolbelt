/*
 * Toolbelt: the menu, the drive and starting apps (docs/design.md).
 *
 * The early entry (tb_early.c) has already decided that the menu runs (an
 * app that starts at once never gets here). This file: the drive, the apps
 * on it, the menu over USB serial, the BOOTSEL button and the LEDs; and, when
 * an app is chosen, putting it in the active area and restarting into it.
 */

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/watchdog.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "tusb.h"
#include "tb_sys.h"
#include "tb_menu.h"
#include "tb_boot.h"
#include "tb_early.h"
#include "tb_usb.h"
#include "tb_flash_rp2040.h"
#include "tb_board.h"
#if PICO_RP2040
#include "tb_boot2.h"       /* generated: tb_boot2[256], Toolbelt's set-up code for this layout */
static const struct tb_hook hook = { tb_boot2, 0 };
#else
#include "tb_rp2350.h"
/* the boot block Toolbelt adds to each app names its entry table */
static const struct tb_hook hook = { NULL, XIP_BASE + TB_RP2350_ENTRY_OFF(TB_FLASH) };
#endif

static struct tb_sys sys;
static struct tb_menu menu;
static char header[96];
static char title[96];       /* the full-screen menu's title bar */
static int failed;          /* the board cannot be used (wrong flash, no drive) */

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static void out(void *ctx, const char *s) { (void)ctx; tb_usb_print(s); }

static void say(const char *s) { tb_usb_print(s); }

/* ---- LEDs (src/tb_board.h) ------------------------------------------------ */

static void led_pin(int pin, int active_low, int on) {
	if (pin >= 0) gpio_put((uint)pin, active_low ? !on : on);
}

/* the status LED: on in the menu; blinks N times when the button shows app N */
static void led_menu(int on) { led_pin(TB_LED_MENU, TB_LED_MENU_ACTIVE_LOW, on); }

/* busy (copying an app): the second LED, or the status LED off */
static void led_busy(int on) {
	if (TB_LED_BUSY >= 0) led_pin(TB_LED_BUSY, TB_LED_BUSY_ACTIVE_LOW, on);
	else led_menu(!on);
}

static void leds_init(void) {
	const int pins[2] = { TB_LED_MENU, TB_LED_BUSY };
	for (int i = 0; i < 2; i++) {
		if (pins[i] < 0) continue;
		gpio_init((uint)pins[i]);
		gpio_set_dir((uint)pins[i], GPIO_OUT);
	}
	led_menu(1);
	if (TB_LED_BUSY >= 0) led_busy(0);
}

static int blink_left;
static uint32_t blink_t;

static void leds_update(void) {
	uint32_t t = now_ms();
	if (failed) {
		/* this build cannot run here: the second LED steady, or the
		 * status LED blinking fast */
		if (TB_LED_BUSY >= 0) led_busy(1);
		else led_menu((t / 100) & 1);
		return;
	}
	if (menu.blink) {
		blink_left = 2 * menu.blink;
		menu.blink = 0;
		blink_t = t;
		led_menu(0);
	}
	if (blink_left) {
		if (t - blink_t >= 200) {
			blink_t = t;
			blink_left--;
			led_menu(blink_left % 2 == 1);
		}
		if (!blink_left) led_menu(1);
	}
}

/* ---- the BOOTSEL button (the flash chip's select line, read from RAM) --- */

/* the chip select: io[1] of the QSPI pads on both chips (the RP2350's
 * struct has its USB PHY registers before io[]); its bit in SIO's high
 * inputs differs */
#define CS_PAD 1
#if PICO_RP2040
#define CS_BIT (1u << 1)
#else
#define CS_BIT SIO_GPIO_HI_IN_QSPI_CSN_BITS
#endif

static bool __no_inline_not_in_flash_func(boot_button)(void) {
	uint32_t flags = save_and_disable_interrupts();
	hw_write_masked(&ioqspi_hw->io[CS_PAD].ctrl, GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
	                IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
	for (volatile int i = 0; i < 1000; i++) ;
	bool pressed = !(sio_hw->gpio_hi_in & CS_BIT);
	hw_write_masked(&ioqspi_hw->io[CS_PAD].ctrl, GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
	                IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
	restore_interrupts(flags);
	return pressed;
}

/* polled every 20 ms: 3 pressed, 1 short press (on release), 2 held 2 s, else 0 */
static int button_event(void) {
	static uint32_t down_since;
	static int down, fired;
	int p = boot_button();
	uint32_t t = now_ms();
	if (p && !down) { down = 1; down_since = t; fired = 0; return 3; }
	if (p && down && !fired && t - down_since >= 2000) { fired = 1; return 2; }
	if (!p && down) {
		down = 0;
		if (!fired && t - down_since >= 40) return 1;
	}
	return 0;
}

/* ---- the drive ----------------------------------------------------------- */

/* hand the drive to the computer, or take it back (unmounted first) */
static void drive_share(int share) {
	if (share == tb_usb_medium_present()) return;
	if (!share) {
		tb_usb_medium(0);
		/* let the computer see it go before anything else happens */
		uint32_t t = now_ms();
		while (now_ms() - t < 300) tud_task();
		tb_disk_flush(&sys.disk);
		sys.shared = 0;
	} else {
		tb_disk_flush(&sys.disk);
		sys.shared = 1;
		tb_usb_medium(1);
	}
}

static int drive_wanted(void) {
	if (failed) return 0;
	switch (sys.cfg.drive) {
	case TB_DRIVE_ALWAYS: return 1;
	case TB_DRIVE_OFF: return 0;
	default: return menu.held;
	}
}

/* ---- actions --------------------------------------------------------------- */

static void print_error(void) {
	char s[128];
	if (menu.t.ui) {
		snprintf(s, sizeof s, "Error: %s", sys.err);
		tb_menu_message(&menu, s, 1);
		return;
	}
	snprintf(s, sizeof s, "\r\nerror: %s\r\n> ", sys.err);
	say(s);
}

static void start_app(int i, int set_default) {
	char s[128];
	if (set_default && tb_sys_set_default(&sys, i) == 0)
		tb_menu_apps(&menu, sys.apps, sys.napps, sys.deflt);
	if (menu.t.ui) {
		snprintf(s, sizeof s, "Starting %s (%s) ...", sys.apps[i].name, sys.apps[i].file);
		tb_menu_message(&menu, s, 0);
	} else {
		snprintf(s, sizeof s, "starting %s (%s) ...\r\n", sys.apps[i].name, sys.apps[i].file);
		say(s);
	}
	drive_share(0);
	led_busy(1);
	if (tb_sys_prepare(&sys, i)) {
		led_busy(0);
		tb_menu_hold(&menu);
		print_error();
		return;
	}
	if (menu.t.ui) {
		/* the terminal back as it was, for the app */
		tb_menu_leave(&menu);
		snprintf(s, sizeof s, "Toolbelt: starting %s (%s)\r\n", sys.apps[i].name, sys.apps[i].file);
		say(s);
	} else {
		say("restarting into it\r\n");
	}
	tud_task();
	sleep_ms(20);
	tud_disconnect();
	sleep_ms(20);
	watchdog_hw->scratch[0] = TB_REQ_START;
	watchdog_hw->scratch[1] = ~TB_REQ_START;
	watchdog_reboot(0, 0, 0);
	for (;;) tight_loop_contents();
}

static void bootloader(void) {
	tb_menu_leave(&menu);
#if PICO_RP2040
	say("the RP2040 bootloader: its own USB drive (RPI-RP2) comes up\r\n");
#else
	say("the RP2350 bootloader: its own USB drive (RP2350) comes up\r\n");
#endif
	drive_share(0);
	tud_task();
	sleep_ms(20);
	tud_disconnect();
	sleep_ms(20);
	reset_usb_boot(0, 0);
}

static void rescan(void) {
	char s[64], chosen[sizeof sys.apps[0].file] = "";
	if (menu.t.ui && menu.shown >= 0) strcpy(chosen, sys.apps[menu.shown].file);
	sys.err[0] = 0;
	tb_sys_scan(&sys);
	tb_sys_header(&sys, header, sizeof header);
	tb_sys_title(&sys, title, sizeof title);
	tb_menu_ui(&menu, sys.cfg.ui, sys.cfg.theme, title);
	tb_menu_apps(&menu, sys.apps, sys.napps, sys.deflt);
	/* the full screen: the app chosen before stays chosen, if it is still there */
	for (int i = 0; chosen[0] && i < sys.napps; i++)
		if (!strcmp(sys.apps[i].file, chosen)) menu.shown = i;
	tb_menu_draw(&menu);
	if (menu.t.ui) {
		snprintf(s, sizeof s, "Read apps/ again: %d app%s.", sys.napps, sys.napps == 1 ? "" : "s");
		tb_menu_message(&menu, s, 0);
	}
}

static void info(void) {
	static char text[TB_INFO_MAX];
	tb_sys_info(&sys, text, sizeof text);
	tb_menu_page(&menu, "Information (also in INFO.TXT on the drive)", text);
}

static void act(enum tb_action a) {
	switch (a) {
	case TB_ACT_START: start_app(menu.index, menu.set_default); break;
	case TB_ACT_DEFAULT:
		if (tb_sys_set_default(&sys, menu.index) == 0) {
			if (menu.t.ui) tb_menu_message(&menu, "The default is set.", 0);
			else say("default set\r\n> ");
		}
		else print_error();
		break;
	case TB_ACT_BOOTLOADER: bootloader(); break;
	case TB_ACT_RESCAN: rescan(); break;
	case TB_ACT_INFO: info(); break;
	default: break;
	}
}

/* ---- start-up and the loop --------------------------------------------------- */

int main(void) {
	leds_init();
	uint32_t t0 = now_ms();
	tb_double_reset_arm();      /* a second RESET within 0.4 s: the menu, held open */

	uint32_t jedec = tb_flash_jedec();
	if (tb_flash_from_cap(jedec & 0xFF) != TB_LAYOUT.flash) {
		failed = 1;
		snprintf(sys.err, sizeof sys.err, "this is Toolbelt for %s of flash, the chip has %lu KB (JEDEC %06lX): "
		         "install toolbelt-%s.uf2", tb_layout_name(&TB_LAYOUT),
		         (unsigned long)((1u << (jedec & 0x1F)) / 1024), (unsigned long)jedec, TB_BOARD_ID);
	} else {
		sys.jedec = jedec;
		if (tb_sys_init(&sys, &TB_LAYOUT, &tb_flash_rp2040, &hook)) {
			failed = 1;
		} else {
			tb_sys_scan(&sys);
			tb_sys_write_info(&sys);
		}
	}
	tb_usb_set_disk(failed ? 0 : &sys.disk);

	int held = failed || tb_early_boot == TB_BOOT_MENU_HELD;
	uint32_t timeout = sys.cfg.timeout_s * 1000;
	if (!failed) tb_sys_header(&sys, header, sizeof header);
	else snprintf(header, sizeof header, "Toolbelt %s on %s", TB_VERSION, TB_BOARD_NAME);
	tb_menu_init(&menu, sys.apps, failed ? 0 : sys.napps, sys.deflt, timeout, held, header, out, 0);
	if (!failed) {
		tb_sys_title(&sys, title, sizeof title);
		tb_menu_ui(&menu, sys.cfg.ui, sys.cfg.theme, title);
	}

	tusb_init();
	if (drive_wanted()) drive_share(1);

	int connected = 0, armed = 1;
	uint32_t last = now_ms(), last_button = last, seen_writes = tb_usb_writes();
	for (;;) {
		tud_task();
		uint32_t t = now_ms();

		if (armed && t - t0 > 400) { tb_double_reset_clear(); armed = 0; }

		/* a terminal opened the port: the whole menu, the whole countdown */
		int c = tud_cdc_connected();
		if (c && !connected) {
			tb_menu_terminal(&menu);
			if (failed) print_error();
		}
		connected = c;
		while (tud_cdc_available()) {
			char ch = (char)tud_cdc_read_char();
			act(tb_menu_key(&menu, ch));
		}

		if (TB_BUTTON && sys.cfg.button && !failed && t - last_button >= 20) {
			last_button = t;
			int b = button_event();
			if (b == 3) tb_menu_button_down(&menu);
			else if (b) act(tb_menu_button(&menu, b == 2));
		}

		/* the computer wrote to the drive: no app starts under it */
		if (tb_usb_writes() != seen_writes) {
			seen_writes = tb_usb_writes();
			tb_menu_drive_write(&menu);
		}
		if (sys.disk.dirty && t - tb_usb_last_write_ms() > 200) tb_disk_flush(&sys.disk);

		uint32_t dt = t - last;
		last = t;
		act(tb_menu_tick(&menu, dt));     /* failed: no apps, the countdown never runs */

		if (drive_wanted() != tb_usb_medium_present() && !tb_usb_ejected()) drive_share(drive_wanted());
		leds_update();
	}
}
