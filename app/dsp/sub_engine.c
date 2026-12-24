/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: voices, envelopes, LFO, allocation. Space FX are in sub_fx.c.
 * Per control step (32 frames): queued notes, the LFO, envelopes, pitch, filter coefficients.
 * Per sample: oscillators, drive, filter, VCA (gain ramped across the step). */
#include "sub_engine.h"
#include "fastmath.h"

void sub_fx_init(sub_fx_t *fx, sub_fxmem_t *mem, float sr);
void sub_fx_process(sub_fx_t *fx, const Patch_t *p, float sr, const float *in, float *l, float *r, uint32_t n);

#define VOICE_GAIN 0.20f
#define PI_F 3.14159265f

/* ---------------------------------------------------------------- helpers --- */
static inline float frac1(float x) { return x - (float)(int32_t)x; }   /* x >= 0 */

static inline float blep(float t, float dt)     /* polyBLEP residual around a step at t = 0 */
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static inline float w_sine(float t) { return fm_sin_turns(t); }
static inline float w_tri(float t) { return 1.0f - 4.0f * fm_fabsf(frac1(t + 0.25f) - 0.5f); }
static inline float w_saw(float t, float dt)    /* 0 rising at t = 0, like the sine; its step at t = 0.5 */
{
    float u = frac1(t + 0.5f);
    return 2.0f * u - 1.0f - blep(u, dt);
}
static inline float w_sqr(float t, float dt, float pw)
{
    float v = t < pw ? 1.0f : -1.0f;
    return v + blep(t, dt) - blep(frac1(t + 1.0f - pw), dt);
}

static inline float soft_limit(float x)          /* linear to 0.75, then a tanh knee to 1.0 */
{
    float a = fm_fabsf(x);
    if (a <= 0.75f)
        return x;
    a = 0.75f + 0.25f * fm_tanhf((a - 0.75f) * 4.0f);
    return x < 0.0f ? -a : a;
}

static inline uint32_t xorshift(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}
static inline float noise(uint32_t *s) { return (float)(int32_t)xorshift(s) * (1.0f / 2147483648.0f); }

/* ------------------------------------------------------------------ setup --- */
void sub_init(sub_engine_t *e, sub_fxmem_t *mem, float sample_rate)
{
    uint8_t *b = (uint8_t *)e;
    uint32_t i;
    for (i = 0; i < sizeof *e; i++)
        b[i] = 0;
    e->sr = sample_rate;
    sub_patch_factory(0, &e->patch);
    for (i = 0; i < SUB_VOICES; i++) {
        e->v[i].note = -1;
        e->v[i].noise = 0x9E3779B9u * (i + 1u);
    }
    e->rng = 0x12345678u;
    e->retrigger = 1;
    e->vel_amount = 0.0f;
    e->last_pitch = 60.0f;
    sub_fx_init(&e->fx, mem, sample_rate);
}

Patch_t *sub_edit_patch(sub_engine_t *e) { return &e->patch; }

void sub_post_patch(sub_engine_t *e, const Patch_t *p)
{
    e->pending_set = 0;
    e->pending = *p;
    e->pending_set = 1;
}

void sub_post_note(sub_engine_t *e, int32_t note, int32_t vel)
{
    uint32_t w = e->q_w;
    if (w - e->q_r >= SUB_QLEN)
        return;                                     /* full: dropped (64 events within 0.73 ms) */
    e->q_note[w % SUB_QLEN] = (uint8_t)(note & 0x7F);
    e->q_vel[w % SUB_QLEN] = (uint8_t)(vel & 0x7F);
    e->q_w = w + 1u;
}

uint32_t sub_voices_active(const sub_engine_t *e)
{
    uint32_t i, n = 0;
    for (i = 0; i < SUB_VOICES; i++)
        n += e->v[i].astage != ENV_IDLE;
    return n;
}

/* ------------------------------------------------------------- allocation --- */
static void voice_start(sub_engine_t *e, sub_voice_t *v, int32_t note, int32_t vel, int glide_from_last)
{
    float glide = sub_glide_ms((float)e->patch.glide_time);
    v->note = (int8_t)note;
    v->gate = 1;
    v->age = e->clock;
    v->vel_gain = 1.0f - e->vel_amount + e->vel_amount * (float)vel * (1.0f / 127.0f);
    v->pitch_target = (float)note;
    if (v->astage == ENV_IDLE) {                    /* a fresh voice: phases from zero, filter empty */
        v->ph1 = v->ph2 = v->phs = 0.0f;
        v->s1a = v->s2a = v->s1b = v->s2b = 0.0f;
        v->again = 0.0f;
        v->aenv = v->fenv = 0.0f;
    }
    v->pitch = (glide_from_last && glide > 0.5f) ? e->last_pitch : (float)note;
    v->astage = v->fstage = ENV_ATTACK;             /* the attack rises from the level it is at: no click */
    e->last_pitch = (float)note;
}

static sub_voice_t *voice_pick(sub_engine_t *e, int32_t note)
{
    uint32_t i;
    sub_voice_t *best = 0;
    for (i = 0; i < SUB_VOICES; i++)                /* the same note again: its own voice */
        if (e->v[i].note == note && e->v[i].astage != ENV_IDLE)
            return &e->v[i];
    for (i = 0; i < SUB_VOICES; i++)
        if (e->v[i].astage == ENV_IDLE)
            return &e->v[i];
    for (i = 0; i < SUB_VOICES; i++)                /* the oldest released voice */
        if (!e->v[i].gate && (!best || e->v[i].age < best->age))
            best = &e->v[i];
    if (best)
        return best;
    for (i = 0; i < SUB_VOICES; i++)                /* else the oldest */
        if (!best || e->v[i].age < best->age)
            best = &e->v[i];
    return best;
}

static void stack_remove(sub_engine_t *e, int32_t note)
{
    uint32_t i, j = 0;
    for (i = 0; i < e->nstack; i++)
        if (e->stack[i] != note)
            e->stack[j++] = e->stack[i];
    e->nstack = j;
}

void sub_note_on(sub_engine_t *e, int32_t note, int32_t vel)
{
    if (vel <= 0) {
        sub_note_off(e, note);
        return;
    }
    if (e->patch.voice_mono) {
        sub_voice_t *v = &e->v[0];
        int legato = e->nstack > 0 && v->gate;
        uint32_t i;
        for (i = 1; i < SUB_VOICES; i++) {          /* poly voices left over from a poly patch: let go */
            sub_voice_t *o = &e->v[i];
            if (!o->gate)
                continue;
            o->gate = 0;
            if (o->astage != ENV_IDLE)
                o->astage = ENV_RELEASE;
            if (o->fstage != ENV_IDLE)
                o->fstage = ENV_RELEASE;
        }
        stack_remove(e, note);
        if (e->nstack < 16u)
            e->stack[e->nstack++] = (int8_t)note;
        if (legato) {                               /* overlapping: glide there, retrigger if asked */
            v->note = (int8_t)note;
            v->pitch_target = (float)note;
            if (sub_glide_ms((float)e->patch.glide_time) <= 0.5f)
                v->pitch = (float)note;
            if (e->retrigger)
                v->astage = v->fstage = ENV_ATTACK;
            e->last_pitch = (float)note;
        } else {
            voice_start(e, v, note, vel, 0);
        }
        return;
    }
    {   /* every voice held: this note takes one (from any source: the keys, MIDI in, a computer) */
        uint32_t i, held = 0;
        for (i = 0; i < SUB_VOICES; i++)
            held += e->v[i].gate ? 1u : 0u;
        if (held >= SUB_VOICES)
            e->taken++;
    }
    voice_start(e, voice_pick(e, note), note, vel, 1);
}

void sub_note_off(sub_engine_t *e, int32_t note)
{
    uint32_t i;
    if (e->patch.voice_mono) {
        sub_voice_t *v = &e->v[0];
        stack_remove(e, note);
        if (v->note != note || !v->gate)
            return;
        if (e->nstack) {                            /* back to the note still held */
            int32_t back = e->stack[e->nstack - 1u];
            v->note = (int8_t)back;
            v->pitch_target = (float)back;
            if (sub_glide_ms((float)e->patch.glide_time) <= 0.5f)
                v->pitch = (float)back;
            e->last_pitch = (float)back;
        } else {
            v->gate = 0;
            v->astage = v->astage ? ENV_RELEASE : ENV_IDLE;
            v->fstage = v->fstage ? ENV_RELEASE : ENV_IDLE;
        }
        return;
    }
    for (i = 0; i < SUB_VOICES; i++) {
        sub_voice_t *v = &e->v[i];
        if (v->note == note && v->gate) {
            v->gate = 0;
            if (v->astage != ENV_IDLE)
                v->astage = ENV_RELEASE;
            if (v->fstage != ENV_IDLE)
                v->fstage = ENV_RELEASE;
        }
    }
}

void sub_all_off(sub_engine_t *e)
{
    uint32_t i;
    for (i = 0; i < SUB_VOICES; i++) {
        e->v[i].gate = 0;
        if (e->v[i].astage != ENV_IDLE)
            e->v[i].astage = ENV_RELEASE;
        if (e->v[i].fstage != ENV_IDLE)
            e->v[i].fstage = ENV_RELEASE;
    }
    e->nstack = 0;
}

void sub_panic(sub_engine_t *e)
{
    uint32_t i;
    for (i = 0; i < SUB_VOICES; i++) {
        e->v[i].gate = 0;
        e->v[i].astage = e->v[i].fstage = ENV_IDLE;
        e->v[i].aenv = e->v[i].fenv = e->v[i].again = 0.0f;
        e->v[i].note = -1;
    }
    e->nstack = 0;
    e->q_r = e->q_w;
    e->fx.dly_stale = e->fx.rv_stale = 1;
}

/* -------------------------------------------------------------- envelopes --- */
typedef struct {
    float att_inc, dec_coef, sus, rel_coef;
} env_coef_t;

static void env_coefs(env_coef_t *c, float sr, uint32_t len, uint8_t a, uint8_t d, uint8_t s, uint8_t r)
{
    float steps = (float)len;
    /* attack: linear, A ms to the top; decay and release: exponential, 99 % of the way in D or R ms */
    c->att_inc = steps / (sub_env_ms((float)a) * 0.001f * sr);
    c->dec_coef = fm_expf(-steps * 4.6051702f / (sub_env_ms((float)d) * 0.001f * sr));
    c->rel_coef = fm_expf(-steps * 4.6051702f / (sub_env_ms((float)r) * 0.001f * sr));
    c->sus = (float)s * (1.0f / 127.0f);
}

static float env_step(float lv, uint8_t *st, const env_coef_t *c)
{
    switch (*st) {
    case ENV_ATTACK:
        lv += c->att_inc;
        if (lv >= 1.0f) {
            lv = 1.0f;
            *st = ENV_DECAY;
        }
        return lv;
    case ENV_DECAY:
        return c->sus + (lv - c->sus) * c->dec_coef;
    case ENV_RELEASE:
        lv *= c->rel_coef;
        if (lv < 0.0001f) {                        /* -80 dB: done */
            lv = 0.0f;
            *st = ENV_IDLE;
        }
        return lv;
    default:
        return 0.0f;
    }
}

/* --------------------------------------------------------------------- LFO --- */
static float lfo_step(sub_engine_t *e, uint32_t len)
{
    const Patch_t *p = &e->patch;
    float ph = e->lfo_ph + sub_lfo_hz((float)p->lfo_rate) * (float)len / e->sr;
    if (ph >= 1.0f) {
        ph -= (float)(int32_t)ph;
        e->lfo_sh = noise(&e->rng);
    }
    e->lfo_ph = ph;
    switch (p->lfo_wave) {
    case LFO_SINE: return fm_sin_turns(ph);
    case LFO_TRI: return w_tri(ph);
    case LFO_SQR: return ph < 0.5f ? 1.0f : -1.0f;
    default: return e->lfo_sh;
    }
}

/* ------------------------------------------------------------------ voice --- */
typedef struct {                                     /* shared by the voices for one step */
    env_coef_t amp, flt;
    float glide_coef;                                /* 1 = jump */
    float lfo_pitch, lfo_oct, lfo_shape;             /* semitones, octaves, -1..1 */
    float base_oct;                                  /* log2 of the cutoff's Hz */
    float env_oct, kt;                               /* octaves at full env; keytrack 0..1 */
    float res_k;
    float drive_g, drive_norm;
    float mix, sub_level, mod;
    float semi;                                      /* OSC2 offset, semitones (with detune, sync sweep) */
    float pw;
    uint32_t w1lo, w1hi;                              /* OSC1: the two waves blended, and the blend */
    float w1b;
} step_t;

static void step_setup(sub_engine_t *e, step_t *s, uint32_t len)
{
    const Patch_t *p = &e->patch;
    float lfo = lfo_step(e, len), depth = (float)p->lfo_depth * (1.0f / 127.0f), m;
    float glide = sub_glide_ms((float)p->glide_time);
    env_coefs(&s->amp, e->sr, len, p->amp_attack, p->amp_decay, p->amp_sustain, p->amp_release);
    env_coefs(&s->flt, e->sr, len, p->flt_attack, p->flt_decay, p->flt_sustain, p->flt_release);
    s->glide_coef = glide <= 0.5f ? 1.0f : 1.0f - fm_expf(-(float)len * 4.6051702f / (glide * 0.001f * e->sr));
    e->lfo_val = lfo;
    s->lfo_pitch = p->lfo_dest == LFO_DEST_PITCH ? lfo * depth * 2.0f : 0.0f;   /* +-2 semitones at 100 % */
    s->lfo_oct = p->lfo_dest == LFO_DEST_CUTOFF ? lfo * depth * 3.0f : 0.0f;    /* +-3 octaves */
    s->lfo_shape = p->lfo_dest == LFO_DEST_SHAPE ? lfo * depth : 0.0f;
    s->base_oct = fm_log2f(sub_cutoff_hz((float)p->filter_cutoff));
    s->env_oct = (float)p->filter_env_amt * (6.0f / 64.0f);                      /* +-6 octaves at 100 % */
    s->kt = (float)p->filter_keytrack * (1.0f / 127.0f);
    s->res_k = 2.0f - 1.97f * (float)(e->comfort && p->filter_res > 108u ? 108u : p->filter_res) * (1.0f / 127.0f);
    s->drive_g = 1.0f + 7.0f * (float)p->filter_drive * (1.0f / 127.0f);
    s->drive_norm = p->filter_drive ? 1.0f / fm_tanhf(s->drive_g) : 1.0f;
    s->mix = (float)p->osc_mix * (1.0f / 127.0f);
    s->mod = (float)p->osc_mod_depth * (1.0f / 127.0f);
    s->sub_level = p->osc_mode == OSC_MODE_SUB ? s->mod : 0.0f;
    s->semi = (float)p->osc2_semi + (float)p->osc2_detune * 0.01f;
    s->pw = 0.5f;
    if (p->osc_mode == OSC_MODE_SYNC)                 /* sync sweep: OSC2 up to 3 octaves above */
        s->semi += fm_clampf(s->mod + s->lfo_shape * 0.5f, 0.0f, 1.0f) * 36.0f;
    else if (p->osc_mode == OSC_MODE_XFM)
        s->mod = fm_clampf(s->mod + s->lfo_shape * 0.5f, 0.0f, 1.0f);
    else
        s->pw = 0.5f - 0.45f * s->lfo_shape;          /* Mix and Sub: Shape is the pulse width */
    /* the named waves sit exactly at 0, 42, 85 and 127 (the spec), blends between */
    m = (float)p->osc1_morph;
    if (m < 42.0f) {
        s->w1lo = 0u;
        s->w1b = m * (1.0f / 42.0f);
    } else if (m < 85.0f) {
        s->w1lo = 1u;
        s->w1b = (m - 42.0f) * (1.0f / 43.0f);
    } else {
        s->w1lo = 2u;
        s->w1b = (m - 85.0f) * (1.0f / 42.0f);
    }
    s->w1hi = s->w1lo + 1u;
}

static inline float osc1_wave(uint32_t w, float t, float dt, float pw)
{
    switch (w) {
    case 0: return w_sine(t);
    case 1: return w_tri(t);
    case 2: return w_saw(t, dt);
    default: return w_sqr(t, dt, pw);
    }
}

static inline float osc2_wave(uint32_t w, float t, float dt, uint32_t *ns)
{
    switch (w) {
    case OSC2_SINE: return w_sine(t);
    case OSC2_TRI: return w_tri(t);
    case OSC2_SAW: return w_saw(t, dt);
    case OSC2_SQR: return w_sqr(t, dt, 0.5f);
    default: return noise(ns);
    }
}

/* one voice for one step, added into acc */
static void voice_run(sub_engine_t *e, sub_voice_t *v, const step_t *s, float *acc, uint32_t len)
{
    const Patch_t *p = &e->patch;
    float g0 = v->again, g1, gi, fc, g, k, a1, a2, a3, b1, b2, b3, kb, cut_oct;
    float inc1, inc2, incs, ph1 = v->ph1, ph2 = v->ph2, phs = v->phs;
    float s1a = v->s1a, s2a = v->s2a, s1b = v->s1b, s2b = v->s2b;
    float mix = s->mix, mixa = 1.0f - mix, sub = s->sub_level, idx = s->mod, pw = s->pw;
    float w1b = s->w1b, w1a = 1.0f - s->w1b, dn = s->drive_norm, dg = s->drive_g;
    uint32_t i, mode = p->osc_mode, wave2 = p->osc2_wave, lo = s->w1lo, hi = s->w1hi, fmode = p->filter_mode;
    int two = fmode == FILTER_LPF && p->filter_slope, drive = p->filter_drive != 0;

    /* control: glide, envelopes, pitch, filter */
    v->pitch += (v->pitch_target - v->pitch) * s->glide_coef;
    v->aenv = env_step(v->aenv, &v->astage, &s->amp);
    v->fenv = env_step(v->fenv, &v->fstage, &s->flt);
    g1 = v->aenv * v->vel_gain * VOICE_GAIN;
    inc1 = 440.0f * fm_exp2f((v->pitch + s->lfo_pitch + e->tune - 69.0f) * (1.0f / 12.0f)) / e->sr;
    inc2 = inc1 * fm_exp2f(s->semi * (1.0f / 12.0f));
    incs = inc1 * (p->sub_octave ? 0.25f : 0.5f);
    if (inc1 > 0.45f)
        inc1 = 0.45f;
    if (inc2 > 0.45f)
        inc2 = 0.45f;
    cut_oct = s->base_oct + s->env_oct * v->fenv + s->kt * (v->pitch - 60.0f) * (1.0f / 12.0f) + s->lfo_oct;
    fc = fm_clampf(fm_exp2f(cut_oct), 20.0f, 0.45f * e->sr);
    g = fm_tanf(PI_F * fc / e->sr);
    k = two ? 1.4142136f : s->res_k;                  /* 24 dB: the first stage plain, the second resonant */
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    kb = s->res_k;
    b1 = 1.0f / (1.0f + g * (g + kb));
    b2 = g * b1;
    b3 = g * b2;
    gi = (g1 - g0) / (float)len;

    for (i = 0; i < len; i++) {
        float o1, o2, x, v1, v2, v3, y;
        /* OSC2 first: X-FM reads it */
        o2 = osc2_wave(wave2, ph2, inc2, &v->noise);
        if (mode == OSC_MODE_XFM) {
            float t = ph1 + idx * o2;                 /* phase modulation, up to one turn */
            t -= fm_floorf(t);
            o1 = w1a * osc1_wave(lo, t, inc1, pw) + w1b * osc1_wave(hi, t, inc1, pw);
        } else {
            o1 = w1a * osc1_wave(lo, ph1, inc1, pw);
            if (w1b > 0.0f)
                o1 += w1b * osc1_wave(hi, ph1, inc1, pw);
        }
        x = mixa * o1 + mix * o2;
        if (sub > 0.0f)
            x += sub * w_sqr(phs, incs, 0.5f);
        ph2 += inc2;
        if (ph2 >= 1.0f)
            ph2 -= 1.0f;
        phs += incs;
        if (phs >= 1.0f)
            phs -= 1.0f;
        ph1 += inc1;
        if (ph1 >= 1.0f) {
            ph1 -= 1.0f;
            if (mode == OSC_MODE_SYNC)                /* OSC1 restarts OSC2, at the sub-sample point */
                ph2 = ph1 * inc2 / inc1;
        }
        if (drive)
            x = fm_tanhf(x * dg) * dn;
        /* state-variable filter (trapezoidal, zero-delay feedback) */
        v3 = x - s2a;
        v1 = a1 * s1a + a2 * v3;
        v2 = s2a + a2 * s1a + a3 * v3;
        s1a = 2.0f * v1 - s1a;
        s2a = 2.0f * v2 - s2a;
        if (two) {
            float u3 = v2 - s2b, u1 = b1 * s1b + b2 * u3, u2 = s2b + b2 * s1b + b3 * u3;
            s1b = 2.0f * u1 - s1b;
            s2b = 2.0f * u2 - s2b;
            y = u2;
        } else if (fmode == FILTER_LPF) {
            y = v2;
        } else if (fmode == FILTER_BPF) {
            y = v1 * k;                               /* constant peak gain */
        } else {
            y = x - k * v1 - v2;
        }
        g0 += gi;
        acc[i] += y * g0;
    }
    v->ph1 = ph1;
    v->ph2 = ph2;
    v->phs = phs;
    v->s1a = fm_flush(s1a);
    v->s2a = fm_flush(s2a);
    v->s1b = fm_flush(s1b);
    v->s2b = fm_flush(s2b);
    v->again = g1;
    if (v->astage == ENV_IDLE) {                      /* finished: free, gain at zero */
        v->again = 0.0f;
        v->note = -1;
        v->gate = 0;
    }
}

/* ----------------------------------------------------------------- render --- */
static void take_queue(sub_engine_t *e)
{
    if (e->pending_set) {
        e->patch = e->pending;
        e->pending_set = 0;
        if (e->patch.voice_mono)
            e->nstack = 0;
    }
    while (e->q_r != e->q_w) {
        uint32_t r = e->q_r % SUB_QLEN;
        sub_note_on(e, e->q_note[r], e->q_vel[r]);    /* vel 0: off */
        e->q_r++;
    }
    if (e->shed) {                                    /* overload: the oldest sounding voice let go fast */
        sub_voice_t *old = 0;
        uint32_t i;
        e->shed = 0;
        for (i = 0; i < SUB_VOICES; i++)
            if (e->v[i].astage != ENV_IDLE && (!old || e->v[i].age < old->age))
                old = &e->v[i];
        if (old) {
            old->gate = 0;
            old->astage = old->fstage = ENV_IDLE;     /* its gain ramps to zero over this step */
            old->aenv = 0.0f;
        }
    }
}

void sub_render(sub_engine_t *e, float *l, float *r, uint32_t n)
{
    float acc[SUB_STEP];
    uint32_t done = 0;
    while (done < n) {
        uint32_t len = n - done < SUB_STEP ? n - done : SUB_STEP, i, active = 0;
        step_t s;
        take_queue(e);
        step_setup(e, &s, len);
        for (i = 0; i < len; i++)
            acc[i] = 0.0f;
        for (i = 0; i < SUB_VOICES; i++)
            if (e->v[i].astage != ENV_IDLE || e->v[i].again > 0.0f) {
                voice_run(e, &e->v[i], &s, acc, len);
                active++;
            }
        for (i = 0; i < len; i++) {                   /* the visualizers' tap */
            e->tap[e->tap_w] = acc[i];
            e->tap_w = (e->tap_w + 1u) % SUB_TAP_LEN;
        }
        sub_fx_process(&e->fx, &e->patch, e->sr, acc, l + done, r + done, len);
        {   /* the patch's level trim, then a soft knee above -2.5 dBFS: the output never passes full scale */
            float gain = fm_db2lin(((float)e->patch.master_gain - 100.0f) * 0.5f), pk = e->peak * 0.995f;
            if (e->comfort) {                         /* ear comfort: 6 dB/oct above ~6 kHz, 3 dB down */
                const float c = 0.575f;
                gain *= 0.708f;
                for (i = 0; i < len; i++) {
                    e->cf_l += c * (l[done + i] - e->cf_l);
                    e->cf_r += c * (r[done + i] - e->cf_r);
                    l[done + i] = e->cf_l;
                    r[done + i] = e->cf_r;
                }
            }
            for (i = 0; i < len; i++) {
                float a = soft_limit(l[done + i] * gain), b = soft_limit(r[done + i] * gain);
                l[done + i] = a;
                r[done + i] = b;
                pk = fm_maxf(pk, fm_maxf(fm_fabsf(a), fm_fabsf(b)));
            }
            e->peak = pk;
        }
        (void)active;
        e->clock++;
        done += len;
    }
}
