/* SPDX-License-Identifier: MPL-2.0 */
/* One Subtract 101: the emulator's firmware (app.wasm, the same build as the browser emulator) turned into C by
 * wasm2c, so each plugin instance has its own memory and its own FM-1. It runs at the FM-1's 44.1 kHz; the plugin
 * resamples. Not thread-safe: one thread (the audio thread) drives it. */
#ifndef S101_CORE_H
#define S101_CORE_H
#include <stdint.h>
#include <stddef.h>

#define S101_RATE 44100u
#define S101_FB_W 240u
#define S101_FB_H 240u
#define S101_NOBJ_MAX 32u

typedef struct S101Core S101Core;

/* a saved FM-1: its flash objects (patches, settings, lesson progress), as the firmware wrote them */
typedef struct {
    uint32_t n;                            /* objects */
    int32_t len[S101_NOBJ_MAX];            /* -1: none */
    uint8_t *data[S101_NOBJ_MAX];
} S101Store;

void s101_runtime_init(void);              /* once, before any core */
S101Core *s101_new(const S101Store *store, uint32_t master);   /* NULL on failure; booted */
void s101_free(S101Core *c);
int s101_dead(const S101Core *c);          /* the firmware trapped: it plays silence from then on */

int s101_render(S101Core *c, uint32_t n, float *l, float *r);  /* n <= 1024 frames at 44.1 kHz; 0 ok */
uint32_t s101_now(S101Core *c);            /* the FM-1's clock, ms */

/* the panel, as the emulator's page drives it (fm1-base plat.h order) */
void s101_buttons(S101Core *c, uint32_t mask);
void s101_keys(S101Core *c, uint32_t mask);
void s101_enc(S101Core *c, uint32_t role, int32_t n);
void s101_master(S101Core *c, uint32_t v);  /* 0..4096 */
void s101_midi(S101Core *c, uint8_t st, uint8_t d1, uint8_t d2);

/* the computer's messages (app/remote.h): one whole F0..F7 frame in; its answers out */
int s101_sx_send(S101Core *c, const uint8_t *f, uint32_t n);   /* 0 taken; -1 refused (busy or too long) */
uint32_t s101_sx_take(S101Core *c, uint8_t *out, uint32_t max);

/* what it shows */
const uint16_t *s101_fb(S101Core *c);      /* 240 x 240 RGB565 */
uint32_t s101_blits(S101Core *c);
uint32_t s101_lit_buttons(S101Core *c), s101_dim_buttons(S101Core *c);
uint32_t s101_lit_keys(S101Core *c), s101_dim_keys(S101Core *c);

/* what it has saved */
uint32_t s101_store_writes(S101Core *c);
uint32_t s101_nobj(S101Core *c);
const uint8_t *s101_store(S101Core *c, uint32_t obj, int32_t *len);
#endif
