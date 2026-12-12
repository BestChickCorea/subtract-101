/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: space FX after the voices (master design section 4): Chorus -> Ping-Pong Delay -> Reverb.
 * Mono in (the voices' sum), stereo out. Delay and reverb lines are 16-bit; a stage whose mix is 0 is
 * skipped, and its lines are cleared before it is heard again (no old echoes). */
#include "sub_engine.h"
#include "fastmath.h"

#define DLY_SCALE 8192.0f                    /* +-4.0 in 16 bits */
#define RV_SCALE 4096.0f                     /* +-8.0 */
#define RV_IN 0.03f
#define RV_WET_SCALE 3.0f

static const uint16_t RV_LEN_44K[12] = {
    1116, 1188, 1277, 1356, 1139, 1211, 1300, 1379,   /* combs: left, then right (+23) */
    556, 441, 579, 464                                /* all-passes: left, then right */
};

static inline int16_t to16(float x, float scale)
{
    float v = x * scale;
    v = v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v;
    return (int16_t)v;
}

void sub_fx_init(sub_fx_t *fx, sub_fxmem_t *mem, float sr)
{
    uint32_t i, base = 0;
    uint8_t *b = (uint8_t *)fx;
    for (i = 0; i < sizeof *fx; i++)
        b[i] = 0;
    fx->dl = mem->dly_l;
    fx->dr = mem->dly_r;
    fx->rv = mem->rv;
    fx->ch = mem->ch;
    for (i = 0; i < 12u; i++) {
        uint32_t len = (uint32_t)((float)RV_LEN_44K[i] * sr * (1.0f / 44100.0f) + 0.5f);
        fx->rv_len[i] = len;
        fx->rv_base[i] = base;
        base += len;
    }
    /* base <= SUB_RV_POOL for any rate up to 44.5 kHz (12,006 samples at 44.1 kHz) */
    for (i = 0; i < SUB_CH_LEN; i++)
        fx->ch[i] = 0.0f;
    fx->dly_stale = fx->rv_stale = 1;
}

static void clear16(int16_t *p, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        p[i] = 0;
}

/* ------------------------------------------------------------------ chorus --- */
static void chorus(sub_fx_t *fx, uint32_t mode, float sr, const float *in, float *l, float *r, uint32_t n)
{
    float rate = mode == CHORUS_I ? 0.5f : 0.83f;
    float base = (mode == CHORUS_I ? 7.0f : 6.0f) * 0.001f * sr;
    float depth = (mode == CHORUS_I ? 1.5f : 2.6f) * 0.001f * sr;
    float ph0 = fx->ch_ph, ph1 = ph0 + rate * (float)n / sr;
    float dl0, dl1, dr0, dr1, dli, dri;
    uint32_t i, w = fx->ch_w;
    if (ph1 >= 1.0f)
        ph1 -= 1.0f;
    fx->ch_ph = ph1;
    dl0 = base + depth * fm_sin_turns(ph0);
    dl1 = base + depth * fm_sin_turns(ph1);
    dr0 = base - depth * fm_sin_turns(ph0);          /* right: the opposite phase */
    dr1 = base - depth * fm_sin_turns(ph1);
    dli = (dl1 - dl0) / (float)n;
    dri = (dr1 - dr0) / (float)n;
    for (i = 0; i < n; i++) {
        float pl, pr, fl, fr, yl, yr;
        uint32_t il, ir;
        fx->ch[w] = in[i];
        pl = (float)w - dl0 + (float)SUB_CH_LEN;
        pr = (float)w - dr0 + (float)SUB_CH_LEN;
        il = (uint32_t)pl;
        ir = (uint32_t)pr;
        fl = pl - (float)il;
        fr = pr - (float)ir;
        yl = fx->ch[il % SUB_CH_LEN] + (fx->ch[(il + 1u) % SUB_CH_LEN] - fx->ch[il % SUB_CH_LEN]) * fl;
        yr = fx->ch[ir % SUB_CH_LEN] + (fx->ch[(ir + 1u) % SUB_CH_LEN] - fx->ch[ir % SUB_CH_LEN]) * fr;
        l[i] = 0.75f * (in[i] + yl);
        r[i] = 0.75f * (in[i] + yr);
        w = (w + 1u) % SUB_CH_LEN;
        dl0 += dli;
        dr0 += dri;
    }
    fx->ch_w = w;
}

/* ------------------------------------------------------------------- delay --- */
static void delay(sub_fx_t *fx, const Patch_t *p, float sr, float *l, float *r, uint32_t n)
{
    float v = (float)p->delay_mix_fb * (1.0f / 127.0f), wet = 0.60f * v, fb = 0.65f * v;
    float target = sub_delay_ms((float)p->delay_time) * 0.001f * sr, t, dl = fx->dly_damp_l, dr = fx->dly_damp_r;
    uint32_t i, w = fx->dly_w;
    if (target > (float)(SUB_DLY_LEN - 2u))
        target = (float)(SUB_DLY_LEN - 2u);
    if (fx->dly_stale) {
        clear16(fx->dl, SUB_DLY_LEN);
        clear16(fx->dr, SUB_DLY_LEN);
        fx->dly_stale = 0;
        fx->dly_t = target;
        dl = dr = 0.0f;
    }
    fx->dly_t += (target - fx->dly_t) * 0.1f;       /* a time change glides (~7 ms) */
    t = fx->dly_t;
    for (i = 0; i < n; i++) {
        float pos = (float)w - t + (float)SUB_DLY_LEN, f, yl, yr, a, b;
        uint32_t i0 = (uint32_t)pos, i1;
        f = pos - (float)i0;
        i0 %= SUB_DLY_LEN;
        i1 = (i0 + 1u) % SUB_DLY_LEN;
        a = (float)fx->dl[i0];
        b = (float)fx->dl[i1];
        yl = (a + (b - a) * f) * (1.0f / DLY_SCALE);
        a = (float)fx->dr[i0];
        b = (float)fx->dr[i1];
        yr = (a + (b - a) * f) * (1.0f / DLY_SCALE);
        dl += 0.45f * (yl - dl);                      /* the repeats darken (~4.5 kHz) */
        dr += 0.45f * (yr - dr);
        /* ping-pong: left takes the input and the right's repeats, right takes the left's */
        fx->dl[w] = to16(0.5f * (l[i] + r[i]) + fb * dr, DLY_SCALE);
        fx->dr[w] = to16(fb * dl, DLY_SCALE);
        l[i] += wet * yl;
        r[i] += wet * yr;
        w = (w + 1u) % SUB_DLY_LEN;
    }
    fx->dly_w = w;
    fx->dly_damp_l = fm_flush(dl);
    fx->dly_damp_r = fm_flush(dr);
}

/* ------------------------------------------------------------------ reverb --- */
static void reverb(sub_fx_t *fx, const Patch_t *p, float *l, float *r, uint32_t n)
{
    float size = (float)p->reverb_size * (1.0f / 127.0f);
    float fb = 0.70f + 0.28f * size, damp = 0.30f, wet = 0.60f * (float)p->reverb_mix * (1.0f / 127.0f) * RV_WET_SCALE;
    uint32_t i, c;
    if (fx->rv_stale) {
        clear16(fx->rv, SUB_RV_POOL);
        for (c = 0; c < 8u; c++)
            fx->rv_filt[c] = 0.0f;
        fx->rv_stale = 0;
    }
    for (i = 0; i < n; i++) {
        float x = (l[i] + r[i]) * (0.5f * RV_IN), out[2];
        uint32_t side;
        for (side = 0; side < 2u; side++) {
            float acc = 0.0f;
            for (c = 0; c < 4u; c++) {                /* parallel combs, damped */
                uint32_t k = side * 4u + c, at = fx->rv_base[k] + fx->rv_pos[k];
                float y = (float)fx->rv[at] * (1.0f / RV_SCALE);
                fx->rv_filt[k] = y * (1.0f - damp) + fx->rv_filt[k] * damp;
                fx->rv[at] = to16(x + fx->rv_filt[k] * fb, RV_SCALE);
                if (++fx->rv_pos[k] >= fx->rv_len[k])
                    fx->rv_pos[k] = 0;
                acc += y;
            }
            for (c = 0; c < 2u; c++) {                /* series all-passes */
                uint32_t k = 8u + side * 2u + c, at = fx->rv_base[k] + fx->rv_pos[k];
                float bo = (float)fx->rv[at] * (1.0f / RV_SCALE);
                fx->rv[at] = to16(acc + bo * 0.5f, RV_SCALE);
                acc = bo - acc;
                if (++fx->rv_pos[k] >= fx->rv_len[k])
                    fx->rv_pos[k] = 0;
            }
            out[side] = acc;
        }
        l[i] += wet * out[0];
        r[i] += wet * out[1];
    }
    for (c = 0; c < 8u; c++)
        fx->rv_filt[c] = fm_flush(fx->rv_filt[c]);
}

void sub_fx_process(sub_fx_t *fx, const Patch_t *p, float sr, const float *in, float *l, float *r, uint32_t n)
{
    uint32_t i;
    if (p->chorus_mode == CHORUS_I || p->chorus_mode == CHORUS_II)
        chorus(fx, p->chorus_mode, sr, in, l, r, n);
    else
        for (i = 0; i < n; i++)
            l[i] = r[i] = in[i];
    if (p->delay_mix_fb)
        delay(fx, p, sr, l, r, n);
    else
        fx->dly_stale = 1;
    if (p->reverb_mix)
        reverb(fx, p, l, r, n);
    else
        fx->rv_stale = 1;
}
