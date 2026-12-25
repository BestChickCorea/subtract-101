/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101: the app. Controls per docs/design/master-design.md section 3: direct knobs plus the SEL layer, three
 * pages (Filter, Oscillators, Envelopes, LFO, Effects, Voice), A/B compare, the save flow, note latch. Part of fm1-base's unity build
 * (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope.
 * GLO settings (SEL + GLO), the Learning Hub (SEL + HOME). Not in this build yet: the Ear Trainer, ghost curves,
 * the spectrum, earcons, Zoom, View B. */
#include "fastmath.h"
#include "sub_engine.h"
#include "lessons.h"
#include "gen.h"
#include "cue.h"

/* --------------------------------------------------------------- themes --- */
/* GLO > THEME (Master Design v2.6): the screen's colours. Each theme pairs its values' hue with a target colour
 * across the wheel from it (amber and cyan, yellow and aqua, frost and orange), so a lesson's target never blends in.
 * The base's palette steps (C_LINE .. C_HI) are set here; the background and the bright accent are the app's own. */
typedef struct {
    const char *name;
    uint16_t bg, c[5], fg, ghost;
} theme_t;
static const theme_t THEMES[] = {
    {"AMBER", RGB(0, 0, 0), {RGB(34, 34, 40), RGB(74, 74, 82), RGB(150, 150, 158), RGB(232, 136, 30), RGB(255, 184, 70)},
     RGB(255, 255, 255), RGB(70, 205, 245)},
    {"HIGH CONTRAST", RGB(0, 0, 0), {RGB(64, 64, 64), RGB(120, 120, 120), RGB(235, 235, 235), RGB(255, 220, 0), RGB(255, 255, 60)},
     RGB(255, 255, 255), RGB(70, 205, 245)},
    {"GRUVBOX", RGB(29, 32, 33), {RGB(60, 56, 54), RGB(102, 92, 84), RGB(189, 174, 147), RGB(254, 128, 25), RGB(250, 189, 47)},
     RGB(251, 241, 199), RGB(142, 192, 124)},
    {"NORD", RGB(46, 52, 64), {RGB(59, 66, 82), RGB(76, 86, 106), RGB(170, 180, 196), RGB(150, 185, 220), RGB(136, 192, 208)},
     RGB(236, 239, 244), RGB(235, 150, 100)},
    {"SOLARIZED", RGB(0, 43, 54), {RGB(7, 54, 66), RGB(88, 110, 117), RGB(147, 161, 161), RGB(242, 128, 70), RGB(220, 170, 20)},
     RGB(253, 246, 227), RGB(42, 161, 152)},
    {"PHOSPHOR", RGB(0, 0, 0), {RGB(30, 40, 34), RGB(66, 86, 72), RGB(140, 160, 146), RGB(80, 220, 120), RGB(150, 255, 175)},
     RGB(235, 255, 240), RGB(235, 110, 230)},
};
#define NTHEMES (sizeof THEMES / sizeof THEMES[0])
#ifdef PLAT_HOST
/* (tests) Every piece of text drawn is checked: inside its strip (clipped otherwise), and not on top of another
 * piece of text in the same strip (overlapping). Counted from the last read of text_clip / text_overlap. */
static struct { int32_t x, y, w, h; } tb[96];
static uint32_t tbn, tb_clip, tb_over;
static void tb_begin(uint32_t w, uint32_t h, uint16_t bg)
{
    cv_begin(w, h, bg);
    tbn = 0;
}
static int32_t tb_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    int32_t w = text_w(f, s), h = f->h, i;
    if (*s && w > 0) {
        if (x < 0 || y < 0 || x + w > (int32_t)cv_w || y + h > (int32_t)cv_h) {
            tb_clip++;
            fprintf(stderr, "text clipped: \"%s\" at %d,%d (%dx%d) in a %ux%u strip\n", s, (int)x, (int)y, (int)w,
                    (int)h, (unsigned)cv_w, (unsigned)cv_h);
        }
        for (i = 0; i < (int32_t)tbn; i++) {   /* (a font's box holds empty space above and below its letters, and a
                                                * word's advance a gap after it: 2 px across and a third of the
                                                * shorter line down may touch) */
            int32_t ox = (x + w < tb[i].x + tb[i].w ? x + w : tb[i].x + tb[i].w) - (x > tb[i].x ? x : tb[i].x);
            int32_t oy = (y + h < tb[i].y + tb[i].h ? y + h : tb[i].y + tb[i].h) - (y > tb[i].y ? y : tb[i].y);
            int32_t mh = h < tb[i].h ? h : tb[i].h;
            if (ox > 2 && oy * 3 > mh) {
                tb_over++;
                fprintf(stderr, "text overlaps: \"%s\" at %d,%d, on text at %d,%d (%dx%d)\n", s, (int)x, (int)y,
                        (int)tb[i].x, (int)tb[i].y, (int)tb[i].w, (int)tb[i].h);
                break;
            }
        }
        if (tbn < 96u) {
            tb[tbn].x = x, tb[tbn].y = y, tb[tbn].w = w, tb[tbn].h = h;
            tbn++;
        }
    }
    return cv_text(x, y, f, s, c);
}
#define cv_begin tb_begin
#define cv_text tb_text
/* the contrast of two RGB565 colours (WCAG's ratio, x10) */
static float lin565(uint32_t v, uint32_t max)
{
    float c = (float)v / (float)max;
    return c <= 0.03928f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}
static float lum565(uint16_t c)
{
    return 0.2126f * lin565(c >> 11, 31u) + 0.7152f * lin565((c >> 5) & 63u, 63u) + 0.0722f * lin565(c & 31u, 31u);
}
static uint32_t contrast10(uint16_t a, uint16_t b)
{
    float la = lum565(a), lb = lum565(b);
    if (la < lb) {
        float t = la;
        la = lb, lb = t;
    }
    return (uint32_t)(10.0f * (la + 0.05f) / (lb + 0.05f));
}
#endif
static uint16_t th_bg, th_fg = 0xFFFFu, th_ghost = RGB(70, 205, 245);
#undef C_BLACK
#undef C_WHITE
#define C_BLACK th_bg                    /* (the background: black in most themes) */
#define C_WHITE th_fg                    /* (accent only: what is being touched / where we are) */
static void theme_set(uint32_t i)
{
    uint32_t k;
    const theme_t *t = &THEMES[i % NTHEMES];
    for (k = 0; k < 5u; k++)
        pal[k] = t->c[k];
    th_bg = t->bg;
    th_fg = t->fg;
    th_ghost = t->ghost;
}

#define SR 44117.647f                    /* the FM-1's measured rate (fm1-dev wiki: Audio Output) */
#define NUSER 64u                        /* U01-U64 */
#define NSLOTS (SUB_NFACTORY + NUSER)    /* F01-F64, then U01-U64 */
#define SET_MAGIC 0x53314D46u            /* "FM1S" settings record */

/* --------------------------------------------------------------- engine --- */
static PLAT_POOL sub_fxmem_t fxmem;      /* delay and reverb lines, chorus: ~91 KB in fm1-base's pool */
static sub_engine_t eng;
static float ren_l[APP_BLOCK], ren_r[APP_BLOCK];
static float gain_now;
static volatile uint8_t midi_ch_in;      /* GLO MIDI channel: 0 = omni, 1..16 (read in the render) */
static gen_t gen;                        /* the rhythm generator (gen.h): its clock runs in the render */
static cue_player_t cue;                 /* earcons and sonification (cue.h): mixed in after the synth */
static uint8_t gen_p[GEN_NP];            /* its settings, as the render reads them (a copy of set.gen) */
static volatile uint8_t gen_tempo = 110;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt, i, done = 0;
    int port;
    float gain = (float)master_q12 * (1.0f / 4096.0f) * 8300000.0f;
    while (plat_midi_in(&pkt, &port)) {      /* MIDI in, straight into the engine (this is its context) */
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24, ch = midi_ch_in;
        if (ch && st >= 0x80u && st < 0xF0u && (st & 0x0Fu) != ch - 1u)
            continue;                    /* another channel's */
        if ((st & 0xF0u) == 0x90u && d2)
            sub_note_on(&eng, (int32_t)d1, (int32_t)d2);
        else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u)
            sub_note_off(&eng, (int32_t)d1);
        else if ((st & 0xF0u) == 0xB0u && (d1 == 120u || d1 == 123u))
            sub_all_off(&eng);
    }
    while (done < n) {
        uint32_t len = n - done < APP_BLOCK ? n - done : APP_BLOCK;
        gen_audio(&gen, &eng, gen_p, gen_tempo, SR, len);
        sub_render(&eng, ren_l, ren_r, len);
        cue_render(&cue, ren_l, ren_r, len, SR, 0.12f);
        for (i = 0; i < len; i++) {
            gain_now += (gain - gain_now) * 0.004f;   /* MASTER glides: no step at a block's edge */
            lr[2u * (done + i)] = (int32_t)(ren_l[i] * gain_now);
            lr[2u * (done + i) + 1u] = (int32_t)(ren_r[i] * gain_now);
        }
        done += len;
    }
}

void app_panic(void) { sub_panic(&eng); }
void app_overload(void) { eng.shed = 1; }

/* ------------------------------------------------------- patches, settings --- */
typedef struct {
    uint32_t magic;
    uint8_t version;
    int8_t octave;                       /* -2..+2 */
    int8_t transpose;                    /* -12..+12 */
    uint8_t retrigger;
    uint8_t slot;                        /* the last patch played */
    /* GLO (v2.3; zero in an older record is each one's default) */
    uint8_t midi_ch;                     /* 0 = omni, 1..16: MIDI in heard on, and MIDI out sent on (omni: 1) */
    uint8_t local_off;                   /* 1: the keys only send MIDI, the synth plays only MIDI in */
    int8_t tune;                         /* Master Tune, cents -50..+50 (440 Hz +/-) */
    uint8_t dim;                         /* screen: 0 = 100 %, 1 = 75 %, 2 = 50 %, 3 = 25 % */
    uint8_t glow;                        /* unlit buttons: 0 = low, 1 = high, 2 = off */
    uint8_t focus_exit;                  /* 1: a page goes back to Home after 8 s with no turn or press */
    uint8_t rsv[1];
    /* v2: the Learning Hub's progress, a word a chapter: bit n = step n done, bit 15 = the chapter done */
    uint16_t progress[16];
    /* v3 (Master Design v2.6): the look, the ears, the rhythm generator */
    uint8_t theme;                       /* THEMES[] */
    uint8_t comfort;                     /* 1: ear comfort (softer top, no whistling resonance, -3 dB) */
    uint8_t rest;                        /* rest reminder: 0 off, 1 / 2 / 3 = after 20 / 30 / 45 min of playing */
    uint8_t tempo;                       /* the generator's tempo, BPM (40..240) */
    uint8_t gen[20];                     /* the generator's pages: GEN_* (zero: each one's default) */
    uint8_t lowmo;                       /* 1: Low-Motion (no live scope or spectrum, nothing pulses) */
    uint8_t earcons;                     /* 0 off, 1 detents only, 2 full */
    uint8_t sonify;                      /* 1: SEL held plays the page's curve as a pitch line */
    uint8_t zoom;                        /* 1: High-Contrast Zoom (large print) */
} settings_t;
#define SET_V1_SIZE 16u                  /* a v1 record (no progress): loaded, the progress zero */
#define SET_V2_SIZE 48u                  /* a v2 record (no look or generator): loaded, those at their defaults */
static settings_t set;
/* milliseconds from stamp t to now. A stamp taken after the frame read its clock (a later plat_ms(), or `| 1u` to
 * keep it non-zero) can be a millisecond or two AHEAD of now; plain unsigned now - t then wraps to about 4 billion
 * and reads as "long ago". Through the signed difference an early stamp counts as just now (0). */
static uint32_t ms_since(uint32_t now, uint32_t t)
{
    int32_t d = (int32_t)(now - t);
    return d > 0 ? (uint32_t)d : 0u;
}

static uint32_t remote_btn;              /* buttons held from USB (remote.h ACT_BUTTON), as if pressed on the panel */
static int32_t remote_enc[NE];           /* encoder turns from USB, taken by the next input() */
static uint8_t set_pending;              /* the settings record waits to be written until it is quiet (app_frame): a
                                          * 4 KiB erase stops the audio for about 17-18 ms. Only SAVE writes at once. */
static Patch_t user[NUSER];              /* U01-U32 in OBJ_USER, U33-U64 in OBJ_USER2 (2,048 bytes each) */

static Patch_t stored;                   /* the slot as saved: A */
static Patch_t cur;                      /* what plays and is edited: B (mirrors the engine's patch) */

/* earcons (GLO, Master Design 6): a tick at a knob's middle (DETENTS ONLY and FULL); with FULL a double tick at its
 * ends, a step up opening a page (down going Home), and a rising triad when a lesson's target is reached */
enum { EAR_DETENT, EAR_LIMIT, EAR_PAGE, EAR_HOME, EAR_DONE };
static void ear(uint32_t kind)
{
    static const float DET[1] = {2093.0f}, DET_ON[1] = {0}, DET_D[1] = {14};
    static const float LIM[2] = {1568.0f, 1568.0f}, LIM_ON[2] = {0, 70}, LIM_D[2] = {16, 16};
    static const float PG[2] = {880.0f, 1175.0f}, HM[2] = {1175.0f, 880.0f}, PG_ON[2] = {0, 70}, PG_D[2] = {60, 70};
    static const float DN[3] = {1047.0f, 1319.0f, 1568.0f}, DN_ON[3] = {0, 90, 180}, DN_D[3] = {110, 110, 220};
    if (!set.earcons || (kind != EAR_DETENT && set.earcons < 2u))
        return;
    switch (kind) {
    case EAR_DETENT: cue_notes(&cue, DET, DET_ON, DET_D, 1); break;
    case EAR_LIMIT: cue_notes(&cue, LIM, LIM_ON, LIM_D, 2); break;
    case EAR_PAGE: cue_notes(&cue, PG, PG_ON, PG_D, 2); break;
    case EAR_HOME: cue_notes(&cue, HM, PG_ON, PG_D, 2); break;
    default: cue_notes(&cue, DN, DN_ON, DN_D, 3); break;
    }
}

static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.version = 4;
    set.octave = 0;
    set.transpose = 0;
    set.retrigger = 1;
    set.slot = 0;
    set.midi_ch = 0;
    set.local_off = 0;
    set.tune = 0;
    set.dim = 0;
    set.glow = 0;
    set.focus_exit = 0;
    memset(set.progress, 0, sizeof set.progress);
    set.theme = set.comfort = set.rest = set.zoom = set.lowmo = set.earcons = set.sonify = 0;
    set.tempo = 110;
    memset(set.gen, 0, sizeof set.gen);
    gen_defaults(set.gen);
}

static void storage_load(void)
{
    uint32_t i;
    int n = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    if (n == (int)SET_V1_SIZE)           /* v1: no progress yet */
        memset(set.progress, 0, sizeof set.progress);
    if (n == (int)SET_V1_SIZE || n == (int)SET_V2_SIZE) {   /* v1, v2: no look, comfort or generator yet */
        set.theme = set.comfort = set.rest = set.zoom = set.lowmo = set.earcons = set.sonify = 0;
        set.tempo = 110;
        memset(set.gen, 0, sizeof set.gen);
        gen_defaults(set.gen);
        set.version = 3;
    }
    if (n > 0 && !gen_valid(set.gen))
        gen_defaults(set.gen);
    if (n > 0 && (set.theme >= NTHEMES || set.zoom > 1u || set.lowmo > 1u || set.earcons > 2u || set.sonify > 1u || set.comfort > 1u || set.rest > 3u || set.tempo < 40u || set.tempo > 240u))
        n = 0;                           /* (out of range: the defaults) */
    if ((n != (int)sizeof set && n != (int)SET_V1_SIZE && n != (int)SET_V2_SIZE) || set.magic != SET_MAGIC
        || set.octave < -2 || set.octave > 2 || set.transpose < -12 || set.transpose > 12 || set.slot >= NSLOTS
        || set.midi_ch > 16u || set.local_off > 1u || set.tune < -50 || set.tune > 50 || set.dim > 3u
        || set.glow > 2u || set.focus_exit > 1u)
        settings_defaults();
    {   /* U01-U32, then U33-U64; an older save (U01-U16, 1,024 bytes) fills the first 16. Whatever is missing or
         * fails its check becomes INIT SAW */
        int a = plat_store_load(OBJ_USER, user, 32u * sizeof user[0]), b;
        for (i = a > 0 ? (uint32_t)a / sizeof user[0] : 0u; i < 32u; i++)
            user[i].magic = 0;
        b = plat_store_load(OBJ_USER2, &user[32], 32u * sizeof user[0]);
        for (i = 32u + (b > 0 ? (uint32_t)b / sizeof user[0] : 0u); i < NUSER; i++)
            user[i].magic = 0;
    }
    for (i = 0; i < NUSER; i++)
        if (!sub_patch_valid(&user[i]))
            sub_patch_factory(0, &user[i]);
    if (set.version < 4u) {              /* v3 and older numbered U01 as slot 16; now F01-F64 come first */
        if (set.slot >= 16u)
            set.slot = (uint8_t)(set.slot - 16u + SUB_NFACTORY);
        set.version = 4;
    }
}

static void slot_patch(uint32_t slot, Patch_t *p)
{
    if (slot < SUB_NFACTORY)
        sub_patch_factory(slot, p);
    else
        *p = user[(slot - SUB_NFACTORY) % NUSER];
}

static void engine_load(const Patch_t *p)
{
    cur = *p;
    sub_post_patch(&eng, &cur);
}

static int edited(void)                  /* the edit differs from the slot as saved (CRC aside) */
{
    const uint8_t *a = (const uint8_t *)&cur, *b = (const uint8_t *)&stored;
    uint32_t i;
    for (i = 0; i < 62u; i++)
        if (a[i] != b[i])
            return 1;
    return 0;
}

static void apply_settings(void)         /* GLO's settings, into the engine and the platform */
{
    midi_ch_in = set.midi_ch;
    eng.tune = (float)set.tune * 0.01f;
    eng.retrigger = set.retrigger;
    eng.comfort = set.comfort;
    theme_set(set.theme);
    memcpy(gen_p, set.gen, GEN_NP);
    gen_tempo = set.tempo;
}

void app_init(void)
{
    sub_init(&eng, &fxmem, SR);
    storage_load();
    apply_settings();
    slot_patch(set.slot, &stored);
    engine_load(&stored);
}

/* --------------------------------------------------------------------- UI --- */
/* The pages (Master Design v2.5; their enum is in lessons.h). Home is the whole synth: the signal chain, live, and
 * KNOB 1-4 for the oscillator mix and the filter. Each button opens its own pages and never goes Home: pressed again it
 * moves to its next page (ENV: Filter, Filter Envelope, Amp Envelope; FX: Delay and Chorus, Reverb), or stays.
 * PRESETS is always OSC 1's wave, ALGORITHM OSC 2's; SEL changes no knob (it is a shift for buttons). */
enum { RETRIG = 102, NONE = -1 };        /* (RETRIG: the Voice page's retrigger, a setting, not the patch's) */
static const char *const PAGE_NAME[F_N] = {"HOME", "OSCILLATORS", "FILTER", "FILTER ENVELOPE", "AMP ENVELOPE", "LFO",
                                           "DELAY AND CHORUS", "REVERB", "VOICE", "ARPEGGIO", "CHORDS", "EUCLID",
                                           "TURING"};
static const char *const PAGE_BTN[F_N] = {"HOME", "EDIT", "ENV", "ENV", "ENV", "LFO", "FX", "FX", "SEQ",
                                          "ARP", "ARP", "ARP", "ARP"};
static const uint8_t PAGE_OF[F_N] = {1, 1, 1, 2, 3, 1, 1, 2, 1, 1, 2, 3, 4};    /* its place in its button's pages */
static const uint8_t PAGE_NN[F_N] = {1, 1, 3, 3, 3, 1, 2, 2, 1, 4, 4, 4, 4};    /* how many pages its button has */
static const int16_t PAGE_K[F_N][4] = {
    {P_MIX, P_DETUNE, P_CUTOFF, P_RES},
    {P_MODE, P_MOD_DEPTH, P_SEMI, P_SUB_OCT},
    {P_FTYPE, P_ENV_AMT, P_KEYTRACK, P_DRIVE},
    {P_FLT_A, P_FLT_D, P_FLT_S, P_FLT_R},
    {P_AMP_A, P_AMP_D, P_AMP_S, P_AMP_R},
    {P_LFO_RATE, P_LFO_DEPTH, P_LFO_WAVE, P_LFO_DEST},
    {P_DLY_TIME, P_DLY_MIX, P_CHORUS, NONE},
    {P_REV_SIZE, P_REV_MIX, NONE, NONE},
    {P_MONO, P_GLIDE, RETRIG, P_GAIN},
    {GEN_ID0 + GA_PAT, GEN_ID0 + GA_RATE, GEN_ID0 + GA_OCT, GEN_ID0 + GA_GATE},
    {GEN_ID0 + GC_PROG, GEN_ID0 + GC_VOICE, GEN_ID0 + GC_RHY, GEN_ID0 + GC_KEY},
    {GEN_ID0 + GE_STEPS, GEN_ID0 + GE_HITS, GEN_ID0 + GE_ROT, GEN_ID0 + GE_RATE},
    {GEN_ID0 + GT_LEN, GEN_ID0 + GT_CHANGE, GEN_ID0 + GT_RANGE, GEN_ID0 + GT_RATE},
};
/* what each part does, in plain words: shown under the page while you turn it (and said once by the reader) */
static const char *const PAGE_ABOUT[F_N] = {
    "The whole synth: sound flows left to right. The button under each block opens it.",
    "How the two oscillators work together, and how OSC 2 is tuned.",
    "The filter's character. Cutoff and resonance are on Home (KNOB 3 and 4).",
    "How the cutoff moves over each note, from key down to after you let go.",
    "How each note's volume moves, from key down to after you let go.",
    "A slow wave that moves the pitch, the cutoff or the shape by itself.",
    "Echoes that bounce left and right, and a chorus that thickens the sound.",
    "The room around the sound: its size, and how much of it you hear.",
    "How the keys play: six notes or one, sliding between them, and the level.",
    "The keys you hold, played one at a time in a pattern. PLAY starts it; hold some keys.",
    "A chord progression that plays itself. A key you play sets its key. PLAY starts it.",
    "Hits spread as evenly as they fit over the steps: the rhythms of the world. PLAY starts it.",
    "A melody that loops and slowly changes. CHANGE 0 locks it, more lets it wander. PLAY starts it."};
static const char *explain(int32_t id)
{
    static const char *const E[P_N] = {
        "OSC 1's shape. Sine is pure; triangle, saw and square add more and more harmonics.",
        "How much of each oscillator you hear: OSC 1 at the left, both in the middle, OSC 2 at the right.",
        "OSC 2's shape, or noise. Raise MIX on Home to hear it.",
        "Tunes OSC 2 in steps: a fifth (7) or an octave (12) above or below OSC 1.",
        "Tunes OSC 2 a little sharp or flat. The two drift and beat: a wider, moving sound.",
        "How the oscillators work together: side by side, sync, FM, or a square an octave down.",
        "How strong the mode is: the sync sweep, the FM depth or the sub's level. Nothing in MIX.",
        "The sub square one or two octaves down. Use headphones: the speaker can't play it.",
        "Which part the filter keeps: LPF the lows, BPF a band, HPF the highs.",
        "Where the filter cuts. Lower is darker and softer, higher is brighter.",
        "A peak at the cutoff. Higher makes the filter ring and whistle.",
        "How far the filter envelope moves the cutoff on each note. Below 0 it moves down.",
        "How much the cutoff follows the keys. Full: high notes stay as bright as low ones.",
        "Overdrives the sound before the filter: thicker, grittier and louder.",
        "The filter's steepness: 24 dB cuts harder than 12.",
        "Attack: how long a note takes to reach full volume after you press the key.",
        "Decay: how long the note then takes to fall to the sustain level.",
        "Sustain: the volume held while you keep the key down.",
        "Release: how long the note fades after you let go.",
        "Filter attack: how long the cutoff takes to move when a note starts.",
        "Filter decay: how long the cutoff then takes to settle at sustain.",
        "Filter sustain: where the cutoff stays while the key is held.",
        "Filter release: how long the cutoff takes to return after you let go.",
        "The LFO's shape: smooth sine, straight triangle, jumping square, or random steps.",
        "What the LFO moves: pitch (vibrato), cutoff (wah), or shape (pulse width, sync, FM).",
        "How fast the LFO moves, from a slow drift to a fast flutter.",
        "How far the LFO moves what it moves. At 0 it does nothing.",
        "Poly plays up to six notes at once; mono plays one, the last key held.",
        "How long each new note slides in pitch from the last one.",
        "The time between echoes.",
        "How loud the echoes are, and how long they keep repeating.",
        "The size of the room, from small and close to a large hall.",
        "How much of the room you hear.",
        "Thickens the sound with slowly moving copies of it: I is subtle, II deeper.",
        "The patch's overall level, to match it with your other sounds.",
        "Which part the filter keeps: LPF the lows, BPF a band, HPF the highs. 24 dB is steeper."};
    if (id == RETRIG)
        return "Mono only. On: each new note restarts the envelope. Off: notes slur into each other.";
    if (id >= GEN_ID0 && id < GEN_ID0 + GEN_NP) {
        static const char *const G[GEN_NP] = {"",
            "The order of the notes: up, down, up and down, random, or the order you played them.",
            "How fast it steps, in notes of the tempo: quarters to thirty-seconds; T is triplets.",
            "How many octaves the pattern climbs before it starts again.",
            "How long each note sounds, as a share of its step: short and plucky to legato.",
            "Which chords follow each other: pop, jazz, rock, doo-wop, epic, minor, sad pop, the blues.",
            "How each chord is built: three notes, a seventh added, spread out, or root and fifth.",
            "When the chords play in each bar: once, twice, on each beat, every eighth, off the beat, pushed.",
            "The progression's key. The last key you play sets it too.",
            "How long the pattern is, in steps.",
            "How many hits, spread as evenly as they fit. 3 of 8 is the tresillo.",
            "Turns the pattern, so it starts on a different step.",
            "How long each step is, in notes of the tempo.",
            "How many steps before the melody repeats.",
            "How often a note changes as it comes round. 0 locks the melody; more lets it wander.",
            "How many octaves the melody can use.",
            "How long each step is, in notes of the tempo."};
        return G[id - GEN_ID0];
    }
    return id >= 0 && id < (int32_t)P_N && E[id] ? E[id] : "";
}

static struct {
    char msg[2][28];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t focus;
    uint8_t sel_latched, sel_used, sel_down;
    uint32_t sel_tap_t;
    uint32_t sel_down_at;                /* SEL pressed at (held 1 s alone: the curve as sound) */
    uint32_t reads;                      /* the screen read aloud (tests) */
    uint8_t compare;                     /* 1: playing A (the stored patch); cur kept aside in keep */
    Patch_t keep;
    uint8_t saving, save_slot;
    char save_name[PATCH_NAME_LEN];       /* the name being given on the save screen (11 places, space-padded) */
    uint8_t name_pos;                    /* its cursor */
    uint8_t latch;                       /* note latch (ARP) */
    uint32_t latched[4];                 /* MIDI notes latched, a bit each */
    int8_t held_note[NKEYS];             /* the note each key started (octave changes don't strand it) */
    int32_t touched_enc;                 /* the last encoder turned, and when: its card lit */
    int32_t touched_id;                  /* what it turned (the Home chain's block, the explanation) */
    uint32_t played_ms, rest_t, quiet_ms; /* the rest reminder: time spent playing, the last look, quiet since */
    uint8_t gen_dirty;                   /* the generator's settings changed: saved when it stops or a page closes */
    uint8_t zoom_dirty;                  /* Zoom toggled in the Hub: saved when it closes */
    uint8_t last_locked;                 /* the last turn was refused: locked in the step (tests) */
    uint32_t tap_t;                      /* SEL + PLAY: the last tap (tap tempo) */
    uint64_t explained;                  /* explanations the reader has said, once each (1 << id; bit 63 retrigger) */
    uint32_t touched_at;
    uint32_t glo_down;
    uint8_t glo, glo_item;               /* the GLO settings page (SEL + GLO), and the setting picked */
    settings_t glo_was;                  /* the settings as the page opened: saved on leaving only if changed */
    uint32_t last_input;                 /* the last turn or press (page auto-exit) */
    uint8_t redraw;
} ui;

static int shift(void) { return ui.sel_down || ui.sel_latched; }
static void les_event(uint32_t ev);      /* the Learning Hub (below): something a lesson step may wait for */

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[64];
    for (i = 0; i < 27u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 27u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void slot_name(uint32_t slot, char *t)   /* "F09" / "U01" */
{
    uint32_t n = slot % SUB_NFACTORY + 1u;
    t[0] = slot < SUB_NFACTORY ? 'F' : 'U';
    t[1] = (char)('0' + n / 10u);
    t[2] = (char)('0' + n % 10u);
    t[3] = 0;
}

static void load_slot(uint32_t slot)
{
    char t[24];
    ui.compare = 0;
    set.slot = (uint8_t)slot;
    slot_patch(slot, &stored);
    engine_load(&stored);
    slot_name(slot, t);
    text_cat(t, " ");
    text_cat(t, stored.name);
    app_say(t, "");
}

/* ------------------------------------------------------- knobs to params --- */
static int32_t knob_param(uint32_t enc, int sh)
{
    (void)sh;                            /* (SEL changes no knob) */
    if (enc >= EN_K1 && enc <= EN_K4)
        return PAGE_K[ui.focus % F_N][enc - EN_K1];
    if (enc == EN_PRESET)                /* PRESETS and ALGORITHM: the two waves, on every page */
        return P_OSC1_WAVE;
    if (enc == EN_ALGO)
        return P_OSC2_WAVE;
    return NONE;
}

static void set_both(uint32_t id, int32_t v)   /* the edit and the engine's copy, a byte at a time */
{
    sub_param_set(&cur, id, v);
    sub_param_set(sub_edit_patch(&eng), id, v);
}


static void leave_compare(void)           /* any edit while hearing A goes back to B first */
{
    if (!ui.compare)
        return;
    ui.compare = 0;
    cur = ui.keep;
    sub_post_patch(&eng, &cur);
}

/* OSC2 is heard only through the mix (Mix, Sync, Sub modes); in X-FM it bends OSC1 even at mix 0 */
static int osc2_silent(uint32_t id)
{
    if (cur.osc_mix || cur.osc_mode == OSC_MODE_XFM)
        return 0;
    return id == P_DETUNE || id == P_SEMI || id == P_OSC2_WAVE || (id == P_MOD_DEPTH && cur.osc_mode == OSC_MODE_SYNC);
}

/* --------------------------------------------------------- GLO settings --- */
/* SEL + GLO opens the page; SELECT picks a setting, KNOB 1 changes it, HOME (or SEL + GLO) leaves and saves them,
 * only if something changed (one flash write). The keys keep playing, so Master Tune can be heard as it moves. */
enum { G_MIDI_CH, G_LOCAL, G_TUNE, G_TEMPO, G_THEME, G_ZOOM, G_LOWMO, G_EARCONS, G_SONIFY, G_GLOW, G_FOCUS_EXIT,
       G_COMFORT, G_REST, G_N };
/* (no Brightness: the FM-1 dims its backlight by switching PA2, which also enables the key and knob matrix, so a
 * dimmed screen made the knobs miss steps on a unit, 2026-12-11; fm1-base's plat_backlight. Until that is solved there,
 * the screen stays full; set.dim is kept, unused) */
static const char *const G_NAME[G_N] = {"MIDI CHANNEL", "LOCAL CONTROL", "MASTER TUNE", "TEMPO", "THEME", "ZOOM",
                                        "LOW-MOTION", "EARCONS", "SONIFY", "BUTTON GLOW",
                                        "PAGE AUTO-EXIT", "EAR COMFORT", "REST REMINDER"};

static const char *const G_ABOUT[G_N] = {   /* what each setting does, in plain words (under the list) */
    "The MIDI channel it listens and sends on. Omni hears every channel.",
    "Off: the keys only send MIDI, and only MIDI coming in plays the synth.",
    "Tunes the whole synth up or down, to match another instrument.",
    "The rhythm generator's speed. SEL + PLAY twice also taps it.",
    "The screen's colours. High Contrast is the easiest to read.",
    "Large print: a few things at a time. Holding GLO also turns it on or off.",
    "Nothing moves by itself: no live wave or spectrum, no pulsing; the screen changes only when you do.",
    "Short sounds: a tick at a knob's middle; with FULL also its ends, pages, and a lesson target reached.",
    "On: hold SEL a second to hear the page's curve as a rising and falling pitch.",
    "How brightly the buttons you can use glow when they are not lit.",
    "On: a page goes back Home by itself after 8 seconds untouched.",
    "For long sessions: a softer top end, no whistling resonance, a little quieter.",
    "Suggests a short break for your ears after that much playing."};

static void int_text(char *t, int32_t v, int plus)   /* appended */
{
    char d[8];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    while (*t)
        t++;
    if (v < 0)
        *t++ = '-';
    else if (plus && v > 0)
        *t++ = '+';
    do {
        d[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u && n < 7u);
    while (n)
        *t++ = d[--n];
    *t = 0;
}

static void glo_text(uint32_t i, char *t)          /* the setting's value, in words */
{
    static const char *const GLOW[3] = {"LOW", "HIGH", "OFF"};
    t[0] = 0;
    switch (i) {
    case G_MIDI_CH:
        if (set.midi_ch)
            int_text(t, set.midi_ch, 0);
        else
            text_cat(t, "OMNI");
        break;
    case G_LOCAL: text_cat(t, set.local_off ? "OFF" : "ON"); break;
    case G_TUNE: {
        int32_t hz10 = (int32_t)(4400.0f * fm_exp2f((float)set.tune * (1.0f / 1200.0f)) + 0.5f);
        int_text(t, set.tune, 1);
        text_cat(t, " c  ");
        int_text(t, hz10 / 10, 0);
        text_cat(t, ".");
        int_text(t, hz10 % 10, 0);
        text_cat(t, " Hz");
        break;
    }
    case G_GLOW: text_cat(t, GLOW[set.glow % 3u]); break;
    case G_THEME: text_cat(t, THEMES[set.theme % NTHEMES].name); break;
    case G_TEMPO: int_text(t, set.tempo, 0); text_cat(t, " BPM"); break;
    case G_COMFORT: text_cat(t, set.comfort ? "ON" : "OFF"); break;
    case G_ZOOM: text_cat(t, set.zoom ? "ON" : "OFF"); break;
    case G_LOWMO: text_cat(t, set.lowmo ? "ON" : "OFF"); break;
    case G_SONIFY: text_cat(t, set.sonify ? "ON" : "OFF"); break;
    case G_EARCONS: {
        static const char *const E[3] = {"OFF", "DETENTS ONLY", "FULL"};
        text_cat(t, E[set.earcons % 3u]);
        break;
    }
    case G_REST: {
        static const char *const R[4] = {"OFF", "AFTER 20 MIN", "AFTER 30 MIN", "AFTER 45 MIN"};
        text_cat(t, R[set.rest & 3u]);
        break;
    }
    default: text_cat(t, set.focus_exit ? "AFTER 8 S" : "OFF"); break;
    }
}

static void glo_say(void)
{
    char t[24];
    glo_text(ui.glo_item, t);
    app_say(G_NAME[ui.glo_item], t);
}

static void glo_open(void)
{
    ui.glo = 1;
    ui.glo_was = set;
    ui.focus = F_HOME;
    ui.saving = 0;
    ui.sel_latched = 0;
    app_say("SETTINGS", "SELECT: PICK  KNOB 1: CHANGE");
}

static void glo_close(void)
{
    ui.glo = 0;
    if (memcmp(&set, &ui.glo_was, sizeof set)) {
        set_pending = 1;
        app_say("SETTINGS", "SAVED");
    } else {
        app_say("SETTINGS", "CLOSED");
    }
}

static void glo_change(int32_t e)                 /* KNOB 1 on the page */
{
    int32_t d = e > 0 ? 1 : -1;
    if (ui.glo_item == G_LOCAL && d > 0 && !set.local_off) {   /* the notes the keys started, released first */
        uint32_t k, n;
        for (k = 0; k < NKEYS; k++)
            if (ui.keys >> k & 1u)
                sub_post_note(&eng, ui.held_note[k], 0);
        for (n = 0; n < 128u; n++)
            if (ui.latched[n >> 5] >> (n & 31u) & 1u)
                sub_post_note(&eng, (int32_t)n, 0);
    }
    switch (ui.glo_item) {
    case G_MIDI_CH: set.midi_ch = (uint8_t)clamp((int32_t)set.midi_ch + d, 0, 16); break;
    case G_LOCAL: set.local_off = (uint8_t)(d > 0); break;
    case G_TUNE: set.tune = (int8_t)clamp((int32_t)set.tune + e, -50, 50); break;
    case G_GLOW: {                       /* shown OFF, LOW, HIGH: stored 2, 0, 1 */
        static const uint8_t ORDER[3] = {2, 0, 1}, POS[3] = {1, 2, 0};
        set.glow = ORDER[clamp((int32_t)POS[set.glow % 3u] + d, 0, 2)];
        break;
    }
    case G_THEME: set.theme = (uint8_t)clamp((int32_t)set.theme + d, 0, (int32_t)NTHEMES - 1); break;
    case G_TEMPO: set.tempo = (uint8_t)clamp((int32_t)set.tempo + e, 40, 240); break;
    case G_COMFORT: set.comfort = (uint8_t)(d > 0); break;
    case G_ZOOM: set.zoom = (uint8_t)(d > 0); break;
    case G_LOWMO: set.lowmo = (uint8_t)(d > 0); break;
    case G_SONIFY: set.sonify = (uint8_t)(d > 0); break;
    case G_EARCONS: set.earcons = (uint8_t)clamp((int32_t)set.earcons + d, 0, 2); break;
    case G_REST: set.rest = (uint8_t)clamp((int32_t)set.rest + d, 0, 3); break;
    default: set.focus_exit = (uint8_t)(d > 0); break;
    }
    apply_settings();
    glo_say();
}

/* -------------------------------------------------------- Learning Hub --- */
/* SEL + HOME opens the Hub (docs/design/curriculum-design.md): SELECT picks a chapter, OCT+ starts it, HOME leaves.
 * In a lesson: OCT+ next (or skip), OCT- back, PLAY/STOP the step's reference sound, SEL + PLAY/STOP the step again,
 * SEL + FX compares with the chapter's start, HOME closes a page or SEL first and otherwise goes back to the Hub. Knobs the
 * step doesn't use are locked. Progress is saved when you leave the Hub, never during a step (a flash write is an
 * audible gap). The patch you had before is back when you leave. */
enum { HUB_OFF, HUB_MENU, HUB_LESSON, HUB_TRAIN };
#define NTIERS 3u                        /* the Ear Trainer's tiers: menu items after the chapters */
static void focus_set(uint8_t f);

static struct {
    uint8_t mode, item;                  /* HUB_*, the chapter picked in the menu */
    uint8_t ch, step, stage;             /* the lesson: chapter, step, target stage (LF_SEQ) */
    uint32_t hit_at, done_at;            /* on target since; step done at (0: not) */
    uint8_t said_on;                     /* "on target" said for this stage */
    uint8_t score;                       /* the last challenge score */
    Patch_t keep, keep_stored;           /* the patch, and the slot as saved, before the Hub */
    Patch_t start;                       /* the chapter's starting sound: FX compares with it (A) */
    uint8_t keep_slot;
    uint16_t prog_was[16];               /* progress as the Hub opened: saved on leaving only if changed */
    uint32_t ref_t0;                     /* the reference phrase: started at (0: not playing) */
    uint8_t ref_base, ref_two;           /* the phrase's lowest note; ref_two: then the same on your sound */
    uint8_t ref_mono[2];                 /* each part's patch is mono (one note at a time) */
    uint32_t ref_on, ref_off;            /* the phrase's notes started and ended (a bit each, 8 a part) */
    Patch_t ref;
    /* the Ear Trainer (Curriculum 4): a round's target, what it varied, attempts, the last score */
    uint8_t tier, attempt, pass, reveal, tr_ref;
    uint64_t tr_mask;
    Patch_t tgt;
    uint32_t rng;
} les;

static const lstep_t *les_step(void) { return &CHAPTERS[les.ch].s[les.step]; }

static int les_allowed(int32_t id)       /* may the step change this (a P_* or a macro)? */
{
    uint64_t a = les_step()->allow;
    return id >= 0 && id < 40 && (a >> id & 1u);
}

static uint32_t les_done_steps(uint32_t ch)
{
    uint32_t i, n = 0;
    for (i = 0; i < CHAPTERS[ch].ns; i++)
        n += set.progress[ch] >> i & 1u;
    return n;
}

static void les_say_long(const char *pre, const char *a, const char *b)   /* a step: shown, and spoken whole */
{
    char t[240];
    app_say(a, "");
    ui.msg_until = 0;                    /* (the lesson page shows the text itself) */
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, pre);
        text_cat(t, a);
        text_cat(t, ". ");
        {
            uint32_t lt = 0, lb = 0;     /* (no strlen on the device: bsp/chip/libc.c has mem* only) */
            while (t[lt])
                lt++;
            while (b[lb])
                lb++;
            if (lb < sizeof t - lt - 1u)
                text_cat(t, b);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static int les_target_ok(const lt_t *t)
{
    int32_t v = sub_param_get(&cur, t->p), d = v - t->v;
    switch (t->kind) {
    case T_EXACT: return d == 0;
    case T_MAX: return v <= t->v;
    case T_MIN: return v >= t->v;
    default: return (d < 0 ? -d : d) <= t->tol;
    }
}

/* the Ear Trainer's score (Curriculum 4.3), the patch against a factory patch, the FX left out */
#define SC_FX (LA(P_DLY_TIME) | LA(P_DLY_MIX) | LA(P_REV_SIZE) | LA(P_REV_MIX) | LA(P_CHORUS))
static uint32_t les_score_m(const Patch_t *me, const Patch_t *tg, uint64_t mask)   /* over the parameters in mask */
{
    static const struct { uint8_t p, w, discrete; } S[] = {
        {P_OSC1_WAVE, 3, 0}, {P_OSC2_WAVE, 3, 1}, {P_MODE, 3, 1}, {P_FTYPE, 3, 1},
        {P_CUTOFF, 2, 0}, {P_RES, 2, 0}, {P_ENV_AMT, 2, 0},
        {P_MIX, 1, 0}, {P_SEMI, 1, 1}, {P_DETUNE, 1, 0}, {P_MOD_DEPTH, 1, 0}, {P_SUB_OCT, 1, 1},
        {P_KEYTRACK, 1, 0}, {P_DRIVE, 1, 0},
        {P_AMP_A, 1, 0}, {P_AMP_D, 1, 0}, {P_AMP_S, 1, 0}, {P_AMP_R, 1, 0},
        {P_FLT_A, 1, 0}, {P_FLT_D, 1, 0}, {P_FLT_S, 1, 0}, {P_FLT_R, 1, 0},
        {P_LFO_WAVE, 1, 1}, {P_LFO_DEST, 1, 1}, {P_LFO_RATE, 1, 0}, {P_LFO_DEPTH, 1, 0},
        {P_MONO, 1, 1}, {P_GLIDE, 1, 0},
        {P_DLY_TIME, 1, 0}, {P_DLY_MIX, 1, 0}, {P_REV_SIZE, 1, 0}, {P_REV_MIX, 1, 0}, {P_CHORUS, 1, 1},
    };
    float sw = 0.0f, sd = 0.0f;
    uint32_t i;
    int osc2_heard = tg->osc_mix || tg->osc_mode == OSC_MODE_XFM;
    for (i = 0; i < sizeof S / sizeof S[0]; i++) {
        uint32_t p = S[i].p;
        const sub_param_t *d = sub_param(p);
        int32_t a = sub_param_get(me, p), b = sub_param_get(tg, p);
        float di;
        if (!(mask >> p & 1u))
            continue;
        if ((p == P_MOD_DEPTH && tg->osc_mode == OSC_MODE_MIX) || (p == P_SUB_OCT && tg->osc_mode != OSC_MODE_SUB)
            || ((p == P_OSC2_WAVE || p == P_SEMI || p == P_DETUNE) && !osc2_heard)
            || ((p == P_LFO_WAVE || p == P_LFO_DEST || p == P_LFO_RATE) && !tg->lfo_depth)
            || (p == P_GLIDE && !tg->voice_mono) || (p == P_DLY_TIME && !tg->delay_mix_fb)
            || (p == P_REV_SIZE && !tg->reverb_mix))
            continue;                    /* what the target doesn't use */
        if (S[i].discrete)
            di = a == b ? 0.0f : 1.0f;
        else
            di = fm_clampf((float)(a > b ? a - b : b - a) / (float)(d->max - d->min), 0.0f, 1.0f);
        sw += (float)S[i].w;
        sd += (float)S[i].w * di;
    }
    return sw > 0.0f ? (uint32_t)(100.0f * (1.0f - sd / sw) + 0.5f) : 100u;
}

static uint32_t les_score(const Patch_t *me, const Patch_t *tg)   /* a challenge: every sound parameter, no FX */
{
    return les_score_m(me, tg, ~SC_FX);
}

static void les_mask_fx(Patch_t *p)
{
    p->delay_mix_fb = 0;
    p->reverb_mix = 0;
    p->chorus_mode = CHORUS_OFF;
}

static void les_step_start(void)
{
    const lchap_t *c = &CHAPTERS[les.ch];
    const lstep_t *st = les_step();
    char t[24];
    uint32_t i;
    les.stage = 0;
    les.hit_at = les.done_at = 0;
    les.said_on = 0;
    les.score = 0;
    ui.compare = 0;
    if (st->type == L_CHALLENGE) {       /* each challenge starts from Init */
        Patch_t init;
        sub_patch_factory(0, &init);
        cur = init;
    }
    for (i = 0; i < st->no; i++)
        sub_param_set(&cur, st->o[i].p, st->o[i].v);
    engine_load(&cur);
    stored = st->type == L_CHALLENGE ? cur : les.start;   /* FX compares with the chapter's start (a challenge: Init) */
    if (st->open)
        focus_set((uint8_t)(st->open - 1u));
    t[0] = 0;
    text_cat(t, "STEP ");
    int_text(t, les.step + 1, 0);
    text_cat(t, " OF ");
    int_text(t, c->ns, 0);
    text_cat(t, ". ");
    les_say_long(t, st->title, st->text);
    if (st->flags & LF_PHONES)
        app_say("USE HEADPHONES", "THE SPEAKER LOSES THE LOW END");
    ui.redraw = 1;
}

static void les_chapter_start(uint32_t ch)
{
    const lchap_t *c = &CHAPTERS[ch];
    Patch_t p;
    uint32_t i, first = 0;
    les.ch = (uint8_t)ch;
    les.mode = HUB_LESSON;
    sub_patch_factory(c->patch, &p);
    for (i = 0; i < c->no; i++)
        sub_param_set(&p, c->o[i].p, c->o[i].v);
    cur = p;
    les.start = p;
    focus_set(c->open ? (uint8_t)(c->open - 1u) : F_HOME);
    while (first + 1u < c->ns && (set.progress[ch] >> first & 1u))   /* on from the first step not done */
        first++;
    if (set.progress[ch] >> 15 & 1u)
        first = 0;
    les.step = (uint8_t)first;
    les_step_start();
}

static uint32_t tr_stars(uint32_t t);
static const char *const TIER_NAME[NTIERS];

static void les_menu_say(void)
{
    char a[40], b[24];
    if (les.item >= NCHAPTERS) {         /* an Ear Trainer tier */
        b[0] = 0;
        int_text(b, (int32_t)tr_stars(les.item - NCHAPTERS), 0);
        text_cat(b, " STARS");
        app_say(TIER_NAME[les.item - NCHAPTERS], b);
        return;
    }
    a[0] = 0;
    text_cat(a, "CHAPTER ");
    int_text(a, les.item, 0);
    text_cat(a, " ");
    text_cat(a, CHAPTERS[les.item].title);
    b[0] = 0;
    if (set.progress[les.item] >> 15 & 1u) {
        text_cat(b, "DONE");
    } else {
        int_text(b, (int32_t)les_done_steps(les.item), 0);
        text_cat(b, " OF ");
        int_text(b, CHAPTERS[les.item].ns, 0);
        text_cat(b, " DONE");
    }
    app_say(a, b);
}

static void les_open(void)
{
    les.keep = cur;
    les.keep_stored = stored;
    les.keep_slot = set.slot;
    memcpy(les.prog_was, set.progress, sizeof les.prog_was);
    les.mode = HUB_MENU;
    ui.focus = F_HOME;
    ui.sel_latched = 0;
    gen.run = 0;                         /* (the generator stops: the Hub plays its own sounds) */
    ui.saving = 0;
    if (ui.compare) {
        cur = ui.keep;
        ui.compare = 0;
    }
    les.keep = cur;
    app_say("LEARNING HUB", "SELECT: CHAPTER  OCT+: START");
    ui.redraw = 1;
}

/* The reference: a short phrase rather than one held chord (fewer drones, less tiring): up the chord a note at a
 * time, then the chord. A mono patch plays the run and ends on the root. Twice for the Ear Trainer: the target, then
 * the same on your sound. */
static const struct { uint16_t on, off; uint8_t d; } REF_PH[7] = {
    {0, 170, 0}, {190, 360, 4}, {380, 550, 7}, {570, 740, 12}, {760, 1550, 0}, {760, 1550, 4}, {760, 1550, 7}};
#define REF_PART 2000u

static void ref_start(const Patch_t *p, uint32_t base, int two)
{
    les.ref_two = (uint8_t)two;
    les.ref_base = (uint8_t)base;
    les.ref_mono[0] = p->voice_mono;
    les.ref_mono[1] = cur.voice_mono;
    les.ref_on = les.ref_off = 0;
    sub_post_patch(&eng, p);
    les.ref_t0 = plat_ms() | 1u;
}

static void ref_tick(uint32_t t)          /* the phrase's notes due by t ms */
{
    uint32_t part, i;
    for (part = 0; part < (les.ref_two ? 2u : 1u); part++) {
        uint32_t t0 = part * REF_PART;
        if (t < t0)
            break;
        if (part == 1u && !(les.ref_on >> 31 & 1u)) {   /* the second part: your sound */
            les.ref_on |= 1u << 31;
            sub_post_patch(&eng, &cur);
            app_say("YOURS", "");
        }
        for (i = 0; i < 7u; i++) {
            uint32_t bit = 1u << (part * 8u + i);
            if (les.ref_mono[part] && i > 4u)
                continue;
            if (!(les.ref_on & bit) && t >= t0 + REF_PH[i].on) {
                les.ref_on |= bit;
                sub_post_note(&eng, les.ref_base + REF_PH[i].d, 100);
            }
            if ((les.ref_on & bit) && !(les.ref_off & bit) && t >= t0 + REF_PH[i].off) {
                les.ref_off |= bit;
                sub_post_note(&eng, les.ref_base + REF_PH[i].d, 0);
            }
        }
    }
}

static void les_ref_stop(void)
{
    uint32_t i;
    if (!les.ref_t0)
        return;
    for (i = 0; i < 16u; i++)            /* the notes still sounding end */
        if ((les.ref_on >> i & 1u) && !(les.ref_off >> i & 1u))
            sub_post_note(&eng, les.ref_base + REF_PH[i % 8u].d, 0);
    les.ref_t0 = 0;
    sub_post_patch(&eng, &cur);
}

static void les_close(void)              /* back to Free Synth: the patch from before, progress saved */
{
    les_ref_stop();
    les.mode = HUB_OFF;
    ui.focus = F_HOME;
    ui.compare = 0;
    cur = les.keep;
    stored = les.keep_stored;
    set.slot = les.keep_slot;
    sub_post_patch(&eng, &cur);
    if (memcmp(set.progress, les.prog_was, sizeof les.prog_was) || ui.zoom_dirty)
        set_pending = 1;
    ui.zoom_dirty = 0;
    app_say("LEARNING HUB", "CLOSED");
    ui.redraw = 1;
}

static void les_back_to_menu(void)
{
    les_ref_stop();
    les.item = les.mode == HUB_TRAIN ? (uint8_t)(NCHAPTERS + les.tier) : les.ch;
    les.mode = HUB_MENU;
    ui.focus = F_HOME;
    ui.compare = 0;
    if (memcmp(set.progress, les.prog_was, sizeof les.prog_was) || ui.zoom_dirty) {   /* kept at each chapter's
                                         * end, so turning off in the Hub loses at most the chapter open */
        set_pending = 1;
        memcpy(les.prog_was, set.progress, sizeof les.prog_was);
        ui.zoom_dirty = 0;
    }
    les_menu_say();
    ui.redraw = 1;
}

static void les_step_done(void)
{
    les.done_at = plat_ms();
    set.progress[les.ch] |= (uint16_t)(1u << les.step);
    ear(EAR_DONE);
    app_say("DONE", "");
    ui.redraw = 1;
}

static void les_next(int dir)            /* OCT+ / OCT-: a step on or back */
{
    const lchap_t *c = &CHAPTERS[les.ch];
    les_ref_stop();
    if (dir > 0 && les_step()->type == L_OBSERVE)   /* an observe step is done when you move on */
        set.progress[les.ch] |= (uint16_t)(1u << les.step);
    if (dir > 0 && les_step()->type == L_TARGET && les.hit_at &&   /* OCT+ while ON TARGET: done, not skipped */
        (!(les_step()->flags & LF_SEQ) || les.stage + 1u >= les_step()->n))
        set.progress[les.ch] |= (uint16_t)(1u << les.step);
    if (dir < 0) {
        if (les.step)
            les.step--;
        les_step_start();
        return;
    }
    if (les.step + 1u < c->ns) {
        les.step++;
        les_step_start();
        return;
    }
    if (les_done_steps(les.ch) == c->ns)
        set.progress[les.ch] |= 0x8000u;
    les_back_to_menu();
    if (set.progress[les.ch] & 0x8000u)
        app_say("CHAPTER DONE", CHAPTERS[les.ch].title);
    else {                               /* which step was passed by: the chapter opens there next time */
        char t[32];
        uint32_t i = 0;
        while (i + 1u < c->ns && (set.progress[les.ch] >> i & 1u))
            i++;
        t[0] = 0;
        text_cat(t, "STEP ");
        int_text(t, (int)(i + 1u), 0);
        text_cat(t, " LEFT: OPEN TO FINISH");
        app_say("END OF CHAPTER", t);
    }
}

static void les_event(uint32_t ev)       /* something happened that a DO step may be waiting for */
{
    const lstep_t *st;
    if (les.mode != HUB_LESSON || les.done_at)
        return;
    st = les_step();
    if (st->type == L_DO && st->event == ev)
        les_step_done();
}

static void les_ref_play(void)           /* PLAY/STOP: the step's sound, a short phrase */
{
    const lstep_t *st = les_step();
    uint32_t i, base = st->flags & LF_PHONES ? 48u : 60u;
    les_ref_stop();
    les.ref = stored;                    /* the step's start, with its targets reached */
    if (st->type == L_CHALLENGE) {
        sub_patch_factory(st->ref, &les.ref);
        les_mask_fx(&les.ref);
    } else if (st->type == L_TARGET) {
        for (i = 0; i < st->n; i++)
            sub_param_set(&les.ref, st->t[i].p, st->t[i].v);
    } else {
        les.ref = cur;
    }
    ref_start(&les.ref, base, 0);
    app_say(st->type == L_CHALLENGE ? "TARGET SOUND" : "REFERENCE", "");
}

static void les_tick(uint32_t now)
{
    {   /* a seventh note took a voice, wherever it came from (the engine counts: keys, MIDI in, a computer) */
        static uint32_t taken;
        if (eng.taken != taken) {
            taken = eng.taken;
            les_event(EV_VOICES_FULL);
        }
    }
    const lstep_t *st;
    if (les.ref_t0) {                    /* the reference phrase (ref_tick); then back to your sound */
        uint32_t t = ms_since(now, les.ref_t0);
        ref_tick(t);
        if (t >= (les.ref_two ? REF_PART + 1800u : 1800u)) {
            les.ref_t0 = 0;
            sub_post_patch(&eng, &cur);
        }
    }
    if (les.mode != HUB_LESSON)
        return;
    st = les_step();
    if (les.done_at) {
        if (ms_since(now, les.done_at) >= 800u)
            les_next(1);
        return;
    }
    if (st->type == L_FOCUS && ui.focus == st->focus)
        les_step_done();
    else if (st->type == L_TARGET) {
        int ok = 1;
        uint32_t i;
        if (st->flags & LF_SEQ)
            ok = les_target_ok(&st->t[les.stage]);
        else
            for (i = 0; i < st->n; i++)
                ok &= les_target_ok(&st->t[i]);
        if (!ok) {
            les.hit_at = 0;
            les.said_on = 0;
        } else if (!les.hit_at) {
            les.hit_at = now;
            if (!les.said_on) {
                app_say("ON TARGET", "HOLD IT");
                les.said_on = 1;
            }
            ui.redraw = 1;
        } else if (ms_since(now, les.hit_at) >= ((st->flags & LF_SEQ) && les.stage + 1u < st->n ? 600u : 1500u)) {
            if ((st->flags & LF_SEQ) && les.stage + 1u < st->n) {
                les.stage++;
                les.hit_at = 0;
                les.said_on = 0;
                app_say("GOOD", "NOW THE NEXT ONE");
            } else {
                les_step_done();
            }
        }
    }
}

/* a button in the Hub or a lesson: 1 = handled here */
static void tr_start(uint32_t tier);
static int tr_press(uint32_t b, int sh);

static int les_press(uint32_t b, int sh)
{
    const lstep_t *st;
    if (les.mode == HUB_TRAIN)
        return tr_press(b, sh);
    if (les.mode == HUB_MENU) {
        if (b == B_OCTUP && les.item >= NCHAPTERS)
            tr_start(les.item - NCHAPTERS);
        else if (b == B_OCTUP)
            les_chapter_start(les.item);
        else if (b == B_HOME)
            les_close();
        else if (b != B_SEL && b != B_ARP)
            app_say("LEARNING HUB", "OCT+ STARTS, HOME LEAVES");
        else
            return 0;
        return 1;
    }
    st = les_step();
    switch (b) {
    case B_HOME:
        if (ui.focus || ui.sel_latched || ui.saving) {   /* HOME closes what is open first */
            ui.focus = F_HOME;
            ui.sel_latched = 0;
            ui.saving = 0;
            app_say("HOME", "");
            les_event(EV_HOME);
        } else {
            les_back_to_menu();
        }
        return 1;
    case B_OCTDN:
    case B_OCTUP:
        if (st->event == EV_OCTAVE || st->event == EV_OCTAVE_RESET || st->event == EV_TRANSPOSE)
            return 0;                    /* this step is about the octave: the buttons do their own job */
        if (b == B_OCTUP && st->type == L_CHALLENGE && !les.done_at) {
            char t[24];
            Patch_t tg;
            sub_patch_factory(st->ref, &tg);
            les.score = (uint8_t)les_score(&cur, &tg);
            t[0] = 0;
            text_cat(t, "SCORE ");
            int_text(t, les.score, 0);
            text_cat(t, " %");
            if (les.score >= 85u) {
                les_step_done();
                app_say(t, "PASSED");
            } else {
                app_say(t, "85 % PASSES. KEEP GOING");
                ui.redraw = 1;
            }
            return 1;
        }
        les_next(b == B_OCTUP ? 1 : -1);
        return 1;
    case B_PLAY:
        if (sh) {
            les_say_long("", st->title, st->text);
            les_event(EV_READER);
        } else if (les.ref_t0) {
            les_ref_stop();
        } else {
            les_ref_play();
        }
        return 1;
    case B_GLO:                          /* SEL + GLO: the settings, over the lesson (HOME back); GLO held: Zoom */
        if (sh)
            return 0;
        ui.glo_down = plat_ms();
        return 1;
    case B_SAVE:
        if (!(st->allow & LA_SAVE)) {
            app_say("LOCKED IN THIS STEP", "");
            return 1;
        }
        return 0;
    default:                             /* (the page buttons always work: a step may need any page) */
        return 0;
    }
}

/* ---------------------------------------------------------- ghost curves --- */
/* In a lesson with targets, the footer draws the part of the sound the step is about: the target as a dotted ghost
 * (the patch with the step's targets reached), your sound as a solid line over it (Curriculum 2.3 "ghost curves",
 * drawn from the patch values, nothing rendered). */
#define C_GHOST th_ghost                /* the target, and only the target: across the wheel from the theme's hue */
enum { GH_NONE, GH_WAVE, GH_FILTER, GH_AMP, GH_FLT, GH_LFO, GH_TAIL, GH_GLIDE, GH_LEVEL };

static uint32_t ghost_kind(uint32_t p)
{
    switch (p) {
    case P_OSC1_WAVE: case P_MIX: case P_OSC2_WAVE: case P_SEMI: case P_DETUNE: case P_MODE: case P_MOD_DEPTH:
    case P_SUB_OCT:
        return GH_WAVE;
    case P_FMODE: case P_CUTOFF: case P_RES: case P_KEYTRACK: case P_DRIVE: case P_SLOPE: case P_FTYPE:
        return GH_FILTER;
    case P_AMP_A: case P_AMP_D: case P_AMP_S: case P_AMP_R:
        return GH_AMP;
    case P_FLT_A: case P_FLT_D: case P_FLT_S: case P_FLT_R: case P_ENV_AMT:
        return GH_FLT;
    case P_LFO_WAVE: case P_LFO_DEST: case P_LFO_RATE: case P_LFO_DEPTH:
        return GH_LFO;
    case P_DLY_TIME: case P_DLY_MIX: case P_REV_SIZE: case P_REV_MIX: case P_CHORUS:
        return GH_TAIL;
    case P_MONO: case P_GLIDE:
        return GH_GLIDE;
    case P_GAIN:
        return GH_LEVEL;
    default:
        return GH_NONE;
    }
}

static float gh_shape(uint32_t w, float ph)          /* one of the waves at phase 0..1, -1..1 (OSC2 / LFO order) */
{
    ph -= fm_floorf(ph);
    switch (w) {
    case 0: return fm_sin_turns(ph);
    case 1: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case 2: return 2.0f * ph - 1.0f;
    case 3: return ph < 0.5f ? 1.0f : -1.0f;
    default: {                                       /* noise: a fixed scatter, so it doesn't crawl */
        uint32_t h = (uint32_t)(ph * 997.0f) * 2654435761u;
        return (float)(h >> 16 & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f;
    }
    }
}

static float gh_osc1(const Patch_t *p, float ph)     /* OSC 1's morph: sine 0, tri 42, saw 85, square 127 */
{
    static const uint8_t AT[4] = {0, 42, 85, 127}, W[4] = {0, 1, 2, 3};
    uint32_t i = 0;
    float f;
    while (i < 2u && p->osc1_morph > AT[i + 1])
        i++;
    f = (float)(p->osc1_morph - AT[i]) / (float)(AT[i + 1] - AT[i]);
    return (1.0f - f) * gh_shape(W[i], ph) + f * gh_shape(W[i + 1], ph);
}

static float gh_wave(const Patch_t *p, float x)      /* one cycle of OSC 1 (two for the sub), as the mode makes it */
{
    float r2 = fm_exp2f(((float)p->osc2_semi + (float)p->osc2_detune * 0.01f) * (1.0f / 12.0f)), mix = p->osc_mix / 127.0f;
    float mod = p->osc_mod_depth / 127.0f, o1, o2, y;
    if (p->osc_mode == OSC_MODE_SYNC) {
        r2 *= fm_exp2f(mod * 3.0f);                  /* up to +36 semitones, restarted each OSC 1 cycle */
        o2 = gh_shape(p->osc2_wave, x * r2);
    } else {
        o2 = gh_shape(p->osc2_wave, x * r2);
    }
    if (p->osc_mode == OSC_MODE_XFM)
        o1 = gh_osc1(p, x + mod * o2);
    else
        o1 = gh_osc1(p, x);
    y = (1.0f - mix) * o1 + mix * o2;
    if (p->osc_mode == OSC_MODE_SUB)
        y = (y + mod * gh_shape(3, x * (p->sub_octave ? 0.25f : 0.5f))) / (1.0f + mod);
    return y;
}

static float gh_filter_db(const Patch_t *p, float x)  /* the filter's gain in dB at 20 Hz * 1000^x */
{
    float f = 20.0f * fm_exp2f(x * 9.9657842f), w = f / sub_cutoff_hz((float)p->filter_cutoff);
    float k = 2.0f - 1.97f * (float)p->filter_res / 127.0f, a = 1.0f - w * w, d2 = a * a + k * k * w * w, g2;
    switch (p->filter_mode) {
    case FILTER_BPF: g2 = k * k * w * w / d2; break;
    case FILTER_HPF: g2 = w * w * w * w / d2; break;
    default:
        g2 = 1.0f / d2;
        if (p->filter_slope)                         /* 24 dB: a plain stage before the resonant one */
            g2 /= a * a + 4.0f * w * w;
        break;
    }
    return 10.0f * fm_log2f(g2 + 1e-9f) * 0.30103f;
}

static float gh_env_ms(const Patch_t *p, int flt, float hold)   /* the contour's length */
{
    const uint8_t *e = flt ? &p->flt_attack : &p->amp_attack;
    return sub_env_ms(e[0]) + sub_env_ms(e[1]) + hold + sub_env_ms(e[3]);
}

static float gh_env(const Patch_t *p, int flt, float t, float hold)   /* the ADSR at t ms, the key held for hold */
{
    const uint8_t *e = flt ? &p->flt_attack : &p->amp_attack;
    float a = sub_env_ms(e[0]), d = sub_env_ms(e[1]), s = e[2] / 127.0f, r = sub_env_ms(e[3]), on = a + d + hold, lv;
    if (t < a)
        return t / a;
    if (t < on) {
        lv = s + (1.0f - s) * fm_expf(-4.6f * (t - a) / d);   /* 99 % of the way in the decay time */
        return lv;
    }
    lv = s + (1.0f - s) * fm_expf(-4.6f * (on - a) / d);
    return lv * fm_expf(-4.6f * (t - on) / r);
}

static float gh_lfo(const Patch_t *p, float x)       /* one second of the LFO, scaled by its depth */
{
    float cyc = fm_minf(sub_lfo_hz((float)p->lfo_rate), 12.0f), ph = x * cyc, v;
    if (p->lfo_wave == LFO_SH) {                     /* a fixed random step each cycle */
        uint32_t h = ((uint32_t)ph + 7u) * 2654435761u;
        v = (float)(h >> 16 & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f;
    } else {
        static const uint8_t W[3] = {0, 1, 3};
        v = gh_shape(W[p->lfo_wave % 3u], ph);
    }
    return v * (float)p->lfo_depth / 127.0f;
}

static float gh_tail(const Patch_t *p, float t)      /* the echoes and the reverb over 1.5 s after a short note */
{
    float dt = sub_delay_ms((float)p->delay_time), wet = 0.6f * p->delay_mix_fb / 127.0f, fb = 0.65f * p->delay_mix_fb / 127.0f;
    float rv = 0.6f * p->reverb_mix / 127.0f * fm_expf(-t / (200.0f + 12.0f * (float)p->reverb_size)), y = 0.0f;
    float n = t / dt;
    if (n >= 1.0f && n - fm_floorf(n) < 0.12f)       /* an echo: a bar at each repeat */
        y = wet * fm_powf(fb, fm_floorf(n) - 1.0f);
    return fm_maxf(y, rv);
}

static float gh_glide(const Patch_t *p, float t)     /* a fifth up, legato, over 400 ms: where the pitch is */
{
    float g = sub_glide_ms((float)p->glide_time);
    if (t < 100.0f)
        return 0.0f;
    if (g < 1.0f)
        return 1.0f;
    return 1.0f - fm_expf(-4.6f * (t - 100.0f) / g);
}

static float gh_value(uint32_t kind, const Patch_t *p, float x, float scale)   /* -1..1 (or 0..1) at x 0..1 */
{
    switch (kind) {
    case GH_WAVE: return gh_wave(p, x);
    case GH_FILTER: return fm_clampf((gh_filter_db(p, x) + 24.0f) / 36.0f, 0.0f, 1.0f);
    case GH_AMP: return gh_env(p, 0, x * scale, 0.25f * scale);
    case GH_FLT: {
        float e = gh_env(p, 1, x * scale, 0.25f * scale) * (float)p->filter_env_amt / 64.0f;
        return 0.5f + 0.5f * e;
    }
    case GH_LFO: return gh_lfo(p, x);
    case GH_TAIL: {                                  /* in dB (-48 .. 0), so every echo shows, as it is heard */
        float v = gh_tail(p, x * 1500.0f);
        return v > 0.004f ? 1.0f + fm_log2f(v * (1.0f / 0.6f)) * 6.0206f / 48.0f : 0.0f;
    }
    case GH_GLIDE: return gh_glide(p, x * 400.0f);
    default: return 0.0f;
    }
}

static void gh_plot(uint32_t kind, const Patch_t *p, float scale, uint16_t col, int dotted, int32_t y0, int32_t h)
{
    int bip = kind == GH_WAVE || kind == GH_LFO;     /* around the middle, or up from the floor */
    int32_t x, prev = -1, mid = y0 + h / 2, amp = h / 2 - 2, floor = y0 + h - 2;
    for (x = 0; x < 232; x++) {
        float v = gh_value(kind, p, (float)x / 231.0f, scale);
        int32_t y = bip ? mid - (int32_t)(fm_clampf(v, -1.0f, 1.0f) * (float)amp)
                        : floor - (int32_t)(fm_clampf(v, 0.0f, 1.0f) * (float)(h - 4));
        if (prev >= 0 && (!dotted || (x & 3) < 2))
            cv_line(3 + x, prev, 4 + x, y, col);
        prev = y;
    }
}

static void draw_curve(uint32_t kind, const Patch_t *g, int32_t y0, int32_t h)   /* g: the ghost, or 0 */
{
    float scale = 1.0f;
    if (kind == GH_AMP || kind == GH_FLT) {          /* one time scale for both, the longer one */
        scale = gh_env_ms(&cur, kind == GH_FLT, 0.0f);
        if (g)
            scale = fm_maxf(scale, gh_env_ms(g, kind == GH_FLT, 0.0f));
        scale *= 1.33f;
    }
    if (kind == GH_LEVEL) {                          /* the level: bars, the target's dotted */
        int32_t wc = 4 + (int32_t)cur.master_gain * 228 / 127, x;
        if (g)
            for (x = 4; x < 4 + (int32_t)g->master_gain * 228 / 127; x += 4)
                cv_rect(x, y0 + h / 2 - 12, 2, 10, C_GHOST);
        cv_rect(4, y0 + h / 2 + 2, wc - 4, 10, C_WHITE);
        return;
    }
    if (kind == GH_WAVE || kind == GH_LFO)
        cv_line(3, y0 + h / 2, 235, y0 + h / 2, C_LINE);
    if (g)
        gh_plot(kind, g, scale, C_GHOST, 1, y0, h);
    gh_plot(kind, &cur, scale, g ? C_WHITE : C_HI, 0, y0, h);
}

static void wrap_draw(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, int32_t lh, uint32_t maxl,
                      const char *s, uint16_t col);
/* ---------------------------------------------------------- Ear Trainer --- */
/* Curriculum 4: a sound is dealt from Init; you rebuild it by ear. PLAY/STOP plays the target, then yours; OCT+
 * checks (three tries); 85 % earns a star and unlocks the comparison; after three, the target is shown and said.
 * OCT- deals another. The scope and curves stay hidden until then: the ears do the work. */
static const char *const TIER_NAME[NTIERS] = {"EAR TRAINER: ONE THING", "EAR TRAINER: TWO OR THREE",
                                              "EAR TRAINER: WHOLE PATCH"};
static const float TR_MS[5] = {5.0f, 30.0f, 150.0f, 600.0f, 2000.0f};

static uint32_t tr_stars(uint32_t t) { return set.progress[15] >> (5u * t) & 31u; }   /* 5 bits a tier */

static uint32_t tr_rand(uint32_t n)
{
    les.rng = les.rng * 1664525u + 1013904223u;
    return (les.rng >> 16) % n;
}

static uint8_t tr_env(float ms)          /* the byte for a time (the envelope curve, inverted) */
{
    return (uint8_t)(127.0f * fm_powf((ms - 1.0f) / 5999.0f, 1.0f / 3.0f) + 0.5f);
}

static uint8_t tr_cut(float hz)          /* the byte for a cutoff */
{
    return (uint8_t)(127.0f * fm_log2f(hz / 20.0f) / 9.9657842f + 0.5f);
}

static void tr_deal(void)                /* a new round in the current tier */
{
    static const int8_t DET[5] = {0, 7, -7, 15, -15}, SEMI[5] = {-12, -7, 0, 7, 12};
    static const uint8_t RES[4] = {0, 40, 80, 110}, DEPTH[4] = {32, 64, 96, 120}, RATE[4] = {30, 55, 76, 96};
    Patch_t s, g;
    uint32_t k, tries = 0;
    les_ref_stop();
    ui.focus = F_HOME;                   /* every round starts on Home */
    sub_patch_factory(0, &s);
    do {
        g = s;
        switch (les.tier) {
        case 0:
            k = tr_rand(8);
            les.tr_mask = 0;
            switch (k) {
            case 0: { static const uint8_t W[3] = {0, 42, 127}; g.osc1_morph = W[tr_rand(3)]; les.tr_mask = LA(P_OSC1_WAVE); break; }
            case 1: { static const uint8_t W[4] = {0, 1, 3, 4}; s.osc_mix = 127; g = s; g.osc2_wave = W[tr_rand(4)]; les.tr_mask = LA(P_OSC2_WAVE); break; }
            case 2: s.filter_cutoff = 70; s.filter_res = 40; g = s; sub_param_set(&g, P_FTYPE, 1 + (int32_t)tr_rand(3)); les.tr_mask = LA(P_FTYPE); break;
            case 3: g.filter_cutoff = tr_cut(200.0f * fm_exp2f((float)tr_rand(13) / 3.0f)); les.tr_mask = LA(P_CUTOFF); break;
            case 4: s.filter_cutoff = 70; g = s; g.filter_res = (uint8_t)(32u * (1u + tr_rand(3)) + 8u); les.tr_mask = LA(P_RES); break;
            case 5: g.amp_attack = tr_env(TR_MS[2 + tr_rand(3)]); g.amp_release = tr_env(TR_MS[2 + tr_rand(3)]);
                les.tr_mask = LA(P_AMP_A) | LA(P_AMP_R); break;
            case 6: s.lfo_depth = 64; s.lfo_dest = LFO_DEST_CUTOFF; s.filter_cutoff = 70; s.lfo_rate = 76; g = s;
                g.lfo_wave = (uint8_t)(1u + tr_rand(3)); les.tr_mask = LA(P_LFO_WAVE); break;
            default: s.lfo_depth = 48; s.lfo_rate = 90; s.filter_cutoff = 80; g = s;
                g.lfo_dest = (uint8_t)(1u + tr_rand(2)); les.tr_mask = LA(P_LFO_DEST); break;
            }
            break;
        case 1:
            k = tr_rand(4);
            switch (k) {
            case 0: s.osc_mix = 64; s.filter_cutoff = 85; g = s; g.osc2_detune = DET[tr_rand(5)]; g.osc2_semi = SEMI[tr_rand(5)];
                g.filter_res = RES[tr_rand(4)]; les.tr_mask = LA(P_DETUNE) | LA(P_SEMI) | LA(P_RES); break;
            case 1: s.osc_mix = 64; g = s; g.osc_mode = (uint8_t)(1u + tr_rand(3)); g.osc_mod_depth = DEPTH[tr_rand(4)];
                les.tr_mask = LA(P_MODE) | LA(P_MOD_DEPTH); break;
            case 2: s.filter_cutoff = 50; s.filter_res = 40; g = s;
                g.amp_attack = tr_env(TR_MS[tr_rand(4)]); g.amp_decay = tr_env(TR_MS[1 + tr_rand(4)]);
                g.amp_sustain = (uint8_t)(tr_rand(3) * 63u); g.amp_release = tr_env(TR_MS[1 + tr_rand(4)]);
                g.flt_attack = tr_env(TR_MS[tr_rand(4)]); g.flt_decay = tr_env(TR_MS[1 + tr_rand(4)]);
                g.flt_sustain = (uint8_t)(tr_rand(3) * 63u); g.flt_release = tr_env(TR_MS[1 + tr_rand(4)]);
                { static const int8_t AMT[3] = {-32, 24, 48}; g.filter_env_amt = AMT[tr_rand(3)]; }
                les.tr_mask = LA_ENV_AMP | LA_ENV_FLT | LA(P_ENV_AMT); break;
            default: s.lfo_depth = 64; s.filter_cutoff = 70; g = s; g.lfo_wave = (uint8_t)tr_rand(4);
                g.lfo_dest = (uint8_t)tr_rand(3); g.lfo_rate = RATE[tr_rand(4)];
                les.tr_mask = LA(P_LFO_WAVE) | LA(P_LFO_DEST) | LA(P_LFO_RATE); break;
            }
            break;
        default:
            les.tr_ref = (uint8_t)(1u + tr_rand(15));                /* F02..F16, FX and all */
            sub_patch_factory(les.tr_ref, &g);
            les.tr_mask = ~0ull;
            break;
        }
    } while (les_score_m(&s, &g, les.tr_mask) >= 80u && ++tries < 20u);   /* (far enough from where you start) */
    les.tgt = g;
    les.start = s;
    cur = s;
    engine_load(&cur);
    stored = s;                          /* FX compares with where you started */
    ui.compare = 0;
    les.attempt = les.pass = les.reveal = 0;
    les.score = 0;
    app_say("NEW SOUND", "PLAY: LISTEN  OCT+: CHECK");
    ui.redraw = 1;
}

static void tr_start(uint32_t tier)
{
    les.mode = HUB_TRAIN;
    les.tier = (uint8_t)tier;
    les.rng ^= plat_ms() * 2654435761u + 1u;
    focus_set(F_HOME);
    tr_deal();
}

static void tr_say_target(void)          /* the target, spoken: the patch's name, or each value it varied */
{
    char t[240], v[20];
    uint32_t p, n = 0;
    t[0] = 0;
    text_cat(t, "THE TARGET: ");
    if (les.tier == 2u) {
        text_cat(t, les.tgt.name);
    } else {
        for (p = 0; p < P_N; p++) {
            if (!(les.tr_mask >> p & 1u) || p == P_FMODE || p == P_SLOPE)
                continue;
            if (n++)
                text_cat(t, ", ");
            text_cat(t, sub_param(p)->name);
            text_cat(t, " ");
            sub_param_text(p, sub_param_get(&les.tgt, p), v, sizeof v);
            text_cat(t, v);
        }
    }
    if (ann_on())
        ann_say(t, 0, ANN_NOW);
}

static int32_t param_page(int32_t id, int *sel);
static void tr_show_page(void);
static void tr_check(void)
{
    char t[24];
    les.attempt++;
    les.score = (uint8_t)les_score_m(&cur, &les.tgt, les.tr_mask);
    t[0] = 0;
    text_cat(t, "SCORE ");
    int_text(t, les.score, 0);
    text_cat(t, " %");
    if (les.score >= 85u) {
        les.pass = les.reveal = 1;
        if (tr_stars(les.tier) < 31u)
            set.progress[15] = (uint16_t)(set.progress[15] + (1u << (5u * les.tier)));
        app_say(t, "A STAR. OCT+: ANOTHER");
    } else if (les.attempt >= 3u) {
        les.reveal = 1;
        tr_show_page();
        app_say(t, "HERE IS THE TARGET");
        tr_say_target();
    } else {
        app_say(t, les.attempt == 1u ? "TWO TRIES LEFT" : "ONE TRY LEFT");
    }
    ui.redraw = 1;
}

static int tr_press(uint32_t b, int sh)
{
    switch (b) {
    case B_HOME:
        if (ui.focus || ui.sel_latched) {
            ui.focus = F_HOME;
            ui.sel_latched = 0;
            app_say("HOME", "");
        } else {
            les_back_to_menu();
        }
        return 1;
    case B_OCTUP:
        if (les.reveal)
            tr_deal();
        else
            tr_check();
        return 1;
    case B_OCTDN:
        tr_deal();
        return 1;
    case B_PLAY:
        if (sh) {
            char a[28];
            a[0] = 0;
            text_cat(a, "TRY ");
            int_text(a, les.attempt + (les.reveal ? 0 : 1), 0);
            text_cat(a, " OF 3");
            app_say(TIER_NAME[les.tier], a);
        } else if (les.ref_t0) {
            les_ref_stop();
        } else {
            les.ref = les.tgt;
            ref_start(&les.ref, les.tgt.voice_mono || les.tgt.category == 1u ? 48u : 60u, 1);
            app_say("TARGET", "");
        }
        return 1;
    case B_GLO:
        if (sh)
            app_say("SETTINGS", "NOT IN THE EAR TRAINER");
        else
            ui.glo_down = plat_ms();
        return 1;
    case B_SAVE:
        app_say("SAVE", "NOT IN THE EAR TRAINER");
        return 1;
    default:
        return 0;
    }
}

static uint32_t wrap_do(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, int32_t lh, uint32_t maxl,
                        const char *s, uint16_t col, int draw)   /* words wrapped to width w; the lines it takes */
{
    char line[64];
    uint32_t n = 0, lines = 0;
    while (*s && lines < maxl) {
        const char *e = s;
        uint32_t m = n, k;
        while (*e == ' ')
            e++;
        if (n)
            line[m++] = ' ';
        for (k = 0; e[k] && e[k] != ' ' && m < sizeof line - 1u; k++)
            line[m++] = e[k];
        line[m] = 0;
        if (n && text_w(f, line) > w) {  /* the word goes on the next line */
            line[n] = 0;
            if (draw)
                cv_text(x, y + (int32_t)lines * lh, f, line, col);
            lines++;
            n = 0;
            continue;
        }
        n = m;
        s = e + k;
    }
    if (n && lines < maxl) {
        line[n] = 0;
        if (draw)
            cv_text(x, y + (int32_t)lines * lh, f, line, col);
        lines++;
    }
    if (*s)                              /* (more than maxl lines: it does not fit) */
        lines = maxl + 1u;
    return lines;
}

static void wrap_draw(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, int32_t lh, uint32_t maxl,
                      const char *s, uint16_t col)
{
    (void)wrap_do(x, y, w, f, lh, maxl, s, col, 1);
}

/* Zoom's text: the largest face in which the words fit the box (23, 15, 12 or 10 px), wrapped at word ends */
static void fit_draw(int32_t x, int32_t y, int32_t w, int32_t h, const char *s, uint16_t col)
{
    static const felucca_font_t *const F[4] = {&FONT_M, &FONT_S, &FONT_XS, &FONT_T};
    static const int32_t LH[4] = {25, 18, 15, 12};
    uint32_t i;
    for (i = 0; i < 3u; i++) {
        uint32_t maxl = (uint32_t)(h / LH[i]);
        if (maxl && wrap_do(x, y, w, F[i], LH[i], maxl, s, col, 0) <= maxl)
            break;
    }
    wrap_draw(x, y, w, F[i], LH[i], (uint32_t)(h / LH[i]), s, col);
}

/* -------------------------------------------------------------- the page --- */
/* One view for Free Synth, lessons and the Ear Trainer: the page's name, PRESETS and ALGORITHM, the page's curve,
 * and the four knob cells. In a lesson (or a trainer round once shown), a target has a cyan border and value. */
static uint32_t page_curve(void)
{
    static const uint8_t K[F_N] = {GH_NONE, GH_WAVE, GH_FILTER, GH_FLT, GH_AMP, GH_LFO, GH_TAIL, GH_TAIL, GH_GLIDE,
                                   GH_NONE, GH_NONE, GH_NONE, GH_NONE};
    return K[ui.focus % F_N];
}

static int target_of(int32_t id, int32_t *v)    /* the step's (or the round's, once shown) target for id */
{
    uint32_t i;
    if (id < 0 || id >= (int32_t)P_N)
        return 0;
    if (les.mode == HUB_LESSON) {
        const lstep_t *st = les_step();
        if (st->type != L_TARGET)
            return 0;
        for (i = 0; i < st->n; i++)
            if ((!(st->flags & LF_SEQ) || i == les.stage) && st->t[i].p == (uint32_t)id) {
                *v = st->t[i].v;
                return st->t[i].kind == T_MAX ? 2 : st->t[i].kind == T_MIN ? 3 : 1;
            }
        return 0;
    }
    if (les.mode == HUB_TRAIN && les.reveal && (les.tr_mask >> id & 1u)) {
        *v = sub_param_get(&les.tgt, (uint32_t)id);
        return 1;
    }
    return 0;
}

static int ghost_patch(Patch_t *g)       /* the target as a patch: yours with the targets reached */
{
    uint32_t i;
    if (les.mode == HUB_TRAIN) {
        if (!les.reveal)
            return 0;
        *g = les.tgt;
        return 1;
    }
    if (les.mode != HUB_LESSON || les_step()->type != L_TARGET)
        return 0;
    *g = cur;
    for (i = 0; i < les_step()->n; i++)
        if (!(les_step()->flags & LF_SEQ) || i == les.stage)
            sub_param_set(g, les_step()->t[i].p, les_step()->t[i].v);
    return 1;
}

static void cell(int32_t x, int32_t y, int32_t w, int32_t h, int32_t id, int lit)
{
    char t[24], g[24];
    const char *label;
    int32_t v = 0, lo = 0, hi = 1, tv;
    int tk;
    const felucca_font_t *f = &FONT_XS;
    if (id == NONE) {
        cv_rect(x, y, w, h, C_LINE);
        return;
    }
    if (id == RETRIG) {
        label = "RETRIGGER";
        v = set.retrigger;
        t[0] = 0;
        text_cat(t, v ? "ON" : "OFF");
    } else if (id >= GEN_ID0 && id < GEN_ID0 + GEN_NP) {
        uint32_t k = (uint32_t)(id - GEN_ID0);
        label = GEN_P[k].name;
        v = set.gen[k];
        lo = GEN_P[k].lo;
        hi = k == GE_HITS ? set.gen[GE_STEPS] : GEN_P[k].hi;
        gen_text(k, v, t);
    } else {
        const sub_param_t *d = sub_param((uint32_t)id);
        label = d->name;
        v = sub_param_get(&cur, (uint32_t)id);
        lo = d->min;
        hi = d->max;
        sub_param_text((uint32_t)id, v, t, sizeof t);
    }
    tk = target_of(id, &tv);
    cv_rect(x, y, w, h, lit ? C_DIM : C_LINE);
    if (tk) {                            /* a target here: a cyan frame */
        cv_rect(x, y, w, 1, C_GHOST);
        cv_rect(x, y + h - 1, w, 1, C_GHOST);
        cv_rect(x, y, 1, h, C_GHOST);
        cv_rect(x + w - 1, y, 1, h, C_GHOST);
    }
    cv_text(x + 3, y + 2, &FONT_T, label, lit ? C_WHITE : C_GRAY);
    if (text_w(f, t) > w - 5)
        f = &FONT_T;
    cv_text(x + 3, y + 14, f, t, C_WHITE);
    if (tk) {
        g[0] = 0;
        text_cat(g, tk == 2 ? "MAX " : tk == 3 ? "MIN " : "> ");
        {
            char u[20];
            sub_param_text((uint32_t)id, tv, u, sizeof u);
            text_cat(g, u);
        }
        cv_text(x + 3, y + 29, &FONT_T, g, C_GHOST);
    }
    if (hi > lo) {                       /* where the value sits in its range */
        int32_t bw = (v - lo) * (w - 6) / (hi - lo);
        cv_rect(x + 3, y + h - 5, w - 6, 2, C_LINE);
        cv_rect(x + 3, y + h - 5, bw, 2, lit ? C_WHITE : C_HI);
    }
}

static void enc_line(int32_t x, int32_t y, uint32_t enc, int sh, int lit)   /* PRESETS / ALGORITHM, one line */
{
    char t[24], u[20];
    int32_t id = knob_param(enc, sh), tv, xx;
    const sub_param_t *d = sub_param((uint32_t)id);
    int tgt = target_of(id, &tv);
    sub_param_text((uint32_t)id, sub_param_get(&cur, (uint32_t)id), t, sizeof t);
    u[0] = 0;
    if (tgt) {
        char w[20];
        sub_param_text((uint32_t)id, tv, w, sizeof w);
        text_cat(u, " > ");
        text_cat(u, w);
    }
    xx = x;     /* 114 px a column: the name goes when value and target need the room, then the target (the
                 * ghost curve still shows it), so a long value (SINE>TRI 71%) never runs into the next column */
    if (text_w(&FONT_T, d->name) + 5 + text_w(&FONT_T, t) + text_w(&FONT_T, u) <= 114)
        xx = cv_text(x, y, &FONT_T, d->name, lit ? C_WHITE : C_GRAY) + 5;
    xx = cv_text(xx, y, &FONT_T, t, C_WHITE);
    if (tgt && xx + text_w(&FONT_T, u) <= x + 114)
        cv_text(xx, y, &FONT_T, u, C_GHOST);
}


/* ------------------------------------------------------------ Home's chain --- */
/* The signal chain, live: OSC 1 and OSC 2 into the mix, the filter, the amp, the effects, out. A block brightens with
 * what passes through it (the voices, the envelopes, the effects' tail); the block of the knob just turned has a white
 * frame, a lesson's target a cyan one; the LFO's line pulses at its rate into what it moves. Under each block, the
 * button that opens it. Hidden (the Ear Trainer's round) it shows no values. */
static uint16_t mix565(uint16_t a, uint16_t b, float t)
{
    int32_t k = (int32_t)(fm_clampf(t, 0.0f, 1.0f) * 32.0f);
    int32_t r = ((a >> 11) * (32 - k) + (b >> 11) * k) >> 5;
    int32_t g = (((a >> 5) & 63) * (32 - k) + ((b >> 5) & 63) * k) >> 5;
    int32_t bl = ((a & 31) * (32 - k) + (b & 31) * k) >> 5;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

enum { BK_OSC, BK_FILTER, BK_AMP, BK_FX, BK_LFO, BK_NONE };
static uint32_t block_of(int32_t id)
{
    switch (id) {
    case P_OSC1_WAVE: case P_MIX: case P_OSC2_WAVE: case P_SEMI: case P_DETUNE: case P_MODE: case P_MOD_DEPTH:
    case P_SUB_OCT:
        return BK_OSC;
    case P_FMODE: case P_CUTOFF: case P_RES: case P_ENV_AMT: case P_KEYTRACK: case P_DRIVE: case P_SLOPE: case P_FTYPE:
    case P_FLT_A: case P_FLT_D: case P_FLT_S: case P_FLT_R:
        return BK_FILTER;
    case P_AMP_A: case P_AMP_D: case P_AMP_S: case P_AMP_R: case P_GAIN:
        return BK_AMP;
    case P_DLY_TIME: case P_DLY_MIX: case P_REV_SIZE: case P_REV_MIX: case P_CHORUS:
        return BK_FX;
    case P_LFO_WAVE: case P_LFO_DEST: case P_LFO_RATE: case P_LFO_DEPTH:
        return BK_LFO;
    }
    return BK_NONE;
}

static void fit_text(char *t, int32_t w)   /* cut to width (a blend's "TRI>SAW 52%" keeps "TRI>SAW") */
{
    uint32_t n = 0;
    while (t[n])
        n++;
    while (n && text_w(&FONT_T, t) > w) {
        uint32_t k = n;
        while (k && t[k - 1] != ' ')
            k--;
        n = k ? k - 1 : n - 1;
        t[n] = 0;
    }
}

static void block(int32_t x, int32_t y, int32_t w, int32_t h, const char *name, int32_t id, float level, int frame,
                  int hide)
{
    char t[24];
    uint16_t edge = frame == 1 ? C_WHITE : frame == 2 ? C_GHOST : level > 0.05f ? C_HI : C_DIM;
    cv_rect(x, y, w, h, edge);
    cv_rect(x + 1, y + 1, w - 2, h - 2, mix565(C_BLACK, C_AMB, level * 0.55f));
    cv_text(x + 3, y + 1, &FONT_T, name, level > 0.05f ? C_WHITE : C_GRAY);
    if (id >= 0) {
        t[0] = 0;
        if (hide)
            text_cat(t, "?");
        else
            sub_param_text((uint32_t)id, sub_param_get(&cur, (uint32_t)id), t, sizeof t);
        fit_text(t, w - 5);
        cv_text(x + 3, y + 10, &FONT_T, t, C_HI);
    }
}

static void chain_draw(int32_t y, uint32_t now, int hide)
{
    float amp = 0.0f, flt = 0.0f, osc, out = fm_clampf(eng.peak * 4.0f, 0.0f, 1.0f), fx, lfo;
    uint32_t i, touched = ms_since(now, ui.touched_at) < 1500u ? block_of(ui.touched_id) : BK_NONE, tgt[BK_NONE + 1];
    int osc2_on = cur.osc_mix || cur.osc_mode == OSC_MODE_XFM;
    uint16_t lc;
    for (i = 0; i <= BK_NONE; i++)
        tgt[i] = 0;
    if (les.mode == HUB_LESSON && les_step()->type == L_TARGET)   /* a lesson's targets: cyan frames */
        for (i = 0; i < les_step()->n; i++)
            tgt[block_of(les_step()->t[i].p)] = 1;
    for (i = 0; i < SUB_VOICES; i++)
        if (eng.v[i].note >= 0 || eng.v[i].aenv > 0.001f) {
            amp = fm_maxf(amp, eng.v[i].aenv);
            flt = fm_maxf(flt, eng.v[i].aenv * (0.55f + 0.45f * eng.v[i].fenv));
        }
    osc = amp > 0.001f ? 1.0f : 0.0f;
    if (set.lowmo) {                     /* Low-Motion: a block is lit or not; nothing fades or pulses */
        amp = flt = osc;
        out = osc;
    }
    fx = cur.delay_mix_fb || cur.reverb_mix || cur.chorus_mode ? out : 0.0f;
    lfo = cur.lfo_depth ? (set.lowmo ? 1.0f : 0.5f + 0.5f * eng.lfo_val) : 0.0f;
#define FR(b) (touched == (b) ? 1 : tgt[b] ? 2 : 0)
    block(4, y, 38, 21, "OSC 1", P_OSC1_WAVE, osc, FR(BK_OSC), hide);
    block(4, y + 24, 38, 21, "OSC 2", P_OSC2_WAVE, osc2_on ? osc : 0.0f, FR(BK_OSC), hide);
    lc = osc > 0.0f ? C_HI : C_DIM;
    cv_line(42, y + 10, 50, y + 20, lc);         /* into the mix */
    cv_line(42, y + 34, 50, y + 28, osc2_on ? lc : C_DIM);
    cv_rect(48, y + 19, 10, 10, lc);
    cv_rect(49, y + 20, 8, 8, C_BLACK);
    cv_rect(52, y + 21, 2, 6, lc);
    cv_rect(50, y + 23, 6, 2, lc);
    cv_line(58, y + 24, 64, y + 24, lc);
    block(64, y + 13, 50, 22, "FILTER", P_CUTOFF, flt, FR(BK_FILTER), hide);
    cv_line(114, y + 24, 120, y + 24, flt > 0.05f ? C_HI : C_DIM);
    block(120, y + 13, 36, 22, "AMP", -1, amp, FR(BK_AMP), hide);
    cv_line(156, y + 24, 162, y + 24, amp > 0.05f ? C_HI : C_DIM);
    block(162, y + 13, 42, 22, "FX", -1, fx, FR(BK_FX), hide);
    if (!hide) {                         /* what the FX block holds */
        const char *fxn = cur.reverb_mix ? (cur.delay_mix_fb ? "ECHO+RM" : "ROOM") : cur.delay_mix_fb ? "ECHO" : cur.chorus_mode ? "CHORUS" : "DRY";
        cv_text(165, y + 23, &FONT_T, fxn, C_HI);
    }
    cv_line(204, y + 24, 210, y + 24, out > 0.05f ? C_HI : C_DIM);
    cv_text(212, y + 19, &FONT_T, "OUT", out > 0.05f ? C_WHITE : C_GRAY);
    cv_text(67, y + 37, &FONT_T, "ENV 1, 2", C_GRAY);   /* the buttons under the blocks */
    cv_text(123, y + 37, &FONT_T, "ENV 3", C_GRAY);
    cv_text(165, y + 37, &FONT_T, "FX", C_GRAY);
    cv_text(4, y + 48, &FONT_T, "EDIT", C_GRAY);
    {   /* the LFO: a box, and a dashed line to what it moves, pulsing with it */
        uint16_t c = cur.lfo_depth ? mix565(C_DIM, C_GHOST, lfo) : C_DIM;
        int32_t dx = cur.lfo_dest == LFO_DEST_CUTOFF ? 108 : 23, k, top = cur.lfo_dest == LFO_DEST_CUTOFF ? y + 35 : y + 48;
        if (FR(BK_LFO))
            cv_rect(63, y + 47, 52, 13, FR(BK_LFO) == 1 ? C_WHITE : C_GHOST);
        cv_rect(64, y + 48, 50, 11, C_LINE);
        cv_text(67, y + 48, &FONT_T, "LFO", cur.lfo_depth ? C_WHITE : C_GRAY);
        if (!hide) {
            char t[16];
            sub_param_text(P_LFO_RATE, cur.lfo_rate, t, sizeof t);
            cv_text(86, y + 48, &FONT_T, cur.lfo_depth ? t : "OFF", C_HI);
        }
        if (cur.lfo_depth) {
            if (dx == 108) {
                for (k = top; k < y + 48; k += 3)
                    cv_rect(dx, k, 1, 2, c);
            } else {
                for (k = 64; k > dx; k -= 3)
                    cv_rect(k - 2, y + 53, 2, 1, c);
                for (k = y + 53; k > y + 48; k -= 3)
                    cv_rect(dx, k - 2, 1, 2, c);
            }
        }
        cv_text(165, y + 48, &FONT_T, "SEQ: VOICE", C_GRAY);
    }
#undef FR
}

/* ------------------------------------------------------ the generator's view --- */
/* In place of a curve: what the generator will play, the step now lit. Arp: the notes of a cycle as bars; Chords:
 * the progression's chords by name, and the bar's rhythm; Euclid: the steps, hits filled; Turing: the register. */
static void gen_draw(int32_t y, uint32_t f)
{
    char t[40];
    uint8_t l[16];
    uint32_t i, n, cur_step = gen.step ? gen.step - 1u : 0u;
    int run = gen.run && gen_p[GEN_MODE] == f - F_ARP;
    t[0] = 0;
    int_text(t, set.tempo, 0);
    text_cat(t, run ? " BPM   PLAYING" : " BPM   PLAY STARTS IT");
    cv_text(6, y, &FONT_T, t, run ? C_WHITE : C_GRAY);
    y += 14;
    switch (f) {
    case F_ARP:
        n = gen_arp_list(&gen, set.gen, l);
        if (!n) {
            cv_text(6, y + 12, &FONT_T, "HOLD SOME KEYS, OR LATCH THEM (SEL + ARP)", C_GRAY);
            break;
        }
        {
            uint32_t lo = 127, hi = 0, w = 228u / n;
            for (i = 0; i < n; i++) {
                lo = l[i] < lo ? l[i] : lo;
                hi = l[i] > hi ? l[i] : hi;
            }
            for (i = 0; i < n; i++) {
                int32_t h = 6 + (int32_t)((l[i] - lo) * 32u / (hi > lo ? hi - lo : 1u));
                int lit = run && !set.lowmo && gen_p[GA_PAT] != 3u && cur_step % n == i;
                cv_rect(6 + (int32_t)(i * w), y + 40 - h, (int32_t)w - 2, h, lit ? C_WHITE : C_HI);
            }
        }
        break;
    case F_CHORD: {
        uint32_t prog = set.gen[GC_PROG] % 8u, len = GEN_PROG_LEN[prog], bar = run ? cur_step / 8u : 0u;
        uint32_t first = len > 4u ? (bar % len) / 4u * 4u : 0u, pos = cur_step % 8u, rhy = set.gen[GC_RHY] % 6u;
        for (i = 0; i < 4u && first + i < len; i++) {
            uint32_t c = first + i, now = run && !set.lowmo && bar % len == c;
            t[0] = 0;
            text_cat(t, GEN_NOTE[(set.gen[GC_KEY] + (uint32_t)(GEN_PROG_ROOT[prog][c] + 12)) % 12u]);
            if (GEN_PROG_MIN[prog][c])
                text_cat(t, "m");
            if (set.gen[GC_VOICE] == 1u)
                text_cat(t, GEN_PROG_MIN[prog][c] || prog == 7u || GEN_PROG_ROOT[prog][c] == 7 ? "7" : "maj7");
            if (set.gen[GC_VOICE] == 3u)
                text_cat(t, "5");
            cv_rect(6 + (int32_t)i * 57, y, 53, 24, now ? C_DIM : C_LINE);
            cv_text(10 + (int32_t)i * 57, y + 5, &FONT_XS, t, now ? C_WHITE : C_HI);
        }
        for (i = 0; i < 8u; i++) {       /* the bar's eighths: where the chords play */
            int on = GEN_RHY_MASK[rhy] >> i & 1u;
            int32_t x = 6 + (int32_t)i * 28;
            cv_rect(x, y + 32, 24, 8, on ? (run && !set.lowmo && pos == i ? C_WHITE : C_HI) : C_LINE);
        }
        break;
    }
    case F_EUCLID: {
        uint32_t st = set.gen[GE_STEPS], w = 228u / st;
        for (i = 0; i < st; i++) {
            int hit = gen_euclid_hit(i, st, set.gen[GE_HITS], set.gen[GE_ROT]);
            int lit = run && !set.lowmo && cur_step % st == i;
            int32_t x = 6 + (int32_t)(i * w);
            cv_rect(x, y + 8, (int32_t)w - 3, 24, lit ? C_WHITE : hit ? C_HI : C_LINE);
        }
        t[0] = 0;
        int_text(t, set.gen[GE_HITS], 0);
        text_cat(t, " HITS IN ");
        int_text(t, (int32_t)st, 0);
        text_cat(t, " STEPS");
        cv_text(6, y + 34, &FONT_T, t, C_GRAY);
        break;
    }
    default: {                           /* Turing: the register's bits; the newest at the right */
        uint32_t len = set.gen[GT_LEN], w = 228u / len, reg = gen.reg ? gen.reg : 0xA5u;
        for (i = 0; i < len; i++) {
            int bit = reg >> (len - 1u - i) & 1u;
            cv_rect(6 + (int32_t)(i * w), y + 8, (int32_t)w - 3, 24, bit ? C_HI : C_LINE);
        }
        cv_text(6, y + 34, &FONT_T, set.gen[GT_CHANGE] ? "THE BITS SHIFT LEFT; SOME FLIP AS THEY COME ROUND"
                                                     : "LOCKED: THE SAME MELODY EACH TIME ROUND", C_GRAY);
        break;
    }
    }
}

/* ------------------------------------------------------------------ Zoom --- */
/* High-Contrast Zoom (GLO held 1.5 s, or GLO > Zoom): the same page in large print, a few things at a time.
 * The knob just turned: its name, its value in 31 px digits, a 16-segment bar, its target in a lesson, which knob
 * it is. Otherwise the page's four knobs, a row each; in a lesson the step's instruction and its targets. The text
 * that explains it goes below in the larger face. */
static void zoom_param(int32_t id, int32_t *v, int32_t *lo, int32_t *hi, const char **name, char *t)
{
    if (id == RETRIG) {
        *name = "RETRIGGER", *v = set.retrigger, *lo = 0, *hi = 1;
        t[0] = 0;
        text_cat(t, *v ? "ON" : "OFF");
    } else if (id >= GEN_ID0 && id < GEN_ID0 + GEN_NP) {
        uint32_t k = (uint32_t)(id - GEN_ID0);
        *name = GEN_P[k].name, *v = set.gen[k], *lo = GEN_P[k].lo, *hi = GEN_P[k].hi;
        gen_text(k, *v, t);
    } else {
        const sub_param_t *d = sub_param((uint32_t)id);
        *name = d->name, *v = sub_param_get(&cur, (uint32_t)id), *lo = d->min, *hi = d->max;
        sub_param_text((uint32_t)id, *v, t, 24);
    }
}

static int32_t zoom_focus(uint32_t now)     /* the knob being turned, if it is still on this page */
{
    if (ms_since(now, ui.touched_at) < 6000u && ui.touched_enc >= 0
        && knob_param((uint32_t)ui.touched_enc, 0) == ui.touched_id && ui.touched_id != NONE)
        return ui.touched_id;
    return NONE;
}

static void zoom_targets(void)           /* Zoom, a lesson's footer: yours and the target, a row each (two) */
{
    const lstep_t *st = les_step();
    char t[40], g[24];
    int32_t v, lo, hi;
    const char *name;
    uint32_t j, rows = 0;
    for (j = 0; st->type == L_TARGET && j < st->n && rows < 2u; j++) {
        if ((st->flags & LF_SEQ) && j != les.stage)
            continue;
        zoom_param(st->t[j].p, &v, &lo, &hi, &name, g);
        t[0] = 0;
        text_cat(t, name);
        text_cat(t, " ");
        text_cat(t, g);
        cv_text(6, (int32_t)rows * 20, &FONT_S, t, C_WHITE);
        sub_param_text(st->t[j].p, st->t[j].v, g, sizeof g);
        t[0] = 0;
        text_cat(t, "> ");
        text_cat(t, g);
        cv_text(234 - text_w(&FONT_S, t), (int32_t)rows * 20, &FONT_S, t, C_GHOST);
        rows++;
    }
}

static void zoom_view(uint32_t now)
{
    char t[40], g[24];
    int32_t id = zoom_focus(now), v, lo, hi, tv, i;
    const char *name;
    t[0] = 0;                            /* where: the page (and its button), or the step */
    if (les.mode == HUB_LESSON) {
        text_cat(t, "STEP ");
        int_text(t, les.step + 1, 0);
        text_cat(t, " OF ");
        int_text(t, CHAPTERS[les.ch].ns, 0);
        text_cat(t, "   ");
    }
    text_cat(t, PAGE_NAME[ui.focus % F_N]);
    if (ui.focus) {
        text_cat(t, "  ");
        text_cat(t, PAGE_BTN[ui.focus % F_N]);
        if (PAGE_NN[ui.focus % F_N] > 1u) {
            text_cat(t, " ");
            int_text(t, PAGE_OF[ui.focus % F_N], 0);
        }
    }
    cv_text(6, 0, &FONT_XS, t, C_GRAY);
    if (id != NONE) {                    /* the knob being turned, large */
        int tk = target_of(id, &tv), seg;
        zoom_param(id, &v, &lo, &hi, &name, g);
        cv_text(6, 18, &FONT_M, name, C_HI);
        cv_text(6, 44, &FONT_L, g, C_WHITE);
        for (seg = 0; seg < 16; seg++) {  /* 16 segments: where it sits in its range */
            int on = hi > lo && (v - lo) * 16 >= (seg + 1) * (hi - lo) - (hi - lo) / 2;
            cv_rect(6 + seg * 14, 82, 12, 12, on ? C_HI : C_LINE);
        }
        if (tk) {
            char u[20];
            sub_param_text((uint32_t)id, tv, u, sizeof u);
            t[0] = 0;
            text_cat(t, tk == 2 ? "TARGET: AT MOST " : tk == 3 ? "TARGET: AT LEAST " : "TARGET: ");
            text_cat(t, u);
            cv_text(6, 100, &FONT_S, t, C_GHOST);
        }
        for (i = 0; i < 4; i++)
            if (knob_param(EN_K1 + (uint32_t)i, 0) == id)
                break;
        t[0] = 0;
        if (ui.touched_enc == EN_PRESET)
            text_cat(t, "PRESETS");
        else if (ui.touched_enc == EN_ALGO)
            text_cat(t, "ALGORITHM");
        else {
            text_cat(t, "KNOB ");
            int_text(t, i + 1, 0);
        }
        cv_text(6, 124, &FONT_XS, t, C_GRAY);
        return;
    }
    if (les.mode == HUB_LESSON) {        /* a lesson: the instruction, as large as it fits (its targets below) */
        fit_draw(6, 16, 228, 128, les_step()->text, C_WHITE);
        return;
    }
    for (i = 0; i < 4; i++) {            /* the page's four knobs, a row each */
        int32_t k = knob_param(EN_K1 + (uint32_t)i, 0), y = 20 + i * 31;
        char n[4] = {(char)('1' + i), 0};
        cv_text(6, y + 4, &FONT_S, n, C_GRAY);
        if (k == NONE) {
            cv_text(24, y + 4, &FONT_S, "-", C_DIM);
            continue;
        }
        zoom_param(k, &v, &lo, &hi, &name, g);
        cv_text(24, y + 4, &FONT_S, name, C_HI);
        if (les.mode == HUB_TRAIN && !les.reveal) {   /* (the round's hidden: no values) */
            g[0] = '?';
            g[1] = 0;
        }
        cv_text(234 - text_w(&FONT_M, g), y, &FONT_M, g, C_WHITE);
        if (i < 3)
            cv_rect(6, y + 29, 228, 1, C_LINE);
    }
}

static void page_view(uint32_t now, int sh)
{
    if (set.zoom) {
        zoom_view(now);
        return;
    }
    Patch_t g;
    uint32_t i, kind = page_curve();
    int ghost = ghost_patch(&g);
    char t[40];
    /* the top line: the page (in a lesson, the step) */
    if (les.mode == HUB_LESSON) {
        t[0] = 0;
        int_text(t, les.step + 1, 0);
        text_cat(t, "/");
        int_text(t, CHAPTERS[les.ch].ns, 0);
        text_cat(t, "  ");
        text_cat(t, les_step()->title);
        cv_text(6, 0, &FONT_T, t, les.done_at ? C_HI : C_WHITE);
    } else if (les.mode == HUB_TRAIN) {
        cv_text(6, 0, &FONT_T, les.pass ? "A STAR" : les.reveal ? "THE TARGET" : "LISTEN, THEN REBUILD IT", C_WHITE);
    } else {
        cv_text(6, 0, &FONT_T, ui.focus ? PAGE_NAME[ui.focus % F_N] : "HOME: THE WHOLE SYNTH", C_HI);
    }
    t[0] = 0;                            /* at the right: the page and its button ("FILTER  ENV 1/3") */
    if (les.mode != HUB_OFF) {
        text_cat(t, PAGE_NAME[ui.focus % F_N]);
        text_cat(t, "  ");
    }
    if (ui.focus) {
        text_cat(t, PAGE_BTN[ui.focus % F_N]);
        if (PAGE_NN[ui.focus % F_N] > 1u) {
            text_cat(t, " ");
            int_text(t, PAGE_OF[ui.focus % F_N], 0);
            text_cat(t, "/");
            int_text(t, PAGE_NN[ui.focus % F_N], 0);
        }
    }
    if (t[0])
        cv_text(234 - text_w(&FONT_T, t), 0, &FONT_T, t, les.mode != HUB_OFF ? C_HI : C_GRAY);
    enc_line(6, 13, EN_PRESET, sh, ui.touched_enc == EN_PRESET && ms_since(now, ui.touched_at) < 600u);
    enc_line(124, 13, EN_ALGO, sh, ui.touched_enc == EN_ALGO && ms_since(now, ui.touched_at) < 600u);
    /* Home: the chain. Elsewhere the curve: the trainer's stays hidden until the round ends */
    if (ui.focus == F_HOME) {
        chain_draw(28, now, les.mode == HUB_TRAIN && !les.reveal);
    } else if (ui.focus >= F_ARP && ui.focus <= F_TURING) {
        gen_draw(28, ui.focus);
    } else if (les.mode == HUB_TRAIN && !les.reveal) {
        cv_rect(3, 28, 234, 58, C_LINE);
        cv_text(120 - text_w(&FONT_XS, "HIDDEN: USE YOUR EARS") / 2, 49, &FONT_XS, "HIDDEN: USE YOUR EARS", C_GRAY);
    } else {
        if (les.mode == HUB_TRAIN) {     /* (a whole patch: its wave; else the part the round varied) */
            uint32_t p;
            for (p = 0; p < P_N; p++)
                if (les.tr_mask >> p & 1u) {
                    kind = les.tier == 2u ? GH_WAVE : ghost_kind(p);
                    break;
                }
        }
        draw_curve(kind, ghost ? &g : 0, 28, 58);
    }
    for (i = 0; i < 4u; i++) {
        int lit = ui.touched_enc == (int32_t)(EN_K1 + i) && ms_since(now, ui.touched_at) < 600u;
        cell(4 + (int32_t)i * 58, 92, 56, 50, knob_param(EN_K1 + i, sh), lit);
    }
}

static void tr_show_page(void)           /* the reveal opens the page of the first thing that differed */
{
    uint32_t p;
    int sl = 0;
    for (p = 0; p < P_N; p++)
        if (les.tr_mask >> p & 1u) {
            int32_t pg = param_page((int32_t)p, &sl);
            if (pg >= 0 && les.tier < 2u)
                ui.focus = (uint8_t)pg;
            return;
        }
}

static void tr_footer(void)              /* the trainer's strip: tries, stars, and what to listen for */
{
    char t[48];
    static const char *const HINT[NTIERS] = {
        "One thing differs from Init: the wave, the filter, the envelope or the LFO. Find it by ear.",
        "Two or three things differ, from one part of the synth. Which part, then how far?",
        "A whole factory patch, effects and all. Start with the wave and the filter."};
    t[0] = 0;
    text_cat(t, TIER_NAME[les.tier] + 13);
    text_cat(t, "  TRY ");
    int_text(t, clamp((int32_t)les.attempt + (les.reveal ? 0 : 1), 1, 3), 0);
    text_cat(t, "/3");
    if (les.attempt) {
        text_cat(t, "  LAST ");
        int_text(t, les.score, 0);
        text_cat(t, " %");
    }
    cv_text(6, 0, &FONT_T, t, C_HI);
    t[0] = 0;
    int_text(t, (int32_t)tr_stars(les.tier), 0);
    text_cat(t, " STARS");
    cv_text(234 - text_w(&FONT_T, t), 0, &FONT_T, t, C_HI);
    if (les.reveal && les.tier == 2u) {
        t[0] = 0;
        text_cat(t, "IT WAS F");
        int_text(t, les.tr_ref + 1, 0);
        text_cat(t, " ");
        text_cat(t, les.tgt.name);
        cv_text(6, 14, &FONT_XS, t, C_GHOST);
    } else if (set.zoom) {               /* Zoom: as large as it fits */
        fit_draw(6, 13, 228, 30, les.reveal ? "The target is in cyan on each knob. OCT+ deals another." : HINT[les.tier],
                 C_GRAY);
    } else if (les.reveal) {
        wrap_draw(6, 13, 228, &FONT_T, 12, 2, "The target is in cyan on each knob, yours in white. OCT+ deals another.", C_GRAY);
    } else {
        wrap_draw(6, 13, 228, &FONT_T, 12, 2, HINT[les.tier], C_GRAY);
    }
}

static int32_t param_page(int32_t id, int *sel)   /* which page has this parameter (for a target elsewhere) */
{
    int32_t f, k;
    *sel = 0;
    for (f = 0; f < F_N; f++)
        for (k = 0; k < 4; k++)
            if (PAGE_K[f][k] == id)
                return f;
    return -1;
}

static void les_draw_menu(void)
{
    uint32_t rows = set.zoom ? 4u : 6u, i, top = les.item > rows / 2u ? les.item - rows / 2u : 0u,
             all = NCHAPTERS + NTIERS;
    int32_t rh = set.zoom ? 28 : 20;     /* (Zoom: four rows in the larger face) */
    const felucca_font_t *f = set.zoom ? &FONT_S : &FONT_XS;
    char t[24];
    cv_text(6, 0, set.zoom ? &FONT_XS : &FONT_T, les.item >= NCHAPTERS ? "EAR TRAINER" : "CHAPTERS", C_HI);
    if (top + rows > all)
        top = all - rows;
    for (i = top; i < top + rows && i < all; i++) {
        int32_t y = (set.zoom ? 18 : 14) + (int32_t)(i - top) * rh;
        int on = i == les.item;
        if (on)
            cv_rect(2, y - 1, 236, rh - 1, C_DIM);
        if (i >= NCHAPTERS) {            /* the Ear Trainer's tiers, with their stars */
            uint32_t k = i - NCHAPTERS;
            t[0] = 0;
            text_cat(t, "E");
            int_text(t, (int32_t)k + 1, 0);
            cv_text(8, y + (set.zoom ? 5 : 1), f, t, on ? C_WHITE : C_GRAY);
            cv_text(30, y + (set.zoom ? 5 : 1), f, TIER_NAME[k] + 13, on ? C_WHITE : C_GRAY);   /* (after "EAR TRAINER: ") */
            t[0] = 0;
            int_text(t, (int32_t)tr_stars(k), 0);
            text_cat(t, " STARS");
            cv_text(232 - text_w(f, t), y + (set.zoom ? 5 : 1), f, t, on ? C_WHITE : tr_stars(k) ? C_HI : C_DIM);
            continue;
        }
        t[0] = 0;
        int_text(t, (int32_t)i, 0);
        cv_text(8, y + (set.zoom ? 5 : 1), f, t, on ? C_WHITE : C_GRAY);
        cv_text(30, y + (set.zoom ? 5 : 1), f, CHAPTERS[i].title, on ? C_WHITE : C_GRAY);
        t[0] = 0;
        if (set.progress[i] >> 15 & 1u) {
            text_cat(t, "DONE");
        } else {
            int_text(t, (int32_t)les_done_steps(i), 0);
            text_cat(t, "/");
            int_text(t, CHAPTERS[i].ns, 0);
        }
        cv_text(232 - text_w(f, t), y + (set.zoom ? 5 : 1), f, t, on ? C_WHITE : (set.progress[i] >> 15 & 1u) ? C_HI : C_DIM);
    }
    if (!set.zoom)                       /* (Zoom: the reader and the status line say it; no room) */
        cv_text(8, 131, &FONT_T, "SELECT: CHAPTER   OCT+: START   HOME: LEAVE", C_GRAY);
}


/* the first turn of each part after power-on: the reader also says what it does (the screen shows it every time) */
static void say_explained(int32_t id, const char *name, const char *val)
{
    uint64_t bit = 1ull << (id == RETRIG ? 63 : id >= GEN_ID0 ? 40 + (id - GEN_ID0) : id);
    char t[200];
    if ((ui.explained & bit) || !ann_on())
        return;
    ui.explained |= bit;
    t[0] = 0;
    text_cat(t, name);
    text_cat(t, " ");
    text_cat(t, val);
    text_cat(t, ". ");
    text_cat(t, explain(id));
    ann_say(t, 0, ANN_NOW);
}

static void turn(uint32_t enc, int32_t e)
{
    int32_t id = knob_param(enc, shift()), v, step;
    char t[20];
    if (shift())
        ui.sel_used = 1;
    ui.last_input = plat_ms();
    if (ui.saving && enc >= EN_K1 && enc <= EN_K3) {   /* the name: KNOB 1 the place, KNOB 2 the letter, KNOB 3 clears */
        static const char CH[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+&./";
        const int32_t nch = (int32_t)sizeof CH - 1;
        char w[4];
        if (enc == EN_K1) {
            ui.name_pos = (uint8_t)clamp((int32_t)ui.name_pos + e, 0, (int32_t)PATCH_NAME_LEN - 2);
        } else if (enc == EN_K2) {
            int32_t i = 0;
            while (i < nch && CH[i] != ui.save_name[ui.name_pos])
                i++;
            i = ((i + e) % nch + nch) % nch;
            ui.save_name[ui.name_pos] = CH[i];
        } else {
            memset(ui.save_name, ' ', PATCH_NAME_LEN - 1u);
            ui.name_pos = 0;
            app_say("NAME", "CLEARED");
            return;
        }
        w[0] = ui.save_name[ui.name_pos] == ' ' ? '_' : ui.save_name[ui.name_pos];
        w[1] = 0;
        {
            char h[24] = "NAME, PLACE ";
            int_text(h, ui.name_pos + 1, 0);
            app_say(h, ui.save_name[ui.name_pos] == ' ' ? "SPACE" : w);
        }
        return;
    }
    if (ui.glo) {
        if (enc == EN_K1)
            glo_change(e);
        else
            app_say("SETTINGS", "KNOB 1 CHANGES, HOME LEAVES");
        return;
    }
    if (les.mode == HUB_MENU) {
        app_say("LEARNING HUB", "SELECT: CHAPTER  OCT+: START");
        return;
    }
    ui.touched_enc = (int32_t)enc;
    ui.touched_id = id;
    ui.touched_at = plat_ms();
    ui.redraw = 1;
    if (id == NONE) {
        app_say("NOT IN THIS VIEW", "");
        return;
    }
    if (id == RETRIG) {                  /* a setting: on or off */
        set.retrigger = (uint8_t)(e > 0);
        eng.retrigger = set.retrigger;
        app_say("RETRIGGER", set.retrigger ? "ON" : "OFF");
        say_explained(id, "RETRIGGER", set.retrigger ? "ON" : "OFF");
        les_event(EV_RETRIGGER);
        return;
    }
    if (id >= GEN_ID0 && id < GEN_ID0 + GEN_NP) {   /* the generator's: settings, not the patch */
        uint32_t k = (uint32_t)(id - GEN_ID0);
        int32_t hi = GEN_P[k].hi;
        char g[16];
        if (k == GE_HITS)
            hi = set.gen[GE_STEPS];
        set.gen[k] = (uint8_t)clamp((int32_t)set.gen[k] + (e > 0 ? 1 : -1), GEN_P[k].lo, hi);
        if (k == GE_STEPS && set.gen[GE_HITS] > set.gen[GE_STEPS])
            set.gen[GE_HITS] = set.gen[GE_STEPS];
        if (k == GE_ROT && set.gen[GE_ROT] >= set.gen[GE_STEPS])
            set.gen[GE_ROT] = 0;
        memcpy(gen_p, set.gen, GEN_NP);
        ui.gen_dirty = 1;
        gen_text(k, set.gen[k], g);
        app_say(GEN_P[k].name, g);
        say_explained(id, GEN_P[k].name, g);
        return;
    }
    ui.last_locked = 0;
    if (les.mode == HUB_LESSON && !les_allowed(id)) {
        ui.last_locked = 1;
        ui.touched_id = NONE;            /* (nothing to show large, or to frame: it did not change) */
        app_say("LOCKED IN THIS STEP", sub_param((uint32_t)id)->name);
        return;
    }
    leave_compare();
    {
        const sub_param_t *d = sub_param((uint32_t)id);
        v = sub_param_get(&cur, (uint32_t)id);
        if (id == P_SEMI) {               /* the musical steps: -12, -7, 0, +7, +12 */
            static const int8_t ST[5] = {-12, -7, 0, 7, 12};
            int32_t k = 0, i;
            for (i = 0; i < 5; i++)
                if (v >= ST[i])
                    k = i;
            v = ST[clamp(k + (e > 0 ? 1 : -1), 0, 4)];
        } else if (d->max - d->min <= 8) { /* a switch (wave, mode, type...): one choice a click */
            v += e > 0 ? 1 : -1;
        } else {
            step = d->max - d->min > 24 && (e > 2 || e < -2) ? 2 : 1;   /* a fast turn moves faster */
            v += e * step;
        }
        {   /* earcons: the middle reached (a detent), or an end turned against */
            int32_t was = sub_param_get(&cur, (uint32_t)id), now_v;
            set_both((uint32_t)id, v);
            now_v = sub_param_get(&cur, (uint32_t)id);
            if (now_v != was && ((id == P_DETUNE && now_v == 0) || (id == P_MIX && now_v == 64)
                                 || (id == P_ENV_AMT && now_v == 0) || (id == P_GAIN && now_v == 100)))
                ear(EAR_DETENT);
            else if (now_v == was && (now_v == d->min || now_v == d->max))
                ear(EAR_LIMIT);
        }
        sub_param_text((uint32_t)id, sub_param_get(&cur, (uint32_t)id), t, sizeof t);
        if (osc2_silent((uint32_t)id)) {     /* a change nobody can hear: say why */
            char h[28];
            uint32_t n = 0, i;
            for (i = 0; d->name[i] && n < 26u; i++)
                h[n++] = d->name[i];
            h[n++] = ' ';
            for (i = 0; t[i] && n < 27u; i++)
                h[n++] = t[i];
            h[n] = 0;
            app_say(h, "OSC2 SILENT: RAISE MIX");
        } else {
            app_say(d->name, t);
            say_explained(id, d->name, t);
        }
    }
}

/* ------------------------------------------------------------------ notes --- */
static void note_send(int32_t note, int32_t vel)
{
    uint32_t ch = set.midi_ch ? set.midi_ch - 1u : 0u;
    if (!set.local_off)                  /* Local Control off: the keys only send MIDI */
        sub_post_note(&eng, note, vel);
    if (vel)
        plat_midi_send(0x09u | (0x90u | ch) << 8 | (uint32_t)note << 16 | (uint32_t)vel << 24, TO_USB);
    else
        plat_midi_send(0x08u | (0x80u | ch) << 8 | (uint32_t)note << 16, TO_USB);
}

static void latch_release(uint32_t keep_keys)   /* let go of latched notes no key holds */
{
    uint32_t n, k;
    for (n = 0; n < 128u; n++) {
        int held = 0;
        if (!(ui.latched[n >> 5] >> (n & 31u) & 1u))
            continue;
        for (k = 0; k < NKEYS; k++)
            if ((keep_keys >> k & 1u) && ui.held_note[k] == (int8_t)n)
                held = 1;
        if (!held)
            note_send((int32_t)n, 0);
        ui.latched[n >> 5] &= ~(1u << (n & 31u));
    }
}

static void keys_in(uint32_t keys)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit) && gen.run) {   /* the generator runs: the keys feed it */
            int32_t note = clamp(53 + (int32_t)k + 12 * set.octave + set.transpose, 0, 127);
            ui.held_note[k] = (int8_t)note;
            gen_key_down(&gen, note, !(ui.keys & ((1u << NKEYS) - 1u)));
            if (gen_p[GEN_MODE] == 1u) { /* Chords: the key's name is the key */
                set.gen[GC_KEY] = gen_p[GC_KEY] = (uint8_t)(note % 12);
                ui.gen_dirty = 1;
            }
        } else if (!(keys & bit) && (ui.keys & bit) && gen.run) {
            gen_key_up(&gen, ui.held_note[k], ui.latch);
        } else if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = clamp(53 + (int32_t)k + 12 * set.octave + set.transpose, 0, 127);
            if (ui.latch && !(ui.keys & ((1u << NKEYS) - 1u)))   /* a new chord replaces the latched one */
                latch_release(0);
            ui.held_note[k] = (int8_t)note;
            note_send(note, 100);
            if (ui.latch)
                ui.latched[note >> 5] |= 1u << (note & 31);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            if (!ui.latch)
                note_send(ui.held_note[k], 0);
        }
    }
}

/* ---------------------------------------------------------------- buttons --- */
static void focus_set(uint8_t f)
{
    char t[16];
    if ((f % F_N) != ui.focus)
        ear(f % F_N ? EAR_PAGE : EAR_HOME);
    ui.focus = f % F_N;
    t[0] = 0;
    text_cat(t, PAGE_BTN[ui.focus]);
    if (PAGE_NN[ui.focus] > 1u) {
        text_cat(t, " ");
        int_text(t, PAGE_OF[ui.focus], 0);
        text_cat(t, " OF ");
        int_text(t, PAGE_NN[ui.focus], 0);
    }
    app_say(PAGE_NAME[ui.focus], t);
}


static uint8_t backup_held;             /* a backup is streaming the store: no saving now */

static void store_now(void)
{
    char t[8];
    if (backup_held) {                   /* (a second or two: the save screen stays, SAVE again stores) */
        app_say("SAVE", "WAIT: BACKING UP");
        return;
    }
    {   /* the name given, trailing spaces trimmed (none: UNTITLED) */
        int32_t k, end = 0;
        for (k = 0; k < (int32_t)PATCH_NAME_LEN - 1; k++)
            if (ui.save_name[k] != ' ')
                end = k + 1;
        memset(cur.name, 0, sizeof cur.name);
        if (end)
            memcpy(cur.name, ui.save_name, (uint32_t)end);
        else
            memcpy(cur.name, "UNTITLED", 8);
    }
    sub_patch_seal(&cur);
    user[ui.save_slot] = cur;
    if (plat_store_save(ui.save_slot < 32u ? OBJ_USER : OBJ_USER2, &user[ui.save_slot < 32u ? 0u : 32u],
                        32u * sizeof user[0]) != 0) {     /* (only the half that holds it) */
        app_say("SAVE", "FAILED");
        return;
    }
    set.slot = (uint8_t)(SUB_NFACTORY + ui.save_slot);
    (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);   /* (SAVE asked for it: now) */
    set_pending = 0;
    stored = cur;
    ui.saving = 0;
    slot_name(set.slot, t);
    app_say("STORED", t);
    les_event(EV_SAVED);
}

static void press(uint32_t b, uint32_t btn)
{
    int sh = shift();
    if (b != B_SEL && sh)
        ui.sel_used = 1;
    ui.last_input = plat_ms();
    if (ui.glo && b != B_SEL) {          /* the settings page: HOME or SEL + GLO leaves; the rest wait */
        if (b == B_HOME || (b == B_GLO && sh))
            glo_close();
        else
            app_say("SETTINGS", "HOME LEAVES");
        return;
    }
    if (les.mode && les_press(b, sh))    /* the Learning Hub's own buttons */
        return;
    switch (b) {
    case B_SEL:
        ui.sel_down = 1;
        ui.sel_down_at = plat_ms();
        ui.sel_used = 0;
        if (ui.sel_latched) {            /* a tap releases the latch */
            ui.sel_latched = 0;
            ui.sel_used = 1;
            app_say("SEL", "RELEASED");
        }
        break;
    case B_HOME:
        if (sh) {
            les_open();
            break;
        }
        if (ui.focus)
            ear(EAR_HOME);
        ui.focus = F_HOME;
        ui.sel_latched = 0;
        ui.saving = 0;
        app_say("HOME", "");
        break;
    case B_OCTDN:
    case B_OCTUP:
        if ((btn >> B_OCTDN & 1u) && (btn >> B_OCTUP & 1u)) {
            set.octave = 0;
            set.transpose = 0;
            app_say("OCTAVE", "RESET");
            les_event(EV_OCTAVE_RESET);
        } else if (sh) {
            char t[8];
            set.transpose = (int8_t)clamp(set.transpose + (b == B_OCTUP ? 1 : -1), -12, 12);
            sub_param_text(P_SEMI, set.transpose, t, sizeof t);
            app_say("TRANSPOSE", t);
            les_event(EV_TRANSPOSE);
        } else {
            char t[4];
            set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
            t[0] = set.octave < 0 ? '-' : '+';
            t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
            t[2] = 0;
            app_say("OCTAVE", t);
            les_event(EV_OCTAVE);
        }
        break;
    case B_FX:
        if (!sh) {
            focus_set(ui.focus == F_DLY ? F_REV : F_DLY);   /* Delay and Chorus, Reverb, and round */
        } else if (ui.compare) {            /* SEL + FX: A/B compare */
            leave_compare();
            app_say("COMPARE", "B: YOURS");
        } else {
            ui.keep = cur;
            ui.compare = 1;
            cur = stored;
            sub_post_patch(&eng, &cur);
            app_say("COMPARE", les.mode == HUB_LESSON ? "A: THE CHAPTER'S START" : "A: BEFORE");
            if (les.mode == HUB_LESSON && les_step()->type == L_COMPARE && !les.done_at)
                les_step_done();
        }
        break;
    case B_ENV:
        focus_set(ui.focus == F_FILTER ? F_ENV_FLT : ui.focus == F_ENV_FLT ? F_ENV_AMP : F_FILTER);
        break;
    case B_LFO:
        focus_set(F_LFO);
        break;
    case B_EDIT:
        focus_set(F_OSC);
        break;
    case B_SEQ:
        focus_set(F_VOICE);
        break;
    case B_GLO:
        if (sh)
            glo_open();
        else
            ui.glo_down = plat_ms();
        break;
    case B_SAVE:
        if (sh) {
            Patch_t init;
            sub_patch_factory(0, &init);
            ui.compare = 0;
            engine_load(&init);
            app_say("INIT PATCH", "LOADED");
            les_event(EV_INIT);
        } else if (ui.saving) {
            store_now();
        } else {
            char t[24] = "SAVE TO ";
            uint32_t k;
            ui.saving = 1;
            ui.save_slot = (uint8_t)(set.slot >= SUB_NFACTORY ? set.slot - SUB_NFACTORY : 0u);
            for (k = 0; k < PATCH_NAME_LEN - 1u; k++)   /* the name starts as the patch's own */
                ui.save_name[k] = cur.name[k] >= ' ' && cur.name[k] <= 'Z' ? cur.name[k] : ' ';
            for (k = 0; k < PATCH_NAME_LEN - 1u && cur.name[k]; k++)
                ;
            for (; k < PATCH_NAME_LEN - 1u; k++)
                ui.save_name[k] = ' ';
            ui.save_name[PATCH_NAME_LEN - 1u] = 0;
            ui.name_pos = 0;
            slot_name(SUB_NFACTORY + ui.save_slot, t + 8);
            app_say(t, "KNOB 1, 2: NAME  SAVE: STORE");
        }
        break;
    case B_ARP:
        if (sh) {                        /* SEL + ARP: note latch */
            ui.latch = (uint8_t)!ui.latch;
            if (!ui.latch) {
                latch_release(ui.keys);
                gen.nheld = 0;
            }
            app_say("LATCH", ui.latch ? "ON" : "OFF");
            if (ui.latch)
                les_event(EV_LATCH_ON);
        } else {                         /* the generator's pages: the one shown is the one that plays */
            uint8_t f = ui.focus >= F_ARP && ui.focus <= F_TURING ? (uint8_t)(ui.focus == F_TURING ? F_ARP : ui.focus + 1)
                                                                   : (uint8_t)(F_ARP + set.gen[GEN_MODE] % 4u);
            set.gen[GEN_MODE] = (uint8_t)(f - F_ARP);
            gen_p[GEN_MODE] = set.gen[GEN_MODE];
            ui.gen_dirty = 1;
            focus_set(f);
        }
        break;
    case B_PLAY:
        if (sh) {                        /* SEL + PLAY: tap tempo (two taps, under 2 s apart) */
            uint32_t now = plat_ms(), dt = ms_since(now, ui.tap_t);
            char t[12];
            ui.tap_t = now;
            if (dt >= 250u && dt <= 1500u) {
                set.tempo = (uint8_t)clamp((int32_t)(60000u / dt), 40, 240);
                gen_tempo = set.tempo;
                ui.gen_dirty = 1;
            }
            t[0] = 0;
            int_text(t, set.tempo, 0);
            text_cat(t, " BPM");
            app_say("TEMPO", t);
        } else if (gen.run) {
            gen.run = 0;
            app_say(PAGE_NAME[F_ARP + gen_p[GEN_MODE] % 4u], "STOPPED");
            if (ui.gen_dirty) {          /* (its settings kept, once it is quiet) */
                ui.gen_dirty = 0;
                set_pending = 1;
            }
        } else {
            uint32_t k;
            gen.nheld = 0;               /* the keys held now feed it */
            for (k = 0; k < NKEYS; k++)
                if (ui.keys >> k & 1u) {
                    note_send(ui.held_note[k], 0);
                    gen_key_down(&gen, ui.held_note[k], 0);
                }
            latch_release(0);
            gen_start(&gen);
            app_say(PAGE_NAME[F_ARP + gen_p[GEN_MODE] % 4u], "PLAYING");
        }
        break;
    case B_REC:
        app_say("REC", "NOT USED");
        break;
    default:
        break;
    }
}

static void release_btn(uint32_t b)
{
    if (b == B_SEL) {
        uint32_t now = plat_ms();
        ui.sel_down = 0;
        if (!ui.sel_used) {
            if (ms_since(now, ui.sel_tap_t) < 350u) {   /* a double tap latches */
                ui.sel_latched = 1;
                ui.sel_tap_t = 0;
                app_say("SEL", "LATCHED");
                les_event(EV_SEL_LATCHED);
                return;
            }
            ui.sel_tap_t = now;
        }
    } else if (b == B_GLO) {
        ui.glo_down = 0;
    }
}

/* SEL alone (Master Design v2.7): a tap reads the screen aloud, the page and what is on it; held a second, the page's
 * curve played as a pitch line (GLO > Sonify). Both for the screen reader's users, and for anyone's ears. */
static void page_text(char *t)            /* what the screen says, as words (t: 240 bytes): read aloud, and to USB */
{
    char v[24];
    uint32_t i;
    t[0] = 0;
    if (ui.glo) {
        text_cat(t, "SETTINGS. ");
        text_cat(t, G_NAME[ui.glo_item]);
        text_cat(t, " ");
        glo_text(ui.glo_item, v);
        text_cat(t, v);
        text_cat(t, ". ");
        text_cat(t, G_ABOUT[ui.glo_item]);
    } else if (ui.saving) {
        text_cat(t, "SAVE TO ");
        slot_name(SUB_NFACTORY + ui.save_slot, v);
        text_cat(t, v);
        text_cat(t, ". NAME ");
        text_cat(t, ui.save_name);
        text_cat(t, ". KNOB 1 THE PLACE, KNOB 2 THE LETTER, KNOB 3 CLEARS. SAVE STORES, HOME CANCELS.");
    } else if (les.mode == HUB_MENU) {
        text_cat(t, "LEARNING HUB. ");
        if (les.item < NCHAPTERS) {
            text_cat(t, "CHAPTER ");
            int_text(t, (int32_t)les.item, 0);
            text_cat(t, ", ");
            text_cat(t, CHAPTERS[les.item].title);
        } else {
            text_cat(t, TIER_NAME[les.item - NCHAPTERS]);
        }
        text_cat(t, ". SELECT PICKS, OCT+ STARTS, HOME LEAVES.");
    } else {
        if (les.mode == HUB_LESSON) {   /* the step, then its targets */
            const lstep_t *st = les_step();
            text_cat(t, "STEP ");
            int_text(t, les.step + 1, 0);
            text_cat(t, ". ");
            text_cat(t, st->text);
            text_cat(t, " ");
        } else if (les.mode == HUB_TRAIN) {
            text_cat(t, TIER_NAME[les.tier]);
            text_cat(t, ". ");
        }
        text_cat(t, PAGE_NAME[ui.focus % F_N]);
        text_cat(t, ". ");
        for (i = 0; i < 4u; i++) {      /* the four knobs, and what each is at */
            int32_t id = knob_param(EN_K1 + i, 0), x, lo, hi;
            const char *name;
            char w[8];
            if (id == NONE)
                continue;
            zoom_param(id, &x, &lo, &hi, &name, v);
            w[0] = 0;
            text_cat(w, "K");
            int_text(w, (int32_t)i + 1, 0);
            text_cat(w, " ");
            text_cat(t, w);
            text_cat(t, name);
            text_cat(t, " ");
            text_cat(t, les.mode == HUB_TRAIN && !les.reveal ? "HIDDEN" : v);
            text_cat(t, ". ");
            {   /* (stop short of the reader's limit) */
                uint32_t n = 0;
                while (t[n])
                    n++;
                if (n > 190u)
                    break;
            }
        }
    }
}
static void read_page(void)
{
    char t[240];
    page_text(t);
    ui.reads++;
    app_say("READING THE SCREEN", "");
    if (ann_on())
        ann_say(t, 0, ANN_NOW);
}

static void sonify_page(void)
{
    float pts[CUE_PTS], scale = 1.0f;
    uint32_t kind = ui.focus == F_HOME ? GH_WAVE : page_curve(), i;
    int bip;
    if (!set.sonify) {
        app_say("SONIFY IS OFF", "SEL + GLO TURNS IT ON");
        return;
    }
    if (kind == GH_NONE) {
        app_say("NO CURVE ON THIS PAGE", "");
        return;
    }
    if (kind == GH_AMP || kind == GH_FLT)
        scale = gh_env_ms(&cur, kind == GH_FLT, 0.0f) * 1.33f;
    bip = kind == GH_WAVE || kind == GH_LFO;
    for (i = 0; i < CUE_PTS; i++) {
        float v = gh_value(kind, &cur, (float)i / (float)(CUE_PTS - 1u), scale);
        pts[i] = bip ? 0.5f + 0.5f * fm_clampf(v, -1.0f, 1.0f) : fm_clampf(v, 0.0f, 1.0f);
    }
    cue_line(&cue, pts, 1500.0f);
    app_say("THE CURVE AS SOUND", PAGE_NAME[ui.focus % F_N]);
}

static void input(void)
{
    uint32_t btn = plat_buttons() | remote_btn, keys = plat_keys(), k;
    int32_t e;
    keys_in(keys);
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if ((btn & bit) && !(ui.btn & bit))
            press(k, btn);
        else if (!(btn & bit) && (ui.btn & bit))
            release_btn(k);
    }
    {   /* SEL alone: a tap (once the double-tap window has passed) reads the screen; held a second, the curve */
        uint32_t now = plat_ms();
        if (ui.sel_down && !ui.sel_used && ms_since(now, ui.sel_down_at) >= 1000u) {
            ui.sel_used = 1;
            sonify_page();
        }
        if (ui.sel_tap_t && !ui.sel_down && !ui.sel_latched && ms_since(now, ui.sel_tap_t) >= 380u) {
            ui.sel_tap_t = 0;
            read_page();
        }
    }
    if (ui.glo_down && ms_since(plat_ms(), ui.glo_down) >= 1500u) {   /* GLO held 1.5 s: Zoom on or off (kept) */
        ui.glo_down = 0;
        set.zoom = (uint8_t)!set.zoom;
        if (!les.mode)                   /* (kept once it is quiet; in the Hub, with its progress when it closes) */
            set_pending = 1;
        else
            ui.zoom_dirty = 1;
        app_say("ZOOM", set.zoom ? "ON: LARGE PRINT" : "OFF");
    }
    for (k = 0; k < NE; k++) {
        e = plat_enc((int)k) + remote_enc[k];
        remote_enc[k] = 0;
        if (e == 0)
            continue;
        if (k == EN_SELECT) {
            ui.last_input = plat_ms();
            if (ui.glo) {
                ui.glo_item = (uint8_t)clamp((int32_t)ui.glo_item + (e > 0 ? 1 : -1), 0, G_N - 1);
                glo_say();
                ui.redraw = 1;
                continue;
            }
            if (les.mode == HUB_MENU) {
                les.item = (uint8_t)clamp((int32_t)les.item + (e > 0 ? 1 : -1), 0, (int32_t)(NCHAPTERS + NTIERS) - 1);
                les_menu_say();
                ui.redraw = 1;
                continue;
            }
            if (les.mode == HUB_TRAIN) {
                app_say("SELECT", "NOT IN THE EAR TRAINER");
                continue;
            }
            if (les.mode == HUB_LESSON && !ui.saving && !(les_step()->allow & LA_BROWSE)) {
                app_say("LOCKED IN THIS STEP", "SELECT");
                continue;
            }
            if (ui.saving) {
                char t[24] = "SAVE TO ";
                ui.save_slot = (uint8_t)clamp((int32_t)ui.save_slot + e, 0, (int32_t)NUSER - 1);
                slot_name(SUB_NFACTORY + ui.save_slot, t + 8);
                app_say(t, user[ui.save_slot].name);
            } else {
                if (shift()) {           /* SEL + SELECT: the other bank, the same number (F12 <-> U12) */
                    ui.sel_used = 1;
                    load_slot(set.slot < SUB_NFACTORY ? set.slot + SUB_NFACTORY : set.slot - SUB_NFACTORY);
                } else {
                    load_slot((uint32_t)clamp((int32_t)set.slot + e, 0, (int32_t)NSLOTS - 1));
                }
                les_event(EV_BROWSE);
            }
            ui.redraw = 1;
            continue;
        }
        turn(k, e);
    }
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    if (set.focus_exit && ui.focus && ms_since(plat_ms(), ui.last_input) >= 8000u)   /* GLO: page auto-exit */
        focus_set(F_HOME);
    {   /* GLO: the rest reminder. Time with notes sounding adds up; five quiet minutes count as a rest (it starts
         * again). At the set time the screen and the reader suggest a short break, once, and it starts again. */
        uint32_t now = plat_ms(), dt = ms_since(now, ui.rest_t);
        ui.rest_t = now;
        if (dt > 1000u)
            dt = 1000u;
        if (sub_voices_active(&eng)) {
            ui.played_ms += dt;
            ui.quiet_ms = 0;
        } else if ((ui.quiet_ms += dt) >= 300000u) {
            ui.played_ms = 0;
        }
        if (set.rest) {
            static const uint32_t MIN[4] = {0, 20, 30, 45};
            if (ui.played_ms >= MIN[set.rest & 3u] * 60000u) {
                ui.played_ms = 0;
                app_say("EAR BREAK", "REST YOUR EARS A FEW MINUTES");
                ui.msg_until = now + 6000u;
            }
        }
    }
    {   /* lights: the open page's button, SEL latched, latch, SAVE while edited or saving; the buttons in use
         * glow (GLO: low, high or off), REC not (it does nothing) */
        uint32_t lit = btn;
        if (ui.focus == F_FILTER || ui.focus == F_ENV_FLT || ui.focus == F_ENV_AMP)
            lit |= 1u << B_ENV;
        if (ui.focus == F_DLY || ui.focus == F_REV)
            lit |= 1u << B_FX;
        if (ui.focus == F_HOME && !ui.glo && !ui.saving && les.mode != HUB_MENU)
            lit |= 1u << B_HOME;
        if (ui.focus == F_VOICE)
            lit |= 1u << B_SEQ;
        if (ui.focus == F_OSC)
            lit |= 1u << B_EDIT;
        if (ui.focus == F_LFO)
            lit |= 1u << B_LFO;
        if (ui.sel_latched)
            lit |= 1u << B_SEL;
        if (ui.latch || (ui.focus >= F_ARP && ui.focus <= F_TURING))
            lit |= 1u << B_ARP;
        if (gen.run)
            lit |= 1u << B_PLAY;
        if (ui.saving || edited())
            lit |= 1u << B_SAVE;
        if (ui.glo)
            lit |= 1u << B_GLO;
        if (les.ref_t0)
            lit |= 1u << B_PLAY;
        {
            uint32_t hint = les.mode == HUB_LESSON && (les_step()->flags & LF_KEYHINT) ? (1u | 1u << 26) : 0u;
            plat_lights(lit, keys, set.glow == 2u ? 0u : (((1u << NB) - 1u) & ~(1u << B_REC)) & ~lit, hint & ~keys,
                        set.glow == 1u ? 2 : 1);
        }
    }
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------- draw --- */

/* the spectrum beside the scope: 16 bands from 80 Hz to 10 kHz (a third of an octave and more each), measured with
 * Goertzel filters over the voices' last 512 samples (Hann window), in dB over 54 dB; bars fall slowly */
static void spectrum_draw(int32_t x0, int32_t y0, int32_t w, int32_t h)
{
    static float win[SUB_TAP_LEN], bar[16];
    static int ready;
    uint32_t b, i, wpos = eng.tap_w;
    if (!ready) {
        for (i = 0; i < SUB_TAP_LEN; i++)
            win[i] = 0.5f - 0.5f * fm_cosf(6.2831853f * (float)i / (float)(SUB_TAP_LEN - 1u));
        ready = 1;
    }
    for (b = 0; b < 16u; b++) {
        float hz = 80.0f * fm_exp2f((float)b * (6.966f / 15.0f));   /* 80 Hz .. 10 kHz */
        float k = 2.0f * fm_cosf(6.2831853f * hz / SR), s1 = 0.0f, s2 = 0.0f, p, db, lv;
        int32_t bh;
        for (i = 0; i < SUB_TAP_LEN; i++) {
            float s0 = eng.tap[(wpos + i) % SUB_TAP_LEN] * win[i] + k * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        p = s1 * s1 + s2 * s2 - k * s1 * s2;
        db = 10.0f * fm_log2f(p * (4.0f / 65536.0f) + 1e-12f) * 0.30103f;   /* (0 dB: a full-scale sine) */
        lv = fm_clampf((db + 54.0f) / 54.0f, 0.0f, 1.0f);
        bar[b] = lv > bar[b] ? lv : bar[b] * 0.85f;
        bh = (int32_t)(bar[b] * (float)h);
        if (bh > 0)
            cv_rect(x0 + (int32_t)b * (w / 16), y0 + h - bh, w / 16 - 1, bh, C_HI);
        cv_rect(x0 + (int32_t)b * (w / 16), y0 + h, w / 16 - 1, 1, C_LINE);
    }
}

static void draw(void)
{
    char t[40];
    uint32_t i, now = plat_ms();
    int sh = shift();
    /* header: slot and name (or a message), badges */
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(6, 2, &FONT_XS, ui.msg[0], C_WHITE);
        (void)x;
        cv_text(6, 17, &FONT_XS, ui.msg[1], C_HI);
    } else if (les.mode) {
        cv_text(6, 8, &FONT_B, les.mode == HUB_MENU ? "LEARNING HUB" : les.mode == HUB_TRAIN ? "EAR TRAINER" : CHAPTERS[les.ch].title, C_WHITE);
    } else {
        slot_name(set.slot, t);
        cv_text(6, 8, &FONT_B, t, C_GRAY);
        cv_text(44, 8, &FONT_B, cur.name, C_WHITE);
    }
    {
        int32_t x = 236, bat = plat_battery();
        if (bat >= 0) {                  /* the battery (Evenkeel-FM1's: the stock scale, 501 empty to 591 full);
                                          * a bolt when a USB host powers the FM-1 */
            int32_t raw = plat_battery_raw(), pc = raw > 0 ? (raw - 501) * 100 / 90 : bat * 33;
            pc = clamp(pc, 0, 100);
            cv_rect(214, 10, 20, 11, C_GRAY);
            cv_rect(215, 11, 18, 9, C_BLACK);
            cv_rect(234, 13, 2, 5, C_GRAY);
            if (bat == 4) {
                cv_line(226, 12, 221, 16, C_HI);
                cv_line(221, 16, 227, 15, C_HI);
                cv_line(227, 15, 222, 19, C_HI);
            } else if (pc * 16 / 100 > 0) {
                cv_rect(216, 12, pc * 16 / 100, 7, pc > 10 ? C_HI : RGB(226, 75, 74));
            }
            x = 208;
        }
        if (les.mode != HUB_MENU && (ui.compare || edited())) {   /* EDITED; while comparing, A: BEFORE */
            const char *ab = ui.compare ? "A: BEFORE" : "EDITED";
            x -= text_w(&FONT_T, ab) + 8;
            cv_rect(x - 3, 9, text_w(&FONT_T, ab) + 6, 13, ui.compare ? C_HI : C_DIM);
            cv_text(x, 10, &FONT_T, ab, ui.compare ? C_BLACK : C_WHITE);
        }
        if (sh) {
            x -= text_w(&FONT_XS, "SEL") + 10;
            cv_rect(x - 2, 8, text_w(&FONT_XS, "SEL") + 6, 16, ui.sel_latched ? C_WHITE : C_HI);
            cv_text(x + 1, 9, &FONT_XS, "SEL", C_BLACK);
        }
    }
    cv_blit(0, 0);

    /* main: save screen, or PRESETS / ALGORITHM and the four knobs for the layer and page in force */
    cv_begin(240, 144, C_BLACK);
    if (les.mode == HUB_MENU) {          /* (the save screen and settings show in a lesson too: what it teaches) */
        les_draw_menu();
    } else if (ui.glo) {
        /* six rows at a time, scrolling with the one picked; a bar at the right shows where in the list */
        uint32_t first = ui.glo_item < 2u ? 0u : ui.glo_item - 2u;
        if (first > G_N - 6u)
            first = G_N - 6u;
        cv_text(6, 0, &FONT_T, "SETTINGS", C_HI);
        t[0] = 0;
        int_text(t, (int32_t)ui.glo_item + 1, 0);
        text_cat(t, " OF ");
        int_text(t, G_N, 0);
        cv_text(234 - text_w(&FONT_T, t), 0, &FONT_T, t, C_GRAY);
        cv_rect(237, 14, 2, 114, C_LINE);
        cv_rect(237, 14 + (int32_t)(first * 114u / G_N), 2, (int32_t)(6u * 114u / G_N), C_HI);
        for (i = first; i < first + 6u; i++) {
            int32_t y = 14 + (int32_t)(i - first) * 19;
            int on = i == ui.glo_item;
            if (on)
                cv_rect(2, y - 1, 233, 18, C_DIM);
            cv_text(8, y + 1, &FONT_XS, G_NAME[i], on ? C_WHITE : C_GRAY);
            glo_text(i, t);
            cv_text(230 - text_w(&FONT_XS, t), y + 1, &FONT_XS, t, on ? C_WHITE : C_HI);
        }
        cv_text(8, 131, &FONT_T, "SELECT: PICK   KNOB 1: CHANGE   HOME: DONE", C_GRAY);
    } else if (ui.saving) {               /* the slot, what is there now, and the name being given */
        char sl[8];
        uint32_t k;
        slot_name(SUB_NFACTORY + ui.save_slot, sl);
        cv_text(8, 0, &FONT_T, "SAVE TO", C_GRAY);
        cv_text(8, 12, &FONT_L, sl, C_WHITE);
        cv_text(80, 14, &FONT_T, "NOW HOLDS", C_GRAY);
        cv_text(80, 26, &FONT_XS, user[ui.save_slot].name, C_AMB);
        cv_text(8, 56, &FONT_T, "NAME", C_GRAY);
        for (k = 0; k < PATCH_NAME_LEN - 1u; k++) {   /* eleven places; the cursor's boxed */
            int32_t x = 8 + (int32_t)k * 20;
            char c[2] = {ui.save_name[k], 0};
            if (k == ui.name_pos)
                cv_rect(x - 2, 68, 18, 22, C_DIM);
            cv_rect(x, 88, 14, 1, k == ui.name_pos ? C_WHITE : C_GRAY);
            cv_text(x + 2, 70, &FONT_XS, c, k == ui.name_pos ? C_WHITE : C_HI);
        }
        cv_text(8, 100, &FONT_T, "KNOB 1: PLACE   KNOB 2: LETTER   KNOB 3: CLEAR", C_GRAY);
        cv_text(8, 114, &FONT_T, "SELECT: SLOT   SAVE: STORE   HOME: CANCEL", C_GRAY);
    } else {
        page_view(now, sh);
    }
    cv_blit(0, 34);

    /* footer: a scope of the voices (before FX), and the status line */
    cv_begin(240, 60, C_BLACK);
    if (les.mode == HUB_LESSON && set.zoom) {   /* (Zoom: the instruction is above; here the targets, or what the knob does) */
        if (zoom_focus(now) != NONE)
            fit_draw(6, 0, 228, 42, explain(ui.touched_id), C_AMB);
        else
            zoom_targets();
    } else if (les.mode == HUB_LESSON) {        /* the step's instruction */
        wrap_draw(6, 0, 228, &FONT_T, 12, 3, les_step()->text, C_GRAY);
    } else if (les.mode == HUB_TRAIN) {
        tr_footer();
    } else {                             /* what you touch, in plain words; then the sound, live */
        uint32_t w = eng.tap_w, x;
        int32_t prev = 34, tid = ui.touched_id;
        int recent = ms_since(now, ui.touched_at) < 8000u && ui.touched_enc >= 0 && !ui.glo && !ui.saving
                     && knob_param((uint32_t)ui.touched_enc, 0) == tid;     /* (still on this page) */
        if (ui.glo) {                    /* the setting picked, in plain words */
            if (set.zoom)
                fit_draw(6, 0, 228, 42, G_ABOUT[ui.glo_item % G_N], C_AMB);
            else
                wrap_draw(6, 0, 228, &FONT_T, 11, 2, G_ABOUT[ui.glo_item % G_N], C_AMB);
            x = 236u;
        } else if (les.mode == HUB_OFF && !ui.glo && !ui.saving && set.zoom) {   /* Zoom: the words larger, no scope */
            fit_draw(6, 0, 228, 42, recent ? explain(tid) : PAGE_ABOUT[ui.focus % F_N], recent ? C_AMB : C_GRAY);
            x = 236u;
        } else if (les.mode == HUB_OFF && !ui.glo && !ui.saving) {
            wrap_draw(6, 0, 228, &FONT_T, 11, 2, recent ? explain(tid) : PAGE_ABOUT[ui.focus % F_N],
                      recent ? C_AMB : C_GRAY);
            x = 0;
        } else {
            x = 0;
        }
        if (x < 236u && !set.lowmo) {    /* the wave at the left, its spectrum at the right (Low-Motion: neither) */
            for (x = 0; x < 114u; x++) {
                float s = eng.tap[(w + SUB_TAP_LEN - 114u + x) % SUB_TAP_LEN];
                int32_t y = 34 - (int32_t)(fm_clampf(s * 2.5f, -1.0f, 1.0f) * 8.0f);
                cv_line(2 + (int32_t)x, prev, 3 + (int32_t)x, y, C_HI);
                prev = y;
            }
            spectrum_draw(122, 26, 114, 17);
        }
    }
    {
        char n[8];
        t[0] = 0;
        text_cat(t, "OCT ");
        n[0] = set.octave < 0 ? '-' : '+';
        n[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
        n[2] = 0;
        text_cat(t, n);
        text_cat(t, "  VOICES ");
        n[0] = (char)('0' + sub_voices_active(&eng));
        n[1] = 0;
        text_cat(t, n);
        text_cat(t, "  CPU ");
        {
            uint32_t pc = plat_cpu_pct(), j = 0;
            if (pc >= 100u)
                n[j++] = (char)('0' + pc / 100u % 10u);
            if (pc >= 10u)
                n[j++] = (char)('0' + pc / 10u % 10u);
            n[j++] = (char)('0' + pc % 10u);
            n[j++] = '%';
            n[j] = 0;
            text_cat(t, n);
        }
        if (ui.latch)
            text_cat(t, "  LATCH");
        if (gen.run) {
            text_cat(t, "  ");
            text_cat(t, PAGE_NAME[F_ARP + gen_p[GEN_MODE] % 4u]);
            text_cat(t, " ");
            int_text(t, set.tempo, 0);
        }
        if (les.mode == HUB_TRAIN) {
            t[0] = 0;
            text_cat(t, les.reveal ? "OCT+ ANOTHER" : "OCT+ CHECK  OCT- ANOTHER");
            text_cat(t, ui.focus ? "  PLAY: HEAR  HOME: HOME" : "  PLAY: HEAR  HOME: HUB");
        } else if (les.mode == HUB_LESSON) {        /* in a lesson: what the buttons do, instead */
            const lstep_t *st = les_step();
            uint32_t j;
            t[0] = 0;
            text_cat(t, st->type == L_CHALLENGE ? "OCT+ SCORE" : "OCT+ NEXT");
            text_cat(t, ui.saving ? "  SAVE: STORE  HOME: CANCEL" : ui.glo ? "  HOME: BACK TO THE STEP"
                        : ui.focus ? "  OCT- BACK  PLAY: HEAR  HOME: HOME" : "  OCT- BACK  PLAY: HEAR  HOME: HUB");
            for (j = 0; st->type == L_TARGET && j < st->n; j++) {   /* a target on another page: say where */
                int sl = 0, here = 0;
                int32_t pg = param_page(st->t[j].p, &sl), k;
                if ((st->flags & LF_SEQ) && j != les.stage)
                    continue;
                for (k = 0; k < 4; k++)
                    here |= knob_param(EN_K1 + (uint32_t)k, sh) == (int32_t)st->t[j].p;
                here |= knob_param(EN_PRESET, sh) == (int32_t)st->t[j].p || knob_param(EN_ALGO, sh) == (int32_t)st->t[j].p;
                if (here || pg < 0)
                    continue;
                t[0] = 0;                /* "FILTER: FILTER PAGE, ENV 1", "CUTOFF: HOME PAGE" */
                text_cat(t, sub_param(st->t[j].p)->name);
                text_cat(t, ": ");
                text_cat(t, PAGE_NAME[pg]);
                text_cat(t, " PAGE");
                if (pg != F_HOME) {
                    text_cat(t, ", ");
                    text_cat(t, PAGE_BTN[pg]);
                    if (PAGE_NN[pg] > 1u) {
                        text_cat(t, " ");
                        int_text(t, PAGE_OF[pg], 0);
                    }
                }
                (void)sl;
                break;
            }
        }
        if (set.zoom && text_w(&FONT_XS, t) <= 232)   /* (Zoom: larger, where it fits) */
            cv_text(6, 44, &FONT_XS, t, C_GRAY);
        else
            cv_text(6, 44, &FONT_T, t, C_GRAY);
    }
    cv_blit(0, 180);
}

static void speak(void)
{
    char t[64], s[8];
    if (ann_on() && ann_where()) {
        slot_name(set.slot, s);
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, s);
        text_cat(t, " ");
        text_cat(t, cur.name);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* backup and restore (app.h): everything saved is saved at once by SAVE, so there is nothing to flush */
int app_backup_playing(void) { return 0; }
void app_backup_flush(void) {}
void app_backup_hold(int on) { backup_held = (uint8_t)(on != 0); }

void app_backup_restored(void)           /* the U patches and settings from the flash again; the slot reloaded */
{
    storage_load();
    eng.retrigger = set.retrigger;
    load_slot(set.slot);
    ui.saving = 0;
    ui.redraw = 1;
    app_say("RESTORED", "U PATCHES");
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.touched_enc = -1;
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_draw;
    uint32_t now = plat_ms();
    input();
    les_tick(now);
    speak();
    {   /* the settings written in silence: no voice, no phrase, no cue, the generator stopped, for 400 ms (the
         * delay and reverb tails mostly gone) */
        static uint32_t quiet_since;
        if (sub_voices_active(&eng) || gen.run || les.ref_t0 || cue.busy)
            quiet_since = 0;
        else if (!quiet_since)
            quiet_since = now | 1u;
        if (set_pending && quiet_since && ms_since(now, quiet_since) >= 400u) {
            set_pending = 0;
            (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);
        }
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw || ms_since(now, last_draw) >= (set.lowmo ? 250u : 33u)) {   /* ~30 frames a second (Low-Motion: 4, for
                                                                       * what changes by itself: notes, the battery) */
        ui.redraw = 0;
        last_draw = now;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "slot"))
        *got = set.slot;
    else if (!strcmp(what, "cutoff"))
        *got = cur.filter_cutoff;
    else if (!strcmp(what, "eng_cutoff"))
        *got = eng.patch.filter_cutoff;
    else if (!strcmp(what, "ftype"))
        *got = sub_param_get(&cur, P_FTYPE);
    else if (!strcmp(what, "focus"))
        *got = ui.focus;
    else if (!strcmp(what, "shift"))
        *got = shift();
    else if (!strcmp(what, "latched_sel"))
        *got = ui.sel_latched;
    else if (!strcmp(what, "compare"))
        *got = ui.compare;
    else if (!strcmp(what, "edited"))
        *got = edited();
    else if (!strcmp(what, "voices_any"))   /* at least one sounding, or three (a chord) */
        *got = sub_voices_active(&eng) > 0u;
    else if (!strcmp(what, "voices_3"))
        *got = sub_voices_active(&eng) >= 3u;
    else if (!strcmp(what, "voices"))
        *got = (int)sub_voices_active(&eng);
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "latch"))
        *got = ui.latch;
    else if (!strcmp(what, "saving"))
        *got = ui.saving;
    else if (!strcmp(what, "chorus"))
        *got = cur.chorus_mode;
    else if (!strcmp(what, "delay_time"))
        *got = cur.delay_time;
    else if (!strcmp(what, "amp_attack"))
        *got = cur.amp_attack;
    else if (!strcmp(what, "amp_release"))
        *got = cur.amp_release;
    else if (!strcmp(what, "mode"))
        *got = cur.osc_mode;
    else if (!strcmp(what, "mix"))
        *got = cur.osc_mix;
    else if (!strcmp(what, "osc2_wave"))
        *got = cur.osc2_wave;
    else if (!strcmp(what, "semi"))
        *got = cur.osc2_semi;
    else if (!strcmp(what, "detune"))
        *got = cur.osc2_detune;
    else if (!strcmp(what, "silent_hint"))
        *got = !strcmp(ui.msg[1], "OSC2 SILENT: RAISE MIX");
    else if (!strcmp(what, "gain"))
        *got = cur.master_gain;
    else if (!strcmp(what, "glo"))
        *got = ui.glo;
    else if (!strcmp(what, "glo_item"))
        *got = ui.glo_item;
    else if (!strcmp(what, "midi_ch"))
        *got = set.midi_ch;
    else if (!strcmp(what, "local_off"))
        *got = set.local_off;
    else if (!strcmp(what, "tune"))
        *got = set.tune;
    else if (!strcmp(what, "eng_tune_c"))
        *got = (int)(eng.tune * 100.0f + (eng.tune < 0.0f ? -0.5f : 0.5f));
    else if (!strcmp(what, "dim"))
        *got = set.dim;
    else if (!strcmp(what, "glow"))
        *got = set.glow;
    else if (!strcmp(what, "focus_exit"))
        *got = set.focus_exit;
    else if (!strncmp(what, "name_c", 6))   /* the patch's name, a character: name_c0 .. name_c10 */
        *got = (uint8_t)cur.name[(what[6] - '0') * (what[7] ? 10 : 1) + (what[7] ? what[7] - '0' : 0)];
    else if (!strcmp(what, "gen_run"))
        *got = gen.run;
    else if (!strcmp(what, "gen_mode"))
        *got = set.gen[GEN_MODE];
    else if (!strcmp(what, "gen_notes"))
        *got = (int)gen.notes;
    else if (!strcmp(what, "gen_key"))
        *got = set.gen[GC_KEY];
    else if (!strcmp(what, "tempo"))
        *got = set.tempo;
    else if (!strcmp(what, "lowmo"))
        *got = set.lowmo;
    else if (!strcmp(what, "earcons"))
        *got = set.earcons;
    else if (!strcmp(what, "sonify"))
        *got = set.sonify;
    else if (!strcmp(what, "reads"))
        *got = (int)ui.reads;
    else if (!strcmp(what, "cue_seq"))
        *got = (int)cue.seq;
    else if (!strcmp(what, "zoom"))
        *got = set.zoom;
    else if (!strcmp(what, "theme"))
        *got = set.theme;
    else if (!strcmp(what, "comfort"))
        *got = set.comfort;
    else if (!strcmp(what, "eng_comfort"))
        *got = eng.comfort;
    else if (!strcmp(what, "rest"))
        *got = set.rest;
    else if (!strcmp(what, "hub"))
        *got = les.mode;
    else if (!strcmp(what, "hub_item"))
        *got = les.item;
    else if (!strcmp(what, "les_ch"))
        *got = les.ch;
    else if (!strcmp(what, "les_step"))
        *got = les.step;
    else if (!strncmp(what, "goto_", 5)) {   /* (tests: goto_C_S opens chapter C at step S, as from the Hub) */
        int c = 0, st = 0;
        const char *q = what + 5;
        while (*q >= '0' && *q <= '9')
            c = c * 10 + (*q++ - '0');
        if (*q == '_')
            q++;
        while (*q >= '0' && *q <= '9')
            st = st * 10 + (*q++ - '0');
        if (les.mode == HUB_OFF)
            les_open();
        les_chapter_start((uint32_t)c);
        les.step = (uint8_t)st;
        les_step_start();
        *got = 1;
    } else if (!strcmp(what, "home_page")) {   /* (tests: back to Home without leaving the lesson) */
        ui.focus = F_HOME;
        *got = 1;
    } else if (!strcmp(what, "last_locked"))
        *got = ui.last_locked;
    else if (!strcmp(what, "touched_p"))
        *got = ui.touched_id;
    else if (!strcmp(what, "les_stage"))
        *got = les.stage;
    else if (!strcmp(what, "les_done"))
        *got = les.done_at != 0;
    else if (!strcmp(what, "les_score"))
        *got = les.score;
    else if (!strcmp(what, "les_ref"))
        *got = les.ref_t0 != 0;
    else if (!strcmp(what, "progress0"))
        *got = set.progress[0];
    else if (!strcmp(what, "progress1"))
        *got = set.progress[1];
    else if (!strcmp(what, "progress14"))
        *got = set.progress[14];
    else if (!strcmp(what, "text_clip")) {  /* (tests: text clipped / overlapping since the last read) */
        *got = tb_clip;
        tb_clip = 0;
    } else if (!strcmp(what, "text_overlap")) {
        *got = tb_over;
        tb_over = 0;
    } else if (!strncmp(what, "contrast_", 9)) {   /* contrast_T: 1 if theme T's weakest text is 4.5:1 or more on what
                                                    * it sits on (WCAG AA) */
        const theme_t *t = &THEMES[(uint32_t)atoi(what + 9) % NTHEMES];
        const uint16_t txt[4] = {t->c[2], t->c[3], t->c[4], t->fg}, under[2] = {t->bg, t->c[0]};
        uint32_t i, j, m = 999u;
        for (i = 0; i < 4u; i++)
            for (j = 0; j < 2u; j++)
                if (contrast10(txt[i], under[j]) < m)
                    m = contrast10(txt[i], under[j]);
        fprintf(stderr, "theme %s: weakest text contrast %u.%u:1\n", t->name, (unsigned)(m / 10u), (unsigned)(m % 10u));
        *got = m >= 45u;
    } else if (!strcmp(what, "set_pending"))   /* (tests: settings waiting for silence to be written) */
        *got = set_pending;
    else if (!strcmp(what, "progress_ch"))   /* (tests: the open chapter's steps done, bit 15 the chapter) */
        *got = set.progress[les.ch];
    else if (!strcmp(what, "osc1"))
        *got = cur.osc1_morph;
    else if (!strcmp(what, "tr_tier"))
        *got = les.tier;
    else if (!strcmp(what, "tr_attempt"))
        *got = les.attempt;
    else if (!strcmp(what, "tr_pass"))
        *got = les.pass;
    else if (!strcmp(what, "tr_reveal"))
        *got = les.reveal;
    else if (!strcmp(what, "tr_far"))         /* the round starts far from its target */
        *got = les_score_m(&cur, &les.tgt, les.tr_mask) < 80u;
    else if (!strcmp(what, "stars"))
        *got = set.progress[15];
    else if (!strcmp(what, "tr_cheat")) {     /* (the test's hand: your sound becomes the target) */
        cur = les.tgt;
        engine_load(&cur);
        *got = 1;
    }
    else if (!strcmp(what, "eng_osc1"))
        *got = eng.patch.osc1_morph;
    else if (!strcmp(what, "stored_osc1"))
        *got = stored.osc1_morph;
    else
        return 0;
    return 1;
}
#endif

#include "remote.h"                      /* Subtract 101 from a computer, over USB (the installer's Controls, the MCP server) */
