/*
 * Toolbelt: the drive and the apps on it, on FatFs (README.md,
 * sections 2, 4, 6 and 7). The firmware and the host tests both use it:
 * the flash under it is the only difference.
 */

#ifndef TB_SYS_H
#define TB_SYS_H

#include <stdint.h>
#include "ff.h"
#include "tb_layout.h"
#include "tb_flash.h"
#include "tb_disk.h"
#include "tb_state.h"
#include "tb_config.h"
#include "tb_menu.h"
#include "tb_image.h"
#include "tb_copy.h"

/* the version: CMakeLists.txt's TB_VERSION (the one place it is set) */
#ifndef TB_VERSION
#define TB_VERSION "dev"
#endif

struct tb_sys {
	const struct tb_layout *lay;
	const struct tb_flash *fl;
	struct tb_hook hook;            /* how the chip enters Toolbelt (tb_copy.h) */
	uint32_t jedec;                 /* the flash chip's JEDEC ID (for INFO.TXT), set by the caller */
	struct tb_disk disk;
	FATFS fs;
	int mounted;
	int formatted;                  /* the drive was made at this start */
	int shared;                     /* the computer has the drive: Toolbelt writes nothing to it */
	struct tb_config cfg;
	uint32_t config_crc;
	struct tb_state st;
	int state_ok;
	struct tb_app apps[TB_MENU_MAX_APPS];
	struct tb_area app_data[TB_MENU_MAX_APPS];  /* each app's data area (size 0: none) */
	int napps;
	int deflt;
	char err[96];                   /* the last error, for the menu and INFO.TXT */
	uint8_t sec[2 * 4096];          /* work buffers */
};

/* The one instance FatFs's disk functions use (diskio.c). */
extern struct tb_sys *tb_sys_disk_owner;

/* Mount the drive, making it if there is none (FAT12, labelled TB_DRIVE_LABEL,
 * apps/, data/, CONFIG.TXT); read CONFIG.TXT and the state; mirror the
 * settings the early entry needs into the state. 0, or -1 (err says). */
int tb_sys_init(struct tb_sys *s, const struct tb_layout *lay, const struct tb_flash *fl,
                const struct tb_hook *hook);
/* Read apps/ again: apps[], napps, deflt. Remounts first (the computer may
 * have changed the drive). */
int tb_sys_scan(struct tb_sys *s);
/* Put apps[i] in the active area if it is not there already (saving the
 * old app's data first, putting the new one's back), and record it.
 * 0: ready to start; -1: not (err says). The drive must not be the
 * computer's while this runs. */
int tb_sys_prepare(struct tb_sys *s, int i);
/* Make apps[i] the default (kept in the state, not in CONFIG.TXT). */
int tb_sys_set_default(struct tb_sys *s, int i);
/* The text of INFO.TXT (and of the menu's `i`). */
/* INFO.TXT's text: at most this (16 apps, each with its description and features) */
#define TB_INFO_MAX 6144
void tb_sys_info(struct tb_sys *s, char *out, uint32_t max);
/* Write INFO.TXT if its text changed. */
int tb_sys_write_info(struct tb_sys *s);
/* the menu's first line */
void tb_sys_header(struct tb_sys *s, char *out, uint32_t max);
/* the full-screen menu's title bar: version, board, flash, free space (tab-separated) */
void tb_sys_title(struct tb_sys *s, char *out, uint32_t max);

#endif
