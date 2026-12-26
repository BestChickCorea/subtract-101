/* SPDX-License-Identifier: MPL-2.0 */
/* The plugin's window: the FM-1 drawn as the emulator draws it (plugin/art, taken from web/emulator.html), its screen
 * and lights from the firmware, its knobs, buttons and keys working it. Platform-free: gui_mac.m and gui_win.c give it
 * a window, hand it the mouse and show its pixels. Sizes are the emulator's, in points; the pixels are twice that. */
#ifndef S101_PANEL_H
#define S101_PANEL_H
#include "plugin.h"

#define PANEL_W 1000               /* points */
#define PANEL_H 610
#define PANEL_PX 2                 /* pixels a point */

typedef struct Panel Panel;
Panel *panel_new(Plugin *p);
void panel_free(Panel *pn);
uint32_t *panel_pixels(Panel *pn); /* PANEL_W*2 x PANEL_H*2, 0x00RRGGBB (PANEL_BGRA) or 0x00BBGGRR in memory order */
int panel_tick(Panel *pn, uint32_t ms);   /* about every 16 ms: 1 if it should be drawn again */
void panel_draw(Panel *pn);
void panel_mouse_down(Panel *pn, float x, float y);   /* points, from the top left */
void panel_mouse_move(Panel *pn, float x, float y);
void panel_mouse_up(Panel *pn);
void panel_wheel(Panel *pn, float x, float y, float dy);
#endif
