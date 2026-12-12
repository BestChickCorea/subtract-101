/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: the Learning Hub's chapters (docs/design/curriculum-design.md, Curriculum v3.0), as data the lesson
 * engine in app.c reads. Every step's text is shown and spoken; it fits the screen's four lines.
 * Values are the patch's bytes (sub_patch.h); a step lists only what it checks and what it lets you change. */
#ifndef LESSONS_H
#define LESSONS_H

#include <stdint.h>

enum { L_OBSERVE, L_TARGET, L_FOCUS, L_COMPARE, L_DO, L_CHALLENGE };
enum { T_NEAR, T_EXACT, T_MAX, T_MIN };
enum { EV_NONE, EV_SEL_LATCHED, EV_HOME, EV_OCTAVE, EV_OCTAVE_RESET, EV_TRANSPOSE, EV_LATCH_ON, EV_BROWSE, EV_INIT,
       EV_SAVED, EV_READER, EV_VOICES_FULL, EV_RETRIGGER };

#define LF_PHONES 1u                     /* "use headphones" (the speaker loses the low end) */
#define LF_KEYHINT 2u                    /* light F3 and G5 (the keys to compare) */
#define LF_SEQ 4u                        /* the targets one after another, each its own stage */

#define LA(p) (1ull << (p))              /* a parameter the step lets you change (P_*) */
#define LA_BROWSE (1ull << 42)           /* SELECT browses patches */
#define LA_SAVE (1ull << 43)             /* SAVE and SEL + SAVE */
#define LA_ENV_AMP (LA(P_AMP_A) | LA(P_AMP_D) | LA(P_AMP_S) | LA(P_AMP_R))
#define LA_ENV_FLT (LA(P_FLT_A) | LA(P_FLT_D) | LA(P_FLT_S) | LA(P_FLT_R))

/* the pages (Master Design v2.6): HOME, EDIT, ENV (three), LFO, FX (two), SEQ, ARP (four) */
enum { F_HOME, F_OSC, F_FILTER, F_ENV_FLT, F_ENV_AMP, F_LFO, F_DLY, F_REV, F_VOICE, F_ARP, F_CHORD, F_EUCLID,
       F_TURING, F_N };
#define OPEN(f) ((uint8_t)((f) + 1))     /* a step or chapter that opens page f (F_*); 0 keeps the page */

typedef struct { uint8_t p, kind; int16_t v; uint8_t tol; } lt_t;   /* a target: parameter, kind, value, tolerance */
typedef struct { uint8_t p; int16_t v; } lo_t;                       /* an override: parameter, value */

typedef struct {
    uint8_t type;                        /* L_* */
    uint8_t focus;                       /* L_FOCUS: the page to open (F_*) */
    uint8_t open;                        /* OPEN(F_*): opened when the step starts */
    uint8_t event;                       /* L_DO: EV_* */
    uint8_t flags;                       /* LF_* */
    uint64_t allow;                      /* LA_* */
    uint8_t n;                           /* targets */
    lt_t t[4];
    uint8_t ref;                         /* L_CHALLENGE: the factory patch (0 = F01) */
    uint8_t no;                          /* overrides when the step starts */
    lo_t o[4];
    const char *title, *text;
} lstep_t;

typedef struct {
    const char *title;
    uint8_t patch;                       /* the factory patch it starts from (0 = F01) */
    uint8_t open;                        /* OPEN(F_*) at the start, or 0 */
    uint8_t no;
    lo_t o[10];
    uint8_t ns;
    const lstep_t *s;
} lchap_t;

#define N(p, v) {p, T_NEAR, v, 6}
#define NT(p, v, t) {p, T_NEAR, v, t}
#define X(p, v) {p, T_EXACT, v, 0}
#define MAXV(p, v) {p, T_MAX, v, 0}

/* ---- 0 Getting Around --------------------------------------------------------------------------------------- */
static const lstep_t CH0[] = {
    {.type = L_OBSERVE, .title = "YOUR EARS FIRST",
     .text = "Turn MASTER to a comfortable level and play a chord. SEL + PLAY/STOP says a step again. OCT+ goes on."},
    {.type = L_DO, .event = EV_BROWSE, .allow = LA_BROWSE, .title = "BROWSE SOUNDS",
     .text = "Turn SELECT to another patch. F01-F64 are the factory sounds, U01-U64 your own. SEL + SELECT jumps between them."},
    {.type = L_DO, .event = EV_SEL_LATCHED, .title = "THE SHIFT KEY",
     .text = "SEL with a button does more (SEL + FX compares). Tap SEL alone: the screen read aloud. Double-tap SEL to latch it."},
    {.type = L_DO, .event = EV_HOME, .title = "THE WAY HOME",
     .text = "Press HOME: SEL lets go. Home shows the whole synth, sound flowing left to right."},
    {.type = L_DO, .event = EV_OCTAVE_RESET, .title = "HANDS FREE, AND RANGE",
     .text = "SEL + ARP latches notes: play a chord. OCT+ twice, then OCT- and OCT+ together back. SEL + ARP lets go."},
    {.type = L_COMPARE, .allow = LA(P_CUTOFF), .title = "BEFORE AND AFTER",
     .text = "Turn KNOB 3 (CUTOFF) a little, then hold SEL and press FX: A is the sound before, B your edit."},
    {.type = L_DO, .event = EV_SAVED, .allow = LA_SAVE | LA(P_CUTOFF), .title = "KEEP YOUR WORK",
     .text = "SEL + SAVE starts from Init. SAVE, pick a U slot with SELECT, name it with KNOB 1 and 2, SAVE again to store."},
    {.type = L_OBSERVE, .title = "THE PAGES",
     .text = "Each block on Home has a button under it. EDIT, ENV, LFO, FX and SEQ open pages; press again for the next."},
    {.type = L_OBSERVE, .title = "PLAYING BY ITSELF",
     .text = "ARP has four pages: arp, chords, euclid, turing. Outside lessons PLAY runs one; SEL + PLAY taps tempo."},
    {.type = L_OBSERVE, .title = "SETTINGS",
     .text = "SEL + GLO: tune, tempo, theme, zoom, low-motion, earcons, sonify, glow, comfort, rest. Hold GLO: zoom."},
};

/* ---- 1 The Raw Wave ----------------------------------------------------------------------------------------- */
static const lstep_t CH1[] = {
    {.type = L_OBSERVE, .title = "PURE FUNDAMENTAL",
     .text = "SEL + ARP (latch) and a key. PRESETS is OSC 1's wave: a sine now, one smooth curve, a pure tone."},
    {.type = L_TARGET, .allow = LA(P_OSC1_WAVE), .n = 1, .t = {N(P_OSC1_WAVE, 42)}, .title = "TRIANGLE",
     .text = "Turn PRESETS to TRI. Odd harmonics appear, falling away fast."},
    {.type = L_TARGET, .allow = LA(P_OSC1_WAVE), .n = 1, .t = {N(P_OSC1_WAVE, 85)}, .title = "SAW",
     .text = "Turn PRESETS to SAW. Every harmonic is there: bright and buzzy."},
    {.type = L_TARGET, .allow = LA(P_OSC1_WAVE), .n = 1, .t = {N(P_OSC1_WAVE, 127)}, .title = "SQUARE",
     .text = "Turn PRESETS to SQUARE. Hollow: the even harmonics are gone. SEL + FX compares it with the sine."},
    {.type = L_TARGET, .allow = LA(P_OSC1_WAVE), .n = 1, .t = {N(P_OSC1_WAVE, 64)}, .title = "BETWEEN THE WAVES",
     .text = "Turn PRESETS half way from TRI to SAW. Every place between two waves is a sound of its own."},
};

/* ---- 2 The Second Oscillator -------------------------------------------------------------------------------- */
static const lstep_t CH2[] = {
    {.type = L_OBSERVE, .allow = LA(P_OSC2_WAVE), .title = "OSC 2 IS SILENT",
     .text = "Turn ALGORITHM (OSC 2's wave): the screen says OSC2 SILENT. At mix 0 you hear only OSC 1."},
    {.type = L_TARGET, .open = OPEN(F_HOME), .allow = LA(P_MIX) | LA(P_OSC2_WAVE), .n = 1, .t = {N(P_MIX, 64)}, .title = "BLEND OSC 2",
     .text = "Turn KNOB 1 (MIX) to 50/50: both oscillators, equally."},
    {.type = L_TARGET, .open = OPEN(F_HOME), .allow = LA(P_MIX) | LA(P_OSC2_WAVE), .n = 2, .t = {N(P_MIX, 127), X(P_OSC2_WAVE, OSC2_TRI)},
     .title = "OSC 2 ALONE", .text = "KNOB 1 all the way to OSC 2, and ALGORITHM to TRI: the second oscillator alone."},
    {.type = L_TARGET, .open = OPEN(F_HOME), .flags = LF_SEQ, .allow = LA(P_MIX) | LA(P_OSC2_WAVE), .n = 2,
     .t = {X(P_OSC2_WAVE, OSC2_SINE), X(P_OSC2_WAVE, OSC2_SQR)}, .title = "SINE, THEN SQUARE",
     .text = "ALGORITHM to SINE, then to SQUARE. OSC 2 has its own waves, with no blends between them."},
    {.type = L_TARGET, .open = OPEN(F_HOME), .allow = LA(P_MIX) | LA(P_OSC2_WAVE), .n = 1, .t = {X(P_OSC2_WAVE, OSC2_NOISE)},
     .title = "NOISE", .text = "ALGORITHM to NOISE. No pitch at all: the start of wind, surf and breath."},
};

/* ---- 3 Tuning Two Oscillators -------------------------------------------------------------------------------- */
static const lstep_t CH3[] = {
    {.type = L_TARGET, .open = OPEN(F_HOME), .allow = LA(P_DETUNE), .n = 1, .t = {NT(P_DETUNE, 18, 5)}, .title = "UNISON DETUNE",
     .text = "Turn KNOB 2 (DETUNE) to +18 cents. The two saws beat slowly: WARM PAD's richness."},
    {.type = L_TARGET, .open = OPEN(F_HOME), .flags = LF_SEQ, .allow = LA(P_DETUNE), .n = 2, .t = {NT(P_DETUNE, -40, 5), NT(P_DETUNE, 0, 2)},
     .title = "WIDER BEATING", .text = "KNOB 2 to -40 cents: faster beating. Then back to 0."},
    {.type = L_TARGET, .allow = LA(P_SEMI) | LA(P_DETUNE), .n = 1, .t = {X(P_SEMI, 7)}, .title = "A FIFTH",
     .text = "Press EDIT for the Oscillators page. KNOB 3 (SEMITONE) to +7: OSC 2 a fifth above."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .flags = LF_SEQ, .allow = LA(P_SEMI) | LA(P_DETUNE), .n = 2, .t = {X(P_SEMI, -7), X(P_SEMI, 12)},
     .title = "FOURTH BELOW, OCTAVE UP", .text = "KNOB 3 to -7, then to +12."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .flags = LF_PHONES, .allow = LA(P_SEMI) | LA(P_DETUNE), .n = 1, .t = {X(P_SEMI, -12)},
     .title = "OCTAVE DOWN", .text = "KNOB 3 to -12. Hold a low key on headphones: the speaker loses it."},
};

/* ---- 4 Oscillator Modes -------------------------------------------------------------------------------------- */
#define LA_OSCM (LA(P_MODE) | LA(P_OSC1_WAVE) | LA(P_OSC2_WAVE) | LA(P_MOD_DEPTH) | LA(P_SUB_OCT) | LA(P_MIX))
static const lstep_t CH4[] = {
    {.type = L_OBSERVE, .allow = LA_OSCM, .title = "MIX MODE",
     .text = "What you have used so far: the two oscillators side by side. KNOB 1 (OSC MODE) changes it."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .allow = LA_OSCM, .n = 2, .t = {X(P_MODE, OSC_MODE_SYNC), N(P_MOD_DEPTH, 90)},
     .title = "HARD SYNC", .text = "KNOB 1 to SYNC, then KNOB 2 to about 70%. Sweep it: the tearing overtones of SYNC LEAD."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .allow = LA_OSCM, .n = 4,
     .t = {X(P_MODE, OSC_MODE_XFM), N(P_OSC1_WAVE, 0), X(P_OSC2_WAVE, OSC2_SINE), N(P_MOD_DEPTH, 72)},
     .title = "CROSS-FM BELL", .text = "KNOB 1 to X-FM, PRESETS and ALGORITHM to SINE, KNOB 2 near 57%: FM EP BELL."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .flags = LF_PHONES, .allow = LA_OSCM, .n = 3,
     .t = {X(P_MODE, OSC_MODE_SUB), N(P_OSC1_WAVE, 42), N(P_MOD_DEPTH, 105)}, .title = "SUB WEIGHT",
     .text = "KNOB 1 to SUB, PRESETS to TRI, KNOB 2 near 83%: a square an octave down. SUB BASS 80."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .flags = LF_PHONES, .allow = LA_OSCM, .n = 1, .t = {X(P_SUB_OCT, 1)}, .title = "DEEPER SUB",
     .text = "KNOB 4 (SUB OCTAVE) to -2 OCT: two octaves down, felt more than heard."},
};

/* ---- 5 The Filter -------------------------------------------------------------------------------------------- */
#define LA_FILT (LA(P_CUTOFF) | LA(P_RES) | LA(P_FTYPE))
static const lstep_t CH5[] = {
    {.type = L_TARGET, .open = OPEN(F_HOME), .allow = LA_FILT, .n = 1, .t = {N(P_CUTOFF, 64)}, .title = "LOW-PASS",
     .text = "Turn KNOB 3 (CUTOFF) down to about 650 Hz. The highs roll away: darker."},
    {.type = L_TARGET, .open = OPEN(F_HOME), .allow = LA_FILT, .n = 1, .t = {N(P_RES, 89)}, .title = "RESONANCE",
     .text = "Turn KNOB 4 (RESONANCE) to about 70%. A peak sings at the cutoff: sweep KNOB 3."},
    {.type = L_TARGET, .allow = LA_FILT, .n = 1, .t = {X(P_FTYPE, 2)}, .title = "BAND-PASS",
     .text = "Press ENV for the Filter page, KNOB 1 (TYPE) to BPF: only a band around the cutoff. GLASS CHOIR."},
    {.type = L_TARGET, .open = OPEN(F_FILTER), .allow = LA_FILT, .n = 1, .t = {X(P_FTYPE, 3)}, .title = "HIGH-PASS",
     .text = "KNOB 1 to HPF: the lows go, the bite stays. POLY CLAV."},
};

/* ---- 6 Filter Character -------------------------------------------------------------------------------------- */
#define LA_CHAR (LA(P_FTYPE) | LA(P_KEYTRACK) | LA(P_DRIVE) | LA(P_GAIN) | LA(P_CUTOFF))
static const lstep_t CH6[] = {
    {.type = L_TARGET, .open = OPEN(F_FILTER), .allow = LA_CHAR, .n = 1, .t = {X(P_FTYPE, 1)}, .title = "GENTLER SLOPE",
     .text = "KNOB 1 (TYPE) to LPF 12. SEL + FX compares with LPF 24: 12 dB lets more of the top through."},
    {.type = L_TARGET, .open = OPEN(F_FILTER), .flags = LF_KEYHINT, .allow = LA_CHAR, .n = 1, .t = {MAXV(P_KEYTRACK, 3)},
     .title = "KEYTRACK OFF", .text = "KNOB 3 (KEYTRACK) to 0. Play the lit keys, low then high: high notes go dull."},
    {.type = L_TARGET, .open = OPEN(F_FILTER), .flags = LF_KEYHINT, .allow = LA_CHAR, .n = 1, .t = {{P_KEYTRACK, T_MIN, 124, 0}},
     .title = "KEYTRACK FULL", .text = "KNOB 3 to 100%: the cutoff follows the keys, every note as bright."},
    {.type = L_TARGET, .open = OPEN(F_FILTER), .allow = LA_CHAR, .n = 1, .t = {N(P_DRIVE, 64)}, .title = "DRIVE",
     .text = "KNOB 4 (DRIVE) to about 50%: thicker, saturated before the filter. ACID 303 drives."},
    {.type = L_TARGET, .allow = LA_CHAR, .n = 1, .t = {NT(P_GAIN, 88, 2)}, .title = "PATCH LEVEL",
     .text = "Press SEQ for the Voice page, KNOB 4 (LEVEL) to -6 dB. Drive adds loudness; Level evens it out."},
};

/* ---- 7 The Amp Envelope -------------------------------------------------------------------------------------- */
static const lstep_t CH7[] = {
    {.type = L_TARGET, .open = OPEN(F_ENV_AMP), .allow = LA_ENV_AMP, .n = 4,
     .t = {MAXV(P_AMP_A, 6), N(P_AMP_D, 47), MAXV(P_AMP_S, 3), N(P_AMP_R, 21)}, .title = "PLUCK",
     .text = "KNOB 1-4 are attack, decay, sustain, release. Attack 0, Decay about 300 ms, Sustain 0, Release 30 ms: a pluck."},
    {.type = L_TARGET, .open = OPEN(F_ENV_AMP), .allow = LA_ENV_AMP, .n = 3, .t = {N(P_AMP_A, 59), {P_AMP_S, T_MIN, 121, 0}, N(P_AMP_R, 67)},
     .title = "SLOW PAD", .text = "Attack about 600 ms, Sustain full, Release about 880 ms: PWM SOLINA's swell."},
    {.type = L_TARGET, .open = OPEN(F_ENV_AMP), .allow = LA_ENV_AMP, .n = 3, .t = {MAXV(P_AMP_A, 6), {P_AMP_S, T_MIN, 121, 0}, MAXV(P_AMP_R, 9)},
     .title = "ORGAN GATE", .text = "Attack 0, Sustain full, Release 0: on while held, off at once."},
    {.type = L_TARGET, .open = OPEN(F_ENV_AMP), .allow = LA_ENV_AMP, .n = 2, .t = {N(P_AMP_A, 31), {P_AMP_S, T_MIN, 121, 0}}, .title = "SOFT START",
     .text = "Attack near 90 ms, Sustain full: the note fades in, no click. BRASS SWELL starts so."},
    {.type = L_TARGET, .open = OPEN(F_ENV_AMP), .allow = LA_ENV_AMP, .n = 1, .t = {N(P_AMP_R, 88)}, .title = "LONG TAIL",
     .text = "Release near 2 s: let go and the note rings on. Pads and bells live here."},
};

/* ---- 8 The Filter Envelope ----------------------------------------------------------------------------------- */
#define LA_FENV (LA_ENV_FLT | LA(P_ENV_AMT) | LA(P_RES))
static const lstep_t CH8[] = {
    {.type = L_FOCUS, .focus = F_ENV_FLT, .allow = LA_FENV, .title = "THE FILTER ENVELOPE",
     .text = "Press ENV again for the Filter Envelope page (2 of 3): KNOB 1-4 shape the cutoff over time."},
    {.type = L_TARGET, .open = OPEN(F_ENV_FLT), .allow = LA_FENV, .n = 3, .t = {N(P_ENV_AMT, 42), N(P_FLT_A, 38), N(P_FLT_D, 45)},
     .title = "BRASS SWELL", .text = "Here: Attack near 160 ms, Decay near 270 ms. Then ENV twice, the Filter page: KNOB 2 (ENV AMOUNT) +65%."},
    {.type = L_TARGET, .open = OPEN(F_ENV_FLT), .allow = LA_FENV, .n = 4, .t = {N(P_RES, 96), N(P_ENV_AMT, 54), N(P_FLT_D, 33), MAXV(P_FLT_S, 3)},
     .title = "ACID SNAP",
     .text = "Here: Decay 100 ms, Sustain 0. ENV twice: KNOB 2 (ENV AMOUNT) +85%. HOME: KNOB 4 (RESONANCE) 75%. ACID 303."},
    {.type = L_TARGET, .open = OPEN(F_ENV_FLT), .allow = LA_FENV, .n = 2, .t = {N(P_FLT_S, 90), N(P_FLT_R, 70)}, .title = "THE FILTER'S RELEASE",
     .text = "KNOB 3 (SUSTAIN) about 70%, KNOB 4 (RELEASE) about 1 s. Let go: the brightness fades with the tail."},
    {.type = L_TARGET, .open = OPEN(F_FILTER), .allow = LA_FENV, .n = 1, .t = {N(P_ENV_AMT, -32)}, .title = "INVERTED DIP",
     .text = "Back on the Filter page: KNOB 2 (ENV AMOUNT) to -50%: the filter closes down on each note."},
};

/* ---- 9 LFO Waves --------------------------------------------------------------------------------------------- */
#define LA_LFOW (LA(P_LFO_WAVE) | LA(P_LFO_RATE) | LA(P_LFO_DEPTH))
static const lstep_t CH9[] = {
    {.type = L_OBSERVE, .allow = LA_LFOW, .title = "SINE",
     .text = "The LFO sweeps the cutoff up and down, smooth and even. Hold a note and listen."},
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOW, .n = 1, .t = {X(P_LFO_WAVE, LFO_TRI)}, .title = "TRIANGLE",
     .text = "Turn KNOB 3 (LFO WAVE) to TRI: straight lines and sharp turns."},
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOW, .n = 1, .t = {X(P_LFO_WAVE, LFO_SQR)}, .title = "SQUARE",
     .text = "KNOB 3 to SQUARE: the cutoff jumps between two places, like a trill."},
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOW, .n = 3, .t = {X(P_LFO_WAVE, LFO_SH), N(P_LFO_RATE, 103), N(P_LFO_DEPTH, 68)},
     .title = "SAMPLE AND HOLD", .text = "KNOB 3 to S&H, KNOB 1 (RATE) to 7 Hz, KNOB 2 (DEPTH) near 54%: random steps."},
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOW, .n = 2, .t = {N(P_LFO_RATE, 30), N(P_LFO_DEPTH, 20)}, .title = "RATE AND DEPTH",
     .text = "KNOB 1 is how fast, KNOB 2 how far. Try 0.35 Hz and 16%: a slow drift."},
};

/* ---- 10 LFO Destinations ------------------------------------------------------------------------------------- */
#define LA_LFOD (LA(P_LFO_DEST) | LA(P_LFO_RATE) | LA(P_LFO_DEPTH) | LA(P_CUTOFF) | LA(P_MODE) | LA(P_OSC1_WAVE))
static const lstep_t CH10[] = {
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOD, .n = 3, .t = {X(P_LFO_DEST, LFO_DEST_PITCH), N(P_LFO_RATE, 96), N(P_LFO_DEPTH, 15)},
     .title = "PITCH: VIBRATO", .text = "KNOB 4 (DEST) to PITCH, KNOB 1 near 5.5 Hz, KNOB 2 near 12%: vibrato."},
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOD, .n = 3, .t = {X(P_LFO_DEST, LFO_DEST_CUTOFF), N(P_CUTOFF, 68), N(P_LFO_DEPTH, 64)},
     .title = "CUTOFF: AUTO-WAH", .text = "KNOB 4 to CUTOFF, KNOB 2 (DEPTH) 50%; then HOME, KNOB 3 (CUTOFF) near 810 Hz: the filter wahs by itself."},
    {.type = L_TARGET, .open = OPEN(F_LFO), .allow = LA_LFOD, .n = 4,
     .t = {X(P_LFO_DEST, LFO_DEST_SHAPE), N(P_OSC1_WAVE, 127), N(P_LFO_RATE, 66), N(P_LFO_DEPTH, 45)},
     .title = "SHAPE: PULSE WIDTH", .text = "KNOB 4 to SHAPE, PRESETS to SQUARE, KNOB 1 1.6 Hz, KNOB 2 depth 35%: PWM SOLINA's motion."},
    {.type = L_TARGET, .allow = LA_LFOD, .n = 2, .t = {X(P_MODE, OSC_MODE_SYNC), X(P_LFO_DEST, LFO_DEST_SHAPE)},
     .title = "SHAPE IN SYNC", .text = "EDIT for the Oscillators page, KNOB 1 to SYNC: now SHAPE sweeps the sync by itself."},
    {.type = L_TARGET, .open = OPEN(F_OSC), .allow = LA_LFOD, .n = 3,
     .t = {X(P_MODE, OSC_MODE_XFM), X(P_LFO_DEST, LFO_DEST_SHAPE), N(P_LFO_DEPTH, 20)}, .title = "SHAPE IN X-FM",
     .text = "Here KNOB 1 (MODE) to X-FM; then LFO, KNOB 2 (DEPTH) near 16%: SHAPE moves the FM depth, it shimmers."},
};

/* ---- 11 Playing Styles --------------------------------------------------------------------------------------- */
#define LA_PLAY (LA(P_MONO) | LA(P_GLIDE))
static const lstep_t CH11[] = {
    {.type = L_DO, .event = EV_VOICES_FULL, .allow = LA_PLAY, .title = "SIX VOICES",
     .text = "Hold six keys, then a seventh: it takes the voice let go longest ago, or the oldest."},
    {.type = L_TARGET, .open = OPEN(F_VOICE), .allow = LA_PLAY, .n = 1, .t = {X(P_MONO, 1)}, .title = "MONO",
     .text = "KNOB 1 (VOICE) to MONO. Hold a key, play another, let it go: the held note comes back."},
    {.type = L_TARGET, .open = OPEN(F_VOICE), .flags = LF_SEQ, .allow = LA_PLAY, .n = 2, .t = {N(P_GLIDE, 80), X(P_MONO, 0)}, .title = "GLIDE",
     .text = "KNOB 2 (GLIDE) to about 125 ms: notes slide. Then KNOB 1 to POLY: it glides there too."},
    {.type = L_DO, .event = EV_RETRIGGER, .allow = LA_PLAY, .title = "RETRIGGER",
     .text = "KNOB 3 turns Retrigger on or off. Off: overlapping mono notes keep one envelope going."},
    {.type = L_DO, .event = EV_TRANSPOSE, .allow = LA_PLAY, .title = "OCTAVE AND TRANSPOSE",
     .text = "OCT+ moves the keys an octave; SEL + OCT+ a semitone. Try a transpose."},
};

/* ---- 12 Delay ------------------------------------------------------------------------------------------------ */
#define LA_DLY (LA(P_DLY_TIME) | LA(P_DLY_MIX))
static const lstep_t CH12[] = {
    {.type = L_FOCUS, .focus = F_DLY, .allow = LA_DLY, .title = "THE DELAY PAGE",
     .text = "Press FX for the Delay page: KNOB 1 time, KNOB 2 mix, KNOB 3 chorus. FX again: reverb."},
    {.type = L_TARGET, .open = OPEN(F_DLY), .allow = LA_DLY, .n = 2, .t = {N(P_DLY_TIME, 29), N(P_DLY_MIX, 64)}, .title = "SLAPBACK",
     .text = "KNOB 1 near 110 ms, KNOB 2 near 30%: one quick echo."},
    {.type = L_TARGET, .open = OPEN(F_DLY), .allow = LA_DLY, .n = 2, .t = {N(P_DLY_TIME, 72), N(P_DLY_MIX, 72)}, .title = "RHYTHMIC CASCADE",
     .text = "KNOB 1 near 215 ms, KNOB 2 near 34%: repeats bounce left and right, darker each time."},
    {.type = L_COMPARE, .allow = LA_DLY, .title = "DRY AND WET",
     .text = "Hold SEL and press FX: the dry pluck (A). Again: with the echo (B)."},
};

/* ---- 13 Chorus & Reverb -------------------------------------------------------------------------------------- */
#define LA_SPACE (LA(P_REV_SIZE) | LA(P_REV_MIX) | LA(P_CHORUS) | LA(P_DLY_MIX))
static const lstep_t CH13[] = {
    {.type = L_TARGET, .open = OPEN(F_REV), .allow = LA_SPACE, .n = 2, .t = {N(P_REV_SIZE, 32), N(P_REV_MIX, 42)}, .title = "STUDIO ROOM",
     .text = "On the Reverb page (FX 2), KNOB 1 near 25%, KNOB 2 near 20%: a small room around the sound."},
    {.type = L_TARGET, .open = OPEN(F_REV), .allow = LA_SPACE, .n = 2, .t = {N(P_REV_SIZE, 94), N(P_REV_MIX, 96)}, .title = "WARM HALL",
     .text = "KNOB 1 near 74%, KNOB 2 near 45%: WARM PAD's hall. Hold a chord."},
    {.type = L_TARGET, .allow = LA_SPACE, .n = 1, .t = {X(P_CHORUS, CHORUS_I)}, .title = "CHORUS I",
     .text = "Press FX for the Delay page, KNOB 3 (CHORUS) to I: slow and subtle, WARM PAD's."},
    {.type = L_TARGET, .open = OPEN(F_DLY), .flags = LF_SEQ, .allow = LA_SPACE, .n = 2, .t = {X(P_CHORUS, CHORUS_II), X(P_CHORUS, CHORUS_OFF)},
     .title = "CHORUS II", .text = "KNOB 3 to II: faster and deeper, PWM SOLINA's. Then OFF to hear what it added."},
    {.type = L_OBSERVE, .allow = LA_SPACE, .title = "YOUR SIGNATURE PATCH",
     .text = "Add a little delay (KNOB 2), then keep it: SAVE it to a U slot after the lesson."},
};

/* ---- 14 Patch Design Challenge ------------------------------------------------------------------------------- */
#define LA_ALL (~0ull & ~LA_BROWSE & ~LA_SAVE)
static const lstep_t CH14[] = {
    {.type = L_CHALLENGE, .flags = LF_PHONES, .allow = LA_ALL, .ref = 1, .title = "80S SUB BASS",
     .text = "Rebuild SUB BASS 80 from Init: triangle and sub, mono, a dark low-pass with a quick envelope."},
    {.type = L_CHALLENGE, .allow = LA_ALL, .ref = 8, .title = "DETUNED STRING PAD",
     .text = "Rebuild WARM PAD: two saws +18 c, LPF 12 near 1.1 kHz, slow attack and release, LFO on cutoff."},
    {.type = L_CHALLENGE, .allow = LA_ALL, .ref = 4, .title = "SYNC LEAD",
     .text = "Rebuild SYNC LEAD: sync, OSC 2 a fifth up, mono with glide, LPF 24 near 2.4 kHz, envelope up."},
    {.type = L_CHALLENGE, .allow = LA_ALL, .ref = 13, .title = "RANDOM STEPS",
     .text = "Rebuild S&H STEPPER: square and sub, resonant LPF 24 near 725 Hz, S&H on cutoff at 7 Hz."},
    {.type = L_CHALLENGE, .allow = LA_ALL, .ref = 15, .title = "WIND AND SURF",
     .text = "Rebuild WIND & SURF: noise alone, resonant BPF near 580 Hz, slow triangle LFO on cutoff."},
};

#define NSTEPS(a) ((uint8_t)(sizeof(a) / sizeof(a)[0]))
static const lchap_t CHAPTERS[] = {
    {"GETTING AROUND", 8, 0, 0, {{0, 0}}, NSTEPS(CH0), CH0},
    {"THE RAW WAVE", 0, OPEN(F_OSC), 4, {{P_OSC1_WAVE, 0}, {P_MIX, 0}, {P_CUTOFF, 127}, {P_REV_MIX, 0}}, NSTEPS(CH1), CH1},
    {"THE SECOND OSCILLATOR", 0, 0, 0, {{0, 0}}, NSTEPS(CH2), CH2},
    {"TUNING TWO OSCILLATORS", 0, 0, 1, {{P_MIX, 64}}, NSTEPS(CH3), CH3},
    {"OSCILLATOR MODES", 0, OPEN(F_OSC), 1, {{P_MIX, 64}}, NSTEPS(CH4), CH4},
    {"THE FILTER", 0, 0, 1, {{P_MIX, 64}}, NSTEPS(CH5), CH5},
    {"FILTER CHARACTER", 0, OPEN(F_FILTER), 3, {{P_MIX, 64}, {P_CUTOFF, 64}, {P_RES, 40}}, NSTEPS(CH6), CH6},
    {"THE AMP ENVELOPE", 0, OPEN(F_ENV_AMP), 2, {{P_MIX, 64}, {P_CUTOFF, 85}}, NSTEPS(CH7), CH7},
    {"THE FILTER ENVELOPE", 0, OPEN(F_FILTER), 4, {{P_MIX, 64}, {P_CUTOFF, 52}, {P_RES, 32}, {P_FTYPE, 0}}, NSTEPS(CH8), CH8},
    {"LFO WAVES", 0, OPEN(F_LFO), 5, {{P_LFO_DEST, LFO_DEST_CUTOFF}, {P_CUTOFF, 68}, {P_RES, 60}, {P_LFO_DEPTH, 64}, {P_LFO_RATE, 76}},
     NSTEPS(CH9), CH9},
    {"LFO DESTINATIONS", 8, OPEN(F_LFO), 5, {{P_LFO_DEPTH, 0}, {P_LFO_WAVE, LFO_SINE}, {P_DLY_MIX, 0}, {P_REV_MIX, 0}, {P_CHORUS, 0}},
     NSTEPS(CH10), CH10},
    {"PLAYING STYLES", 6, OPEN(F_VOICE), 2, {{P_MONO, 0}, {P_GLIDE, 0}}, NSTEPS(CH11), CH11},
    {"DELAY", 14, 0, 2, {{P_DLY_MIX, 0}, {P_REV_MIX, 0}}, NSTEPS(CH12), CH12},
    {"CHORUS AND REVERB", 8, OPEN(F_REV), 3, {{P_REV_MIX, 0}, {P_DLY_MIX, 0}, {P_CHORUS, CHORUS_OFF}}, NSTEPS(CH13), CH13},
    {"PATCH DESIGN CHALLENGE", 0, 0, 0, {{0, 0}}, NSTEPS(CH14), CH14},
};
#define NCHAPTERS ((uint32_t)(sizeof CHAPTERS / sizeof CHAPTERS[0]))

#endif
