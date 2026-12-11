/* Subtract 101: the app. Controls per docs/design/master-design.md section 3: direct knobs plus the SEL layer, three
 * Focus views (ENV, FX, Detail), A/B compare, the save flow, note latch. Part of fm1-base's unity build
 * (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope.
 * GLO settings (SEL + GLO), the Learning Hub (SEL + HOME). Not in this build yet: the Ear Trainer, ghost curves,
 * the spectrum, earcons, Zoom, View B. */
#include "fastmath.h"
#include "sub_engine.h"
#include "lessons.h"

#define SR 44117.647f                    /* the FM-1's measured rate (fm1-dev wiki: Audio Output) */
#define NSLOTS 32u                       /* F01-F16, then U01-U16 */
#define SET_MAGIC 0x53314D46u            /* "FM1S" settings record */

/* --------------------------------------------------------------- engine --- */
static PLAT_POOL sub_fxmem_t fxmem;      /* delay and reverb lines, chorus: ~91 KB in fm1-base's pool */
static sub_engine_t eng;
static float ren_l[APP_BLOCK], ren_r[APP_BLOCK];
static float gain_now;
static volatile uint8_t midi_ch_in;      /* GLO MIDI channel: 0 = omni, 1..16 (read in the render) */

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
        sub_render(&eng, ren_l, ren_r, len);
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
    uint8_t focus_exit;                  /* 1: a Focus closes after 8 s with no turn or press */
    uint8_t rsv[1];
    /* v2: the Learning Hub's progress, a word a chapter: bit n = step n done, bit 15 = the chapter done */
    uint16_t progress[16];
} settings_t;
#define SET_V1_SIZE 16u                  /* a v1 record (no progress): loaded, the progress zero */
static settings_t set;
static Patch_t user[16];                 /* U01-U16 (OBJ_USER, 1,024 bytes) */

static Patch_t stored;                   /* the slot as saved: A */
static Patch_t cur;                      /* what plays and is edited: B (mirrors the engine's patch) */

static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.version = 2;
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
}

static void storage_load(void)
{
    uint32_t i;
    int n = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    if (n == (int)SET_V1_SIZE) {         /* v1: no progress yet */
        memset(set.progress, 0, sizeof set.progress);
        set.version = 2;
    }
    if ((n != (int)sizeof set && n != (int)SET_V1_SIZE) || set.magic != SET_MAGIC
        || set.octave < -2 || set.octave > 2 || set.transpose < -12 || set.transpose > 12 || set.slot >= NSLOTS
        || set.midi_ch > 16u || set.local_off > 1u || set.tune < -50 || set.tune > 50 || set.dim > 3u
        || set.glow > 2u || set.focus_exit > 1u)
        settings_defaults();
    if (plat_store_load(OBJ_USER, user, sizeof user) != (int)sizeof user)
        for (i = 0; i < 16u; i++)
            user[i].magic = 0;
    for (i = 0; i < 16u; i++)           /* anything that fails its check becomes INIT SAW */
        if (!sub_patch_valid(&user[i]))
            sub_patch_factory(0, &user[i]);
}

static void slot_patch(uint32_t slot, Patch_t *p)
{
    if (slot < 16u)
        sub_patch_factory(slot, p);
    else
        *p = user[slot - 16u];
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
enum { F_NONE, F_ENV_AMP, F_ENV_FLT, F_FX, F_DETAIL };
enum { MACRO_AR = 100, MACRO_DS = 101, NONE = -1 };

static struct {
    char msg[2][28];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t focus;
    uint8_t sel_latched, sel_used, sel_down;
    uint32_t sel_tap_t;
    uint8_t compare;                     /* 1: playing A (the stored patch); cur kept aside in keep */
    Patch_t keep;
    uint8_t saving, save_slot;
    uint8_t latch;                       /* note latch (ARP) */
    uint32_t latched[4];                 /* MIDI notes latched, a bit each */
    int8_t held_note[NKEYS];             /* the note each key started (octave changes don't strand it) */
    int32_t touched_enc;                 /* the last encoder turned, and when: its card lit */
    uint32_t touched_at;
    uint32_t glo_down;
    uint8_t glo, glo_item;               /* the GLO settings page (SEL + GLO), and the setting picked */
    settings_t glo_was;                  /* the settings as the page opened: saved on leaving only if changed */
    uint32_t last_input;                 /* the last turn or press (Focus auto-exit) */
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
    uint32_t n = slot % 16u + 1u;
    t[0] = slot < 16u ? 'F' : 'U';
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
    switch (ui.focus) {
    case F_ENV_AMP:
    case F_ENV_FLT:
        if (enc >= EN_K1 && enc <= EN_K4 && !sh)
            return (int32_t)((ui.focus == F_ENV_AMP ? P_AMP_A : P_FLT_A) + (enc - EN_K1));
        if (enc >= EN_K1)
            return NONE;
        break;
    case F_FX:
        if (enc >= EN_K1 && !sh)
            return (int32_t)(P_DLY_TIME + (enc - EN_K1));
        if (enc == EN_K1)
            return P_CHORUS;
        if (enc >= EN_K1)
            return NONE;
        break;
    case F_DETAIL:
        if (enc >= EN_K1 && !sh) {
            static const int32_t D[4] = {P_OSC2_WAVE, P_MOD_DEPTH, P_KEYTRACK, P_DRIVE};
            return D[enc - EN_K1];
        }
        if (enc == EN_K1)
            return P_SUB_OCT;
        if (enc == EN_K2)
            return P_GLIDE;
        if (enc == EN_K4)
            return P_GAIN;                   /* the patch's level, against the others */
        if (enc >= EN_K1)
            return NONE;
        break;
    default:
        break;
    }
    switch (enc) {
    case EN_PRESET: return sh ? P_MIX : P_OSC1_WAVE;
    case EN_ALGO: return sh ? P_SEMI : P_DETUNE;
    case EN_K1: return sh ? P_FTYPE : P_CUTOFF;
    case EN_K2: return sh ? P_ENV_AMT : P_RES;
    case EN_K3: return sh ? MACRO_DS : MACRO_AR;
    case EN_K4: return sh ? P_LFO_DEPTH : P_LFO_RATE;
    default: return NONE;
    }
}

static uint8_t env_byte(float ms)        /* the envelope curve's inverse: the byte for a time */
{
    float x = (ms - 1.0f) * (1.0f / 5999.0f);
    int32_t v;
    if (x <= 0.0f)
        return 0;
    v = (int32_t)(127.0f * fm_powf(x, 1.0f / 3.0f) + 0.5f);
    return (uint8_t)clamp(v, 0, 127);
}

static int32_t ds_pos(const Patch_t *p)  /* where the D/S macro sits for this patch */
{
    float ms;
    if (p->amp_sustain)
        return 64 + ((int32_t)p->amp_sustain * 63 + 63) / 127;
    ms = sub_env_ms((float)p->amp_decay);
    if (ms <= 30.0f)
        return 0;
    return clamp((int32_t)(63.0f * fm_log2f(ms * (1.0f / 30.0f)) / fm_log2f(2000.0f / 30.0f) + 0.5f), 0, 63);
}

static void set_both(uint32_t id, int32_t v)   /* the edit and the engine's copy, a byte at a time */
{
    sub_param_set(&cur, id, v);
    sub_param_set(sub_edit_patch(&eng), id, v);
}

static void macro(int32_t which, int32_t e)
{
    char a[16], b[16], t[28];
    if (which == MACRO_AR) {             /* Attack = m, Release = m + 9: the tail rings ~1.5x the swell */
        int32_t m = clamp((int32_t)cur.amp_attack + e, 0, 127), r = clamp(m + 9, 0, 127);
        set_both(P_AMP_A, m);
        set_both(P_FLT_A, m);
        set_both(P_AMP_R, r);
        set_both(P_FLT_R, r);
        sub_param_text(P_AMP_A, m, a, sizeof a);
        sub_param_text(P_AMP_R, r, b, sizeof b);
        t[0] = 0;
        text_cat(t, "A ");
        text_cat(t, a);
        text_cat(t, " R ");
        text_cat(t, b);
        app_say("ENV A/R", t);
    } else {                             /* 0-63: pluck length (S 0, D 30 ms .. 2 s); 64-127: sustain up (D 400 ms) */
        int32_t m = clamp(ds_pos(&cur) + e, 0, 127), d, s;
        if (m < 64) {
            d = env_byte(30.0f * fm_powf(2000.0f / 30.0f, (float)m * (1.0f / 63.0f)));
            s = 0;
        } else {
            d = env_byte(400.0f);
            s = clamp(((m - 64) * 127 + 31) / 63, 0, 127);
        }
        set_both(P_AMP_D, d);
        set_both(P_FLT_D, d);
        set_both(P_AMP_S, s);
        set_both(P_FLT_S, s);
        sub_param_text(P_AMP_D, d, a, sizeof a);
        sub_param_text(P_AMP_S, s, b, sizeof b);
        t[0] = 0;
        text_cat(t, "D ");
        text_cat(t, a);
        text_cat(t, " S ");
        text_cat(t, b);
        app_say("ENV D/S", t);
    }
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
enum { G_MIDI_CH, G_LOCAL, G_TUNE, G_GLOW, G_FOCUS_EXIT, G_N };
/* (no Brightness: the FM-1 dims its backlight by switching PA2, which also enables the key and knob matrix, so a
 * dimmed screen made the knobs miss steps on a unit, 2026-12-11; fm1-base's plat_backlight. Until that is solved there,
 * the screen stays full; set.dim is kept, unused) */
static const char *const G_NAME[G_N] = {"MIDI CHANNEL", "LOCAL CONTROL", "MASTER TUNE", "BUTTON GLOW", "FOCUS AUTO-EXIT"};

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
    ui.focus = F_NONE;
    ui.saving = 0;
    ui.sel_latched = 0;
    app_say("SETTINGS", "SELECT: PICK  KNOB 1: CHANGE");
}

static void glo_close(void)
{
    ui.glo = 0;
    if (memcmp(&set, &ui.glo_was, sizeof set)) {
        (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);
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
    default: set.focus_exit = (uint8_t)(d > 0); break;
    }
    apply_settings();
    glo_say();
}

/* -------------------------------------------------------- Learning Hub --- */
/* SEL + HOME opens the Hub (docs/design/curriculum-design.md): SELECT picks a chapter, OCT+ starts it, HOME leaves.
 * In a lesson: OCT+ next (or skip), OCT- back, PLAY/STOP the step's reference sound, SEL + PLAY/STOP the step again,
 * FX compares with the step's start, HOME closes a Focus or SEL first and otherwise goes back to the Hub. Knobs the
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
    uint8_t ref_notes[3], ref_n, ref_off, ref_base, ref_two;   /* (ref_two: then the same on your sound) */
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
    if (id == MACRO_AR)
        return (a & LA_AR) != 0;
    if (id == MACRO_DS)
        return (a & LA_DS) != 0;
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
    focus_set(c->open ? (uint8_t)(c->open - 1u) : F_NONE);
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
    ui.focus = F_NONE;
    ui.sel_latched = 0;
    ui.saving = 0;
    if (ui.compare) {
        cur = ui.keep;
        ui.compare = 0;
    }
    les.keep = cur;
    app_say("LEARNING HUB", "SELECT: CHAPTER  OCT+: START");
    ui.redraw = 1;
}

static void les_ref_stop(void)
{
    uint32_t i;
    if (!les.ref_t0)
        return;
    for (i = 0; i < les.ref_n; i++)
        sub_post_note(&eng, les.ref_notes[i], 0);
    les.ref_t0 = 0;
    sub_post_patch(&eng, &cur);
}

static void les_close(void)              /* back to Free Synth: the patch from before, progress saved */
{
    les_ref_stop();
    les.mode = HUB_OFF;
    ui.focus = F_NONE;
    ui.compare = 0;
    cur = les.keep;
    stored = les.keep_stored;
    set.slot = les.keep_slot;
    sub_post_patch(&eng, &cur);
    if (memcmp(set.progress, les.prog_was, sizeof les.prog_was))
        (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);
    app_say("LEARNING HUB", "CLOSED");
    ui.redraw = 1;
}

static void les_back_to_menu(void)
{
    les_ref_stop();
    les.item = les.mode == HUB_TRAIN ? (uint8_t)(NCHAPTERS + les.tier) : les.ch;
    les.mode = HUB_MENU;
    ui.focus = F_NONE;
    ui.compare = 0;
    les_menu_say();
    ui.redraw = 1;
}

static void les_step_done(void)
{
    les.done_at = plat_ms();
    set.progress[les.ch] |= (uint16_t)(1u << les.step);
    app_say("DONE", "");
    ui.redraw = 1;
}

static void les_next(int dir)            /* OCT+ / OCT-: a step on or back */
{
    const lchap_t *c = &CHAPTERS[les.ch];
    les_ref_stop();
    if (dir > 0 && les_step()->type == L_OBSERVE)   /* an observe step is done when you move on */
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
    app_say(set.progress[les.ch] & 0x8000u ? "CHAPTER DONE" : "END OF CHAPTER", CHAPTERS[les.ch].title);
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
    les.ref_two = 0;
    sub_post_patch(&eng, &les.ref);
    les.ref_base = (uint8_t)base;
    les.ref_n = les.ref.voice_mono ? 1u : 3u;
    les.ref_notes[0] = (uint8_t)base;
    les.ref_notes[1] = (uint8_t)(base + 4u);
    les.ref_notes[2] = (uint8_t)(base + 7u);
    for (i = 0; i < les.ref_n; i++)
        sub_post_note(&eng, les.ref_notes[i], 100);
    les.ref_t0 = plat_ms();
    les.ref_off = 0;
    app_say(st->type == L_CHALLENGE ? "TARGET SOUND" : "REFERENCE", "");
}

static void les_tick(uint32_t now)
{
    const lstep_t *st;
    if (les.ref_t0) {                    /* the reference: a mono patch slides up a fifth; then off, then back */
        uint32_t t = now - les.ref_t0, i;
        if (les.ref_n == 1u && t >= 700u && les.ref_off == 0) {
            sub_post_note(&eng, (int32_t)les.ref_notes[2], 100);   /* (overlapping: it glides) */
            sub_post_note(&eng, (int32_t)les.ref_notes[0], 0);
            les.ref_notes[0] = les.ref_notes[2];
            les.ref_off = 1;
        }
        if (t >= 1600u && les.ref_off < 2u) {
            for (i = 0; i < les.ref_n; i++)
                sub_post_note(&eng, les.ref_notes[i], 0);
            les.ref_off = 2;
        }
        if (les.ref_two && les.ref_off == 2u && t >= 2200u) {   /* then the same, on your sound */
            sub_post_patch(&eng, &cur);
            les.ref_n = cur.voice_mono ? 1u : 3u;
            for (i = 0; i < 3u; i++)
                les.ref_notes[i] = (uint8_t)(les.ref_base + (i == 1u ? 4u : i == 2u ? 7u : 0u));
            for (i = 0; i < les.ref_n; i++)
                sub_post_note(&eng, les.ref_notes[i], 100);
            les.ref_off = 3;
            app_say("YOURS", "");
        }
        if (les.ref_off == 3u && t >= 3800u) {
            for (i = 0; i < les.ref_n; i++)
                sub_post_note(&eng, les.ref_notes[i], 0);
            les.ref_off = 4;
        }
        if (t >= (les.ref_two ? 5400u : 3200u)) {
            les.ref_t0 = 0;
            sub_post_patch(&eng, &cur);
        }
    }
    if (les.mode != HUB_LESSON)
        return;
    st = les_step();
    if (les.done_at) {
        if (now - les.done_at >= 800u)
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
        } else if (now - les.hit_at >= ((st->flags & LF_SEQ) && les.stage + 1u < st->n ? 600u : 1500u)) {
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
            ui.focus = F_NONE;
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
    case B_GLO:
        app_say("SETTINGS", "NOT IN A LESSON");
        return 1;
    case B_SAVE:
        if (!(st->allow & LA_SAVE)) {
            app_say("LOCKED IN THIS STEP", "");
            return 1;
        }
        return 0;
    case B_LFO:
        if (!les_allowed(sh ? P_LFO_WAVE : P_LFO_DEST)) {
            app_say("LOCKED IN THIS STEP", sh ? "LFO WAVE" : "LFO DEST");
            return 1;
        }
        return 0;
    case B_EDIT:
        if (!les_allowed(sh ? P_MONO : P_MODE)) {
            app_say("LOCKED IN THIS STEP", sh ? "VOICE" : "OSC MODE");
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

/* ---------------------------------------------------------- ghost curves --- */
/* In a lesson with targets, the footer draws the part of the sound the step is about: the target as a dotted ghost
 * (the patch with the step's targets reached), your sound as a solid line over it (Curriculum 2.3 "ghost curves",
 * drawn from the patch values, nothing rendered). */
#define C_GHOST RGB(70, 205, 245)       /* the target, and only the target: cyan, a hue the amber theme never uses */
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

static void gh_plot(uint32_t kind, const Patch_t *p, float scale, uint16_t col, int dotted)
{
    int bip = kind == GH_WAVE || kind == GH_LFO;     /* around the middle, or up from the floor */
    int32_t x, prev = -1;
    for (x = 0; x < 232; x++) {
        float v = gh_value(kind, p, (float)x / 231.0f, scale);
        int32_t y = bip ? 20 - (int32_t)(fm_clampf(v, -1.0f, 1.0f) * 17.0f) : 38 - (int32_t)(fm_clampf(v, 0.0f, 1.0f) * 35.0f);
        if (prev >= 0 && (!dotted || (x & 3) < 2))
            cv_line(3 + x, prev, 4 + x, y, col);
        prev = y;
    }
}

static void gh_pair(uint32_t kind, const Patch_t *gp);

static int les_draw_ghost(void)                       /* the footer's curve: 1 if drawn */
{
    const lstep_t *st;
    Patch_t g;
    uint32_t kind, i;
    float scale = 1.0f;
    if (les.mode != HUB_LESSON)
        return 0;
    st = les_step();
    if (st->type != L_TARGET || !st->n)
        return 0;
    kind = ghost_kind(st->t[(st->flags & LF_SEQ) ? les.stage : 0].p);
    if (kind == GH_NONE)
        return 0;
    g = cur;                                         /* the ghost: your sound with the step's targets reached */
    for (i = 0; i < st->n; i++)
        if (!(st->flags & LF_SEQ) || i == les.stage)
            sub_param_set(&g, st->t[i].p, st->t[i].v);
    (void)scale;
    gh_pair(kind, &g);
    return 1;
}

static void gh_pair(uint32_t kind, const Patch_t *gp)   /* the ghost (gp, dotted cyan) and your sound (white) */
{
    Patch_t g = *gp;
    float scale = 1.0f;
    if (kind == GH_AMP || kind == GH_FLT)            /* one time scale for both, the longer one */
        scale = fm_maxf(gh_env_ms(&g, kind == GH_FLT, 0.0f), gh_env_ms(&cur, kind == GH_FLT, 0.0f)) * 1.33f;
    if (kind == GH_LEVEL) {                          /* the level: two bars, the target's dotted */
        int32_t wg = 4 + (int32_t)g.master_gain * 228 / 127, wc = 4 + (int32_t)cur.master_gain * 228 / 127, x;
        for (x = 4; x < wg; x += 4)
            cv_rect(x, 8, 2, 10, C_GHOST);
        cv_rect(4, 24, wc - 4, 10, C_WHITE);
        return;
    }
    if (kind == GH_WAVE || kind == GH_LFO)
        cv_line(3, 20, 235, 20, C_LINE);
    gh_plot(kind, &g, scale, C_GHOST, 1);
    gh_plot(kind, &cur, scale, C_WHITE, 0);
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
    focus_set(F_NONE);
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
            ui.focus = F_NONE;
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
            uint32_t i;
            les.ref = les.tgt;
            les.ref_two = 1;
            les.ref_base = les.tgt.voice_mono || les.tgt.category == 1u ? 48u : 60u;
            sub_post_patch(&eng, &les.ref);
            les.ref_n = les.ref.voice_mono ? 1u : 3u;
            for (i = 0; i < 3u; i++)
                les.ref_notes[i] = (uint8_t)(les.ref_base + (i == 1u ? 4u : i == 2u ? 7u : 0u));
            for (i = 0; i < les.ref_n; i++)
                sub_post_note(&eng, les.ref_notes[i], 100);
            les.ref_t0 = plat_ms();
            les.ref_off = 0;
            app_say("TARGET", "");
        }
        return 1;
    case B_GLO:
        app_say("SETTINGS", "NOT IN THE EAR TRAINER");
        return 1;
    case B_SAVE:
        app_say("SAVE", "NOT IN THE EAR TRAINER");
        return 1;
    default:
        return 0;
    }
}

static void tr_draw(void)
{
    char t[48], a[20], b[20];
    uint32_t p, row = 0;
    cv_text(6, 0, &FONT_T, TIER_NAME[les.tier], C_HI);
    cv_text(6, 12, &FONT_B, les.pass ? "A STAR" : les.reveal ? "THE TARGET" : "LISTEN, THEN REBUILD IT", les.pass ? C_HI : C_WHITE);
    t[0] = 0;
    text_cat(t, "TRY ");
    int_text(t, clamp((int32_t)les.attempt + (les.reveal ? 0 : 1), 1, 3), 0);
    text_cat(t, " OF 3");
    if (les.attempt) {
        text_cat(t, "   LAST SCORE ");
        int_text(t, les.score, 0);
        text_cat(t, " %");
    }
    cv_text(6, 34, &FONT_XS, t, C_GRAY);
    t[0] = 0;
    int_text(t, (int32_t)tr_stars(les.tier), 0);
    text_cat(t, tr_stars(les.tier) == 1u ? " STAR" : " STARS");
    cv_text(232 - text_w(&FONT_XS, t), 34, &FONT_XS, t, C_HI);
    if (!les.reveal) {
        static const char *const HINT[NTIERS] = {
            "One thing differs from Init: the wave, the filter, the envelope or the LFO. Find it, by ear.",
            "Two or three things differ, from one part of the synth. Listen for which part, then how far.",
            "A whole factory patch, effects and all, from Init. Start with the wave and the filter."};
        wrap_draw(6, 54, 228, &FONT_XS, 15, 4, HINT[les.tier], C_GRAY);
        return;
    }
    if (les.tier == 2u) {                /* a whole patch: its name */
        t[0] = 0;
        text_cat(t, "IT WAS F");
        int_text(t, les.tr_ref + 1, 0);
        text_cat(t, " ");
        text_cat(t, les.tgt.name);
        cv_text(6, 56, &FONT_XS, t, C_GHOST);
        return;
    }
    for (p = 0; p < P_N && row < 6u; p++) {   /* yours, and the target in the ghost's colour */
        int32_t y = 56 + (int32_t)row * 12, xx;
        if (!(les.tr_mask >> p & 1u) || p == P_FMODE || p == P_SLOPE)
            continue;
        sub_param_text(p, sub_param_get(&cur, p), a, sizeof a);
        sub_param_text(p, sub_param_get(&les.tgt, p), b, sizeof b);
        cv_text(8, y, &FONT_T, sub_param(p)->name, C_GRAY);
        xx = cv_text(100, y, &FONT_T, a, C_WHITE);
        t[0] = 0;
        text_cat(t, "  > ");
        text_cat(t, b);
        cv_text(xx, y, &FONT_T, t, C_GHOST);
        row++;
    }
}

static int tr_draw_footer(void)          /* the lock card, or (once revealed) yours over the target */
{
    uint32_t p, kind = GH_WAVE;
    if (les.mode != HUB_TRAIN)
        return 0;
    if (!les.reveal) {
        cv_rect(3, 4, 234, 34, C_LINE);
        cv_text(120 - text_w(&FONT_XS, "HIDDEN: USE YOUR EARS") / 2, 13, &FONT_XS, "HIDDEN: USE YOUR EARS", C_GRAY);
        return 1;
    }
    for (p = 0; p < P_N; p++)
        if (les.tr_mask >> p & 1u) {
            kind = les.tier == 2u ? GH_WAVE : ghost_kind(p);
            break;
        }
    gh_pair(kind, &les.tgt);
    return 1;
}

static void wrap_draw(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, int32_t lh, uint32_t maxl,
                      const char *s, uint16_t col)   /* words wrapped to width w */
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
        cv_text(x, y + (int32_t)lines * lh, f, line, col);
    }
}

static void les_draw_menu(void)
{
    uint32_t i, top = les.item > 3u ? les.item - 3u : 0u, all = NCHAPTERS + NTIERS;
    char t[24];
    cv_text(6, 0, &FONT_T, les.item >= NCHAPTERS ? "EAR TRAINER" : "CHAPTERS", C_HI);
    if (top + 6u > all)
        top = all - 6u;
    for (i = top; i < top + 6u && i < all; i++) {
        int32_t y = 14 + (int32_t)(i - top) * 20;
        int on = i == les.item;
        if (on)
            cv_rect(2, y - 1, 236, 19, C_DIM);
        if (i >= NCHAPTERS) {            /* the Ear Trainer's tiers, with their stars */
            uint32_t k = i - NCHAPTERS;
            t[0] = 0;
            text_cat(t, "E");
            int_text(t, (int32_t)k + 1, 0);
            cv_text(8, y + 1, &FONT_XS, t, on ? C_WHITE : C_GRAY);
            cv_text(30, y + 1, &FONT_XS, TIER_NAME[k] + 13, on ? C_WHITE : C_GRAY);   /* (after "EAR TRAINER: ") */
            t[0] = 0;
            int_text(t, (int32_t)tr_stars(k), 0);
            text_cat(t, " STARS");
            cv_text(232 - text_w(&FONT_XS, t), y + 1, &FONT_XS, t, on ? C_WHITE : tr_stars(k) ? C_HI : C_DIM);
            continue;
        }
        t[0] = 0;
        int_text(t, (int32_t)i, 0);
        cv_text(8, y + 1, &FONT_XS, t, on ? C_WHITE : C_GRAY);
        cv_text(30, y + 1, &FONT_XS, CHAPTERS[i].title, on ? C_WHITE : C_GRAY);
        t[0] = 0;
        if (set.progress[i] >> 15 & 1u) {
            text_cat(t, "DONE");
        } else {
            int_text(t, (int32_t)les_done_steps(i), 0);
            text_cat(t, "/");
            int_text(t, CHAPTERS[i].ns, 0);
        }
        cv_text(232 - text_w(&FONT_XS, t), y + 1, &FONT_XS, t, on ? C_WHITE : (set.progress[i] >> 15 & 1u) ? C_HI : C_DIM);
    }
    cv_text(8, 131, &FONT_T, "SELECT: CHAPTER   OCT+: START   HOME: LEAVE", C_GRAY);
}

static void les_draw_step(void)
{
    const lchap_t *c = &CHAPTERS[les.ch];
    const lstep_t *st = les_step();
    char t[40], a[20], b[20];
    uint32_t i;
    t[0] = 0;
    text_cat(t, "CH ");
    int_text(t, les.ch, 0);
    text_cat(t, "  STEP ");
    int_text(t, les.step + 1, 0);
    text_cat(t, "/");
    int_text(t, c->ns, 0);
    cv_text(6, 0, &FONT_T, t, C_HI);
    if (st->flags & LF_PHONES)
        cv_text(232 - text_w(&FONT_T, "HEADPHONES"), 0, &FONT_T, "HEADPHONES", C_AMB);
    cv_text(6, 12, &FONT_B, st->title, les.done_at ? C_HI : C_WHITE);
    wrap_draw(6, 32, 228, &FONT_XS, 15, 4, st->text, C_GRAY);
    if (st->type == L_TARGET) {
        for (i = 0; i < st->n; i++) {
            int32_t y = 95 + (int32_t)i * 12;
            const lt_t *tg = &st->t[i];
            int ok = les_target_ok(tg), now_stage = !(st->flags & LF_SEQ) || i == les.stage;
            if ((st->flags & LF_SEQ) && i > les.stage)
                break;
            sub_param_text(tg->p, sub_param_get(&cur, tg->p), a, sizeof a);
            sub_param_text(tg->p, tg->v, b, sizeof b);
            t[0] = 0;
            text_cat(t, sub_param(tg->p)->name);
            cv_text(8, y, &FONT_T, t, now_stage ? C_GRAY : C_DIM);
            {                            /* yours, then the target in the ghost's colour */
                int32_t xx = cv_text(100, y, &FONT_T, a, C_WHITE);
                t[0] = 0;
                text_cat(t, tg->kind == T_MAX ? "  MAX " : tg->kind == T_MIN ? "  MIN " : "  > ");
                text_cat(t, b);
                cv_text(xx, y, &FONT_T, t, C_GHOST);
            }
            if (ok)
                cv_text(226, y, &FONT_T, "OK", C_HI);
        }
    } else {
        static const char *const HINT[6] = {"OCT+: ON", "", "OPEN THE FOCUS", "PRESS FX TO COMPARE", "DO IT",
                                           "OCT+: CHECK MY SCORE"};
        const char *h = HINT[st->type];
        if (st->type == L_CHALLENGE && les.score) {
            t[0] = 0;
            text_cat(t, "LAST SCORE ");
            int_text(t, les.score, 0);
            text_cat(t, " %  (85 % PASSES)");
            h = t;
        }
        cv_text(8, 100, &FONT_XS, les.done_at ? "DONE" : h, les.done_at ? C_HI : C_AMB);
    }
}

static void turn(uint32_t enc, int32_t e)
{
    int32_t id = knob_param(enc, shift()), v, step;
    char t[20];
    if (shift())
        ui.sel_used = 1;
    ui.last_input = plat_ms();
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
    ui.touched_at = plat_ms();
    ui.redraw = 1;
    if (id == NONE) {
        app_say("NOT IN THIS VIEW", "");
        return;
    }
    if (les.mode == HUB_LESSON && !les_allowed(id)) {
        app_say("LOCKED IN THIS STEP", id == MACRO_AR ? "A/R" : id == MACRO_DS ? "D/S" : sub_param((uint32_t)id)->name);
        return;
    }
    leave_compare();
    if (id == MACRO_AR || id == MACRO_DS) {
        macro(id, e);
        return;
    }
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
        } else {
            step = d->max - d->min > 24 && (e > 2 || e < -2) ? 2 : 1;   /* a fast turn moves faster */
            v += e * step;
        }
        set_both((uint32_t)id, v);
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
            app_say(h, "OSC2 SILENT: SEL+PRESETS");
        } else {
            app_say(d->name, t);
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
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = clamp(53 + (int32_t)k + 12 * set.octave + set.transpose, 0, 127);
            if (ui.latch && !(ui.keys & ((1u << NKEYS) - 1u)))   /* a new chord replaces the latched one */
                latch_release(0);
            ui.held_note[k] = (int8_t)note;
            note_send(note, 100);
            {
                uint32_t held = keys & ((1u << NKEYS) - 1u), n = 0;
                while (held) {
                    n += held & 1u;
                    held >>= 1;
                }
                if (n > SUB_VOICES)      /* a seventh note: it takes a voice */
                    les_event(EV_VOICES_FULL);
            }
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
    static const char *const N[5] = {"", "ENV: AMP", "ENV: FILTER", "FX FOCUS", "DETAIL"};
    ui.focus = f;
    app_say(f ? N[f] : "FOCUS OFF", "");
}

static void cycle(uint32_t id, const char *label)
{
    const sub_param_t *d = sub_param(id);
    int32_t v = sub_param_get(&cur, id) + 1;
    char t[20];
    leave_compare();
    if (v > d->max)
        v = d->min;
    set_both(id, v);
    sub_param_text(id, v, t, sizeof t);
    app_say(label, t);
}

static uint8_t backup_held;             /* a backup is streaming the store: no saving now */

static void store_now(void)
{
    char t[8];
    if (backup_held) {                   /* (a second or two: the save screen stays, SAVE again stores) */
        app_say("SAVE", "WAIT: BACKING UP");
        return;
    }
    sub_patch_seal(&cur);
    user[ui.save_slot] = cur;
    if (plat_store_save(OBJ_USER, user, sizeof user) != 0) {
        app_say("SAVE", "FAILED");
        return;
    }
    set.slot = (uint8_t)(16u + ui.save_slot);
    (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);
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
        ui.focus = F_NONE;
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
        if (sh) {
            focus_set(ui.focus == F_FX ? F_NONE : F_FX);
        } else if (ui.compare) {
            leave_compare();
            app_say("COMPARE", "B: YOUR EDIT");
        } else {
            ui.keep = cur;
            ui.compare = 1;
            cur = stored;
            sub_post_patch(&eng, &cur);
            app_say("COMPARE", les.mode == HUB_LESSON ? "A: THE CHAPTER'S START" : "A: STORED");
            if (les.mode == HUB_LESSON && les_step()->type == L_COMPARE && !les.done_at)
                les_step_done();
        }
        break;
    case B_ENV:
        if (sh) {
            set.retrigger = (uint8_t)!set.retrigger;
            eng.retrigger = set.retrigger;
            app_say("RETRIGGER", set.retrigger ? "ON" : "OFF");
            les_event(EV_RETRIGGER);
        } else {
            focus_set(ui.focus == F_ENV_AMP ? F_ENV_FLT : ui.focus == F_ENV_FLT ? F_NONE : F_ENV_AMP);
        }
        break;
    case B_LFO:
        if (sh)
            cycle(P_LFO_WAVE, "LFO WAVE");
        else
            cycle(P_LFO_DEST, "LFO DEST");
        break;
    case B_EDIT:
        if (sh)
            cycle(P_MONO, "VOICE");
        else
            cycle(P_MODE, "OSC MODE");
        break;
    case B_SEQ:
        if (!sh)
            focus_set(ui.focus == F_DETAIL ? F_NONE : F_DETAIL);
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
            ui.saving = 1;
            ui.save_slot = (uint8_t)(set.slot >= 16u ? set.slot - 16u : 0u);
            slot_name(16u + ui.save_slot, t + 8);
            app_say(t, "SAVE AGAIN TO STORE");
        }
        break;
    case B_ARP:
        if (sh) {
            app_say("SEL + ARP", "NOT USED");
        } else {
            ui.latch = (uint8_t)!ui.latch;
            if (!ui.latch)
                latch_release(ui.keys);
            app_say("LATCH", ui.latch ? "ON" : "OFF");
            if (ui.latch)
                les_event(EV_LATCH_ON);
        }
        break;
    case B_PLAY:
        app_say("PLAY/STOP", "PLAYS A LESSON'S SOUND");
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
            if (now - ui.sel_tap_t < 350u) {   /* a double tap latches */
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

static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), k;
    int32_t e;
    keys_in(keys);
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if ((btn & bit) && !(ui.btn & bit))
            press(k, btn);
        else if (!(btn & bit) && (ui.btn & bit))
            release_btn(k);
    }
    if (ui.glo_down && plat_ms() - ui.glo_down >= 1500u) {   /* GLO held: Zoom (a later phase) */
        ui.glo_down = 0;
        app_say("ZOOM", "IN A LATER BUILD");
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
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
                ui.save_slot = (uint8_t)clamp((int32_t)ui.save_slot + e, 0, 15);
                slot_name(16u + ui.save_slot, t + 8);
                app_say(t, user[ui.save_slot].name);
            } else {
                load_slot((uint32_t)clamp((int32_t)set.slot + e, 0, (int32_t)NSLOTS - 1));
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
    if (set.focus_exit && ui.focus && plat_ms() - ui.last_input >= 8000u)   /* GLO: Focus auto-exit */
        focus_set(F_NONE);
    {   /* lights: the open Focus's button, SEL latched, latch, SAVE while edited or saving; the buttons in use
         * glow (GLO: low, high or off), REC not (it does nothing) */
        uint32_t lit = btn;
        if (ui.focus == F_ENV_AMP || ui.focus == F_ENV_FLT)
            lit |= 1u << B_ENV;
        if (ui.focus == F_FX)
            lit |= 1u << B_FX;
        if (ui.focus == F_DETAIL)
            lit |= 1u << B_SEQ;
        if (ui.sel_latched)
            lit |= 1u << B_SEL;
        if (ui.latch)
            lit |= 1u << B_ARP;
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
static void card(int32_t x, int32_t y, int32_t w, int32_t h, int32_t id, int lit)
{
    char t[24];
    const char *label;
    int32_t v = 0, lo = 0, hi = 127;
    if (id == NONE) {
        cv_rect(x, y, w, h, C_LINE);
        return;
    }
    if (id == MACRO_AR) {
        label = "A/R";
        v = cur.amp_attack;
        sub_param_text(P_AMP_A, v, t, sizeof t);
    } else if (id == MACRO_DS) {
        label = "D/S";
        v = ds_pos(&cur);
        if (cur.amp_sustain)
            sub_param_text(P_AMP_S, cur.amp_sustain, t, sizeof t);
        else
            sub_param_text(P_AMP_D, cur.amp_decay, t, sizeof t);
    } else {
        const sub_param_t *d = sub_param((uint32_t)id);
        label = d->name;
        v = sub_param_get(&cur, (uint32_t)id);
        lo = d->min;
        hi = d->max;
        sub_param_text((uint32_t)id, v, t, sizeof t);
    }
    cv_rect(x, y, w, h, lit ? C_DIM : C_LINE);
    cv_text(x + 3, y + 2, &FONT_T, label, lit ? C_WHITE : C_GRAY);
    cv_text(x + 3, y + 18, &FONT_XS, t, lit ? C_WHITE : C_HI);
    if (hi > lo) {                          /* a bar: where the value sits in its range */
        int32_t bw = (v - lo) * (w - 6) / (hi - lo);
        cv_rect(x + 3, y + h - 6, w - 6, 3, C_DIM);
        cv_rect(x + 3, y + h - 6, bw, 3, lit ? C_WHITE : C_HI);
    }
}

static void draw(void)
{
    char t[40];
    uint32_t i, now = plat_ms();
    int sh = shift();
    static const char *const FOCUS_N[5] = {"", "ENV AMP", "ENV FILTER", "FX", "DETAIL"};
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
        int32_t x = 236;
        if (les.mode != HUB_MENU && (ui.compare || edited())) {
            const char *ab = ui.compare ? "A" : "B";
            x -= text_w(&FONT_XS, ab) + 6;
            cv_rect(x - 2, 8, text_w(&FONT_XS, ab) + 6, 16, ui.compare ? C_HI : C_DIM);
            cv_text(x + 1, 9, &FONT_XS, ab, C_BLACK);
        }
        if (sh) {
            x -= text_w(&FONT_XS, "SEL") + 10;
            cv_rect(x - 2, 8, text_w(&FONT_XS, "SEL") + 6, 16, ui.sel_latched ? C_WHITE : C_HI);
            cv_text(x + 1, 9, &FONT_XS, "SEL", C_BLACK);
        }
    }
    cv_blit(0, 0);

    /* main: save screen, or PRESETS / ALGORITHM and the four knobs for the layer and Focus in force */
    cv_begin(240, 144, C_BLACK);
    if (les.mode == HUB_MENU) {
        les_draw_menu();
    } else if (les.mode == HUB_LESSON) {
        les_draw_step();
    } else if (les.mode == HUB_TRAIN) {
        tr_draw();
    } else if (ui.glo) {
        cv_text(6, 0, &FONT_T, "SETTINGS", C_HI);
        for (i = 0; i < G_N; i++) {
            int32_t y = 14 + (int32_t)i * 20;
            int on = i == ui.glo_item;
            if (on)
                cv_rect(2, y - 1, 236, 19, C_DIM);
            cv_text(8, y + 1, &FONT_XS, G_NAME[i], on ? C_WHITE : C_GRAY);
            glo_text(i, t);
            cv_text(232 - text_w(&FONT_XS, t), y + 1, &FONT_XS, t, on ? C_WHITE : C_HI);
        }
        cv_text(8, 131, &FONT_T, "SELECT: PICK   KNOB 1: CHANGE   HOME: DONE", C_GRAY);
    } else if (ui.saving) {
        char s[8];
        slot_name(16u + ui.save_slot, s);
        cv_text(8, 8, &FONT_XS, "SAVE TO", C_GRAY);
        cv_text(8, 26, &FONT_L, s, C_WHITE);
        cv_text(8, 66, &FONT_XS, user[ui.save_slot].name, C_AMB);
        cv_text(8, 96, &FONT_T, "SELECT: SLOT   SAVE: STORE", C_GRAY);
        cv_text(8, 112, &FONT_T, "HOME: CANCEL", C_GRAY);
    } else {
        int lit_p = ui.touched_enc == EN_PRESET && now - ui.touched_at < 600u;
        int lit_a = ui.touched_enc == EN_ALGO && now - ui.touched_at < 600u;
        if (ui.focus)
            cv_text(6, 0, &FONT_T, FOCUS_N[ui.focus], C_HI);
        card(4, 14, 114, 40, knob_param(EN_PRESET, sh), lit_p);
        card(122, 14, 114, 40, knob_param(EN_ALGO, sh), lit_a);
        for (i = 0; i < 4u; i++) {
            int lit = ui.touched_enc == (int32_t)(EN_K1 + i) && now - ui.touched_at < 600u;
            card(4 + (int32_t)i * 58, 62, 56, 46, knob_param(EN_K1 + i, sh), lit);
        }
        cv_text(6, 116, &FONT_T, "K1", C_DIM);
        cv_text(64, 116, &FONT_T, "K2", C_DIM);
        cv_text(122, 116, &FONT_T, "K3", C_DIM);
        cv_text(180, 116, &FONT_T, "K4", C_DIM);
        {
            static const char *const MODE[OSC_NMODES] = {"MIX", "SYNC", "X-FM", "SUB"};
            static const char *const LD[LFO_NDESTS] = {"PITCH", "CUTOFF", "SHAPE"};
            t[0] = 0;
            text_cat(t, MODE[cur.osc_mode % OSC_NMODES]);
            text_cat(t, cur.voice_mono ? "  MONO" : "  POLY");
            text_cat(t, "  LFO>");
            text_cat(t, LD[cur.lfo_dest % LFO_NDESTS]);
            cv_text(6, 130, &FONT_T, t, C_AMB);
        }
    }
    cv_blit(0, 34);

    /* footer: a scope of the voices (before FX), and the status line */
    cv_begin(240, 60, C_BLACK);
    if (!tr_draw_footer() && !les_draw_ghost()) {
        uint32_t w = eng.tap_w, x;
        int32_t prev = 20;
        for (x = 0; x < 236u; x++) {
            float s = eng.tap[(w + SUB_TAP_LEN - 236u + x) % SUB_TAP_LEN];
            int32_t y = 20 - (int32_t)(fm_clampf(s * 2.5f, -1.0f, 1.0f) * 18.0f);
            cv_line(2 + (int32_t)x, prev, 3 + (int32_t)x, y, C_HI);
            prev = y;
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
        if (les.mode == HUB_TRAIN) {
            t[0] = 0;
            text_cat(t, les.reveal ? "OCT+ ANOTHER" : "OCT+ CHECK  OCT- ANOTHER");
            text_cat(t, "  PLAY: HEAR  HOME: HUB");
        } else if (les.mode == HUB_LESSON) {        /* in a lesson: what the buttons do, instead */
            t[0] = 0;
            text_cat(t, les_step()->type == L_CHALLENGE ? "OCT+ SCORE" : "OCT+ NEXT");
            text_cat(t, "  OCT- BACK  PLAY: HEAR  HOME: HUB");
        }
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
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw || now - last_draw >= 33u) {   /* the scope moves at ~30 frames a second */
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
        *got = !strcmp(ui.msg[1], "OSC2 SILENT: SEL+PRESETS");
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
    else if (!strcmp(what, "hub"))
        *got = les.mode;
    else if (!strcmp(what, "hub_item"))
        *got = les.item;
    else if (!strcmp(what, "les_ch"))
        *got = les.ch;
    else if (!strcmp(what, "les_step"))
        *got = les.step;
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
