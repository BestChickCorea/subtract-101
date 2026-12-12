/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: the app's half of the contract with fm1-base (base/include/plat.h, device/unity.c, host/plat_host.c).
 * Design: docs/design/master-design.md. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SUBTRACT 101"
#ifndef APP_VERSION                      /* a release build passes its own (base/tools/build.py --release X.Y) */
#define APP_VERSION "0.1-dev"
#endif
#define APP_SPLASH_RGB RGB(232, 136, 30)
#define APP_BLOCK 128u                   /* frames per audio block: 2.9 ms at 44.1 kHz (four control steps) */
#define APP_OVERLOAD                     /* app_overload: the render ran over 90 %: shed a voice */
#define APP_BATTERY_RAW                  /* plat_battery_raw: the battery's reading, for its percentage */

/* the store: the app's objects and their flash sectors (each object a pair: A and B).
 * docs/design/master-design.md section 7: 0xD0000-0xD3FFF, clear of the update staging, V15's loader and
 * settings, and key_mac. OBJ_PANEL is the unit's panel calibration, at fm1-base's usual place. */
enum { OBJ_USER, OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xD0000u, 0xD2000u, 0xDC000u}

/* backup and restore over USB (fm1.toml backup = true; base/include/plat.h "Backup and restore"): the U patches and
 * the settings, not the panel's calibration (the unit's own) */
#define APP_BACKUP_OBJS {OBJ_USER, OBJ_SETTINGS}
#define APP_BACKUP_MAGIC 0x31303153u    /* "S101", little-endian */
#define APP_BACKUP_VERSION 1u
#define APP_BACKUP_WHAT "replaces all U patches"
int app_backup_playing(void);
void app_backup_flush(void);
void app_backup_hold(int on);
void app_backup_restored(void);

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
void app_overload(void);

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
