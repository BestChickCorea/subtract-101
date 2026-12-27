/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101 as a plugin: CPLUG's VST3 and AU wrappers around one emulated FM-1 per instance (core.c).
 *  - MIDI from the host plays it, as from a MIDI keyboard on its USB port.
 *  - Every control the firmware reports (web/control/controls.json, app/remote.h) is a host parameter, under its FM-1
 *    name and range, each value in the FM-1's words. The host's changes go to the firmware as the computer's SET
 *    messages; what the firmware has (a knob turned in the window, a patch loaded) comes back by DUMP, and the host is
 *    told. MASTER (the volume knob) is the plugin's own parameter.
 *  - The project keeps the FM-1's saved data (its patches, settings and lesson progress) and the sound as it is.
 * The audio thread owns the core. The window (panel.c) sends its presses through a queue and draws the frames the
 * audio thread publishes. */
#include "plugin.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#define XCHG_PTR(p, v) _InterlockedExchangePointer((void *volatile *)(p), (v))
#define LOAD_PTR(p) _InterlockedCompareExchangePointer((void *volatile *)(p), NULL, NULL)
#else
#define XCHG_PTR(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
#define LOAD_PTR(p) __atomic_load_n((p), __ATOMIC_SEQ_CST)
#endif

#define HEAD0 0xF0
static const uint8_t HEAD[4] = {0xF0, 0x7D, 0x53, 0x31};
enum { CMD_DUMP = 3, CMD_SET = 4 };
#define DUMP_MS 40u            /* how often the firmware's values are read back */
#define START_MS 1200u         /* a loaded project's values wait until its FM-1 has started */
#define WAIT_MS 500u           /* an answer not come by then: given up */
#define MASTER_DEF 2800u       /* (as the emulator starts) */

/* the saved data, as the audio thread last saw it (the main thread saves the project from this, not from the core) */
typedef struct {
    cplug_atomic_i32 seq;      /* odd while being written */
    uint32_t n;
    int32_t len[S101_NOBJ_MAX];
    uint8_t *data;             /* n x max bytes */
    uint32_t max;
    uint32_t writes;
} Snapshot;

typedef struct {
    Plugin p;
    Snapshot snap;
} Instance;

int s101_param_index(uint32_t id)
{
    int i;
    for (i = 0; i < S101_NPARAMS; i++)
        if (S101_PARAMS[i].id == id)
            return i;
    return id == S101_MASTER_ID ? S101_NPARAMS : -1;
}

/* ---- the resampler ---- */
static void rs_init(Resampler *rs, double sr)
{
    int ph, k;
    double fc = sr < S101_RATE ? sr / S101_RATE * 0.94 : 0.94;   /* (below 44.1 kHz: no aliasing down) */
    memset(rs, 0, sizeof *rs);
    rs->step = S101_RATE / sr;
    rs->bypass = fabs(sr - S101_RATE) < 0.5;
    rs->pos = RS_TAPS / 2;
    for (ph = 0; ph <= RS_PHASES; ph++) {
        double frac = (double)ph / RS_PHASES, sum = 0;
        for (k = 0; k < RS_TAPS; k++) {
            double x = (double)(k - (RS_TAPS / 2 - 1)) - frac;       /* taps at -7 .. +8 around the point */
            double w = 0.42 + 0.5 * cos(M_PI * x / (RS_TAPS / 2)) + 0.08 * cos(2 * M_PI * x / (RS_TAPS / 2));
            double s = fabs(x) < 1e-9 ? fc : sin(M_PI * fc * x) / (M_PI * x);
            if (fabs(x) >= RS_TAPS / 2)
                w = 0;
            rs->h[ph][k] = (float)(s * w);
            sum += s * w;
        }
        for (k = 0; k < RS_TAPS; k++)                               /* (unity gain at every phase) */
            rs->h[ph][k] = (float)(rs->h[ph][k] / sum);
    }
}

static void rs_pull(Plugin *p, uint32_t upto)         /* the FM-1's output, until input sample `upto` is in the ring */
{
    float l[64], r[64];
    while (p->rs.have <= upto) {
        uint32_t k;
        s101_render(p->core, 64, l, r);
        for (k = 0; k < 64; k++) {
            p->rs.l[(p->rs.have + k) % RS_RING] = l[k];
            p->rs.r[(p->rs.have + k) % RS_RING] = r[k];
        }
        p->rs.have += 64;
    }
}

static void rs_render(Plugin *p, float *outL, float *outR, uint32_t from, uint32_t to)
{
    Resampler *rs = &p->rs;
    uint32_t f;
    if (rs->bypass) {
        while (from < to) {
            uint32_t n = to - from > 1024u ? 1024u : to - from;
            s101_render(p->core, n, outL + from, outR + from);
            from += n;
        }
        return;
    }
    for (f = from; f < to; f++) {
        uint32_t base = (uint32_t)rs->pos, ph, k;
        double frac = rs->pos - base;
        float sl = 0, sr = 0;
        const float *h;
        rs_pull(p, base + RS_TAPS / 2);
        ph = (uint32_t)(frac * RS_PHASES + 0.5);
        h = rs->h[ph];
        for (k = 0; k < RS_TAPS; k++) {
            uint32_t at = (base + k - (RS_TAPS / 2 - 1)) % RS_RING;
            sl += rs->l[at] * h[k];
            sr += rs->r[at] * h[k];
        }
        outL[f] = sl;
        outR[f] = sr;
        rs->pos += rs->step;
        if (rs->pos > (double)(1u << 30)) {           /* (keep the counts small: both by a whole number of rings) */
            rs->pos -= (double)(RS_RING * 256u);
            rs->have -= RS_RING * 256u;
        }
    }
}

/* ---- the plugin ---- */
void cplug_libraryLoad(void) { s101_runtime_init(); }
void cplug_libraryUnload(void) {}

static void defaults(Plugin *p)
{
    int i;
    for (i = 0; i < S101_NPARAMS; i++) {
        p->val[i] = S101_PARAMS[i].def;
        p->dirty[i] = 0;
    }
}

void *cplug_createPlugin(CplugHostContext *ctx)
{
    Instance *in = (Instance *)calloc(1, sizeof *in);
    Plugin *p;
    if (!in)
        return NULL;
    p = &in->p;
    p->host = ctx;
    p->master = p->masterSent = MASTER_DEF;
    p->core = s101_new(NULL, MASTER_DEF);
    p->sr = S101_RATE;
    p->maxBlock = 1024;
    rs_init(&p->rs, p->sr);
    defaults(p);
    in->snap.max = 65536;
    in->snap.data = (uint8_t *)calloc(S101_NOBJ_MAX, in->snap.max);
    in->snap.writes = 0xFFFFFFFFu;
    return in;
}

void cplug_destroyPlugin(void *ptr)
{
    Instance *in = (Instance *)ptr;
    s101_free(in->p.core);
    s101_free((S101Core *)XCHG_PTR(&in->p.incoming, (S101Core *)NULL));
    s101_free((S101Core *)XCHG_PTR(&in->p.retired, (S101Core *)NULL));
    free(in->snap.data);
    free(in);
}

/* No input; but an AU instrument has one (Logic gives every instrument an input, and CPLUG's AU wrapper expects one):
 * there, a stereo input that is never read */
static int is_au(void *ptr) { Plugin *p = &((Instance *)ptr)->p; return p->host && p->host->type == CPLUG_PLUGIN_IS_AUV2; }
uint32_t cplug_getNumInputBusses(void *ptr) { return is_au(ptr) ? 1 : 0; }
uint32_t cplug_getNumOutputBusses(void *ptr) { (void)ptr; return 1; }
uint32_t cplug_getInputBusChannelCount(void *ptr, uint32_t idx) { (void)idx; return is_au(ptr) ? 2 : 0; }
uint32_t cplug_getOutputBusChannelCount(void *ptr, uint32_t idx) { (void)ptr; (void)idx; return 2; }
void cplug_getInputBusName(void *ptr, uint32_t idx, char *buf, size_t n) { (void)ptr; (void)idx; snprintf(buf, n, "Input"); }
void cplug_getOutputBusName(void *ptr, uint32_t idx, char *buf, size_t n) { (void)ptr; (void)idx; snprintf(buf, n, "Stereo Output"); }
uint32_t cplug_getLatencyInSamples(void *ptr) { (void)ptr; return 0; }
uint32_t cplug_getTailInSamples(void *ptr) { (void)ptr; return 0; }

void cplug_setSampleRateAndBlockSize(void *ptr, double sampleRate, uint32_t maxBlockSize)
{
    Plugin *p = &((Instance *)ptr)->p;
    p->sr = sampleRate > 1000 ? sampleRate : S101_RATE;
    p->maxBlock = maxBlockSize;
    rs_init(&p->rs, p->sr);
}

/* ---- parameters ---- */
uint32_t cplug_getNumParameters(void *ptr) { (void)ptr; return S101_NHOST; }
uint32_t cplug_getParameterID(void *ptr, uint32_t i)
{
    (void)ptr;
    return i < S101_NPARAMS ? S101_PARAMS[i].id : S101_MASTER_ID;
}
uint32_t cplug_getParameterFlags(void *ptr, uint32_t id)
{
    (void)ptr;
    (void)id;
    return CPLUG_FLAG_PARAMETER_IS_AUTOMATABLE | CPLUG_FLAG_PARAMETER_IS_INTEGER;
}
void cplug_getParameterRange(void *ptr, uint32_t id, double *min, double *max)
{
    int i = s101_param_index(id);
    (void)ptr;
    if (i < 0 || i == S101_NPARAMS) {
        *min = 0;
        *max = 100;
    } else {
        *min = S101_PARAMS[i].lo;
        *max = S101_PARAMS[i].hi;
    }
}
void cplug_getParameterName(void *ptr, uint32_t id, char *buf, size_t n)
{
    int i = s101_param_index(id);
    (void)ptr;
    snprintf(buf, n, "%s", i >= 0 && i < S101_NPARAMS ? S101_PARAMS[i].label : "MASTER");
}
double cplug_getParameterValue(void *ptr, uint32_t id)
{
    Plugin *p = &((Instance *)ptr)->p;
    int i = s101_param_index(id);
    if (i < 0)
        return 0;
    if (i == S101_NPARAMS)
        return floor(p->master * 100.0 / 4096 + 0.5);
    return p->val[i];
}
double cplug_getDefaultParameterValue(void *ptr, uint32_t id)
{
    int i = s101_param_index(id);
    (void)ptr;
    if (i < 0)
        return 0;
    return i == S101_NPARAMS ? floor(MASTER_DEF * 100.0 / 4096 + 0.5) : S101_PARAMS[i].def;
}
void cplug_setParameterValue(void *ptr, uint32_t id, double value)
{
    Plugin *p = &((Instance *)ptr)->p;
    int i = s101_param_index(id);
    int32_t v = (int32_t)floor(value + 0.5);
    if (i < 0)
        return;
    if (i == S101_NPARAMS) {
        v = v < 0 ? 0 : v > 100 ? 100 : v;
        p->master = (uint32_t)(v * 4096 / 100);
        return;
    }
    if (v < S101_PARAMS[i].lo)
        v = S101_PARAMS[i].lo;
    if (v > S101_PARAMS[i].hi)
        v = S101_PARAMS[i].hi;
    if (v == p->val[i] && !p->dirty[i])
        return;
    p->want[i] = v;
    p->val[i] = v;
    p->dirty[i] = 1;
}
double cplug_denormaliseParameterValue(void *ptr, uint32_t id, double n)
{
    double lo, hi;
    cplug_getParameterRange(ptr, id, &lo, &hi);
    n = n < 0 ? 0 : n > 1 ? 1 : n;
    return floor(lo + n * (hi - lo) + 0.5);
}
double cplug_normaliseParameterValue(void *ptr, uint32_t id, double v)
{
    double lo, hi, n;
    cplug_getParameterRange(ptr, id, &lo, &hi);
    n = hi > lo ? (v - lo) / (hi - lo) : 0;
    return n < 0 ? 0 : n > 1 ? 1 : n;
}
static int same_word(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = (char)(*a >= 'a' && *a <= 'z' ? *a - 32 : *a), y = (char)(*b >= 'a' && *b <= 'z' ? *b - 32 : *b);
        if (x != y)
            return 0;
    }
    return *a == *b;
}
double cplug_parameterStringToValue(void *ptr, uint32_t id, const char *s)
{
    int i = s101_param_index(id), v;
    (void)ptr;
    if (i >= 0 && i < S101_NPARAMS)
        for (v = S101_PARAMS[i].lo; v <= S101_PARAMS[i].hi; v++)
            if (same_word(S101_WORDS[S101_PARAMS[i].words + (uint32_t)(v - S101_PARAMS[i].lo)], s))
                return v;
    return atof(s);
}
void cplug_parameterValueToString(void *ptr, uint32_t id, char *buf, size_t n, double value)
{
    int i = s101_param_index(id), v = (int)floor(value + 0.5);
    (void)ptr;
    if (i == S101_NPARAMS)
        snprintf(buf, n, "%d%%", v);
    else if (i >= 0 && v >= S101_PARAMS[i].lo && v <= S101_PARAMS[i].hi)
        snprintf(buf, n, "%s", S101_WORDS[S101_PARAMS[i].words + (uint32_t)(v - S101_PARAMS[i].lo)]);
    else
        snprintf(buf, n, "%d", v);
}

/* ---- the window's queue ---- */
#define QMASK (UI_QN - 1)
void ui_send(Plugin *p, uint32_t type, uint32_t a, int32_t b)
{
    int head = cplug_atomic_load_i32(&p->qHead) & QMASK;
    if (((head + 1) & QMASK) == (cplug_atomic_load_i32(&p->qTail) & QMASK))
        return;                                       /* (full: the audio thread isn't running; dropped) */
    p->q[head].type = type;
    p->q[head].a = a;
    p->q[head].b = b;
    cplug_atomic_exchange_i32(&p->qHead, (head + 1) & QMASK);
}

const Frame *ui_frame(Plugin *p, int32_t *seq)
{
    *seq = cplug_atomic_load_i32(&p->frameSeq);
    return &p->frames[cplug_atomic_load_i32(&p->front) & 1];
}

static void notify(CplugProcessContext *ctx, uint32_t id, double v);
static void ui_take(Plugin *p, CplugProcessContext *ctx)
{
    int head = cplug_atomic_load_i32(&p->qHead) & QMASK, tail = cplug_atomic_load_i32(&p->qTail) & QMASK;
    while (tail != head) {
        const UiEvent *e = &p->q[tail];
        switch (e->type) {
        case UI_BUTTONS: s101_buttons(p->core, (uint32_t)e->b); break;
        case UI_KEYS: s101_keys(p->core, (uint32_t)e->b); break;
        case UI_ENC: s101_enc(p->core, e->a, e->b); break;
        case UI_MASTER:                               /* (MASTER turned in the window: the host is told) */
            p->master = (uint32_t)(e->b < 0 ? 0 : e->b > 4096 ? 4096 : e->b);
            notify(ctx, S101_MASTER_ID, floor(p->master * 100.0 / 4096 + 0.5));
            break;
        }
        tail = (tail + 1) & QMASK;
    }
    cplug_atomic_exchange_i32(&p->qTail, tail);
}

static void publish(Plugin *p)
{
    uint32_t blits = s101_blits(p->core);
    uint32_t lit = s101_lit_buttons(p->core), dim = s101_dim_buttons(p->core);
    uint32_t litk = s101_lit_keys(p->core), dimk = s101_dim_keys(p->core);
    uint32_t lights = lit * 2654435761u ^ dim * 40503u ^ litk * 97u ^ dimk;
    const uint16_t *fb;
    Frame *f;
    int back;
    if (blits == p->lastBlits && lights == p->lastLights && !s101_dead(p->core))
        return;
    p->lastBlits = blits;
    p->lastLights = lights;
    back = !(cplug_atomic_load_i32(&p->front) & 1);
    f = &p->frames[back];
    fb = s101_fb(p->core);
    if (fb)
        memcpy(f->fb, fb, sizeof f->fb);
    f->lit = lit;
    f->dim = dim;
    f->litk = litk;
    f->dimk = dimk;
    f->dead = (uint32_t)s101_dead(p->core);
    cplug_atomic_exchange_i32(&p->front, back);
    cplug_atomic_fetch_add_i32(&p->frameSeq, 1);
}

static void snapshot(Instance *in)                    /* the saved data, when the firmware has written some */
{
    Plugin *p = &in->p;
    Snapshot *s = &in->snap;
    uint32_t w = s101_store_writes(p->core), o, n;
    if (w == s->writes || !s->data)
        return;
    s->writes = w;
    cplug_atomic_fetch_add_i32(&s->seq, 1);
    n = s101_nobj(p->core);
    s->n = n > S101_NOBJ_MAX ? S101_NOBJ_MAX : n;
    for (o = 0; o < s->n; o++) {
        int32_t len;
        const uint8_t *d = s101_store(p->core, o, &len);
        if (!d || len < 0 || (uint32_t)len > s->max) {
            s->len[o] = -1;
            continue;
        }
        memcpy(s->data + (size_t)o * s->max, d, (size_t)len);
        s->len[o] = len;
    }
    cplug_atomic_fetch_add_i32(&s->seq, 1);
}

/* ---- the computer's messages ---- */
static void notify(CplugProcessContext *ctx, uint32_t id, double v)
{
    CplugEvent e;
    memset(&e, 0, sizeof e);
    e.parameter.id = id;
    e.parameter.value = v;
    e.parameter.type = CPLUG_EVENT_PARAM_CHANGE_BEGIN;
    ctx->enqueueEvent(ctx, &e, 0);
    e.parameter.type = CPLUG_EVENT_PARAM_CHANGE_UPDATE;
    ctx->enqueueEvent(ctx, &e, 0);
    e.parameter.type = CPLUG_EVENT_PARAM_CHANGE_END;
    ctx->enqueueEvent(ctx, &e, 0);
}

static int send(Plugin *p, uint8_t cmd, const uint8_t *args, uint32_t n)
{
    uint8_t f[640];
    if (n + 6 > sizeof f)
        return -1;
    memcpy(f, HEAD, 4);
    f[4] = cmd;
    memcpy(f + 5, args, n);
    f[5 + n] = 0xF7;
    if (s101_sx_send(p->core, f, n + 6) != 0)
        return -1;
    p->waitCmd = cmd;
    p->waitAt = s101_now(p->core);
    return 0;
}

static void heard(Plugin *p, CplugProcessContext *ctx, const uint8_t *f, uint32_t n)
{
    const uint8_t *d = f + 5;
    uint32_t len = n - 6, i;
    if (n < 6 || memcmp(f, HEAD, 4) != 0 || f[n - 1] != 0xF7)
        return;
    if (f[4] == (0x40 | CMD_DUMP)) {
        for (i = 0; i < S101_NPARAMS; i++) {
            uint32_t at = (uint32_t)S101_PARAMS[i].idx * 2u;
            int32_t v;
            if (at + 1 >= len)
                continue;
            v = (int32_t)((d[at] << 7) | d[at + 1]) - 8192;
            if (!p->dirty[i] && v != p->val[i]) {     /* changed on the FM-1 itself: the host is told */
                p->val[i] = v;
                notify(ctx, S101_PARAMS[i].id, v);
            }
        }
    } else if (f[4] == (0x40 | CMD_SET)) {
        for (i = 0; i < p->nSet && 2 * i + 1 < len; i++) {
            int k = p->setIdx[i];
            int32_t v = (int32_t)((d[2 * i] << 7) | d[2 * i + 1]) - 8192;
            if (!p->dirty[k] && v != p->val[k]) {     /* (the firmware kept another value: a lesson's lock) */
                p->val[k] = v;
                notify(ctx, S101_PARAMS[k].id, v);
            }
        }
    }
    if (f[4] == (0x40 | p->waitCmd) || f[4] == 0x7F)
        p->waitCmd = 0;
}

static void talk(Plugin *p, CplugProcessContext *ctx)
{
    uint8_t got[4096], args[4 * S101_NPARAMS];
    uint32_t n = s101_sx_take(p->core, got, sizeof got), at = 0, now = s101_now(p->core), i;
    while (at < n) {                                  /* whole F0 .. F7 frames */
        uint32_t k = at + 1;
        while (k < n && got[k] != 0xF7 && got[k] != HEAD0)
            k++;
        if (k < n && got[k] == 0xF7)
            heard(p, ctx, got + at, k + 1 - at);
        at = k < n && got[k] == 0xF7 ? k + 1 : k;
    }
    if (p->waitCmd && now - p->waitAt > WAIT_MS)
        p->waitCmd = 0;
    if (p->waitCmd)
        return;
    if (p->restoreWanted && now >= START_MS) {       /* a loaded project's sound, once its FM-1 has started */
        for (i = 0; i < S101_NPARAMS; i++) {
            p->want[i] = p->restore[i];
            p->val[i] = p->restore[i];
            p->dirty[i] = 1;
        }
        p->restoreWanted = 0;
    }
    if (p->restoreWanted)
        return;
    p->nSet = 0;
    for (i = 0; i < S101_NPARAMS; i++)
        if (p->dirty[i]) {
            uint32_t idx = S101_PARAMS[i].idx, v = (uint32_t)(p->want[i] + 8192);
            uint8_t *q = args + 4 * p->nSet;
            q[0] = (uint8_t)((idx >> 7) & 127);
            q[1] = (uint8_t)(idx & 127);
            q[2] = (uint8_t)((v >> 7) & 127);
            q[3] = (uint8_t)(v & 127);
            p->setIdx[p->nSet++] = (uint8_t)i;
        }
    if (p->nSet) {
        if (send(p, CMD_SET, args, 4 * p->nSet) == 0)
            for (i = 0; i < p->nSet; i++)
                p->dirty[p->setIdx[i]] = 0;
        return;
    }
    if ((int32_t)(now - p->nextDump) >= 0 && send(p, CMD_DUMP, NULL, 0) == 0)
        p->nextDump = now + DUMP_MS;
}

void cplug_process(void *ptr, CplugProcessContext *ctx)
{
    Instance *in = (Instance *)ptr;
    Plugin *p = &in->p;
    float **out = ctx->getAudioOutput(ctx, 0);
    CplugEvent e;
    uint32_t frame = 0;
    if (LOAD_PTR(&p->incoming) && !LOAD_PTR(&p->retired)) {        /* a loaded project's FM-1 takes over */
        S101Core *next = (S101Core *)XCHG_PTR(&p->incoming, (S101Core *)NULL);
        if (next) {
            XCHG_PTR(&p->retired, p->core);
            p->core = next;
            p->waitCmd = 0;
            p->restoreWanted = 1;
            p->masterSent = 0xFFFFFFFFu;
            p->nextDump = START_MS;
            in->snap.writes = 0xFFFFFFFFu;
            rs_init(&p->rs, p->sr);
        }
    }
    ui_take(p, ctx);
    if (p->master != p->masterSent) {
        p->masterSent = p->master;
        s101_master(p->core, p->master);
    }
    while (ctx->dequeueEvent(ctx, &e, frame)) {
        switch (e.type) {
        case CPLUG_EVENT_PARAM_CHANGE_UPDATE:
            cplug_setParameterValue(ptr, e.parameter.id, e.parameter.value);
            break;
        case CPLUG_EVENT_MIDI:
            if ((e.midi.status & 0xF0) != 0xF0 || e.midi.status == 0xFF)
                s101_midi(p->core, e.midi.status, e.midi.data1 & 127, e.midi.data2 & 127);
            break;
        case CPLUG_EVENT_PROCESS_AUDIO:
            if (p->master != p->masterSent) {
                p->masterSent = p->master;
                s101_master(p->core, p->master);
            }
            if (out && out[0] && out[1])
                rs_render(p, out[0], out[1], frame, e.processAudio.endFrame);
            frame = e.processAudio.endFrame;
            break;
        default:
            break;
        }
    }
    talk(p, ctx);
    publish(p);
    snapshot(in);
}

/* ---- the project ---- */
/* "S101" 1, MASTER, the values (id, value), then the saved data (length, bytes) */
static void put32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

void cplug_saveState(void *ptr, const void *stateCtx, cplug_writeProc writeProc)
{
    Instance *in = (Instance *)ptr;
    Plugin *p = &in->p;
    Snapshot *s = &in->snap;
    size_t cap = 64 + 8 * S101_NPARAMS + (size_t)S101_NOBJ_MAX * (4 + s->max), at = 0;
    uint8_t *b = (uint8_t *)malloc(cap);
    uint32_t i, tries;
    if (!b)
        return;
    memcpy(b, "S101", 4);
    put32(b + 4, 1);
    put32(b + 8, p->master);
    put32(b + 12, S101_NPARAMS);
    at = 16;
    for (i = 0; i < S101_NPARAMS; i++, at += 8) {
        put32(b + at, S101_PARAMS[i].id);
        put32(b + at + 4, (uint32_t)p->val[i]);
    }
    for (tries = 0; tries < 50; tries++) {            /* (the audio thread may be copying it just now) */
        size_t a = at;
        int32_t seq = cplug_atomic_load_i32(&s->seq);
        if (seq & 1)
            continue;
        put32(b + a, s->n);
        a += 4;
        for (i = 0; i < s->n; i++) {
            put32(b + a, (uint32_t)s->len[i]);
            a += 4;
            if (s->len[i] > 0) {
                memcpy(b + a, s->data + (size_t)i * s->max, (size_t)s->len[i]);
                a += (size_t)s->len[i];
            }
        }
        if (cplug_atomic_load_i32(&s->seq) == seq) {
            at = a;
            break;
        }
    }
    writeProc(stateCtx, b, at);
    free(b);
}

void cplug_loadState(void *ptr, const void *stateCtx, cplug_readProc readProc)
{
    Instance *in = (Instance *)ptr;
    Plugin *p = &in->p;
    size_t cap = 1 << 16, n = 0;
    uint8_t *b = (uint8_t *)malloc(cap);
    S101Store store;
    uint32_t i, nv, at, master;
    S101Core *c;
    if (!b)
        return;
    for (;;) {                                        /* all of it, however long: bytes read each time, 0 at the end */
        int64_t got;
        if (n == cap) {
            uint8_t *nb = (uint8_t *)realloc(b, cap * 2);
            if (!nb)
                break;
            b = nb;
            cap *= 2;
        }
        got = readProc(stateCtx, b + n, cap - n);
        if (got <= 0)
            break;
        n += (size_t)got;
    }
    if (n < 16 || memcmp(b, "S101", 4) != 0 || get32(b + 4) != 1) {
        free(b);
        return;
    }
    master = get32(b + 8);
    nv = get32(b + 12);
    at = 16;
    for (i = 0; i < S101_NPARAMS; i++)
        p->restore[i] = p->val[i];
    for (i = 0; i < nv && at + 8 <= n; i++, at += 8) {
        int k = s101_param_index(get32(b + at));
        if (k >= 0 && k < S101_NPARAMS)
            p->restore[k] = (int32_t)get32(b + at + 4);
    }
    memset(&store, 0, sizeof store);
    if (at + 4 <= n) {
        store.n = get32(b + at);
        at += 4;
        if (store.n > S101_NOBJ_MAX)
            store.n = S101_NOBJ_MAX;
        for (i = 0; i < store.n && at + 4 <= n; i++) {
            int32_t len = (int32_t)get32(b + at);
            at += 4;
            store.len[i] = -1;
            if (len > 0 && at + (uint32_t)len <= n) {
                store.len[i] = len;
                store.data[i] = b + at;
                at += (uint32_t)len;
            } else if (len == 0)
                store.len[i] = 0;
        }
    }
    s101_free((S101Core *)XCHG_PTR(&p->retired, (S101Core *)NULL));
    c = s101_new(&store, master);
    free(b);
    if (!c)
        return;
    p->master = master > 4096 ? 4096 : master;
    for (i = 0; i < S101_NPARAMS; i++)
        p->val[i] = p->restore[i];
    s101_free((S101Core *)XCHG_PTR(&p->incoming, c));
}
