/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101 from a computer, live over USB: every control by a name of its own, read, set and described by the
 * firmware itself, so the installer page's Controls (web/control) and the MCP server (tools/subtract-mcp) can't drift
 * from it. The end of app.c (it uses app.c's own state), main loop only.
 *
 * SysEx: F0 7D 53 31 <cmd> .. F7 ("S1"); the answer is cmd | 0x40. A number is two 7-bit bytes, the high one first; a
 * value is sent + 8192. The controls: the patch's (scope 0), then the rhythm generator's (scope 1, kept in settings).
 *   01 HELLO                         -> proto, controls:2, slots:2, factory:2, "version"
 *   02 DESCRIBE i:2                  -> i:2, scope, unit, lo:2, hi:2, detent:2, "key" 0 "LABEL" 0 "choice" 10 "choice" ..
 *   03 DUMP                          -> every control's value:2, in order
 *   04 SET (i:2 value:2) ..          -> what each became:2 (in a lesson, a control the step locks stays as it was)
 *   05 STATE                         -> see remote_state
 *   06 ACT action args ..            -> action, 0 done, 1 not now, 2 not understood
 *   07 NAMES from:2                  -> from:2, then each slot's "F01 INIT SAW" 0 .. from there (as many as fit)
 *   08 TEXT i:2 value:2              -> how the screen would write it
 *   09 SCREEN                        -> what the screen says, in words (as SEL reads it aloud)
 *   7F                               -> not understood: the cmd */
#define S1_PROTO 1u
#define S1_MAX 340u                              /* (what the FM-1's USB ring takes without a wait) */
static const char *const S1_KEY[P_N] = {
    [P_OSC1_WAVE] = "osc.wave1", [P_MIX] = "osc.mix", [P_OSC2_WAVE] = "osc.wave2", [P_SEMI] = "osc.semitone",
    [P_DETUNE] = "osc.detune", [P_MODE] = "osc.mode", [P_MOD_DEPTH] = "osc.mod_depth", [P_SUB_OCT] = "osc.sub_octave",
    [P_FMODE] = "filter.mode", [P_CUTOFF] = "filter.cutoff", [P_RES] = "filter.resonance",
    [P_ENV_AMT] = "filter.env_amount", [P_KEYTRACK] = "filter.keytrack", [P_DRIVE] = "filter.drive",
    [P_SLOPE] = "filter.slope", [P_AMP_A] = "amp_env.attack", [P_AMP_D] = "amp_env.decay",
    [P_AMP_S] = "amp_env.sustain", [P_AMP_R] = "amp_env.release", [P_FLT_A] = "filter_env.attack",
    [P_FLT_D] = "filter_env.decay", [P_FLT_S] = "filter_env.sustain", [P_FLT_R] = "filter_env.release",
    [P_LFO_WAVE] = "lfo.wave", [P_LFO_DEST] = "lfo.destination", [P_LFO_RATE] = "lfo.rate",
    [P_LFO_DEPTH] = "lfo.depth", [P_MONO] = "voice.mono", [P_GLIDE] = "voice.glide", [P_DLY_TIME] = "delay.time",
    [P_DLY_MIX] = "delay.mix", [P_REV_SIZE] = "reverb.size", [P_REV_MIX] = "reverb.mix", [P_CHORUS] = "chorus.mode",
    [P_GAIN] = "patch.level", [P_FTYPE] = "filter.type",
};
static const char *const S1_GKEY[GEN_NP] = {
    "gen.generator", "arp.pattern", "arp.rate", "arp.octaves", "arp.gate", "chords.progression", "chords.voicing",
    "chords.rhythm", "chords.key", "euclid.steps", "euclid.hits", "euclid.rotate", "euclid.rate", "turing.length",
    "turing.change", "turing.range", "turing.rate",
};
static const char *const S1_GENS[4] = {"ARPEGGIO", "CHORDS", "EUCLID", "TURING"};
#define S1_N (P_N + GEN_NP)
static uint32_t s1_len(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }   /* (the FM-1's C library declares no string length) */
/* how a value reads, by a number of its own (the page and the MCP server write it the same way) */
enum { S1_LIST = 100, S1_NUM, S1_PCT16, S1_PLUS1 };
static uint32_t s1_unit(uint32_t i)
{
    if (i < P_N) {
        const sub_param_t *d = sub_param(i);
        return d->max - d->min <= 8 && i != P_SEMI ? S1_LIST : d->unit;
    }
    i -= P_N;
    if (i == GEN_MODE || i == GA_PAT || i == GA_RATE || i == GE_RATE || i == GT_RATE || i == GC_PROG
        || i == GC_VOICE || i == GC_RHY || i == GC_KEY)
        return S1_LIST;
    return i == GA_GATE || i == GT_CHANGE ? S1_PCT16 : i == GA_OCT || i == GT_RANGE ? S1_PLUS1 : S1_NUM;
}
static void s1_lohi(uint32_t i, int32_t *lo, int32_t *hi, int32_t *det)
{
    if (i < P_N) {
        *lo = sub_param(i)->min, *hi = sub_param(i)->max, *det = sub_param(i)->detent;
        return;
    }
    *lo = GEN_P[i - P_N].lo, *hi = GEN_P[i - P_N].hi, *det = GEN_P[i - P_N].def;
}
static int32_t s1_get(uint32_t i)
{
    return i < P_N ? sub_param_get(&cur, i) : (int32_t)set.gen[i - P_N];
}
static void s1_text(uint32_t i, int32_t v, char *t)   /* t: 24 bytes */
{
    if (i < P_N)
        sub_param_text(i, v, t, 24u);
    else if (i == P_N + GEN_MODE)
        memcpy(t, S1_GENS[v & 3], s1_len(S1_GENS[v & 3]) + 1u);
    else
        gen_text(i - P_N, v, t);
}
static void s1_set(uint32_t i, int32_t v)
{
    int32_t lo, hi, det;
    s1_lohi(i, &lo, &hi, &det);
    v = clamp(v, lo, hi);
    if (i < P_N) {
        if (les.mode == HUB_LESSON && !les_allowed((int32_t)i))
            return;                              /* (as a knob: locked in this step) */
        leave_compare();
        set_both(i, v);
    } else {
        set.gen[i - P_N] = (uint8_t)v;
        memcpy(gen_p, set.gen, GEN_NP);
        ui.gen_dirty = 1;
        set_pending = 1;
    }
    ui.redraw = 1;
}

static uint8_t s1_out[S1_MAX + 24u];
static uint32_t s1_n;
static void s1_begin(uint32_t cmd)
{
    static const uint8_t H[4] = {0xF0, 0x7D, 0x53, 0x31};
    memcpy(s1_out, H, 4);
    s1_out[4] = (uint8_t)(cmd | 0x40u);
    s1_n = 5;
}
static void s1_1(uint32_t v) { if (s1_n < S1_MAX) s1_out[s1_n++] = (uint8_t)(v & 0x7Fu); }
static void s1_2(uint32_t v) { s1_1(v >> 7); s1_1(v); }
static void s1_v(int32_t v) { s1_2((uint32_t)(v + 8192)); }
static void s1_s(const char *s) { while (*s) s1_1((uint8_t)*s++); }
static uint32_t s1_in2(const uint8_t *p) { return (uint32_t)p[0] << 7 | p[1]; }

/* a number that changes with anything a control or the screen could show */
static uint32_t s1_hash(void)
{
    const uint8_t *const part[3] = {(const uint8_t *)&cur, (const uint8_t *)&set, (const uint8_t *)&ui.focus};
    const uint32_t size[3] = {sizeof cur, sizeof set, sizeof ui.focus};
    uint32_t h = 2166136261u, i, k;
    for (k = 0; k < 3u; k++)
        for (i = 0; i < size[k]; i++)
            h = (h ^ part[k][i]) * 16777619u;
    h = (h ^ les.mode) * 16777619u;
    h = (h ^ les.ch) * 16777619u;
    h = (h ^ les.step) * 16777619u;
    return h ^ h >> 28;
}
/* STATE: hash:4, slot:2, flags, page, lesson mode, chapter, step, voices, CPU %, the patch's name 0, the message's
 * two lines (0 after each). flags: 1 edited, 2 comparing (A), 4 saving screen, 8 settings open, 16 generator
 * running, 32 latch, 64 Zoom */
static void s1_state(void)
{
    const uint32_t h = s1_hash();
    s1_1(h >> 21), s1_1(h >> 14), s1_1(h >> 7), s1_1(h);
    s1_2(set.slot);
    s1_1((memcmp(&cur, &stored, sizeof cur) ? 1u : 0u) | (ui.compare ? 2u : 0u) | (ui.saving ? 4u : 0u)
         | (ui.glo ? 8u : 0u) | (gen.run ? 16u : 0u) | (ui.latch ? 32u : 0u) | (set.zoom ? 64u : 0u));
    s1_1(ui.focus);
    s1_1(les.mode);
    s1_1(les.ch);
    s1_1(les.step);
    s1_1(sub_voices_active(&eng));
    s1_1((uint32_t)plat_cpu_pct());
    s1_s(cur.name);
    s1_1(0);
    if (plat_ms() < ui.msg_until) {
        s1_s(ui.msg[0]);
        s1_1(0);
        s1_s(ui.msg[1]);
    } else
        s1_1(0);
    s1_1(0);
}

enum { S1_LOAD = 1, S1_SAVE, S1_NOTE, S1_PANIC, S1_BUTTON, S1_TURN, S1_PLAY };
/* what isn't a value. 0: done; 1: not now; 2: not understood */
static uint32_t s1_act(uint32_t act, const uint8_t *p, uint32_t n)
{
    uint32_t i;
    switch (act) {
    case S1_LOAD:                                    /* slot:2 (0 = F01 .. 127 = U64) */
        if (n < 2u || s1_in2(p) >= NSLOTS) return 2;
        if (ui.saving || les.mode) return 1;
        load_slot(s1_in2(p));
        return 0;
    case S1_SAVE:                                    /* user slot 0 .. 63, name ..: SAVE, only when asked */
        if (n < 1u || p[0] >= NUSER) return 2;
        if (backup_held || les.mode) return 1;
        ui.save_slot = p[0];
        memset(ui.save_name, ' ', sizeof ui.save_name);
        for (i = 0; i + 1u < n && i < PATCH_NAME_LEN - 1u; i++)
            ui.save_name[i] = (char)(p[i + 1u] >= 'a' && p[i + 1u] <= 'z' ? p[i + 1u] - 32u
                                     : p[i + 1u] < 32u || p[i + 1u] > 95u ? ' ' : p[i + 1u]);
        store_now();
        return 0;
    case S1_NOTE:                                    /* note, velocity (0: let go): as a key plays it */
        if (n < 2u) return 2;
        note_send(p[0], p[1]);
        return 0;
    case S1_PANIC:
        app_panic();
        return 0;
    case S1_BUTTON:                                  /* button (plat.h B_*), 1 down / 0 up: as on the panel */
        if (n < 2u || p[0] >= NB) return 2;
        remote_btn = p[1] ? remote_btn | 1u << p[0] : remote_btn & ~(1u << p[0]);
        return 0;
    case S1_TURN:                                    /* encoder (plat.h EN_*), clicks + 64 */
        if (n < 2u || p[0] >= NE) return 2;
        remote_enc[p[0]] += (int32_t)p[1] - 64;
        return 0;
    default: return 2;
    }
}

int app_sysex(const uint8_t *p, uint32_t n)
{
    uint32_t i, at, cmd;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x53u || p[2] != 0x31u)
        return 0;
    cmd = p[3];
    p += 4, n -= 4u;
    s1_begin(cmd);
    if (cmd == 1u) {
        s1_1(S1_PROTO);
        s1_2(S1_N);
        s1_2(NSLOTS);
        s1_2(SUB_NFACTORY);
        s1_s(APP_VERSION);
    } else if (cmd == 2u && n == 2u && s1_in2(p) < S1_N) {
        int32_t lo, hi, det, v;
        i = s1_in2(p);
        s1_lohi(i, &lo, &hi, &det);
        s1_2(i);
        s1_1(i < P_N ? 0u : 1u);
        s1_1(s1_unit(i));
        s1_v(lo);
        s1_v(hi);
        s1_v(det);
        s1_s(i < P_N ? S1_KEY[i] : S1_GKEY[i - P_N]);
        s1_1(0);
        s1_s(i < P_N ? sub_param(i)->name : GEN_P[i - P_N].name);
        s1_1(0);
        if (s1_unit(i) == S1_LIST)
            for (v = lo; v <= hi; v++) {
                char t[24];
                s1_text(i, v, t);
                if (v > lo)
                    s1_1(10);
                s1_s(t);
            }
    } else if (cmd == 3u) {
        for (i = 0; i < S1_N; i++)
            s1_v(s1_get(i));
    } else if (cmd == 4u && n >= 4u && n % 4u == 0u) {
        for (at = 0; at < n; at += 4u) {
            i = s1_in2(p + at);
            if (i >= S1_N) {
                s1_2(0);
                continue;
            }
            s1_set(i, (int32_t)s1_in2(p + at + 2u) - 8192);
            s1_v(s1_get(i));
        }
    } else if (cmd == 5u) {
        s1_state();
    } else if (cmd == 6u && n >= 1u) {
        s1_1(p[0]);
        s1_1(s1_act(p[0], p + 1, n - 1u));
        ui.redraw = 1;
    } else if (cmd == 7u && n == 2u) {
        const uint32_t from = s1_in2(p);
        s1_2(from);
        for (i = from; i < NSLOTS; i++) {
            char t[24];
            Patch_t q;
            slot_name(i, t);
            slot_patch(i, &q);
            if (s1_n + 4u + s1_len(q.name) + 1u > S1_MAX)
                break;
            s1_s(t);
            s1_1(' ');
            s1_s(q.name);
            s1_1(0);
        }
    } else if (cmd == 8u && n == 4u && s1_in2(p) < S1_N) {
        char t[24];
        s1_text(s1_in2(p), (int32_t)s1_in2(p + 2) - 8192, t);
        s1_s(t);
    } else if (cmd == 9u) {
        char t[240];
        page_text(t);
        s1_s(t);
    } else {
        s1_begin(0x3F);
        s1_1(cmd);
    }
    s1_out[s1_n++] = 0xF7;
    (void)plat_sysex_send(s1_out, s1_n);
    return 1;
}
