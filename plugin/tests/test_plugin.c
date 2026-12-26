/* SPDX-License-Identifier: MPL-2.0 */
/* The plugin without a host: CPLUG's calls made as a host makes them, its answers checked.
 *   - it plays: MIDI in, sound out, at 48 kHz (resampled) and at 44.1 kHz
 *   - every control is a parameter with the FM-1's name, range and words; the host's change reaches the firmware
 *   - a knob turned on the FM-1 (the window) comes back to the host as a parameter change
 *   - a project saved and loaded gives back the sound and the saved patches
 *   - two instances are two FM-1s
 *   - the window's picture, written to a PNG (argv[1]) to look at
 * Built by plugin/tests/run.sh. */
#include "plugin.h"
#include "panel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { printf("  %s ", (c) ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)

/* ---- a host ---- */
typedef struct {
    CplugProcessContext c;
    float l[4096], r[4096], *out[2];
    CplugEvent in[64];
    uint32_t nIn, at;
    int gave;
    CplugEvent outEv[512];
    uint32_t nOut;
} Host;

static bool h_enqueue(CplugProcessContext *ctx, const CplugEvent *e, uint32_t f)
{
    Host *h = (Host *)ctx;
    (void)f;
    if (h->nOut < 512)
        h->outEv[h->nOut++] = *e;
    return true;
}
static bool h_dequeue(CplugProcessContext *ctx, CplugEvent *e, uint32_t frame)
{
    Host *h = (Host *)ctx;
    if (frame >= h->c.numFrames)
        return false;
    if (h->at < h->nIn && h->in[h->at].midi.frame <= frame) {
        *e = h->in[h->at++];
        return true;
    }
    e->type = CPLUG_EVENT_PROCESS_AUDIO;
    e->processAudio.endFrame = h->at < h->nIn ? h->in[h->at].midi.frame : h->c.numFrames;
    return true;
}
static float **h_out(const CplugProcessContext *ctx, uint32_t bus)
{
    Host *h = (Host *)ctx;
    (void)bus;
    return h->out;
}

static void host_init(Host *h, uint32_t n)
{
    memset(h, 0, sizeof *h);
    h->c.numFrames = n;
    h->c.numOutputs = 1;
    h->c.enqueueEvent = h_enqueue;
    h->c.dequeueEvent = h_dequeue;
    h->c.getAudioOutput = h_out;
    h->out[0] = h->l;
    h->out[1] = h->r;
}

static void midi(Host *h, uint32_t frame, uint8_t st, uint8_t d1, uint8_t d2)
{
    CplugEvent *e = &h->in[h->nIn++];
    memset(e, 0, sizeof *e);
    e->midi.type = CPLUG_EVENT_MIDI;
    e->midi.frame = frame;
    e->midi.status = st;
    e->midi.data1 = d1;
    e->midi.data2 = d2;
}

static double run(void *pl, Host *h, double seconds, double sr)   /* -> RMS of what it played */
{
    double sum = 0;
    uint32_t blocks = (uint32_t)(seconds * sr / h->c.numFrames), b, k;
    long n = 0;
    for (b = 0; b < blocks; b++) {
        h->at = 0;
        cplug_process(pl, &h->c);
        h->nIn = 0;
        for (k = 0; k < h->c.numFrames; k++, n++)
            sum += h->l[k] * h->l[k] + h->r[k] * h->r[k];
    }
    return sqrt(sum / (2.0 * (n ? n : 1)));
}

/* state, as a host keeps it */
typedef struct { uint8_t b[1 << 20]; size_t n, at; } Blob;
static int64_t w_proc(const void *ctx, void *src, size_t n) { Blob *b = (Blob *)ctx; memcpy(b->b + b->n, src, n); b->n += n; return (int64_t)n; }
static int64_t r_proc(const void *ctx, void *dst, size_t n)
{
    Blob *b = (Blob *)ctx;
    size_t k = b->n - b->at < n ? b->n - b->at : n;
    memcpy(dst, b->b + b->at, k);
    b->at += k;
    return (int64_t)k;
}

static int param_named(void *pl, const char *label)
{
    uint32_t i;
    char name[64];
    for (i = 0; i < cplug_getNumParameters(pl); i++) {
        cplug_getParameterName(pl, cplug_getParameterID(pl, i), name, sizeof name);
        if (!strcmp(name, label))
            return (int)cplug_getParameterID(pl, i);
    }
    return -1;
}

static void write_png(const char *path, const uint32_t *px, int w, int h);

int main(int argc, char **argv)
{
    static Host h;
    static Blob blob;
    void *pl, *pl2;
    double rms, lo, hi;
    char txt[64];
    uint32_t cutoff, master, i, nEv;
    int found;
    cplug_libraryLoad();
    pl = cplug_createPlugin(NULL);
    CHECK(pl != NULL, "an instance is made");

    /* parameters */
    CHECK(cplug_getNumParameters(pl) == S101_NHOST, "%u parameters: every control the firmware reports, and MASTER", cplug_getNumParameters(pl));
    cutoff = (uint32_t)param_named(pl, "CUTOFF");
    master = (uint32_t)param_named(pl, "MASTER");
    CHECK((int)cutoff >= 0 && (int)master >= 0, "CUTOFF and MASTER are there by their FM-1 names");
    cplug_getParameterRange(pl, cutoff, &lo, &hi);
    cplug_parameterValueToString(pl, cutoff, txt, sizeof txt, 40);
    CHECK(lo == 0 && hi == 127 && !strcmp(txt, "176 Hz"), "CUTOFF runs 0-127, and 40 reads as the FM-1 says it: %s", txt);
    CHECK(cplug_parameterStringToValue(pl, cutoff, "176 hz") == 40, "and \"176 hz\" typed in is 40");
    {
        uint32_t ids[S101_NHOST], j, dup = 0;
        for (i = 0; i < S101_NHOST; i++)
            ids[i] = cplug_getParameterID(pl, i);
        for (i = 0; i < S101_NHOST; i++)
            for (j = i + 1; j < S101_NHOST; j++)
                dup += ids[i] == ids[j];
        CHECK(!dup, "each parameter has its own id");
    }

    /* it plays, at 48 kHz */
    cplug_setSampleRateAndBlockSize(pl, 48000, 512);
    host_init(&h, 512);
    rms = run(pl, &h, 1.5, 48000);
    CHECK(rms < 1e-4, "silent before a note (RMS %.6f)", rms);
    midi(&h, 100, 0x90, 60, 100);
    rms = run(pl, &h, 0.5, 48000);
    CHECK(rms > 0.01, "a note from the host plays it, at 48 kHz (RMS %.4f)", rms);
    midi(&h, 0, 0x80, 60, 0);
    run(pl, &h, 3.0, 48000);
    rms = run(pl, &h, 0.3, 48000);
    CHECK(rms < 1e-3, "let go, it stops (RMS %.6f)", rms);

    /* the host's change reaches the firmware, and the firmware's comes back */
    cplug_setParameterValue(pl, cutoff, 40);
    run(pl, &h, 0.2, 48000);
    CHECK(cplug_getParameterValue(pl, cutoff) == 40, "the host sets CUTOFF to 40; it stays 40 (the firmware took it)");
    h.nOut = 0;
    ui_send(&((Plugin *)pl)[0], UI_ENC, 5, 3);       /* KNOB 3 on Home: the cutoff, 3 clicks up (as the window turns it) */
    run(pl, &h, 0.3, 48000);
    nEv = 0;
    found = 0;
    for (i = 0; i < h.nOut; i++)
        if (h.outEv[i].type == CPLUG_EVENT_PARAM_CHANGE_UPDATE && h.outEv[i].parameter.id == cutoff) {
            nEv++;
            found = (int)h.outEv[i].parameter.value;
        }
    CHECK(nEv >= 1 && found > 40 && cplug_getParameterValue(pl, cutoff) == found,
          "KNOB 3 turned up on the FM-1: the host is told CUTOFF is now %d", found);

    /* MASTER */
    {
        double quiet, loud;
        cplug_setParameterValue(pl, master, 0);
        midi(&h, 0, 0x90, 64, 110);
        run(pl, &h, 1.0, 48000);
        quiet = run(pl, &h, 0.4, 48000);
        cplug_setParameterValue(pl, master, 68);
        run(pl, &h, 1.0, 48000);
        loud = run(pl, &h, 0.4, 48000);
        CHECK(loud > 0.005 && quiet < loud * 0.02, "MASTER at 0%%: silent (RMS %.6f); back at 68%%: heard (RMS %.4f)", quiet, loud);
    }
    midi(&h, 0, 0x80, 64, 0);
    run(pl, &h, 2.0, 48000);

    /* a project, saved and loaded into a new instance */
    blob.n = blob.at = 0;
    cplug_saveState(pl, &blob, w_proc);
    CHECK(blob.n > 16 + 8 * S101_NHOST, "the project keeps %zu bytes (the sound and the FM-1's saved data)", blob.n);
    pl2 = cplug_createPlugin(NULL);
    cplug_setSampleRateAndBlockSize(pl2, 44100, 441);
    cplug_loadState(pl2, &blob, r_proc);
    host_init(&h, 441);
    run(pl2, &h, 2.0, 44100);
    CHECK(cplug_getParameterValue(pl2, cutoff) == found, "loaded into another instance: CUTOFF is %d there too", found);
    blob.at = 0;
    {
        Blob b2;
        static Blob again;
        (void)b2;
        again.n = again.at = 0;
        cplug_saveState(pl2, &again, w_proc);
        CHECK(again.n >= 16 + 8 * S101_NHOST && !memcmp(again.b, blob.b, 16 + 8 * S101_NPARAMS),
              "and saves the same sound again (%zu bytes)", again.n);
    }
    midi(&h, 10, 0x90, 67, 100);
    rms = run(pl2, &h, 0.5, 44100);
    CHECK(rms > 0.001, "the loaded one plays, at 44.1 kHz (RMS %.4f)", rms);

    /* two instances, two FM-1s */
    cplug_setParameterValue(pl2, cutoff, 100);
    host_init(&h, 512);
    run(pl, &h, 0.2, 48000);
    host_init(&h, 441);
    run(pl2, &h, 0.2, 44100);
    CHECK(cplug_getParameterValue(pl, cutoff) == found && cplug_getParameterValue(pl2, cutoff) == 100,
          "two instances keep their own CUTOFF (%d and 100)", found);

#if 1
    /* the window's picture */
    {
        Panel *pn = panel_new((Plugin *)pl);
        CHECK(pn != NULL, "the window's picture is made");
        if (pn) {
            host_init(&h, 512);
            run(pl, &h, 0.3, 48000);
            panel_tick(pn, 16);
            panel_mouse_down(pn, 44 + 4 * 57 + 25, 500);   /* a key held down (C4, the fifth white key) */
            panel_mouse_down(pn, 652 + 25, 40 + 25);     /* KNOB 1 dragged up 32 points: 4 clicks */
            panel_mouse_move(pn, 652 + 25, 40 + 25 - 32);
            panel_mouse_up(pn);
            panel_mouse_down(pn, 648 + 27, 180 + 17);    /* FX pressed */
            run(pl, &h, 0.2, 48000);
            panel_tick(pn, 16);
            panel_draw(pn);
            if (argc > 1)
                write_png(argv[1], panel_pixels(pn), PANEL_W * PANEL_PX, PANEL_H * PANEL_PX);
            panel_free(pn);
        }
    }
#endif
    cplug_destroyPlugin(pl);
    cplug_destroyPlugin(pl2);
    cplug_libraryUnload();
    printf(fails ? "plugin: %d failed\n" : "plugin: all checks passed\n", fails);
    return fails ? 1 : 0;
}

/* ---- a PNG, uncompressed (stored deflate blocks), for looking at the picture ---- */
static uint32_t crc_t[256];
static uint32_t crc(const uint8_t *b, size_t n, uint32_t c)
{
    size_t i;
    if (!crc_t[1])
        for (i = 0; i < 256; i++) {
            uint32_t v = (uint32_t)i;
            int k;
            for (k = 0; k < 8; k++)
                v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_t[i] = v;
        }
    for (i = 0; i < n; i++)
        c = crc_t[(c ^ b[i]) & 255] ^ (c >> 8);
    return c;
}
static void be32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v; }
static void chunk(FILE *f, const char *t, const uint8_t *d, uint32_t n)
{
    uint8_t h[8];
    uint32_t c;
    be32(h, n);
    memcpy(h + 4, t, 4);
    fwrite(h, 1, 8, f);
    fwrite(d, 1, n, f);
    c = crc(h + 4, 4, 0xFFFFFFFFu);
    c = crc(d, n, c) ^ 0xFFFFFFFFu;
    be32(h, c);
    fwrite(h, 1, 4, f);
}
static void write_png(const char *path, const uint32_t *px, int w, int h)
{
    size_t raw_n = (size_t)h * (1 + 3 * (size_t)w), z_n = raw_n + raw_n / 65535 * 5 + 16, i, at = 0, k;
    uint8_t *raw = (uint8_t *)malloc(raw_n), *z = (uint8_t *)malloc(z_n), ihdr[13];
    uint32_t a = 1, b = 0;
    FILE *f = fopen(path, "wb");
    int x, y;
    if (!f || !raw || !z)
        return;
    for (y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * (1 + 3 * (size_t)w);
        r[0] = 0;
        for (x = 0; x < w; x++) {
            uint32_t v = px[(size_t)y * w + x];
#ifdef PANEL_BGRA
            r[1 + 3 * x] = (uint8_t)(v >> 16); r[2 + 3 * x] = (uint8_t)(v >> 8); r[3 + 3 * x] = (uint8_t)v;
#else
            r[1 + 3 * x] = (uint8_t)v; r[2 + 3 * x] = (uint8_t)(v >> 8); r[3 + 3 * x] = (uint8_t)(v >> 16);
#endif
        }
    }
    z[at++] = 0x78;
    z[at++] = 0x01;
    for (i = 0; i < raw_n; i += 65535) {
        size_t n = raw_n - i < 65535 ? raw_n - i : 65535;
        z[at++] = i + n >= raw_n;
        z[at++] = (uint8_t)n;
        z[at++] = (uint8_t)(n >> 8);
        z[at++] = (uint8_t)~n;
        z[at++] = (uint8_t)(~n >> 8);
        memcpy(z + at, raw + i, n);
        at += n;
    }
    for (k = 0; k < raw_n; k++) {
        a = (a + raw[k]) % 65521;
        b = (b + a) % 65521;
    }
    be32(z + at, b << 16 | a);
    at += 4;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    be32(ihdr, (uint32_t)w);
    be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)at);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
}
