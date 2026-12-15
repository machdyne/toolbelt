/*
 * Toolbelt: what the early entry (tb_early.c) leaves for main().
 */

#ifndef TB_EARLY_H
#define TB_EARLY_H

#include <stdint.h>
#include "tb_layout.h"

/* this build's layout: CMakeLists.txt builds Toolbelt once per flash size
 * (TB_FLASH, in bytes), each linked at the top of its flash */
#ifndef TB_FLASH
#error "build with TB_FLASH (the flash size in bytes)"
#endif
static const struct tb_layout tb_layout_build = TB_LAYOUT_INIT(TB_FLASH);
#define TB_LAYOUT tb_layout_build

/* why the menu runs: TB_BOOT_MENU or TB_BOOT_MENU_HELD (enum tb_boot) */
extern uint32_t tb_early_boot;

/* the double-RESET window: armed, a second reset finds the mark */
void tb_double_reset_arm(void);
void tb_double_reset_clear(void);

#endif
