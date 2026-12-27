/* SPDX-License-Identifier: MPL-2.0 */
/* The firmware, as wasm2c made it from app.wasm (tools/make_plugin_core.sh -> build/gen/s101.c), with what it imports
 * from WASI answered here. Bounds-checked memory and counted stack depth: no signal handlers in a host's process. A trap
 * (the firmware going wrong) is caught; that core is dead and plays silence, the host carries on. */
#include "core.h"
#include <stdlib.h>
#include <string.h>
#include "s101.h"
#include "wasm-rt-impl.h"
#include "wasm-rt-exceptions.h"         /* (wasm_rt_set_unwind_target, which wasm_rt_impl_try uses) */

struct w2c_wasi__snapshot__preview1 {
    S101Core *core;
};

struct S101Core {
    w2c_s101 inst;
    struct w2c_wasi__snapshot__preview1 wasi;
    int live, dead;
    uint64_t ns;                               /* the clock WASI asks for: the FM-1's own */
};

static uint8_t *mem(S101Core *c, uint32_t at, uint32_t n)
{
    wasm_rt_memory_t *m = w2c_s101_memory(&c->inst);
    if ((uint64_t)at + n > m->size)
        return NULL;
    return m->data + at;
}

/* ---- WASI, as the emulator's page answers it ---- */
u32 w2c_wasi__snapshot__preview1_clock_time_get(struct w2c_wasi__snapshot__preview1 *w, u32 id, u64 prec, u32 out)
{
    uint8_t *p = mem(w->core, out, 8);
    (void)id;
    (void)prec;
    if (p) {
        uint64_t v = w->core->ns;
        memcpy(p, &v, 8);                      /* (wasm is little-endian, as every host this builds for) */
    }
    return 0;
}
u32 w2c_wasi__snapshot__preview1_environ_get(struct w2c_wasi__snapshot__preview1 *w, u32 a, u32 b)
{
    (void)w; (void)a; (void)b;
    return 0;
}
u32 w2c_wasi__snapshot__preview1_environ_sizes_get(struct w2c_wasi__snapshot__preview1 *w, u32 count, u32 size)
{
    uint8_t *a = mem(w->core, count, 4), *b = mem(w->core, size, 4);
    if (a)
        memset(a, 0, 4);
    if (b)
        memset(b, 0, 4);
    return 0;
}
u32 w2c_wasi__snapshot__preview1_fd_close(struct w2c_wasi__snapshot__preview1 *w, u32 fd)
{
    (void)w; (void)fd;
    return 8;                                  /* EBADF */
}
u32 w2c_wasi__snapshot__preview1_fd_fdstat_get(struct w2c_wasi__snapshot__preview1 *w, u32 fd, u32 out)
{
    (void)w; (void)fd; (void)out;
    return 8;
}
u32 w2c_wasi__snapshot__preview1_fd_seek(struct w2c_wasi__snapshot__preview1 *w, u32 fd, u64 off, u32 wh, u32 out)
{
    (void)w; (void)fd; (void)off; (void)wh; (void)out;
    return 8;
}
u32 w2c_wasi__snapshot__preview1_fd_write(struct w2c_wasi__snapshot__preview1 *w, u32 fd, u32 iov, u32 n, u32 out)
{
    uint32_t total = 0, i;
    uint8_t *o = mem(w->core, out, 4);
    (void)fd;
    for (i = 0; i < n; i++) {                  /* (the firmware's printf: taken, and dropped) */
        uint8_t *e = mem(w->core, iov + 8u * i, 8);
        uint32_t len;
        if (!e)
            break;
        memcpy(&len, e + 4, 4);
        total += len;
    }
    if (o)
        memcpy(o, &total, 4);
    return 0;
}
void w2c_wasi__snapshot__preview1_proc_exit(struct w2c_wasi__snapshot__preview1 *w, u32 code)
{
    (void)code;
    w->core->dead = 1;
    wasm_rt_trap(WASM_RT_TRAP_UNREACHABLE);
}

/* every call into the firmware goes through here: a trap comes back as dead, not as the host's crash */
#define GUARD(c, fail)                                                                                                \
    do {                                                                                                              \
        if (!(c) || !(c)->live || (c)->dead)                                                                          \
            return fail;                                                                                              \
        if (wasm_rt_impl_try() != 0) {                                                                                \
            (c)->dead = 1;                                                                                            \
            return fail;                                                                                              \
        }                                                                                                             \
    } while (0)

void s101_runtime_init(void)
{
    static int done;
    if (!done) {
        done = 1;
        wasm_rt_init();
    }
}

static int boot(S101Core *c, const S101Store *store, uint32_t master)
{
    uint32_t o, max;
    if (wasm_rt_impl_try() != 0)
        return -1;
    w2c_s101_0x5Finitialize(&c->inst);
    max = w2c_s101_web_store_max(&c->inst);
    if (store)
        for (o = 0; o < store->n && o < S101_NOBJ_MAX; o++) {
            uint32_t n;
            uint8_t *dst;
            if (store->len[o] < 0 || !store->data[o])
                continue;
            n = (uint32_t)store->len[o] > max ? max : (uint32_t)store->len[o];
            dst = mem(c, w2c_s101_web_store(&c->inst, o), n);
            if (!dst)
                continue;
            memcpy(dst, store->data[o], n);
            w2c_s101_web_store_set_len(&c->inst, o, n);
        }
    w2c_s101_web_master(&c->inst, master > 4096u ? 4096u : master);
    w2c_s101_web_buttons(&c->inst, 0);
    w2c_s101_web_boot(&c->inst);
    return 0;
}

S101Core *s101_new(const S101Store *store, uint32_t master)
{
    S101Core *c = (S101Core *)calloc(1, sizeof *c);
    if (!c)
        return NULL;
    c->wasi.core = c;
    wasm2c_s101_instantiate(&c->inst, &c->wasi);
    c->live = 1;
    if (boot(c, store, master) != 0) {
        s101_free(c);
        return NULL;
    }
    return c;
}

void s101_free(S101Core *c)
{
    if (!c)
        return;
    if (c->live)
        wasm2c_s101_free(&c->inst);
    free(c);
}

int s101_dead(const S101Core *c) { return !c || c->dead; }

int s101_render(S101Core *c, uint32_t n, float *l, float *r)
{
    uint8_t *pl, *pr;
    if (n > 1024u)
        n = 1024u;
    if (!c || c->dead) {
        memset(l, 0, n * sizeof *l);
        memset(r, 0, n * sizeof *r);
        return -1;
    }
    if (wasm_rt_impl_try() != 0) {
        c->dead = 1;
        memset(l, 0, n * sizeof *l);
        memset(r, 0, n * sizeof *r);
        return -1;
    }
    w2c_s101_web_render(&c->inst, n);
    c->ns = (uint64_t)w2c_s101_web_now(&c->inst) * 1000000u;
    pl = mem(c, w2c_s101_web_out_l(&c->inst), n * 4u);
    pr = mem(c, w2c_s101_web_out_r(&c->inst), n * 4u);
    if (!pl || !pr)
        return -1;
    memcpy(l, pl, n * 4u);
    memcpy(r, pr, n * 4u);
    return 0;
}

uint32_t s101_now(S101Core *c) { GUARD(c, 0); return w2c_s101_web_now(&c->inst); }
void s101_buttons(S101Core *c, uint32_t m) { GUARD(c, ); w2c_s101_web_buttons(&c->inst, m); }
void s101_keys(S101Core *c, uint32_t m) { GUARD(c, ); w2c_s101_web_keys(&c->inst, m); }
void s101_enc(S101Core *c, uint32_t role, int32_t n) { GUARD(c, ); w2c_s101_web_enc(&c->inst, role, (u32)n); }
void s101_master(S101Core *c, uint32_t v) { GUARD(c, ); w2c_s101_web_master(&c->inst, v > 4096u ? 4096u : v); }

void s101_midi(S101Core *c, uint8_t st, uint8_t d1, uint8_t d2)
{
    GUARD(c, );                                /* (a USB-MIDI packet: the code index, then the three bytes) */
    w2c_s101_web_midi_in(&c->inst, 0, (uint32_t)(st >> 4) | (uint32_t)st << 8 | (uint32_t)d1 << 16 | (uint32_t)d2 << 24);
}

int s101_sx_send(S101Core *c, const uint8_t *f, uint32_t n)
{
    uint8_t *dst;
    GUARD(c, -1);
    if (n > w2c_s101_web_sx_in_max(&c->inst))
        return -1;
    dst = mem(c, w2c_s101_web_sx_in_buf(&c->inst), n);
    if (!dst)
        return -1;
    memcpy(dst, f, n);
    return w2c_s101_web_sx_in(&c->inst, n) == 1 ? 0 : -1;   /* (taken and answered at once, as the device's main loop does) */
}

uint32_t s101_sx_take(S101Core *c, uint8_t *out, uint32_t max)
{
    uint32_t n;
    uint8_t *src;
    GUARD(c, 0);
    n = w2c_s101_web_sx_out_len(&c->inst);
    if (!n)
        return 0;
    if (n > max)
        n = max;                               /* (more than asked: the rest is dropped, as a full USB buffer would) */
    src = mem(c, w2c_s101_web_sx_out_buf(&c->inst), n);
    if (src)
        memcpy(out, src, n);
    w2c_s101_web_sx_out_clear(&c->inst);
    return src ? n : 0;
}

const uint16_t *s101_fb(S101Core *c)
{
    GUARD(c, NULL);
    return (const uint16_t *)mem(c, w2c_s101_web_fb(&c->inst), S101_FB_W * S101_FB_H * 2u);
}
uint32_t s101_blits(S101Core *c) { GUARD(c, 0); return w2c_s101_web_blits(&c->inst); }
uint32_t s101_lit_buttons(S101Core *c) { GUARD(c, 0); return w2c_s101_web_lit_buttons(&c->inst); }
uint32_t s101_dim_buttons(S101Core *c) { GUARD(c, 0); return w2c_s101_web_dim_buttons(&c->inst); }
uint32_t s101_lit_keys(S101Core *c) { GUARD(c, 0); return w2c_s101_web_lit_keys(&c->inst); }
uint32_t s101_dim_keys(S101Core *c) { GUARD(c, 0); return w2c_s101_web_dim_keys(&c->inst); }
uint32_t s101_store_writes(S101Core *c) { GUARD(c, 0); return w2c_s101_web_store_writes(&c->inst); }
uint32_t s101_nobj(S101Core *c) { GUARD(c, 0); return w2c_s101_web_nobj(&c->inst); }

const uint8_t *s101_store(S101Core *c, uint32_t obj, int32_t *len)
{
    int32_t n;
    *len = -1;
    GUARD(c, NULL);
    n = (int32_t)w2c_s101_web_store_len(&c->inst, obj);
    if (n < 0)
        return NULL;
    *len = n;
    return mem(c, w2c_s101_web_store(&c->inst, obj), (uint32_t)n);
}
