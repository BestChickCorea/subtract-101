/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: earcons and sonification (Master Design v2.7, section 6). One small sine voice mixed in after the
 * synth, before MASTER, all above 400 Hz so the FM-1's speaker plays it. The main loop writes a cue (a few notes, or
 * a curve as a pitch line) and bumps its number; the render picks it up at the next block. Off unless GLO says. */
#ifndef SUB101_CUE_H
#define SUB101_CUE_H
#include <stdint.h>

#define CUE_PTS 64u                      /* a curve: 64 points, played as a pitch line */
typedef struct {
    float hz[8], on_ms[8], dur_ms[8];    /* notes: pitch, start, length */
    uint32_t n;
    float line[CUE_PTS];                 /* or a curve: 0..1 at even steps */
    float line_ms;                       /* its length (0: notes) */
} cue_t;

typedef struct {
    cue_t next;                          /* written by the main loop */
    volatile uint32_t seq;               /* bumped when next is ready */
    cue_t now;                           /* playing (the render's copy) */
    uint32_t seen, t;                    /* the last seq taken; samples into it */
    float ph, level;
    uint8_t busy;
} cue_player_t;

static void cue_notes(cue_player_t *c, const float *hz, const float *on, const float *dur, uint32_t n)
{
    uint32_t i;
    c->next.n = n < 8u ? n : 8u;
    for (i = 0; i < c->next.n; i++) {
        c->next.hz[i] = hz[i];
        c->next.on_ms[i] = on[i];
        c->next.dur_ms[i] = dur[i];
    }
    c->next.line_ms = 0.0f;
    c->seq++;
}

static void cue_line(cue_player_t *c, const float *pts, float ms)   /* pts: 0..1, CUE_PTS of them */
{
    uint32_t i;
    for (i = 0; i < CUE_PTS; i++)
        c->next.line[i] = pts[i];
    c->next.line_ms = ms;
    c->next.n = 0;
    c->seq++;
}

/* the render: add the cue into l/r (n frames at sr), at level lv (linear, before MASTER) */
static void cue_render(cue_player_t *c, float *l, float *r, uint32_t n, float sr, float lv)
{
    uint32_t i, k;
    if (c->seq != c->seen) {
        c->seen = c->seq;
        c->now = c->next;
        c->t = 0;
        c->busy = 1;
    }
    if (!c->busy)
        return;
    for (i = 0; i < n; i++, c->t++) {
        float ms = (float)c->t * 1000.0f / sr, hz = 0.0f, env = 0.0f, s;
        if (c->now.line_ms > 0.0f) {     /* a curve: the pitch follows it, 330 Hz to 1.32 kHz (two octaves) */
            float x = ms / c->now.line_ms * (float)(CUE_PTS - 1u), f;
            uint32_t j;
            if (ms >= c->now.line_ms) {
                c->busy = 0;
                break;
            }
            j = (uint32_t)x;
            f = x - (float)j;
            hz = 330.0f * fm_exp2f(2.0f * (c->now.line[j] * (1.0f - f) + c->now.line[j + 1u < CUE_PTS ? j + 1u : j] * f));
            env = fm_minf(1.0f, fm_minf(ms, c->now.line_ms - ms) * 0.05f);
        } else {
            int any = 0;
            for (k = 0; k < c->now.n; k++) {
                float a = ms - c->now.on_ms[k];
                if (a >= 0.0f && a < c->now.dur_ms[k]) {
                    hz = c->now.hz[k];   /* (one at a time: the latest started) */
                    env = fm_minf(1.0f, a * 0.5f) * (1.0f - a / c->now.dur_ms[k]);
                }
                if (a < c->now.dur_ms[k])
                    any = 1;
            }
            if (!any) {
                c->busy = 0;
                break;
            }
        }
        if (hz > 0.0f) {
            c->ph += hz / sr;
            c->ph -= (float)(int32_t)c->ph;
        }
        s = fm_sinf(6.2831853f * c->ph) * env * lv;
        l[i] += s;
        r[i] += s;
    }
}
#endif
