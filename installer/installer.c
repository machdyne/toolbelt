/*
 * Toolbelt: the installer (toolbelt-BOARD.uf2; docs/design.md, "Installing").
 *
 * An ordinary app at the start of the flash, carrying a Toolbelt build for
 * each flash size the board comes with (payload.h, made by CMakeLists.txt).
 * Dropped onto the chip's own drive (RPI-RP2, or RP2350), it starts, reads
 * the flash chip's size, and writes:
 *
 *   1. the matching Toolbelt at the top of the flash (verified);
 *   2. Toolbelt's state: "no app in the active area" (the default chosen
 *      earlier is kept), so the menu copies the app again from the drive;
 *   3. last, from RAM: over the first sector of the flash, which is where
 *      this installer itself runs from, what enters Toolbelt: on the
 *      RP2040 Toolbelt's flash set-up code (boot2), on the RP2350 a boot
 *      block naming Toolbelt's entry table (src/tb_rp2350.h).
 *
 * Then it restarts into Toolbelt. The drive and its files are not touched;
 * Toolbelt makes the drive if there is none.
 *
 * LEDs (src/tb_board.h): the second LED on while writing, then both
 * blinking in turn: done, restarting. Fast blinking (the second LED, or the
 * status LED if there is none): this flash chip is not a size this
 * installer has a Toolbelt for, nothing was written.
 */

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/structs/watchdog.h"
#include "hardware/regs/watchdog.h"
#include "tb_layout.h"
#include "tb_state.h"
#include "tb_crc.h"
#include "tb_board.h"
#include "tb_rp2350.h"

/* one Toolbelt build: for a flash of this size, linked at its top */
struct tb_payload {
	uint32_t flash;
	const uint8_t *image;
	uint32_t len;
	const uint8_t *boot2;   /* its flash set-up code, 256 bytes (RP2040; NULL on the RP2350) */
};
#include "payload.h"    /* generated: tb_payload[], one entry per flash size */

static uint8_t buf[FLASH_SECTOR_SIZE];
static uint8_t boot2_ram[256];

static void led_pin(int pin, int active_low, int on) {
	if (pin < 0) return;
	gpio_init((uint)pin);
	gpio_set_dir((uint)pin, GPIO_OUT);
	gpio_put((uint)pin, active_low ? !on : on);
}
static void led_menu(int on) { led_pin(TB_LED_MENU, TB_LED_MENU_ACTIVE_LOW, on); }
static void led_busy(int on) { led_pin(TB_LED_BUSY, TB_LED_BUSY_ACTIVE_LOW, on); }
/* the LED that says "something is wrong": the second, or the status LED */
static void led_alarm(int on) { if (TB_LED_BUSY >= 0) led_busy(on); else led_menu(on); }

static uint32_t jedec(void) {
	uint8_t tx[4] = { 0x9F, 0, 0, 0 }, rx[4] = { 0 };
	uint32_t s = save_and_disable_interrupts();
	flash_do_cmd(tx, rx, 4);
	restore_interrupts(s);
	return (uint32_t)rx[1] << 16 | (uint32_t)rx[2] << 8 | rx[3];
}

static void erase(uint32_t off) {
	uint32_t s = save_and_disable_interrupts();
	flash_range_erase(off, FLASH_SECTOR_SIZE);
	restore_interrupts(s);
}

static void program(uint32_t off, const uint8_t *ram, uint32_t len) {
	uint32_t s = save_and_disable_interrupts();
	flash_range_program(off, ram, len);
	restore_interrupts(s);
}

/* write len bytes (from this program's flash) to off, sector by sector */
static int write_image(uint32_t off, const uint8_t *src, uint32_t len) {
	for (uint32_t p = 0; p < len; p += FLASH_SECTOR_SIZE) {
		memcpy(buf, src + p, FLASH_SECTOR_SIZE);    /* the source is flash: through RAM */
		erase(off + p);
		program(off + p, buf, FLASH_SECTOR_SIZE);
		if (memcmp((const void *)(XIP_BASE + off + p), buf, FLASH_SECTOR_SIZE)) return -1;
	}
	return 0;
}

static void __attribute__((noreturn)) fail_blink(void) {
	for (;;) {
		led_alarm(1); sleep_ms(100);
		led_alarm(0); sleep_ms(100);
	}
}

/* the last step: this program's own first sector becomes what enters
 * Toolbelt. Runs from RAM, since the flash under it is erased. */
static void __no_inline_not_in_flash_func(finish)(void) {
	save_and_disable_interrupts();
	flash_range_erase(0, FLASH_SECTOR_SIZE);
	flash_range_program(0, boot2_ram, 256);
	watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;    /* restart: into Toolbelt */
	for (;;) ;
}

int main(void) {
	led_menu(0);
	led_busy(1);

	struct tb_layout l;
	const struct tb_layout *lay = &l;
	uint32_t flash = tb_flash_from_cap(jedec() & 0xFF);
	const struct tb_payload *pl = 0;
	for (unsigned i = 0; i < sizeof tb_payload / sizeof tb_payload[0]; i++)
		if (tb_payload[i].flash == flash) pl = &tb_payload[i];
	if (!pl || tb_layout_for(flash, &l)) fail_blink();
	const uint8_t *image = pl->image, *boot2 = pl->boot2;
	uint32_t len = pl->len;
	if (len > lay->tb_size) fail_blink();

	if (write_image(lay->tb_off, image, len)) fail_blink();

	/* the state: nothing in the active area; the default is kept */
	struct tb_state st;
	const struct tb_state *old = (const struct tb_state *)(XIP_BASE + lay->state_off);
	memset(&st, 0, sizeof st);
	if (tb_state_valid(old)) {
		memcpy(st.deflt, old->deflt, sizeof st.deflt);
		st.config_crc = old->config_crc;
		st.seq = old->seq;
		st.flags = old->flags & TB_STATE_TIMEOUT0;
	}
	st.magic = TB_STATE_MAGIC;
	st.seq++;
	st.crc_self = tb_crc32(0, &st, sizeof st - 4);
	memcpy(buf, &st, sizeof st);
	memset(buf + sizeof st, 0xFF, FLASH_PAGE_SIZE - sizeof st);
	erase(lay->state_off);
	program(lay->state_off, buf, FLASH_PAGE_SIZE);
	if (memcmp((const void *)(XIP_BASE + lay->state_off), &st, sizeof st)) fail_blink();

	for (int i = 0; i < 3; i++) {
		led_menu(1); led_busy(0); sleep_ms(150);
		led_menu(0); led_busy(1); sleep_ms(150);
	}
	if (boot2) {
		memcpy(boot2_ram, boot2, 256);
	} else {
		memset(boot2_ram, 0xFF, sizeof boot2_ram);
		tb_rp2350_stub(XIP_BASE + TB_RP2350_ENTRY_OFF(flash), boot2_ram);
	}
	finish();
}
