/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: the subtractive engine (master design section 4). Portable C99, float, no allocation.
 * Threading: sub_render runs in the audio interrupt. The main loop talks to it only through
 * sub_post_* (a lock-free queue read at the start of every control step) and by writing single
 * bytes of sub_edit_patch(), which the engine reads once per control step. */
#pragma once
#include <stdint.h>
#include "sub_patch.h"

#define SUB_VOICES 6u
#define SUB_STEP 32u                    /* frames per control step: 0.73 ms */
#define SUB_DLY_LEN 15456u              /* > 350 ms at 44,117.6 Hz, per line */
#define SUB_RV_POOL 12160u              /* reverb combs and all-passes, both sides */
#define SUB_CH_LEN 1024u                /* chorus line: 23 ms */
#define SUB_QLEN 64u                    /* note events queued from the main loop */
#define SUB_TAP_LEN 512u                /* the visualizers' tap: the last frames, mono, pre-FX */

/* the big buffers: the app places them (fm1-base's pool, PLAT_POOL) */
typedef struct {
    int16_t dly_l[SUB_DLY_LEN], dly_r[SUB_DLY_LEN];
    int16_t rv[SUB_RV_POOL];
    float ch[SUB_CH_LEN];
} sub_fxmem_t;

typedef struct {
    int8_t note;                        /* MIDI note, -1 = free */
    uint8_t gate;                       /* key (or hold) down */
    uint8_t astage, fstage;             /* ENV_* */
    uint32_t age;                       /* when it started: the oldest is stolen */
    float vel_gain;
    float pitch, pitch_target;          /* MIDI note numbers, fractional while gliding */
    float ph1, ph2, phs;                /* oscillator phases, turns */
    float aenv, fenv;                   /* envelope levels 0..1 */
    float again;                        /* the VCA gain at the end of the last step */
    float s1a, s2a, s1b, s2b;           /* filter states, two stages */
    uint32_t noise;
} sub_voice_t;

typedef struct {
    int16_t *dl, *dr, *rv;
    float *ch;
    uint32_t dly_w, ch_w;
    float dly_t;                        /* delay time now, samples (glides to the patch's) */
    float dly_damp_l, dly_damp_r;
    uint8_t dly_stale, rv_stale;        /* lines hold old sound: cleared before they are heard again */
    uint32_t rv_len[12], rv_pos[12], rv_base[12];
    float rv_filt[8];
    float ch_ph;
} sub_fx_t;

typedef struct {
    float sr;
    Patch_t patch;                      /* what plays: edited live by the main loop (single bytes) */
    Patch_t pending;                    /* a whole new patch, copied in at the next control step */
    volatile uint8_t pending_set;
    sub_voice_t v[SUB_VOICES];
    uint32_t clock;                     /* control steps since start */
    /* note queue from the main loop: one producer, one consumer */
    uint8_t q_note[SUB_QLEN], q_vel[SUB_QLEN];
    volatile uint32_t q_w, q_r;
    /* mono note stack (last-note priority) */
    int8_t stack[16];
    uint32_t nstack;
    float last_pitch;                   /* poly glide starts from the last note played */
    /* LFO, shared by the voices */
    float lfo_ph, lfo_sh, lfo_val;
    uint32_t rng;
    /* global settings (not in the patch) */
    uint8_t retrigger;                  /* mono: 1 = each new note restarts the attack */
    volatile uint32_t taken;            /* notes that took a voice still held (all six playing): the lessons' SIX VOICES */
    float vel_amount;                   /* 0 = velocity ignored .. 1 = full */
    float tune;                         /* Master Tune, semitones (GLO: -0.5 .. +0.5) */
    uint8_t comfort;                    /* GLO ear comfort: a softer top (6 dB/oct above ~6 kHz), resonance kept
                                         * below a whistle (85 %), 3 dB down */
    float cf_l, cf_r;                   /* (its low-pass) */
    volatile uint8_t shed;              /* overload: release the oldest voice at the next step */
    sub_fx_t fx;
    /* visualizers */
    float tap[SUB_TAP_LEN];
    uint32_t tap_w;
    float peak;                         /* output peak, decays */
} sub_engine_t;

enum { ENV_IDLE, ENV_ATTACK, ENV_DECAY, ENV_RELEASE };

void sub_init(sub_engine_t *e, sub_fxmem_t *mem, float sample_rate);
Patch_t *sub_edit_patch(sub_engine_t *e);          /* the patch playing, for live edits (main loop) */
void sub_post_patch(sub_engine_t *e, const Patch_t *p);   /* a new patch (main loop) */
void sub_post_note(sub_engine_t *e, int32_t note, int32_t vel);   /* vel 0 = note off (main loop) */
void sub_note_on(sub_engine_t *e, int32_t note, int32_t vel);     /* audio interrupt only (MIDI in) */
void sub_note_off(sub_engine_t *e, int32_t note);                 /* audio interrupt only */
void sub_all_off(sub_engine_t *e);                 /* release everything: audio interrupt only */
void sub_panic(sub_engine_t *e);                   /* silence now: any context, then audio stops */
void sub_render(sub_engine_t *e, float *l, float *r, uint32_t n);   /* n: any count, steps of 32 inside */
uint32_t sub_voices_active(const sub_engine_t *e);
