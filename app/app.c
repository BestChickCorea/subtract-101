/* Subtract 101: the app. Controls per docs/design/master-design.md section 3: direct knobs plus the SEL layer, three
 * Focus views (ENV, FX, Detail), A/B compare, the save flow, note latch. Part of fm1-base's unity build
 * (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope.
 * GLO settings (SEL + GLO). Not in this build yet: lessons, earcons, Zoom, View B. */
#include "fastmath.h"
#include "sub_engine.h"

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
} settings_t;
static settings_t set;
static Patch_t user[16];                 /* U01-U16 (OBJ_USER, 1,024 bytes) */

static Patch_t stored;                   /* the slot as saved: A */
static Patch_t cur;                      /* what plays and is edited: B (mirrors the engine's patch) */

static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.version = 1;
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
}

static void storage_load(void)
{
    uint32_t i;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC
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
    plat_backlight(PLAT_BACKLIGHT_FULL - 4u * set.dim);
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
enum { G_MIDI_CH, G_LOCAL, G_TUNE, G_BRIGHT, G_GLOW, G_FOCUS_EXIT, G_N };
static const char *const G_NAME[G_N] = {"MIDI CHANNEL", "LOCAL CONTROL", "MASTER TUNE", "BRIGHTNESS", "BUTTON GLOW",
                                         "FOCUS AUTO-EXIT"};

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
    case G_BRIGHT: int_text(t, 100 - 25 * (int32_t)set.dim, 0); text_cat(t, " %"); break;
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
    case G_BRIGHT: set.dim = (uint8_t)clamp((int32_t)set.dim - d, 0, 3); break;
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
    ui.touched_enc = (int32_t)enc;
    ui.touched_at = plat_ms();
    ui.redraw = 1;
    if (id == NONE) {
        app_say("NOT IN THIS VIEW", "");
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
            app_say("LEARNING HUB", "IN A LATER BUILD");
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
        } else if (sh) {
            char t[8];
            set.transpose = (int8_t)clamp(set.transpose + (b == B_OCTUP ? 1 : -1), -12, 12);
            sub_param_text(P_SEMI, set.transpose, t, sizeof t);
            app_say("TRANSPOSE", t);
        } else {
            char t[4];
            set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
            t[0] = set.octave < 0 ? '-' : '+';
            t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
            t[2] = 0;
            app_say("OCTAVE", t);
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
            app_say("COMPARE", "A: STORED");
        }
        break;
    case B_ENV:
        if (sh) {
            set.retrigger = (uint8_t)!set.retrigger;
            eng.retrigger = set.retrigger;
            app_say("RETRIGGER", set.retrigger ? "ON" : "OFF");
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
        }
        break;
    case B_PLAY:
        app_say("PLAY/STOP", "FOR LESSONS (LATER BUILD)");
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
            if (ui.saving) {
                char t[24] = "SAVE TO ";
                ui.save_slot = (uint8_t)clamp((int32_t)ui.save_slot + e, 0, 15);
                slot_name(16u + ui.save_slot, t + 8);
                app_say(t, user[ui.save_slot].name);
            } else {
                load_slot((uint32_t)clamp((int32_t)set.slot + e, 0, (int32_t)NSLOTS - 1));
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
        plat_lights(lit, keys, set.glow == 2u ? 0u : (((1u << NB) - 1u) & ~(1u << B_REC)) & ~lit, 0u,
                    set.glow == 1u ? 2 : 1);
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
    } else {
        slot_name(set.slot, t);
        cv_text(6, 8, &FONT_B, t, C_GRAY);
        cv_text(44, 8, &FONT_B, cur.name, C_WHITE);
    }
    {
        int32_t x = 236;
        if (ui.compare || edited()) {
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
    if (ui.glo) {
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
        cv_text(8, 136, &FONT_T, "SELECT: PICK   KNOB 1: CHANGE   HOME: DONE", C_GRAY);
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
    {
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
    else
        return 0;
    return 1;
}
#endif
