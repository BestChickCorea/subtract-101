/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: the patch format (docs/design/factory-soundbank-patch-spec.md, v2.1).
 * Portable C99: no platform headers, no double, no allocation. */
#pragma once
#include <stdint.h>

#define PATCH_MAGIC      0x464D3153u   /* "FM1S" (spec value) */
#define PATCH_FORMAT_VER 2u
#define PATCH_NAME_LEN   12u
#define SUB_NFACTORY     64u

enum { OSC_MODE_MIX, OSC_MODE_SYNC, OSC_MODE_XFM, OSC_MODE_SUB, OSC_NMODES };
enum { OSC2_SINE, OSC2_TRI, OSC2_SAW, OSC2_SQR, OSC2_NOISE, OSC2_NWAVES };
enum { FILTER_LPF, FILTER_BPF, FILTER_HPF, FILTER_NMODES };
enum { LFO_DEST_PITCH, LFO_DEST_CUTOFF, LFO_DEST_SHAPE, LFO_NDESTS };
enum { LFO_SINE, LFO_TRI, LFO_SQR, LFO_SH, LFO_NWAVES };
enum { CHORUS_OFF, CHORUS_I, CHORUS_II, CHORUS_NMODES };
enum { CAT_UTIL, CAT_BASS, CAT_LEAD, CAT_PAD, CAT_KEYS, CAT_ARP, CAT_FX, CAT_N };

typedef struct __attribute__((packed)) {
    /* header, 18 bytes */
    uint32_t magic;
    uint8_t version;
    uint8_t category;
    char name[PATCH_NAME_LEN];         /* null-padded ASCII, at most 11 characters */
    /* oscillators, 8 bytes */
    uint8_t osc1_morph;                /* 0 sine, 42 tri, 85 saw, 127 square */
    uint8_t osc_mix;                   /* 0 OSC1 only, 64 = 50/50, 127 OSC2 only */
    uint8_t osc2_wave;                 /* OSC2_* */
    int8_t osc2_semi;                  /* -24..+24 */
    int8_t osc2_detune;                /* -50..+50 cents */
    uint8_t osc_mode;                  /* OSC_MODE_* */
    uint8_t osc_mod_depth;             /* sync sweep / X-FM index / sub level */
    uint8_t sub_octave;                /* 0 = -1 oct, 1 = -2 oct */
    /* filter, 6 bytes */
    uint8_t filter_mode;               /* FILTER_* */
    uint8_t filter_cutoff;             /* 20 * 1000^(v/127) Hz */
    uint8_t filter_res;
    int8_t filter_env_amt;             /* -64..+63 */
    uint8_t filter_keytrack;
    uint8_t filter_drive;
    /* envelopes, 8 bytes */
    uint8_t amp_attack, amp_decay, amp_sustain, amp_release;
    uint8_t flt_attack, flt_decay, flt_sustain, flt_release;
    /* LFO, 4 bytes */
    uint8_t lfo_wave, lfo_dest, lfo_rate, lfo_depth;
    /* voice and space FX, 8 bytes */
    uint8_t voice_mono;
    uint8_t glide_time;
    uint8_t delay_time;
    uint8_t delay_mix_fb;
    uint8_t reverb_size;
    uint8_t reverb_mix;
    uint8_t chorus_mode;
    uint8_t master_gain;               /* level trim: (v - 100) / 2 dB, 100 = 0 dB (-50 .. +13.5 dB) */
    /* extension and integrity, 12 bytes */
    uint8_t filter_slope;              /* 0 = 12 dB, 1 = 24 dB (LPF only) */
    uint8_t reserved[9];
    uint16_t crc16;                    /* CRC-16/CCITT-FALSE over bytes 0..61 */
} Patch_t;

typedef char sub_patch_size_check[(sizeof(Patch_t) == 64u) ? 1 : -1];

/* integrity */
uint16_t sub_crc16(const uint8_t *p, uint32_t n);
void sub_patch_seal(Patch_t *p);                 /* magic, version, CRC */
int sub_patch_valid(const Patch_t *p);           /* 1: magic, version, CRC and every field in range */
void sub_patch_factory(uint32_t i, Patch_t *out); /* factory patch i (0 = F01), sealed */
const char *sub_category_name(uint32_t c);

/* scaling curves (spec section 3) */
float sub_cutoff_hz(float v);                    /* 20 Hz .. 20 kHz, log */
float sub_env_ms(float v);                       /* 1 ms .. 6 s, cubic */
float sub_lfo_hz(float v);                       /* 0.1 .. 20 Hz, log */
float sub_delay_ms(float v);                     /* 40 .. 350 ms */
float sub_glide_ms(float v);                     /* 0 .. 500 ms, cubic */

/* parameters by id: one table for the UI, lessons, the companion and tests */
enum {
    P_OSC1_WAVE, P_MIX, P_OSC2_WAVE, P_SEMI, P_DETUNE, P_MODE, P_MOD_DEPTH, P_SUB_OCT,
    P_FMODE, P_CUTOFF, P_RES, P_ENV_AMT, P_KEYTRACK, P_DRIVE, P_SLOPE,
    P_AMP_A, P_AMP_D, P_AMP_S, P_AMP_R, P_FLT_A, P_FLT_D, P_FLT_S, P_FLT_R,
    P_LFO_WAVE, P_LFO_DEST, P_LFO_RATE, P_LFO_DEPTH,
    P_MONO, P_GLIDE, P_DLY_TIME, P_DLY_MIX, P_REV_SIZE, P_REV_MIX, P_CHORUS, P_GAIN,
    P_FTYPE,                                     /* virtual: LPF 24, LPF 12, BPF, HPF (mode + slope) */
    P_N
};
enum { U_RAW, U_WAVE1, U_MIXPCT, U_WAVE2, U_SEMI, U_CENTS, U_MODE, U_PCT, U_SUBOCT, U_FMODE, U_HZ, U_BIPCT,
       U_SLOPE, U_TIME, U_LFOWAVE, U_LFODEST, U_LFOHZ, U_VOICE, U_GLIDE, U_DLYMS, U_WET60, U_CHORUS, U_FTYPE,
       U_DB };

typedef struct {
    const char *name;                  /* short, upper case: the screen's label */
    int16_t min, max, detent;          /* detent: a value with a tick (earcons), or -128 none */
    uint8_t unit;                      /* U_* */
} sub_param_t;

const sub_param_t *sub_param(uint32_t id);
int32_t sub_param_get(const Patch_t *p, uint32_t id);
void sub_param_set(Patch_t *p, uint32_t id, int32_t v);   /* clamped to min..max */
void sub_param_text(uint32_t id, int32_t v, char *out, uint32_t cap);   /* "650 Hz", "+18 c", "SAW" ... */
