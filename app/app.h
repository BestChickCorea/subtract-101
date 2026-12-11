/* Subtract 101: the app's half of the contract with fm1-base (base/include/plat.h, device/unity.c, host/plat_host.c).
 * Design: docs/design/master-design.md. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SUBTRACT 101"
#define APP_VERSION "0.1-dev"
#define APP_SPLASH_RGB RGB(232, 136, 30)
#define APP_BLOCK 128u                   /* frames per audio block: 2.9 ms at 44.1 kHz (four control steps) */
#define APP_OVERLOAD                     /* app_overload: the render ran over 90 %: shed a voice */

/* the store: the app's objects and their flash sectors (each object a pair: A and B).
 * docs/design/master-design.md section 7: 0xD0000-0xD3FFF, clear of the update staging, V15's loader and
 * settings, and key_mac. OBJ_PANEL is the unit's panel calibration, at fm1-base's usual place. */
enum { OBJ_USER, OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xD0000u, 0xD2000u, 0xDC000u}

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
