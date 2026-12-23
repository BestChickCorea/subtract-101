/* Subtract 101 engine tests on the computer: the spec's numbers, then sound.
 *   tests/engine/run.sh            (builds with -ffp-contract=off like the device, runs, writes WAVs)
 * Exit code 0 = every check passed. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "sub_engine.h"

#define SR 44117.647f
static int fails, checks;
static sub_fxmem_t mem;
static sub_engine_t eng;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near(double got, double want, double rel) { return fabs(got - want) <= fabs(want) * rel; }

/* ---------------------------------------------------------------- WAV out --- */
static void wav_write(const char *path, const float *l, const float *r, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    uint32_t i, sr = 44118u, bytes = n * 4u, v32;
    uint16_t v16;
    if (!f)
        return;
    fwrite("RIFF", 1, 4, f); v32 = 36u + bytes; fwrite(&v32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v32 = 16; fwrite(&v32, 4, 1, f); v16 = 1; fwrite(&v16, 2, 1, f); v16 = 2; fwrite(&v16, 2, 1, f);
    fwrite(&sr, 4, 1, f); v32 = sr * 4u; fwrite(&v32, 4, 1, f); v16 = 4; fwrite(&v16, 2, 1, f);
    v16 = 16; fwrite(&v16, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (i = 0; i < n; i++) {
        float a = l[i] * 32767.0f, b = r[i] * 32767.0f;
        int16_t s[2];
        s[0] = (int16_t)(a > 32767.0f ? 32767 : a < -32768.0f ? -32768 : a);
        s[1] = (int16_t)(b > 32767.0f ? 32767 : b < -32768.0f ? -32768 : b);
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}

static void fresh(uint32_t factory)
{
    Patch_t p;
    sub_init(&eng, &mem, SR);
    sub_patch_factory(factory, &p);
    sub_post_patch(&eng, &p);
}

/* a plain test patch: one sine or saw, filter open, no FX, gate envelope */
static void plain(uint8_t morph)
{
    Patch_t *p;
    fresh(0);
    p = &eng.pending;
    p->osc1_morph = morph;
    p->filter_cutoff = 127;
    p->filter_slope = 0;
    p->filter_keytrack = 0;
    p->amp_attack = 0; p->amp_decay = 0; p->amp_sustain = 127; p->amp_release = 0;
    sub_patch_seal(p);
}

static float buf_l[44118 * 8], buf_r[44118 * 8];

static void render(uint32_t n) { sub_render(&eng, buf_l, buf_r, n); }

static double rms(const float *x, uint32_t n)
{
    double s = 0;
    uint32_t i;
    for (i = 0; i < n; i++)
        s += (double)x[i] * x[i];
    return sqrt(s / n);
}

/* ------------------------------------------------------------------ tests --- */
static void test_format(void)
{
    Patch_t p;
    uint32_t i;
    static const char *const NAMES[16] = {"INIT SAW", "SUB BASS 80", "ACID 303", "MOOG PLUCK", "SYNC LEAD",
        "FIFTH STACK", "SILK SINE", "PWM SOLINA", "WARM PAD", "GLASS CHOIR", "BRASS SWELL", "FM EP BELL",
        "POLY CLAV", "S&H STEPPER", "ARP SPARKLE", "WIND & SURF"};
    CHECK(sizeof(Patch_t) == 64, "Patch_t is %zu bytes", sizeof(Patch_t));
    CHECK(offsetof(Patch_t, osc1_morph) == 18, "oscillators at %zu", offsetof(Patch_t, osc1_morph));
    CHECK(offsetof(Patch_t, filter_mode) == 26, "filter at %zu", offsetof(Patch_t, filter_mode));
    CHECK(offsetof(Patch_t, amp_attack) == 32, "envelopes at %zu", offsetof(Patch_t, amp_attack));
    CHECK(offsetof(Patch_t, lfo_wave) == 40, "LFO at %zu", offsetof(Patch_t, lfo_wave));
    CHECK(offsetof(Patch_t, voice_mono) == 44, "voice at %zu", offsetof(Patch_t, voice_mono));
    CHECK(offsetof(Patch_t, filter_slope) == 52, "slope at %zu", offsetof(Patch_t, filter_slope));
    CHECK(offsetof(Patch_t, crc16) == 62, "crc at %zu", offsetof(Patch_t, crc16));
    CHECK(sub_crc16((const uint8_t *)"123456789", 9) == 0x29B1, "CRC-16/CCITT-FALSE check value");
    for (i = 0; i < SUB_NFACTORY; i++) {   /* (F17-F64: valid, named; F01-F16 also by the spec's names) */
        sub_patch_factory(i, &p);
        CHECK(sub_patch_valid(&p), "F%02u not valid", i + 1);
        CHECK(i >= 16 || !strcmp(p.name, NAMES[i]), "F%02u named %s", i + 1, p.name);
        CHECK(p.name[0] != 0, "F%02u has no name", i + 1);
    }
    /* spot values straight from the spec's tables */
    sub_patch_factory(1, &p);   /* F02 */
    CHECK(p.osc1_morph == 42 && p.osc_mode == OSC_MODE_SUB && p.osc_mod_depth == 105 && p.voice_mono == 1 &&
          p.filter_cutoff == 54 && p.amp_decay == 45 && p.lfo_rate == 85 && p.reverb_mix == 20, "F02 fields");
    sub_patch_factory(8, &p);   /* F09 */
    CHECK(p.osc2_detune == 18 && p.amp_attack == 63 && p.amp_release == 72 && p.lfo_rate == 55 &&
          p.reverb_size == 94 && p.reverb_mix == 96 && p.chorus_mode == CHORUS_I && p.filter_slope == 0, "F09 fields");
    sub_patch_factory(14, &p);  /* F15 */
    CHECK(p.delay_time == 72 && p.delay_mix_fb == 72, "F15 delay");
    p.filter_res = 99;
    CHECK(!sub_patch_valid(&p), "a changed byte must fail the CRC");
}

static void test_curves(void)
{
    char t[24];
    CHECK(near(sub_cutoff_hz(64), 650, 0.01), "cutoff 64 = %.1f", sub_cutoff_hz(64));
    CHECK(near(sub_cutoff_hz(42), 196, 0.01), "cutoff 42 = %.1f", sub_cutoff_hz(42));
    CHECK(near(sub_cutoff_hz(127), 20000, 0.01), "cutoff 127 = %.1f", sub_cutoff_hz(127));
    CHECK(near(sub_env_ms(59), 602, 0.01), "env 59 = %.1f", sub_env_ms(59));
    CHECK(near(sub_env_ms(21), 28, 0.03), "env 21 = %.1f", sub_env_ms(21));
    CHECK(near(sub_env_ms(127), 6000, 0.001), "env 127 = %.1f", sub_env_ms(127));
    CHECK(near(sub_env_ms(0), 1, 0.001), "env 0 = %.2f", sub_env_ms(0));
    CHECK(near(sub_lfo_hz(96), 5.5, 0.02), "lfo 96 = %.2f", sub_lfo_hz(96));
    CHECK(near(sub_lfo_hz(55), 1.0, 0.02), "lfo 55 = %.2f", sub_lfo_hz(55));
    CHECK(near(sub_lfo_hz(30), 0.35, 0.02), "lfo 30 = %.3f", sub_lfo_hz(30));
    CHECK(near(sub_delay_ms(72), 216, 0.005), "delay 72 = %.1f", sub_delay_ms(72));
    CHECK(near(sub_delay_ms(29), 111, 0.01), "delay 29 = %.1f", sub_delay_ms(29));
    sub_param_text(P_CUTOFF, 64, t, sizeof t);
    CHECK(!strcmp(t, "650 Hz"), "cutoff text %s", t);
    sub_param_text(P_CUTOFF, 88, t, sizeof t);
    CHECK(!strcmp(t, "2.4 kHz"), "cutoff text %s", t);
    sub_param_text(P_DETUNE, 18, t, sizeof t);
    CHECK(!strcmp(t, "+18 c"), "detune text %s", t);
    sub_param_text(P_AMP_R, 72, t, sizeof t);
    CHECK(!strcmp(t, "1.1 s"), "release text %s", t);
    sub_param_text(P_FTYPE, 0, t, sizeof t);
    CHECK(!strcmp(t, "LPF 24"), "filter type text %s", t);
    sub_param_text(P_OSC1_WAVE, 85, t, sizeof t);
    CHECK(!strcmp(t, "SAW"), "wave text %s", t);
}

static void test_params(void)
{
    Patch_t p;
    sub_patch_factory(0, &p);
    sub_param_set(&p, P_FTYPE, 1);
    CHECK(p.filter_mode == FILTER_LPF && p.filter_slope == 0 && sub_param_get(&p, P_FTYPE) == 1, "LPF 12");
    sub_param_set(&p, P_FTYPE, 3);
    CHECK(p.filter_mode == FILTER_HPF && p.filter_slope == 0, "HPF");
    sub_param_set(&p, P_ENV_AMT, -100);
    CHECK(p.filter_env_amt == -64, "env amount clamps to -64");
    sub_param_set(&p, P_DETUNE, 77);
    CHECK(p.osc2_detune == 50, "detune clamps to +50");
}

static double freq_of(const float *x, uint32_t n)   /* rising zero crossings, interpolated */
{
    double first = -1, last = 0;
    uint32_t i, count = 0;
    for (i = 1; i < n; i++)
        if (x[i - 1] < 0 && x[i] >= 0) {
            double t = (i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0)
                first = t;
            else
                count++;
            last = t;
        }
    return count ? count / ((last - first) / SR) : 0;
}

static void test_pitch(void)
{
    plain(0);                                        /* sine */
    sub_post_note(&eng, 69, 100);
    render(4410);
    render(44118);
    CHECK(near(freq_of(buf_l, 44118), 440.0, 0.001), "A4 = %.3f Hz", freq_of(buf_l, 44118));
    sub_post_note(&eng, 69, 0);
    eng.pending.osc2_semi = 7;                       /* (unused: mix 0) */
}

static void test_envelope(void)
{
    uint32_t steps = 0;
    plain(85);
    eng.pending.amp_attack = 59;                     /* 602 ms */
    eng.pending.amp_decay = 47;                      /* 305 ms to 1 % */
    eng.pending.amp_sustain = 0;
    sub_post_note(&eng, 60, 100);
    render(32);
    while (eng.v[0].astage == ENV_ATTACK && steps < 100000) {
        render(32);
        steps++;
    }
    CHECK(near((steps + 1) * 32.0 / SR * 1000.0, 602, 0.02), "attack took %.1f ms", (steps + 1) * 32.0 / SR * 1000.0);
    steps = 0;
    while (eng.v[0].aenv > 0.01f && steps < 100000) {
        render(32);
        steps++;
    }
    CHECK(near(steps * 32.0 / SR * 1000.0, 305, 0.03), "decay to 1%% took %.1f ms", steps * 32.0 / SR * 1000.0);
}

static double tone_through(uint8_t ftype, uint8_t cutoff, int note)
{
    plain(0);                                        /* a sine through the filter */
    sub_param_set(&eng.pending, P_FTYPE, ftype);
    eng.pending.filter_cutoff = cutoff;
    sub_patch_seal(&eng.pending);
    sub_post_note(&eng, note, 100);
    render(8820);
    render(22059);
    return rms(buf_l, 22059);
}

static void test_filter(void)
{
    /* cutoff 64 = 650 Hz. A sine at 2,600 Hz (two octaves up, note 100 = 2637 Hz) against one at 130 Hz (48) */
    double pass, stop, db;
    pass = tone_through(0, 64, 48);
    stop = tone_through(0, 64, 100);
    db = 20 * log10(stop / pass);
    CHECK(db < -42 && db > -54, "LPF 24, two octaves up: %.1f dB (want about -48)", db);
    pass = tone_through(1, 64, 48);
    stop = tone_through(1, 64, 100);
    db = 20 * log10(stop / pass);
    CHECK(db < -20 && db > -28, "LPF 12, two octaves up: %.1f dB (want about -24)", db);
    pass = tone_through(3, 64, 100);
    stop = tone_through(3, 64, 36);                  /* 65 Hz: over three octaves down */
    db = 20 * log10(stop / pass);
    CHECK(db < -30, "HPF, three octaves down: %.1f dB", db);
    pass = tone_through(2, 64, 76);                  /* 659 Hz: at the centre */
    stop = tone_through(2, 64, 100);
    db = 20 * log10(stop / pass);
    CHECK(db < -5.5 && db > -7.5, "BPF at 0 %% resonance (Q 0.5), two octaves up: %.1f dB (want about -6.5)", db);
}

static void test_voices(void)
{
    int n;
    fresh(8);                                        /* F09: poly */
    for (n = 0; n < 8; n++)
        sub_post_note(&eng, 48 + n * 2, 100);
    render(128);
    CHECK(sub_voices_active(&eng) == 6, "poly: %u voices for 8 notes", sub_voices_active(&eng));
    fresh(1);                                        /* F02: mono */
    sub_post_note(&eng, 40, 100);
    sub_post_note(&eng, 43, 100);
    render(128);
    CHECK(sub_voices_active(&eng) == 1 && eng.v[0].note == 43, "mono: last note wins (%d)", eng.v[0].note);
    sub_post_note(&eng, 43, 0);
    render(128);
    CHECK(eng.v[0].note == 40 && eng.v[0].gate, "mono: back to the held note (%d)", eng.v[0].note);
    sub_post_note(&eng, 40, 0);
    render(44118);
    CHECK(sub_voices_active(&eng) == 0, "mono: released");
}

static void test_glide(void)
{
    uint32_t i;
    fresh(1);
    eng.pending.glide_time = 80;                     /* 125 ms */
    sub_patch_seal(&eng.pending);
    sub_post_note(&eng, 40, 100);
    render(4410);
    sub_post_note(&eng, 52, 100);                    /* legato: glides */
    render(32);
    CHECK(eng.v[0].pitch > 40.0f && eng.v[0].pitch < 52.0f, "glide under way (%.2f)", eng.v[0].pitch);
    for (i = 0; i < 20; i++)
        render(441);
    CHECK(fabs(eng.v[0].pitch - 52.0f) < 0.05f, "glide arrived (%.3f)", eng.v[0].pitch);
}

static void test_determinism(void)
{
    static float a[44118], b[44118];
    fresh(4);
    sub_post_note(&eng, 60, 100);
    sub_render(&eng, a, buf_r, 44118);
    fresh(4);
    sub_post_note(&eng, 60, 100);
    sub_render(&eng, b, buf_r, 44118);
    CHECK(!memcmp(a, b, sizeof a), "the same input renders the same samples");
}

/* every factory patch: a C major triad for 1.5 s, then 2.5 s of release, as a WAV */
static double loudness_db(const float *l, const float *r, uint32_t n)
{
    double y = 0, xp = 0, best = 0, a = exp(-2 * M_PI * 100.0 / SR), acc = 0;
    uint32_t i, win = (uint32_t)(0.1 * SR), lim = (uint32_t)(1.5 * SR);
    static double e[44118 * 2];
    if (n > lim)
        n = lim;
    for (i = 0; i < n; i++) {                         /* one-pole high-pass at 100 Hz on the mid signal */
        double x = 0.5 * (l[i] + r[i]);
        y = a * (y + x - xp);
        xp = x;
        e[i] = y * y;
        acc += e[i];
        if (i >= win)
            acc -= e[i - win];
        if (i >= win - 1 && acc / win > best)
            best = acc / win;
    }
    return 10 * log10(best + 1e-20);
}

/* The audio reference (best-practice checklist: renders match the saved reference, or each difference is explained):
 * each factory patch's render as its level in 24 bands, 50 Hz - 12 kHz (a Goertzel filter each, left channel), in
 * tests/engine/reference.txt. A band more than 1.5 dB away (and above -100 dB) fails. SUB_REF_UPDATE=1 writes the file
 * anew: do it only for an intended change of sound, and say why in the commit. */
#define NBANDS 24
static double bands_ref[64][NBANDS];
static int have_ref, update_ref;
static void bands_of(const float *x, uint32_t n, double *out)
{
    uint32_t b, j;
    for (b = 0; b < NBANDS; b++) {
        double f = 50.0 * pow(12000.0 / 50.0, (double)b / (NBANDS - 1)), w = 2.0 * M_PI * f / SR, c = 2.0 * cos(w);
        double s0, s1 = 0, s2 = 0, pw;
        for (j = 0; j < n; j++) {
            s0 = x[j] + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        pw = s1 * s1 + s2 * s2 - c * s1 * s2;
        out[b] = 10.0 * log10(pw / ((double)n * n) + 1e-14);
    }
}
static void ref_load(void)
{
    FILE *f = fopen("tests/engine/reference.txt", "r");
    char line[1024];
    update_ref = getenv("SUB_REF_UPDATE") && *getenv("SUB_REF_UPDATE") == '1';
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        unsigned k;
        char *q = line;
        int b, used;
        if (line[0] != 'F' || sscanf(line, "F%u%n", &k, &used) != 1 || k < 1 || k > 64)
            continue;
        q += used;
        for (b = 0; b < NBANDS; b++) {
            if (sscanf(q, "%lf%n", &bands_ref[k - 1][b], &used) != 1)
                break;
            q += used;
        }
        have_ref |= b == NBANDS;
    }
    fclose(f);
}

static void test_factory(const char *dir)
{
    uint32_t i, n = (uint32_t)(4.0f * SR), j;
    for (i = 0; i < SUB_NFACTORY; i++) {
        Patch_t p;
        char path[256];
        double peak = 0, r1;
        int finite = 1;
        fresh(i);
        sub_patch_factory(i, &p);
        if (p.voice_mono) {                          /* mono: a short line instead of a chord */
            sub_post_note(&eng, 48, 100);
            sub_render(&eng, buf_l, buf_r, n / 8);
            sub_post_note(&eng, 51, 100);
            sub_render(&eng, buf_l + n / 8, buf_r + n / 8, n / 8);
            sub_post_note(&eng, 48, 0);
            sub_post_note(&eng, 55, 100);
            sub_render(&eng, buf_l + n / 4, buf_r + n / 4, n / 8);
            sub_post_note(&eng, 51, 0);
            sub_post_note(&eng, 55, 0);
            sub_render(&eng, buf_l + 3 * n / 8, buf_r + 3 * n / 8, n - 3 * n / 8);
        } else {
            sub_post_note(&eng, 60, 100);
            sub_post_note(&eng, 64, 100);
            sub_post_note(&eng, 67, 100);
            sub_render(&eng, buf_l, buf_r, (uint32_t)(1.5f * SR));
            sub_post_note(&eng, 60, 0);
            sub_post_note(&eng, 64, 0);
            sub_post_note(&eng, 67, 0);
            sub_render(&eng, buf_l + (uint32_t)(1.5f * SR), buf_r + (uint32_t)(1.5f * SR), n - (uint32_t)(1.5f * SR));
        }
        for (j = 0; j < n; j++) {
            if (!isfinite(buf_l[j]) || !isfinite(buf_r[j]))
                finite = 0;
            if (fabs(buf_l[j]) > peak) peak = fabs(buf_l[j]);
            if (fabs(buf_r[j]) > peak) peak = fabs(buf_r[j]);
        }
        r1 = rms(buf_l, (uint32_t)(1.5f * SR));
        {
            double ld = loudness_db(buf_l, buf_r, n);
            printf("  F%02u %-12s peak %5.2f (%6.1f dBFS)  loudness %6.1f dB\n", i + 1, p.name, peak,
                   20 * log10(peak + 1e-12), ld);
            CHECK(fabs(ld + 18.0) <= 1.0, "F%02u loudness %.1f dB, the bank's is -18 +-1", i + 1, ld);
        }
        {
            static double now_b[64][NBANDS];
            uint32_t b, off = 0;
            bands_of(buf_l, n, now_b[i]);
            if (have_ref && !update_ref)
                for (b = 0; b < NBANDS; b++)
                    if ((now_b[i][b] > -100.0 || bands_ref[i][b] > -100.0) && fabs(now_b[i][b] - bands_ref[i][b]) > 1.5)
                        off++;
            if (have_ref && !update_ref)
                CHECK(off == 0, "F%02u sounds different from tests/engine/reference.txt in %u of %d bands", i + 1, off,
                      NBANDS);
            if (update_ref && i + 1 == SUB_NFACTORY) {
                FILE *f = fopen("tests/engine/reference.txt", "w");
                uint32_t k;
                fprintf(f, "# tests/engine/test_engine.c: each factory patch's level (dB) in 24 bands, 50 Hz - 12 kHz\n");
                for (k = 0; k < SUB_NFACTORY; k++) {
                    fprintf(f, "F%02u", k + 1);
                    for (b = 0; b < NBANDS; b++)
                        fprintf(f, " %.2f", now_b[k][b]);
                    fprintf(f, "\n");
                }
                fclose(f);
                printf("  wrote tests/engine/reference.txt\n");
            }
        }
        CHECK(finite, "F%02u has non-finite samples", i + 1);
        CHECK(peak <= 1.0, "F%02u passes full scale: peak %.3f", i + 1, peak);
        CHECK(r1 > 0.003, "F%02u is near silent: rms %.4f", i + 1, r1);
        snprintf(path, sizeof path, "%s/F%02u-%s.wav", dir, i + 1, p.name);
        for (j = 0; path[j]; j++)
            if (path[j] == ' ' || path[j] == '&')
                path[j] = path[j] == '&' ? 'n' : '_';
        wav_write(path, buf_l, buf_r, n);
    }
}

static void test_speed(void)
{
    /* the heaviest case: 6 voices of SYNC LEAD made poly, 24 dB, drive, chorus, delay and reverb on */
    clock_t t0;
    uint32_t i, blocks = 3000;
    double us;
    fresh(4);
    eng.pending.voice_mono = 0;
    eng.pending.chorus_mode = CHORUS_II;
    eng.pending.reverb_mix = 100;
    sub_patch_seal(&eng.pending);
    for (i = 0; i < 6; i++)
        sub_post_note(&eng, 48 + 4 * (int)i, 100);
    render(128);
    t0 = clock();
    for (i = 0; i < blocks; i++)
        render(128);
    us = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / blocks;
    printf("  host: %.1f us per 128-frame block (%.2f%% of its 2.9 ms), 6 voices, all FX\n", us, us / 2901.6 * 100);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    test_format();
    test_curves();
    test_params();
    test_pitch();
    test_envelope();
    test_filter();
    test_voices();
    test_glide();
    test_determinism();
    printf("factory renders -> %s\n", dir);
    ref_load();
    CHECK(have_ref || update_ref, "no tests/engine/reference.txt (SUB_REF_UPDATE=1 makes it)");
    test_factory(dir);
    test_speed();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
