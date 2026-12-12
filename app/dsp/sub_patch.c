/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: patch format, factory bank, scaling curves and the parameter table.
 * Values are docs/design/factory-soundbank-patch-spec.md v2.1, tables 4A-4C. */
#include "sub_patch.h"
#include "fastmath.h"

/* ------------------------------------------------------------ integrity --- */
uint16_t sub_crc16(const uint8_t *p, uint32_t n)        /* CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF */
{
    uint16_t c = 0xFFFFu;
    uint32_t i, b;
    for (i = 0; i < n; i++) {
        c ^= (uint16_t)((uint16_t)p[i] << 8);
        for (b = 0; b < 8u; b++)
            c = (uint16_t)((c & 0x8000u) ? (uint16_t)(c << 1) ^ 0x1021u : (uint16_t)(c << 1));
    }
    return c;
}

void sub_patch_seal(Patch_t *p)
{
    p->magic = PATCH_MAGIC;
    p->version = PATCH_FORMAT_VER;
    p->name[PATCH_NAME_LEN - 1u] = 0;
    p->crc16 = sub_crc16((const uint8_t *)p, 62u);
}

/* ------------------------------------------------------------- factory --- */
/* one row per patch, in table order:
 * name, cat | morph mix wave2 semi det mode mod subOct | fmode cut res env kt drive slope24
 * | amp A D S R | flt A D S R | lfoWave dest rate depth | mono glide | dTime dMix rSize rMix chorus */
typedef struct {
    const char *name;
    uint8_t cat;
    uint8_t morph, mix, wave2; int8_t semi, det; uint8_t mode, mod, sub_oct;
    uint8_t fmode, cut, res; int8_t env; uint8_t kt, drive, slope24;
    uint8_t aa, ad, as, ar, fa, fd, fs, fr;
    uint8_t lw, ld, lr, ldp;
    uint8_t mono, glide;
    uint8_t dt, dm, rs, rm, ch;
} factory_row_t;

static const factory_row_t FACTORY[SUB_NFACTORY] = {
    {"INIT SAW", CAT_UTIL, 85, 0, OSC2_SAW, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 127, 0, 0, 64, 0, 1, 2, 17, 127, 13, 2, 17, 127, 13,
     LFO_SINE, LFO_DEST_PITCH, 94, 0, 0, 0, 64, 0, 40, 0, CHORUS_OFF},
    {"SUB BASS 80", CAT_BASS, 42, 20, OSC2_SAW, -12, 0, OSC_MODE_SUB, 105, 0,
     FILTER_LPF, 54, 32, 35, 32, 10, 1, 2, 45, 40, 21, 2, 38, 10, 17,
     LFO_SINE, LFO_DEST_PITCH, 85, 0, 1, 57, 40, 0, 28, 20, CHORUS_OFF},
    {"ACID 303", CAT_BASS, 127, 0, OSC2_SAW, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 48, 96, 54, 32, 40, 1, 1, 40, 0, 16, 1, 33, 0, 13,
     LFO_TRI, LFO_DEST_CUTOFF, 80, 12, 1, 63, 48, 32, 25, 15, CHORUS_OFF},
    {"MOOG PLUCK", CAT_BASS, 85, 64, OSC2_SAW, 0, 12, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 56, 45, 42, 48, 0, 1, 2, 42, 0, 24, 2, 37, 0, 22,
     LFO_SINE, LFO_DEST_PITCH, 91, 0, 0, 0, 78, 54, 45, 30, CHORUS_OFF},
    {"SYNC LEAD", CAT_LEAD, 85, 80, OSC2_SAW, 7, 5, OSC_MODE_SYNC, 90, 0,
     FILTER_LPF, 88, 50, 38, 96, 30, 1, 7, 26, 115, 28, 16, 48, 40, 31,
     LFO_SINE, LFO_DEST_PITCH, 97, 16, 1, 70, 86, 64, 55, 40, CHORUS_OFF},
    {"FIFTH STACK", CAT_LEAD, 85, 64, OSC2_SAW, 7, 8, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 86, 25, 20, 96, 0, 0, 9, 31, 110, 31, 10, 39, 70, 31,
     LFO_SINE, LFO_DEST_PITCH, 96, 12, 0, 0, 74, 48, 60, 45, CHORUS_I},
    {"SILK SINE", CAT_LEAD, 0, 45, OSC2_TRI, 0, 4, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 95, 10, 10, 96, 0, 0, 22, 35, 115, 39, 26, 44, 80, 39,
     LFO_SINE, LFO_DEST_PITCH, 95, 18, 1, 79, 82, 42, 72, 68, CHORUS_OFF},
    {"PWM SOLINA", CAT_PAD, 120, 64, OSC2_SQR, 0, 14, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 78, 20, 15, 64, 0, 0, 59, 52, 115, 68, 66, 57, 90, 66,
     LFO_TRI, LFO_DEST_SHAPE, 66, 45, 0, 0, 64, 25, 88, 88, CHORUS_II},
    {"WARM PAD", CAT_PAD, 85, 64, OSC2_SAW, 0, 18, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 73, 28, 22, 64, 0, 0, 63, 57, 118, 72, 70, 61, 85, 70,
     LFO_SINE, LFO_DEST_CUTOFF, 55, 24, 0, 0, 92, 38, 94, 96, CHORUS_I},
    {"GLASS CHOIR", CAT_PAD, 0, 55, OSC2_SINE, 12, 6, OSC_MODE_XFM, 48, 0,
     FILTER_BPF, 76, 58, 18, 64, 0, 0, 66, 52, 120, 74, 72, 66, 95, 74,
     LFO_SINE, LFO_DEST_SHAPE, 61, 20, 0, 0, 98, 46, 105, 108, CHORUS_II},
    {"BRASS SWELL", CAT_KEYS, 85, 64, OSC2_SAW, 0, 10, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 58, 35, 46, 80, 20, 1, 31, 39, 112, 33, 38, 45, 75, 33,
     LFO_SINE, LFO_DEST_PITCH, 93, 10, 0, 0, 52, 20, 48, 48, CHORUS_OFF},
    {"FM EP BELL", CAT_KEYS, 0, 50, OSC2_SINE, 12, 3, OSC_MODE_XFM, 72, 0,
     FILTER_LPF, 92, 15, 28, 80, 0, 0, 1, 59, 25, 45, 1, 37, 0, 35,
     LFO_TRI, LFO_DEST_PITCH, 90, 8, 0, 0, 76, 52, 64, 58, CHORUS_I},
    {"POLY CLAV", CAT_KEYS, 118, 58, OSC2_SAW, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_HPF, 44, 40, 36, 80, 25, 0, 1, 38, 15, 17, 1, 31, 0, 16,
     LFO_TRI, LFO_DEST_SHAPE, 83, 15, 0, 0, 28, 36, 30, 28, CHORUS_OFF},
    {"S&H STEPPER", CAT_ARP, 127, 35, OSC2_SAW, -12, 0, OSC_MODE_SUB, 85, 0,
     FILTER_LPF, 66, 78, 24, 48, 0, 1, 3, 33, 95, 23, 3, 30, 30, 21,
     LFO_SH, LFO_DEST_CUTOFF, 103, 68, 0, 0, 84, 76, 50, 42, CHORUS_OFF},
    {"ARP SPARKLE", CAT_ARP, 42, 60, OSC2_SINE, 12, 5, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 82, 30, 38, 80, 0, 0, 1, 37, 0, 28, 1, 31, 0, 26,
     LFO_SINE, LFO_DEST_CUTOFF, 76, 18, 0, 0, 72, 72, 68, 62, CHORUS_OFF},
    {"WIND & SURF", CAT_FX, 0, 127, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_BPF, 62, 88, 0, 0, 0, 0, 74, 70, 120, 83, 74, 70, 120, 83,
     LFO_TRI, LFO_DEST_CUTOFF, 30, 75, 0, 0, 110, 58, 118, 118, CHORUS_II},
    /* F17-F64 (Patch Spec v2.4): eight basses, eight leads, eight pads, eight keys, six plucks and arps, ten
     * effects and noise drums */
    {"REESE BASS", CAT_BASS, 85, 64, OSC2_SAW, 0, 25, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 62, 20, 10, 32, 30, 1, 1, 40, 110, 20, 2, 40, 90, 20,
     LFO_SINE, LFO_DEST_CUTOFF, 40, 10, 1, 40, 40, 0, 30, 10, CHORUS_OFF},
    {"FM BASS", CAT_BASS, 0, 0, OSC2_SINE, 0, 0, OSC_MODE_XFM, 60, 0,
     FILTER_LPF, 80, 0, 20, 48, 0, 0, 1, 45, 60, 18, 1, 38, 0, 18,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 1, 30, 40, 0, 30, 0, CHORUS_OFF},
    {"PICK BASS", CAT_BASS, 85, 30, OSC2_SQR, -12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 50, 35, 40, 48, 10, 1, 1, 42, 30, 20, 1, 32, 0, 18,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 30, 0, CHORUS_OFF},
    {"DEEP SUB", CAT_BASS, 0, 0, OSC2_SAW, 0, 0, OSC_MODE_SUB, 90, 0,
     FILTER_LPF, 40, 0, 0, 32, 0, 1, 4, 40, 120, 22, 2, 40, 100, 20,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 1, 20, 40, 0, 30, 0, CHORUS_OFF},
    {"GROWL BASS", CAT_BASS, 127, 64, OSC2_SAW, -12, 6, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 52, 70, 20, 32, 80, 1, 1, 40, 115, 18, 1, 40, 80, 18,
     LFO_SINE, LFO_DEST_CUTOFF, 80, 40, 1, 30, 40, 0, 30, 0, CHORUS_OFF},
    {"ROUND BASS", CAT_BASS, 42, 0, OSC2_SAW, 0, 0, OSC_MODE_SUB, 70, 0,
     FILTER_LPF, 60, 15, 25, 40, 0, 1, 1, 48, 70, 24, 1, 40, 20, 20,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 30, 0, CHORUS_OFF},
    {"ACID SQUARE", CAT_BASS, 127, 0, OSC2_SAW, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 44, 105, 58, 32, 50, 1, 1, 40, 100, 12, 1, 30, 0, 12,
     LFO_TRI, LFO_DEST_CUTOFF, 80, 0, 1, 60, 60, 30, 30, 0, CHORUS_OFF},
    {"DUB BASS", CAT_BASS, 0, 40, OSC2_TRI, -12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 46, 30, 15, 32, 20, 1, 6, 50, 100, 40, 4, 50, 80, 40,
     LFO_TRI, LFO_DEST_CUTOFF, 50, 20, 1, 20, 90, 40, 50, 30, CHORUS_OFF},
    {"SQUARE LEAD", CAT_LEAD, 127, 30, OSC2_SQR, 12, 4, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 86, 25, 20, 80, 0, 0, 2, 30, 110, 28, 2, 35, 80, 28,
     LFO_SINE, LFO_DEST_PITCH, 95, 14, 1, 70, 70, 40, 50, 30, CHORUS_OFF},
    {"CHIP LEAD", CAT_LEAD, 127, 0, OSC2_SQR, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 127, 0, 0, 64, 0, 0, 1, 20, 127, 8, 1, 20, 127, 8,
     LFO_SINE, LFO_DEST_PITCH, 110, 18, 1, 0, 40, 0, 30, 0, CHORUS_OFF},
    {"SAW LEAD", CAT_LEAD, 85, 64, OSC2_SAW, 0, 12, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 92, 35, 25, 80, 30, 1, 2, 30, 110, 30, 2, 40, 70, 30,
     LFO_SINE, LFO_DEST_PITCH, 96, 12, 1, 45, 72, 45, 50, 40, CHORUS_I},
    {"WHISTLE", CAT_LEAD, 0, 0, OSC2_SINE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 110, 0, 0, 64, 0, 0, 18, 30, 120, 34, 2, 30, 120, 30,
     LFO_SINE, LFO_DEST_PITCH, 98, 20, 1, 80, 40, 0, 80, 60, CHORUS_OFF},
    {"HOLLOW LEAD", CAT_LEAD, 42, 40, OSC2_SQR, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 92, 25, 0, 96, 0, 0, 6, 30, 110, 32, 6, 30, 110, 32,
     LFO_TRI, LFO_DEST_PITCH, 94, 12, 1, 55, 50, 40, 60, 45, CHORUS_OFF},
    {"SCREAMER", CAT_LEAD, 85, 90, OSC2_SAW, 12, 0, OSC_MODE_SYNC, 100, 0,
     FILTER_LPF, 95, 60, 30, 80, 90, 1, 2, 30, 115, 25, 2, 40, 80, 25,
     LFO_SINE, LFO_DEST_SHAPE, 70, 40, 1, 50, 72, 50, 40, 25, CHORUS_OFF},
    {"BRASS LEAD", CAT_LEAD, 85, 64, OSC2_SAW, 0, 6, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 60, 20, 45, 80, 10, 1, 18, 35, 115, 30, 30, 40, 70, 30,
     LFO_SINE, LFO_DEST_PITCH, 93, 8, 1, 30, 40, 0, 50, 30, CHORUS_OFF},
    {"FLUTE", CAT_LEAD, 42, 18, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 88, 10, 10, 96, 0, 0, 22, 30, 110, 30, 22, 30, 90, 30,
     LFO_SINE, LFO_DEST_PITCH, 92, 10, 1, 25, 40, 0, 70, 50, CHORUS_OFF},
    {"STRING MACH", CAT_PAD, 85, 64, OSC2_SAW, 0, 14, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 82, 5, 0, 64, 0, 0, 50, 50, 115, 66, 50, 50, 115, 66,
     LFO_TRI, LFO_DEST_SHAPE, 60, 20, 0, 0, 40, 0, 90, 80, CHORUS_II},
    {"SWEEP PAD", CAT_PAD, 85, 64, OSC2_SQR, 0, 10, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 40, 60, 50, 48, 0, 1, 60, 60, 118, 80, 88, 88, 70, 80,
     LFO_SINE, LFO_DEST_CUTOFF, 40, 20, 0, 0, 40, 0, 100, 90, CHORUS_I},
    {"DARK DRONE", CAT_PAD, 85, 64, OSC2_SAW, -12, 8, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 44, 50, 0, 32, 20, 1, 60, 60, 127, 100, 60, 60, 127, 100,
     LFO_SINE, LFO_DEST_CUTOFF, 25, 40, 0, 0, 110, 60, 120, 110, CHORUS_II},
    {"VOX PAD", CAT_PAD, 85, 64, OSC2_SAW, 0, 10, OSC_MODE_MIX, 0, 0,
     FILTER_BPF, 70, 70, 0, 64, 0, 0, 50, 60, 118, 70, 50, 60, 118, 70,
     LFO_TRI, LFO_DEST_CUTOFF, 45, 25, 0, 0, 40, 0, 90, 80, CHORUS_II},
    {"AIR PAD", CAT_PAD, 0, 40, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_HPF, 90, 30, 0, 64, 0, 0, 58, 60, 118, 90, 58, 60, 118, 90,
     LFO_SINE, LFO_DEST_CUTOFF, 30, 30, 0, 0, 40, 0, 120, 120, CHORUS_II},
    {"SHIMMER PAD", CAT_PAD, 42, 50, OSC2_SINE, 12, 0, OSC_MODE_XFM, 30, 0,
     FILTER_LPF, 95, 0, 0, 64, 0, 0, 60, 60, 118, 90, 60, 60, 118, 90,
     LFO_SINE, LFO_DEST_SHAPE, 60, 30, 0, 0, 100, 70, 115, 110, CHORUS_II},
    {"GLASS PAD", CAT_PAD, 0, 50, OSC2_SINE, 12, 0, OSC_MODE_XFM, 40, 0,
     FILTER_BPF, 90, 40, 0, 64, 0, 0, 55, 60, 118, 80, 55, 60, 118, 80,
     LFO_SINE, LFO_DEST_SHAPE, 50, 20, 0, 0, 40, 0, 110, 100, CHORUS_II},
    {"CHOIR AAH", CAT_PAD, 85, 64, OSC2_SQR, 0, 8, OSC_MODE_MIX, 0, 0,
     FILTER_BPF, 66, 55, 0, 64, 0, 0, 50, 50, 118, 70, 50, 50, 118, 70,
     LFO_SINE, LFO_DEST_PITCH, 90, 6, 0, 0, 40, 0, 100, 90, CHORUS_II},
    {"ORGAN", CAT_KEYS, 0, 50, OSC2_SINE, 12, 0, OSC_MODE_SUB, 60, 0,
     FILTER_LPF, 110, 0, 0, 64, 0, 0, 1, 20, 127, 9, 1, 20, 127, 9,
     LFO_SINE, LFO_DEST_PITCH, 100, 6, 0, 0, 40, 0, 50, 30, CHORUS_II},
    {"PERC ORGAN", CAT_KEYS, 0, 50, OSC2_SINE, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 70, 10, 40, 80, 0, 0, 1, 30, 110, 10, 1, 35, 0, 10,
     LFO_SINE, LFO_DEST_PITCH, 100, 0, 0, 0, 40, 0, 50, 30, CHORUS_I},
    {"MARIMBA", CAT_KEYS, 0, 40, OSC2_TRI, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 90, 0, 20, 80, 0, 0, 1, 44, 0, 40, 1, 30, 0, 30,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 50, 30, CHORUS_OFF},
    {"HARP PLUCK", CAT_KEYS, 42, 30, OSC2_SAW, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 70, 20, 40, 90, 0, 0, 1, 60, 0, 60, 1, 45, 0, 45,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 60, 30, 80, 60, CHORUS_OFF},
    {"KALIMBA", CAT_KEYS, 0, 50, OSC2_SINE, 12, 0, OSC_MODE_XFM, 35, 0,
     FILTER_LPF, 95, 0, 10, 80, 0, 0, 1, 48, 0, 48, 1, 40, 0, 40,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 60, 40, CHORUS_OFF},
    {"TOY PIANO", CAT_KEYS, 42, 50, OSC2_SINE, 12, 0, OSC_MODE_XFM, 55, 0,
     FILTER_LPF, 100, 0, 0, 80, 0, 0, 1, 42, 0, 40, 1, 40, 0, 40,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 40, 30, CHORUS_OFF},
    {"VIBES", CAT_KEYS, 0, 30, OSC2_SINE, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 100, 0, 0, 80, 0, 0, 1, 70, 0, 70, 1, 60, 0, 60,
     LFO_SINE, LFO_DEST_PITCH, 85, 4, 0, 0, 40, 0, 80, 60, CHORUS_I},
    {"BELL TONES", CAT_KEYS, 0, 50, OSC2_SINE, 12, 7, OSC_MODE_XFM, 90, 0,
     FILTER_LPF, 110, 0, 0, 80, 0, 0, 1, 80, 0, 80, 1, 70, 0, 70,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 100, 80, CHORUS_OFF},
    {"PLUCK SEQ", CAT_ARP, 85, 0, OSC2_SAW, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 48, 60, 50, 64, 0, 1, 1, 40, 0, 30, 1, 36, 0, 30,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 72, 60, 50, 30, CHORUS_OFF},
    {"BLIP", CAT_ARP, 127, 50, OSC2_SQR, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 90, 0, 0, 64, 0, 0, 1, 22, 0, 20, 1, 22, 0, 20,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 50, 60, 40, 30, CHORUS_OFF},
    {"FIFTH STAB", CAT_ARP, 85, 64, OSC2_SAW, 7, 6, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 70, 30, 40, 64, 0, 1, 1, 36, 30, 30, 1, 34, 0, 30,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 70, 50, CHORUS_OFF},
    {"PIZZ", CAT_ARP, 85, 40, OSC2_TRI, 12, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 66, 10, 35, 90, 0, 0, 1, 34, 0, 34, 1, 30, 0, 30,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 70, 60, CHORUS_OFF},
    {"DIGI PLUCK", CAT_ARP, 127, 60, OSC2_SAW, 12, 0, OSC_MODE_SYNC, 70, 0,
     FILTER_LPF, 80, 30, 30, 64, 0, 0, 1, 38, 0, 36, 1, 32, 0, 30,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 60, 40, 40, 30, CHORUS_OFF},
    {"BELL ARP", CAT_ARP, 0, 50, OSC2_SINE, 12, 0, OSC_MODE_XFM, 70, 0,
     FILTER_LPF, 100, 0, 0, 80, 0, 0, 1, 52, 0, 52, 1, 50, 0, 50,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 72, 60, 80, 60, CHORUS_OFF},
    {"KICK BOOM", CAT_FX, 0, 0, OSC2_SINE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 50, 0, 0, 0, 10, 1, 1, 38, 0, 30, 1, 30, 0, 30,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 1, 0, 40, 0, 30, 0, CHORUS_OFF},
    {"SNARE", CAT_FX, 42, 80, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 108, 0, 0, 0, 30, 0, 1, 42, 0, 40, 1, 42, 0, 40,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 40, 30, CHORUS_OFF},
    {"HI-HAT", CAT_FX, 0, 127, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_HPF, 104, 10, 0, 0, 0, 0, 1, 30, 0, 28, 1, 30, 0, 28,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 30, 0, CHORUS_OFF},
    {"OPEN HAT", CAT_FX, 0, 127, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_HPF, 108, 10, 0, 0, 0, 0, 1, 40, 0, 40, 1, 40, 0, 40,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 30, 20, CHORUS_OFF},
    {"CLAP", CAT_FX, 0, 127, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 100, 10, 0, 0, 0, 0, 1, 40, 0, 40, 1, 40, 0, 40,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 60, 60, CHORUS_OFF},
    {"RISER", CAT_FX, 0, 127, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_BPF, 50, 70, 63, 0, 0, 0, 55, 60, 127, 40, 80, 60, 127, 40,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 0, 0, 40, 0, 90, 70, CHORUS_OFF},
    {"LASER ZAP", CAT_FX, 127, 50, OSC2_SQR, 12, 0, OSC_MODE_XFM, 120, 0,
     FILTER_LPF, 40, 100, 63, 64, 0, 1, 1, 38, 0, 30, 1, 36, 0, 20,
     LFO_SINE, LFO_DEST_PITCH, 90, 0, 1, 0, 40, 60, 40, 30, CHORUS_OFF},
    {"RAIN", CAT_FX, 0, 127, OSC2_NOISE, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_BPF, 100, 30, 0, 0, 0, 0, 60, 60, 127, 80, 60, 60, 127, 80,
     LFO_SH, LFO_DEST_CUTOFF, 115, 80, 0, 0, 40, 0, 110, 100, CHORUS_OFF},
    {"UFO", CAT_FX, 0, 50, OSC2_SINE, 7, 0, OSC_MODE_XFM, 80, 0,
     FILTER_LPF, 100, 0, 0, 64, 0, 0, 30, 60, 127, 80, 30, 60, 127, 80,
     LFO_SINE, LFO_DEST_SHAPE, 85, 120, 0, 0, 90, 70, 110, 90, CHORUS_II},
    {"ALARM", CAT_FX, 127, 0, OSC2_SQR, 0, 0, OSC_MODE_MIX, 0, 0,
     FILTER_LPF, 100, 0, 0, 64, 0, 0, 1, 20, 127, 20, 1, 20, 127, 20,
     LFO_SQR, LFO_DEST_PITCH, 90, 127, 1, 0, 40, 0, 30, 0, CHORUS_OFF},
};

/* the loudness pass: each patch's level trim ((v - 100) / 2 dB) so the bank plays at one loudness, -18 dB by
 * tests/engine's measure (the loudest 100 ms of the first 1.5 s, after a 100 Hz high-pass) */
static const uint8_t LEVEL[SUB_NFACTORY] = {
    92, 107, 107, 108, 100, 100, 104, 91, 98, 111, 93, 103, 109, 86, 114, 121,
    102, 103, 104, 109, 96, 92, 88, 103, 100, 94, 97, 100, 108, 96, 103, 108,
    100, 95, 96, 107, 117, 94, 112, 102, 89, 100, 107, 103, 103, 113, 97, 97,
    108, 119, 111, 120, 109, 105, 118, 110, 117, 111, 121, 102, 113, 99, 94, 94
};

void sub_patch_factory(uint32_t i, Patch_t *out)
{
    const factory_row_t *r = &FACTORY[i % SUB_NFACTORY];
    uint8_t *b = (uint8_t *)out;
    uint32_t k;
    for (k = 0; k < sizeof(Patch_t); k++)
        b[k] = 0;
    for (k = 0; k < PATCH_NAME_LEN - 1u && r->name[k]; k++)
        out->name[k] = r->name[k];
    out->category = r->cat;
    out->osc1_morph = r->morph;
    out->osc_mix = r->mix;
    out->osc2_wave = r->wave2;
    out->osc2_semi = r->semi;
    out->osc2_detune = r->det;
    out->osc_mode = r->mode;
    out->osc_mod_depth = r->mod;
    out->sub_octave = r->sub_oct;
    out->filter_mode = r->fmode;
    out->filter_cutoff = r->cut;
    out->filter_res = r->res;
    out->filter_env_amt = r->env;
    out->filter_keytrack = r->kt;
    out->filter_drive = r->drive;
    out->filter_slope = r->fmode == FILTER_LPF ? r->slope24 : 0u;
    out->amp_attack = r->aa;
    out->amp_decay = r->ad;
    out->amp_sustain = r->as;
    out->amp_release = r->ar;
    out->flt_attack = r->fa;
    out->flt_decay = r->fd;
    out->flt_sustain = r->fs;
    out->flt_release = r->fr;
    out->lfo_wave = r->lw;
    out->lfo_dest = r->ld;
    out->lfo_rate = r->lr;
    out->lfo_depth = r->ldp;
    out->voice_mono = r->mono;
    out->glide_time = r->glide;
    out->delay_time = r->dt;
    out->delay_mix_fb = r->dm;
    out->reverb_size = r->rs;
    out->reverb_mix = r->rm;
    out->chorus_mode = r->ch;
    out->master_gain = LEVEL[i % SUB_NFACTORY];
    sub_patch_seal(out);
}

const char *sub_category_name(uint32_t c)
{
    static const char *const N[CAT_N] = {"UTIL", "BASS", "LEAD", "PAD", "KEYS", "ARP", "FX"};
    return c < CAT_N ? N[c] : "?";
}

/* ------------------------------------------------------- scaling curves --- */
float sub_cutoff_hz(float v) { return 20.0f * fm_exp2f(v * (9.9657842f / 127.0f)); }
float sub_env_ms(float v) { float x = v * (1.0f / 127.0f); return 1.0f + 5999.0f * x * x * x; }
float sub_lfo_hz(float v) { return 0.1f * fm_exp2f(v * (7.6438562f / 127.0f)); }
float sub_delay_ms(float v) { return 40.0f + v * (310.0f / 127.0f); }
float sub_glide_ms(float v) { float x = v * (1.0f / 127.0f); return 500.0f * x * x * x; }

/* ----------------------------------------------------------- parameters --- */
#define NO_DETENT (-128)
static const sub_param_t PARAMS[P_N] = {
    [P_OSC1_WAVE] = {"OSC1 WAVE", 0, 127, NO_DETENT, U_WAVE1},
    [P_MIX] = {"OSC MIX", 0, 127, 64, U_MIXPCT},
    [P_OSC2_WAVE] = {"OSC2 WAVE", 0, OSC2_NWAVES - 1, NO_DETENT, U_WAVE2},
    [P_SEMI] = {"SEMITONE", -24, 24, 0, U_SEMI},
    [P_DETUNE] = {"DETUNE", -50, 50, 0, U_CENTS},
    [P_MODE] = {"OSC MODE", 0, OSC_NMODES - 1, NO_DETENT, U_MODE},
    [P_MOD_DEPTH] = {"MOD DEPTH", 0, 127, NO_DETENT, U_PCT},
    [P_SUB_OCT] = {"SUB OCT", 0, 1, NO_DETENT, U_SUBOCT},
    [P_FMODE] = {"FILTER", 0, FILTER_NMODES - 1, NO_DETENT, U_FMODE},
    [P_CUTOFF] = {"CUTOFF", 0, 127, NO_DETENT, U_HZ},
    [P_RES] = {"RESONANCE", 0, 127, NO_DETENT, U_PCT},
    [P_ENV_AMT] = {"ENV AMOUNT", -64, 63, 0, U_BIPCT},
    [P_KEYTRACK] = {"KEYTRACK", 0, 127, NO_DETENT, U_PCT},
    [P_DRIVE] = {"DRIVE", 0, 127, NO_DETENT, U_PCT},
    [P_SLOPE] = {"SLOPE", 0, 1, NO_DETENT, U_SLOPE},
    [P_AMP_A] = {"ATTACK", 0, 127, NO_DETENT, U_TIME},
    [P_AMP_D] = {"DECAY", 0, 127, NO_DETENT, U_TIME},
    [P_AMP_S] = {"SUSTAIN", 0, 127, NO_DETENT, U_PCT},
    [P_AMP_R] = {"RELEASE", 0, 127, NO_DETENT, U_TIME},
    [P_FLT_A] = {"F ATTACK", 0, 127, NO_DETENT, U_TIME},
    [P_FLT_D] = {"F DECAY", 0, 127, NO_DETENT, U_TIME},
    [P_FLT_S] = {"F SUSTAIN", 0, 127, NO_DETENT, U_PCT},
    [P_FLT_R] = {"F RELEASE", 0, 127, NO_DETENT, U_TIME},
    [P_LFO_WAVE] = {"LFO WAVE", 0, LFO_NWAVES - 1, NO_DETENT, U_LFOWAVE},
    [P_LFO_DEST] = {"LFO DEST", 0, LFO_NDESTS - 1, NO_DETENT, U_LFODEST},
    [P_LFO_RATE] = {"LFO RATE", 0, 127, NO_DETENT, U_LFOHZ},
    [P_LFO_DEPTH] = {"LFO DEPTH", 0, 127, NO_DETENT, U_PCT},
    [P_MONO] = {"VOICE", 0, 1, NO_DETENT, U_VOICE},
    [P_GLIDE] = {"GLIDE", 0, 127, NO_DETENT, U_GLIDE},
    [P_DLY_TIME] = {"DELAY TIME", 0, 127, NO_DETENT, U_DLYMS},
    [P_DLY_MIX] = {"DELAY MIX", 0, 127, NO_DETENT, U_WET60},
    [P_REV_SIZE] = {"REV SIZE", 0, 127, NO_DETENT, U_PCT},
    [P_REV_MIX] = {"REV MIX", 0, 127, NO_DETENT, U_WET60},
    [P_CHORUS] = {"CHORUS", 0, CHORUS_NMODES - 1, NO_DETENT, U_CHORUS},
    [P_GAIN] = {"LEVEL", 0, 127, 100, U_DB},
    [P_FTYPE] = {"FILTER", 0, 3, NO_DETENT, U_FTYPE},
};

const sub_param_t *sub_param(uint32_t id) { return &PARAMS[id < P_N ? id : 0]; }

static uint8_t *field(Patch_t *p, uint32_t id)
{
    switch (id) {
    case P_OSC1_WAVE: return &p->osc1_morph;
    case P_MIX: return &p->osc_mix;
    case P_OSC2_WAVE: return &p->osc2_wave;
    case P_SEMI: return (uint8_t *)&p->osc2_semi;
    case P_DETUNE: return (uint8_t *)&p->osc2_detune;
    case P_MODE: return &p->osc_mode;
    case P_MOD_DEPTH: return &p->osc_mod_depth;
    case P_SUB_OCT: return &p->sub_octave;
    case P_FMODE: return &p->filter_mode;
    case P_CUTOFF: return &p->filter_cutoff;
    case P_RES: return &p->filter_res;
    case P_ENV_AMT: return (uint8_t *)&p->filter_env_amt;
    case P_KEYTRACK: return &p->filter_keytrack;
    case P_DRIVE: return &p->filter_drive;
    case P_SLOPE: return &p->filter_slope;
    case P_AMP_A: return &p->amp_attack;
    case P_AMP_D: return &p->amp_decay;
    case P_AMP_S: return &p->amp_sustain;
    case P_AMP_R: return &p->amp_release;
    case P_FLT_A: return &p->flt_attack;
    case P_FLT_D: return &p->flt_decay;
    case P_FLT_S: return &p->flt_sustain;
    case P_FLT_R: return &p->flt_release;
    case P_LFO_WAVE: return &p->lfo_wave;
    case P_LFO_DEST: return &p->lfo_dest;
    case P_LFO_RATE: return &p->lfo_rate;
    case P_LFO_DEPTH: return &p->lfo_depth;
    case P_MONO: return &p->voice_mono;
    case P_GLIDE: return &p->glide_time;
    case P_DLY_TIME: return &p->delay_time;
    case P_DLY_MIX: return &p->delay_mix_fb;
    case P_REV_SIZE: return &p->reverb_size;
    case P_REV_MIX: return &p->reverb_mix;
    case P_CHORUS: return &p->chorus_mode;
    case P_GAIN: return &p->master_gain;
    default: return 0;
    }
}

static int is_signed(uint32_t id) { return id == P_SEMI || id == P_DETUNE || id == P_ENV_AMT; }

int32_t sub_param_get(const Patch_t *p, uint32_t id)
{
    const uint8_t *f;
    if (id == P_FTYPE)                               /* LPF 24 = 0, LPF 12 = 1, BPF = 2, HPF = 3 */
        return p->filter_mode == FILTER_LPF ? (p->filter_slope ? 0 : 1) : (int32_t)p->filter_mode + 1;
    f = field((Patch_t *)p, id);
    if (!f)
        return 0;
    return is_signed(id) ? (int32_t)*(const int8_t *)f : (int32_t)*f;
}

void sub_param_set(Patch_t *p, uint32_t id, int32_t v)
{
    const sub_param_t *d = sub_param(id);
    uint8_t *f;
    if (v < d->min)
        v = d->min;
    if (v > d->max)
        v = d->max;
    if (id == P_FTYPE) {
        p->filter_mode = (uint8_t)(v <= 1 ? FILTER_LPF : v - 1);
        p->filter_slope = (uint8_t)(v == 0);
        return;
    }
    f = field(p, id);
    if (!f)
        return;
    if (is_signed(id))
        *(int8_t *)f = (int8_t)v;
    else
        *f = (uint8_t)v;
    if (id == P_FMODE && v != FILTER_LPF)
        p->filter_slope = 0;
}

int sub_patch_valid(const Patch_t *p)
{
    uint32_t id;
    if (p->magic != PATCH_MAGIC || p->version != PATCH_FORMAT_VER)
        return 0;
    if (sub_crc16((const uint8_t *)p, 62u) != p->crc16)
        return 0;
    for (id = 0; id < P_FTYPE; id++) {
        int32_t v = sub_param_get(p, id);
        if (v < PARAMS[id].min || v > PARAMS[id].max)
            return 0;
    }
    return p->category < CAT_N && p->name[PATCH_NAME_LEN - 1u] == 0;
}

/* ----------------------------------------------------------------- text --- */
static uint32_t put_s(char *o, uint32_t at, uint32_t cap, const char *s)
{
    while (*s && at + 1u < cap)
        o[at++] = *s++;
    o[at < cap ? at : cap - 1u] = 0;
    return at;
}

static uint32_t put_i(char *o, uint32_t at, uint32_t cap, int32_t v, int plus)
{
    char t[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11u);
    if (v < 0)
        at = put_s(o, at, cap, "-");
    else if (plus && v > 0)
        at = put_s(o, at, cap, "+");
    while (n && at + 1u < cap)
        o[at++] = t[--n];
    o[at] = 0;
    return at;
}

static uint32_t put_f1(char *o, uint32_t at, uint32_t cap, float v)   /* one decimal */
{
    int32_t t = (int32_t)(v * 10.0f + 0.5f);
    at = put_i(o, at, cap, t / 10, 0);
    at = put_s(o, at, cap, ".");
    return put_i(o, at, cap, t % 10, 0);
}

static int32_t pct(int32_t v, int32_t full) { return (v * 100 + full / 2) / full; }

void sub_param_text(uint32_t id, int32_t v, char *o, uint32_t cap)
{
    static const char *const W1[4] = {"SINE", "TRI", "SAW", "SQUARE"};
    static const char *const W2[OSC2_NWAVES] = {"SINE", "TRI", "SAW", "SQUARE", "NOISE"};
    static const char *const MODE[OSC_NMODES] = {"MIX", "SYNC", "X-FM", "SUB"};
    static const char *const FM[FILTER_NMODES] = {"LPF", "BPF", "HPF"};
    static const char *const FT[4] = {"LPF 24", "LPF 12", "BPF", "HPF"};
    static const char *const LW[LFO_NWAVES] = {"SINE", "TRI", "SQUARE", "S&H"};
    static const char *const LD[LFO_NDESTS] = {"PITCH", "CUTOFF", "SHAPE"};
    static const char *const CH[CHORUS_NMODES] = {"OFF", "I", "II"};
    uint32_t at = 0;
    float f;
    if (!cap)
        return;
    o[0] = 0;
    switch (sub_param(id)->unit) {
    case U_WAVE1:                                  /* the nearest named wave, or a blend */
        if (v == 0 || v == 42 || v == 85 || v == 127)
            put_s(o, 0, cap, W1[v == 0 ? 0 : v == 42 ? 1 : v == 85 ? 2 : 3]);
        else {
            int32_t seg = v < 42 ? 0 : v < 85 ? 1 : 2, lo = seg == 0 ? 0 : seg == 1 ? 42 : 85;
            int32_t hi = seg == 0 ? 42 : seg == 1 ? 85 : 127;
            at = put_s(o, 0, cap, W1[seg]);
            at = put_s(o, at, cap, ">");
            at = put_s(o, at, cap, W1[seg + 1]);
            at = put_s(o, at, cap, " ");
            at = put_i(o, at, cap, pct(v - lo, hi - lo), 0);
            put_s(o, at, cap, "%");
        }
        break;
    case U_MIXPCT:
        at = put_i(o, 0, cap, 100 - pct(v, 127), 0);
        at = put_s(o, at, cap, "/");
        put_i(o, at, cap, pct(v, 127), 0);
        break;
    case U_WAVE2: put_s(o, 0, cap, W2[v % OSC2_NWAVES]); break;
    case U_SEMI: at = put_i(o, 0, cap, v, 1); put_s(o, at, cap, " st"); break;
    case U_CENTS: at = put_i(o, 0, cap, v, 1); put_s(o, at, cap, " c"); break;
    case U_MODE: put_s(o, 0, cap, MODE[v % OSC_NMODES]); break;
    case U_DB:                                     /* the patch's level trim: (v - 100) / 2 dB */
        if (v > 100)
            at = put_s(o, 0, cap, "+");
        else if (v < 100)
            at = put_s(o, 0, cap, "-");
        at = put_f1(o, at, cap, (float)(v > 100 ? v - 100 : 100 - v) * 0.5f);
        put_s(o, at, cap, " dB");
        break;
    case U_PCT: at = put_i(o, 0, cap, pct(v, 127), 0); put_s(o, at, cap, "%"); break;
    case U_SUBOCT: put_s(o, 0, cap, v ? "-2 OCT" : "-1 OCT"); break;
    case U_FMODE: put_s(o, 0, cap, FM[v % FILTER_NMODES]); break;
    case U_HZ:
        f = sub_cutoff_hz((float)v);
        if (f >= 1000.0f) {
            at = put_f1(o, 0, cap, f / 1000.0f);
            put_s(o, at, cap, " kHz");
        } else {
            at = put_i(o, 0, cap, (int32_t)(f + 0.5f), 0);
            put_s(o, at, cap, " Hz");
        }
        break;
    case U_BIPCT: at = put_i(o, 0, cap, (v * 100 + (v < 0 ? -32 : 32)) / 64, 1); put_s(o, at, cap, "%"); break;
    case U_SLOPE: put_s(o, 0, cap, v ? "24 dB" : "12 dB"); break;
    case U_TIME:
    case U_GLIDE:
        f = sub_param(id)->unit == U_TIME ? sub_env_ms((float)v) : sub_glide_ms((float)v);
        if (f >= 1000.0f) {
            at = put_f1(o, 0, cap, f / 1000.0f);
            put_s(o, at, cap, " s");
        } else {
            at = put_i(o, 0, cap, (int32_t)(f + 0.5f), 0);
            put_s(o, at, cap, " ms");
        }
        break;
    case U_LFOWAVE: put_s(o, 0, cap, LW[v % LFO_NWAVES]); break;
    case U_LFODEST: put_s(o, 0, cap, LD[v % LFO_NDESTS]); break;
    case U_LFOHZ:
        f = sub_lfo_hz((float)v);
        at = f < 10.0f ? put_f1(o, 0, cap, f) : put_i(o, 0, cap, (int32_t)(f + 0.5f), 0);
        put_s(o, at, cap, " Hz");
        break;
    case U_VOICE: put_s(o, 0, cap, v ? "MONO" : "POLY"); break;
    case U_DLYMS: at = put_i(o, 0, cap, (int32_t)(sub_delay_ms((float)v) + 0.5f), 0); put_s(o, at, cap, " ms"); break;
    case U_WET60: at = put_i(o, 0, cap, (v * 60 + 63) / 127, 0); put_s(o, at, cap, "%"); break;
    case U_CHORUS: put_s(o, 0, cap, CH[v % CHORUS_NMODES]); break;
    case U_FTYPE: put_s(o, 0, cap, FT[v & 3]); break;
    default: put_i(o, 0, cap, v, 0); break;
    }
}
