/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: the rhythm generator (Master Design v2.6, section 3D). Four ways to make the synth play by itself,
 * one page each behind ARP: Arp (the keys held, in turn), Chords (a progression in a key), Euclid (hits spread
 * evenly over a bar) and Turing (a looping, slowly changing melody). PLAY/STOP runs the one on screen; SEL + PLAY
 * taps the tempo. It only sends notes to the engine's six voices, so it costs next to nothing.
 *
 * Its clock runs in the audio interrupt (gen_audio, every block: 2.9 ms), where the engine takes notes directly.
 * The main loop hands it the keys (gen_key_down / gen_key_up) and its settings (set.gen, read each step). */
#ifndef SUB101_GEN_H
#define SUB101_GEN_H
#include <stdint.h>

enum {
    GEN_MODE,                            /* which one plays: 0 arp, 1 chords, 2 euclid, 3 turing (the page last shown) */
    GA_PAT, GA_RATE, GA_OCT, GA_GATE,
    GC_PROG, GC_VOICE, GC_RHY, GC_KEY,
    GE_STEPS, GE_HITS, GE_ROT, GE_RATE,
    GT_LEN, GT_CHANGE, GT_RANGE, GT_RATE,
    GEN_NP
};
#define GEN_ID0 110                      /* the pages' knob ids: GEN_ID0 + GA_PAT .. (not the patch's: settings) */

typedef struct {
    const char *name;
    uint8_t lo, hi, def;
} gen_param_t;
static const gen_param_t GEN_P[GEN_NP] = {
    {"GENERATOR", 0, 3, 0},
    {"PATTERN", 0, 4, 0}, {"RATE", 0, 5, 3}, {"OCTAVES", 0, 3, 0}, {"GATE", 1, 16, 8},
    {"PROGRESSION", 0, 7, 0}, {"VOICING", 0, 3, 0}, {"RHYTHM", 0, 5, 1}, {"KEY", 0, 11, 0},
    {"STEPS", 1, 16, 8}, {"HITS", 0, 16, 3}, {"ROTATE", 0, 15, 0}, {"RATE", 0, 5, 3},
    {"LENGTH", 2, 16, 8}, {"CHANGE", 0, 16, 4}, {"RANGE", 0, 2, 1}, {"RATE", 0, 5, 3},
};
static const char *const GEN_RATE[6] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const float GEN_RATE_BEATS[6] = {1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f};
static const char *const GEN_PAT[5] = {"UP", "DOWN", "UP-DOWN", "RANDOM", "AS PLAYED"};
static const char *const GEN_PROG[8] = {"POP", "JAZZ", "ROCK", "DOO-WOP", "EPIC", "MINOR", "SAD POP", "BLUES"};
static const char *const GEN_VOICE[4] = {"TRIAD", "SEVENTH", "OPEN", "POWER"};
static const char *const GEN_RHY[6] = {"WHOLE", "HALF", "QUARTER", "EIGHTHS", "OFFBEAT", "PUSH"};
static const char *const GEN_NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
/* the progressions: each chord a degree's root (semitones over the key) and its quality (0 major, 1 minor) */
static const int8_t GEN_PROG_ROOT[8][12] = {
    {0, 7, 9, 5}, {2, 7, 0, 0}, {0, 5, 7, 7}, {0, 9, 5, 7}, {0, 8, 3, 10}, {0, 5, 7, 0}, {9, 5, 0, 7},
    {0, 0, 0, 0, 5, 5, 0, 0, 7, 5, 0, 7}};
static const uint8_t GEN_PROG_MIN[8][12] = {
    {0, 0, 1, 0}, {1, 0, 0, 0}, {0, 0, 0, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {1, 1, 1, 1}, {1, 0, 0, 0}, {0}};
static const uint8_t GEN_PROG_LEN[8] = {4, 4, 4, 4, 4, 4, 4, 12};
/* the rhythms: which of a bar's eight eighths start the chord, and how many eighths it lasts */
static const uint8_t GEN_RHY_MASK[6] = {0x01, 0x11, 0x55, 0xFF, 0xAA, 0x49};
static const uint8_t GEN_RHY_LEN[6] = {8, 4, 2, 1, 1, 3};
static const uint8_t GEN_PENT[5] = {0, 2, 4, 7, 9};   /* Turing's scale: the major pentatonic over the last key */

typedef struct {
    volatile uint8_t run;                /* PLAY/STOP */
    volatile uint8_t held[8], nheld;     /* the keys, in the order played (Arp, Euclid) */
    volatile uint8_t root;               /* the last key played (Turing; Chords take its note name as the key) */
    int32_t due;                         /* samples to the next step (carries the remainder: no drift) */
    uint32_t step;                       /* steps since PLAY */
    uint16_t reg;                        /* Turing's register */
    uint32_t rng;
    uint8_t on[8], non;                  /* notes sounding, and when each ends (samples) */
    uint32_t off_at[8];
    uint32_t clock;                      /* samples since PLAY */
    uint8_t shown[16], nshown;           /* the notes of the cycle in view (the page draws them) */
    volatile uint32_t notes;             /* notes started (tests) */
} gen_t;

static uint32_t gen_rand(gen_t *g)
{
    g->rng = g->rng * 1664525u + 1013904223u;
    return g->rng >> 8;
}

static void gen_defaults(uint8_t *p)
{
    uint32_t i;
    for (i = 0; i < GEN_NP; i++)
        p[i] = GEN_P[i].def;
}

static int gen_valid(const uint8_t *p)
{
    uint32_t i;
    for (i = 0; i < GEN_NP; i++)
        if (p[i] < GEN_P[i].lo || p[i] > GEN_P[i].hi)
            return 0;
    return 1;
}

static void gen_text(uint32_t k, int32_t v, char *t)   /* a setting's value, in words (t: 16 bytes) */
{
    const char *s = 0;
    char n[8];
    uint32_t i = 0;
    switch (k) {
    case GA_PAT: s = GEN_PAT[v % 5]; break;
    case GA_RATE: case GE_RATE: case GT_RATE: s = GEN_RATE[v % 6]; break;
    case GC_PROG: s = GEN_PROG[v % 8]; break;
    case GC_VOICE: s = GEN_VOICE[v % 4]; break;
    case GC_RHY: s = GEN_RHY[v % 6]; break;
    case GC_KEY: s = GEN_NOTE[v % 12]; break;
    default: break;
    }
    if (s) {
        while (s[i] && i < 15u) {
            t[i] = s[i];
            i++;
        }
        t[i] = 0;
        return;
    }
    if (k == GA_GATE || k == GT_CHANGE)  /* sixteenths, as a percentage */
        v = v * 100 / 16;
    if (k == GA_OCT || k == GT_RANGE)
        v += 1;
    {   /* the number */
        uint32_t u = (uint32_t)v, j = 0;
        do {
            n[j++] = (char)('0' + u % 10u);
            u /= 10u;
        } while (u && j < 6u);
        while (j)
            t[i++] = n[--j];
    }
    if (k == GA_GATE || k == GT_CHANGE)
        t[i++] = '%';
    else if (k == GA_OCT || k == GT_RANGE) {
        const char *o = v == 1 ? " OCT" : " OCTS";
        while (*o)
            t[i++] = *o++;
    }
    t[i] = 0;
}

/* the main loop: keys while it runs (they feed it instead of playing). A new chord (a key after all were let go)
 * replaces what is held; with note latch the notes stay after the keys are let go. */
static void gen_key_down(gen_t *g, int32_t note, int first_of_chord)
{
    if (first_of_chord)
        g->nheld = 0;
    if (g->nheld < 8u)
        g->held[g->nheld++] = (uint8_t)note;
    g->root = (uint8_t)note;
}

static void gen_key_up(gen_t *g, int32_t note, int latched)
{
    uint32_t i, j = 0;
    if (latched)
        return;
    for (i = 0; i < g->nheld; i++)
        if (g->held[i] != (uint8_t)note)
            g->held[j++] = g->held[i];
    g->nheld = (uint8_t)j;
}

/* ---- the audio side ---------------------------------------------------------------------------------------- */
static void gen_note(gen_t *g, sub_engine_t *e, int32_t note, uint32_t len)
{
    uint32_t i;
    if (note < 0 || note > 127)
        return;
    for (i = 0; i < g->non; i++)         /* the same note again: its old one ends first */
        if (g->on[i] == (uint8_t)note) {
            sub_note_off(e, note);
            g->on[i] = g->on[--g->non];
            g->off_at[i] = g->off_at[g->non];
            break;
        }
    if (g->non >= 8u) {                  /* full: the oldest ends */
        sub_note_off(e, g->on[0]);
        for (i = 1; i < g->non; i++) {
            g->on[i - 1] = g->on[i];
            g->off_at[i - 1] = g->off_at[i];
        }
        g->non--;
    }
    sub_note_on(e, note, 100);
    g->on[g->non] = (uint8_t)note;
    g->off_at[g->non++] = g->clock + (len ? len : 1u);
    g->notes++;
}

static void gen_all_off(gen_t *g, sub_engine_t *e)
{
    while (g->non)
        sub_note_off(e, g->on[--g->non]);
}

static uint32_t gen_arp_list(const gen_t *g, const uint8_t *p, uint8_t *out)   /* the notes of a cycle, in order */
{
    uint8_t s[8];
    uint32_t n = g->nheld < 8u ? g->nheld : 8u, i, j, o, k = 0, oct = (uint32_t)p[GA_OCT] + 1u;
    for (i = 0; i < n; i++)
        s[i] = g->held[i];
    if (p[GA_PAT] != 4u)                  /* sorted low to high, but AS PLAYED */
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && s[j - 1] > s[j]; j--) {
                uint8_t x = s[j];
                s[j] = s[j - 1];
                s[j - 1] = x;
            }
    for (o = 0; o < oct; o++)
        for (i = 0; i < n && k < 16u; i++)
            out[k++] = (uint8_t)(s[i] + 12u * o > 127u ? 127u : s[i] + 12u * o);
    if (p[GA_PAT] == 1u)                  /* down */
        for (i = 0; i < k / 2u; i++) {
            uint8_t x = out[i];
            out[i] = out[k - 1u - i];
            out[k - 1u - i] = x;
        }
    else if (p[GA_PAT] == 2u && k > 2u)   /* up, then down without repeating the ends */
        for (i = k - 2u; i > 0 && k < 16u; i--)
            out[k++] = out[i];
    return k;
}

static int gen_euclid_hit(uint32_t i, uint32_t steps, uint32_t hits, uint32_t rot)
{
    if (!steps || !hits)
        return 0;
    i = (i + steps - rot % steps) % steps;
    return (i * hits) % steps < hits;
}

static void gen_chord_notes(const uint8_t *p, uint32_t bar, uint8_t *out, uint32_t *n)
{
    uint32_t prog = p[GC_PROG] % 8u, c = bar % GEN_PROG_LEN[prog], minor = GEN_PROG_MIN[prog][c];
    int32_t root = 48 + p[GC_KEY] + GEN_PROG_ROOT[prog][c], third = minor ? 3 : 4;
    switch (p[GC_VOICE]) {
    case 1:                              /* seventh: minor 7th on minor chords, and on the blues' and the V's */
        out[0] = (uint8_t)root, out[1] = (uint8_t)(root + third), out[2] = (uint8_t)(root + 7);
        out[3] = (uint8_t)(root + (minor || prog == 7u || GEN_PROG_ROOT[prog][c] == 7 ? 10 : 11));
        *n = 4;
        break;
    case 2:                              /* open: the root low, the fifth, the third an octave up */
        out[0] = (uint8_t)(root - 12), out[1] = (uint8_t)(root + 7), out[2] = (uint8_t)(root + 12 + third);
        *n = 3;
        break;
    case 3:                              /* power: root, fifth, octave */
        out[0] = (uint8_t)root, out[1] = (uint8_t)(root + 7), out[2] = (uint8_t)(root + 12);
        *n = 3;
        break;
    default:
        out[0] = (uint8_t)root, out[1] = (uint8_t)(root + third), out[2] = (uint8_t)(root + 7);
        *n = 3;
        break;
    }
}

static uint32_t gen_step_len(const uint8_t *p, uint32_t tempo, float sr)   /* samples a step (the page's rate) */
{
    uint32_t r = p[GEN_MODE] == 0u ? p[GA_RATE] : p[GEN_MODE] == 2u ? p[GE_RATE] : p[GEN_MODE] == 3u ? p[GT_RATE] : 1u;
    float beat = sr * 60.0f / (float)(tempo < 40u ? 40u : tempo);
    return (uint32_t)(beat * GEN_RATE_BEATS[r % 6u]);   /* (Chords count in eighths) */
}

/* one step: what to play now */
static void gen_step(gen_t *g, sub_engine_t *e, const uint8_t *p, uint32_t len)
{
    uint32_t i, n;
    uint8_t s[16];
    switch (p[GEN_MODE]) {
    case 0: {                            /* Arp */
        n = gen_arp_list(g, p, s);
        if (!n)
            break;
        i = p[GA_PAT] == 3u ? gen_rand(g) % n : g->step % n;
        gen_note(g, e, s[i], len * p[GA_GATE] / 16u);
        break;
    }
    case 1: {                            /* Chords: steps are eighths, a chord a bar */
        uint32_t pos = g->step % 8u, rhy = p[GC_RHY] % 6u;
        if (GEN_RHY_MASK[rhy] >> pos & 1u) {
            gen_chord_notes(p, g->step / 8u, s, &n);
            for (i = 0; i < n; i++)
                gen_note(g, e, s[i], len * GEN_RHY_LEN[rhy] * 7u / 8u);
        }
        break;
    }
    case 2:                              /* Euclid: the held notes on each hit, or the last key */
        if (gen_euclid_hit(g->step % p[GE_STEPS], p[GE_STEPS], p[GE_HITS], p[GE_ROT])) {
            if (!g->nheld)
                gen_note(g, e, g->root, len / 2u);
            for (i = 0; i < g->nheld; i++)
                gen_note(g, e, g->held[i], len / 2u);
        }
        break;
    default: {                           /* Turing: a register that loops, each bit sometimes flipped */
        uint32_t l = p[GT_LEN], bit = (g->reg >> (l - 1u)) & 1u, deg, span = 5u * ((uint32_t)p[GT_RANGE] + 1u);
        if (gen_rand(g) % 16u < p[GT_CHANGE])
            bit ^= 1u;
        g->reg = (uint16_t)(((g->reg << 1) | bit) & ((1u << l) - 1u));
        deg = (uint32_t)(g->reg & 0xFFu) * span / 256u;
        gen_note(g, e, (int32_t)(g->root - g->root % 12u) + 12 * (int32_t)(deg / 5u) + GEN_PENT[deg % 5u]
                           + (int32_t)(g->root % 12u), len / 2u);
        break;
    }
    }
}

static void gen_audio(gen_t *g, sub_engine_t *e, const uint8_t *p, uint32_t tempo, float sr, uint32_t n)
{
    uint32_t i, len;
    if (!g->run) {
        if (g->non)
            gen_all_off(g, e);
        return;
    }
    len = gen_step_len(p, tempo, sr);
    if (p[GEN_MODE] == 1u)
        len = (uint32_t)(sr * 30.0f / (float)(tempo < 40u ? 40u : tempo));   /* an eighth */
    for (i = 0; i < g->non;)             /* notes that end in this block */
        if ((int32_t)(g->off_at[i] - (g->clock + n)) <= 0) {
            sub_note_off(e, g->on[i]);
            g->on[i] = g->on[--g->non];
            g->off_at[i] = g->off_at[g->non];
        } else {
            i++;
        }
    if (g->due <= 0) {
        gen_step(g, e, p, len);
        g->step++;
        g->due += (int32_t)len;
    }
    g->due -= (int32_t)n;
    g->clock += n;
}

static void gen_start(gen_t *g)
{
    g->due = 0;
    g->step = 0;
    if (!g->reg)
        g->reg = 0xA5u;
    if (!g->root)
        g->root = 60;
    g->run = 1;
}

#endif
