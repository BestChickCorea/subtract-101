/* SPDX-License-Identifier: MPL-2.0 */
/* The FM-1, drawn in software into a picture of PANEL_W x PANEL_H points at 2 pixels a point (see panel.h). The parts
 * are the emulator's (web/emulator.html: its positions and sizes are copied here): MASTER, SELECT, PRESETS and ALGORITHM
 * on the left, the screen, KNOB 1-4 and twelve buttons on the right, OCT- and OCT+, and 27 keys. */
#include "panel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

extern const unsigned char art_base[], art_down[], art_lit[], art_dim[], art_downlit[], art_downdim[];
extern const size_t art_base_len, art_down_len, art_lit_len, art_dim_len, art_downlit_len, art_downdim_len;

#define IW (PANEL_W * PANEL_PX)
#define IH (PANEL_H * PANEL_PX)
#define MARGIN_Y 6                 /* points above and below a part kept with it (its shadow, its press) */

enum { ST_BASE, ST_DOWN, ST_LIT, ST_DIM, ST_DOWNLIT, ST_DOWNDIM, ST_N };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, EN_N };
#define NBTN 14
#define NKEY 27

typedef struct { int x, y, w, h; } Rect;   /* points */

/* ---- where the parts are (the emulator's numbers) ---- */
static const Rect MASTER = {48, 40, 60, 60};
static const Rect KNOB[EN_N] = {{168, 40, 60, 60}, {168, 150, 60, 60}, {48, 150, 60, 60},
                                {652, 40, 50, 50}, {732, 40, 50, 50}, {812, 40, 50, 50}, {892, 40, 50, 50}};
static const Rect SCREEN = {380, 40, 240, 240};
static Rect BTN[NBTN], KEY[NKEY];
static const int WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};

static void layout(void)
{
    int i, w;
    for (i = 0; i < 6; i++) {
        Rect a = {648 + 56 * i, 180, 54, 34}, b = {648 + 56 * i, 232, 54, 34};
        BTN[i] = a;
        BTN[6 + i] = b;
    }
    {
        Rect m = {52, 262, 62, 30}, p = {170, 262, 62, 30};
        BTN[12] = m;
        BTN[13] = p;
    }
    for (i = 0; i < NKEY; i++) {
        int white = -1;
        for (w = 0; w < 16; w++)
            if (WHITE[w] == i)
                white = w;
        if (white >= 0) {
            Rect r = {44 + white * 57, 462, 50, 108};
            KEY[i] = r;
        } else {
            for (w = 0; w < 16; w++)
                if (WHITE[w] == i - 1)
                    white = w;
            {
                Rect r = {44 + white * 57 + 57 / 2 + 3, 376, 44, 70};
                KEY[i] = r;
            }
        }
    }
}

/* ---- the pictures: decoded once for all windows; each part's states cut out ---- */
typedef struct {
    Rect r;                        /* pixels */
    uint32_t *px[ST_N];
} Sprite;

static struct {
    int refs;
    uint32_t *base;
    Sprite btn[NBTN], key[NKEY];
} ART;

static uint32_t pack(uint8_t r, uint8_t g, uint8_t b)
{
#ifdef PANEL_BGRA
    return (uint32_t)r << 16 | (uint32_t)g << 8 | b;   /* Windows' DIB: B, G, R, X in memory */
#else
    return (uint32_t)b << 16 | (uint32_t)g << 8 | r;   /* R, G, B, X in memory */
#endif
}

static uint32_t *decode(const unsigned char *png, size_t len)
{
    int w, h, n, i;
    uint8_t *rgb = stbi_load_from_memory(png, (int)len, &w, &h, &n, 3);
    uint32_t *out;
    if (!rgb)
        return NULL;
    if (w != IW || h != IH) {
        stbi_image_free(rgb);
        return NULL;
    }
    out = (uint32_t *)malloc((size_t)IW * IH * 4);
    if (out)
        for (i = 0; i < IW * IH; i++)
            out[i] = pack(rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]);
    stbi_image_free(rgb);
    return out;
}

static Rect px_rect(Rect r, int mx)               /* mx: points either side (less than the gap to the next part) */
{
    Rect o;
    o.x = (r.x - mx) * PANEL_PX;
    o.y = (r.y - MARGIN_Y) * PANEL_PX;
    o.w = (r.w + 2 * mx) * PANEL_PX;
    o.h = (r.h + 2 * MARGIN_Y) * PANEL_PX;
    if (o.x < 0) { o.w += o.x; o.x = 0; }
    if (o.y < 0) { o.h += o.y; o.y = 0; }
    if (o.x + o.w > IW) o.w = IW - o.x;
    if (o.y + o.h > IH) o.h = IH - o.y;
    return o;
}

static void cut(Sprite *s, Rect r, int mx, int st, const uint32_t *img)
{
    int y;
    s->r = px_rect(r, mx);
    s->px[st] = (uint32_t *)malloc((size_t)s->r.w * s->r.h * 4);
    if (s->px[st])
        for (y = 0; y < s->r.h; y++)
            memcpy(s->px[st] + (size_t)y * s->r.w, img + (size_t)(s->r.y + y) * IW + s->r.x, (size_t)s->r.w * 4);
}

static int art_load(void)
{
    static const unsigned char *const PNG[ST_N] = {art_base, art_down, art_lit, art_dim, art_downlit, art_downdim};
    const size_t LEN[ST_N] = {art_base_len, art_down_len, art_lit_len, art_dim_len, art_downlit_len, art_downdim_len};
    int st, i;
    if (ART.refs++)
        return ART.base != NULL;
    layout();
    for (st = 0; st < ST_N; st++) {
        uint32_t *img = decode(PNG[st], LEN[st]);
        if (!img)
            return 0;
        for (i = 0; i < NBTN; i++)
            cut(&ART.btn[i], BTN[i], 1, st, img);     /* (buttons 2 points apart, keys 7) */
        for (i = 0; i < NKEY; i++)
            cut(&ART.key[i], KEY[i], 3, st, img);
        if (st == ST_BASE)
            ART.base = img;
        else
            free(img);
    }
    return 1;
}

static void art_drop(void)
{
    int st, i;
    if (--ART.refs > 0)
        return;
    for (st = 0; st < ST_N; st++) {
        for (i = 0; i < NBTN; i++) { free(ART.btn[i].px[st]); ART.btn[i].px[st] = NULL; }
        for (i = 0; i < NKEY; i++) { free(ART.key[i].px[st]); ART.key[i].px[st] = NULL; }
    }
    free(ART.base);
    ART.base = NULL;
    ART.refs = 0;
}

/* ---- one window ---- */
enum { DRAG_NONE, DRAG_KNOB, DRAG_MASTER, DRAG_BUTTON, DRAG_KEY };

struct Panel {
    Plugin *p;
    uint32_t *img;
    float angle[EN_N];             /* where each pointer is drawn: 15 degrees a click, as in the emulator */
    uint32_t master;
    uint32_t btnMask, keyMask;
    uint32_t btnAt[NBTN], keyAt[NKEY], btnLetGo, keyLetGo;   /* a press lasts 40 ms at least, so a frame sees it */
    uint32_t now;
    int drag, dragWhat;
    float dragY, acc;
    int32_t seq;
    int dirty;
};

#define MIN_HOLD 40u

static int inside(Rect r, float x, float y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

Panel *panel_new(Plugin *p)
{
    Panel *pn = (Panel *)calloc(1, sizeof *pn);
    if (!pn)
        return NULL;
    if (!art_load()) {
        art_drop();
        free(pn);
        return NULL;
    }
    pn->p = p;
    pn->img = (uint32_t *)malloc((size_t)IW * IH * 4);
    pn->master = p->master;
    pn->seq = -1;
    pn->dirty = 1;
    if (!pn->img) {
        panel_free(pn);
        return NULL;
    }
    return pn;
}

void panel_free(Panel *pn)
{
    if (!pn)
        return;
    if (pn->btnMask)
        ui_send(pn->p, UI_BUTTONS, 0, 0);
    if (pn->keyMask)
        ui_send(pn->p, UI_KEYS, 0, 0);
    free(pn->img);
    free(pn);
    art_drop();
}

uint32_t *panel_pixels(Panel *pn) { return pn->img; }

static void set_btn(Panel *pn, int i, int on)
{
    uint32_t bit = 1u << i;
    if (!on && (pn->btnMask & bit) && pn->now - pn->btnAt[i] < MIN_HOLD) {
        pn->btnLetGo |= bit;               /* (let go when the 40 ms are up) */
        return;
    }
    pn->btnLetGo &= ~bit;
    if (!!(pn->btnMask & bit) == on)
        return;
    if (on)
        pn->btnAt[i] = pn->now;
    pn->btnMask = on ? pn->btnMask | bit : pn->btnMask & ~bit;
    ui_send(pn->p, UI_BUTTONS, 0, (int32_t)pn->btnMask);
    pn->dirty = 1;
}

static void set_key(Panel *pn, int i, int on)
{
    uint32_t bit = 1u << i;
    if (!on && (pn->keyMask & bit) && pn->now - pn->keyAt[i] < MIN_HOLD) {
        pn->keyLetGo |= bit;
        return;
    }
    pn->keyLetGo &= ~bit;
    if (!!(pn->keyMask & bit) == on)
        return;
    if (on)
        pn->keyAt[i] = pn->now;
    pn->keyMask = on ? pn->keyMask | bit : pn->keyMask & ~bit;
    ui_send(pn->p, UI_KEYS, 0, (int32_t)pn->keyMask);
    pn->dirty = 1;
}

int panel_tick(Panel *pn, uint32_t ms)
{
    int32_t seq;
    int i;
    pn->now += ms;
    for (i = 0; i < NBTN; i++)
        if ((pn->btnLetGo >> i) & 1u)
            set_btn(pn, i, 0);
    for (i = 0; i < NKEY; i++)
        if ((pn->keyLetGo >> i) & 1u)
            set_key(pn, i, 0);
    ui_frame(pn->p, &seq);
    if (seq != pn->seq) {
        pn->seq = seq;
        pn->dirty = 1;
    }
    if (pn->drag != DRAG_MASTER && pn->master != pn->p->master) {   /* (the host moved MASTER) */
        pn->master = pn->p->master;
        pn->dirty = 1;
    }
    return pn->dirty;
}

/* ---- drawing ---- */
static void blit(Panel *pn, const Sprite *s, int st)
{
    int y;
    const uint32_t *src = s->px[st] ? s->px[st] : s->px[ST_BASE];
    if (!src)
        return;
    for (y = 0; y < s->r.h; y++)
        memcpy(pn->img + (size_t)(s->r.y + y) * IW + s->r.x, src + (size_t)y * s->r.w, (size_t)s->r.w * 4);
}

static uint32_t mix(uint32_t a, uint32_t b, float t)   /* a toward b */
{
    uint32_t r = (uint32_t)(((a >> 16) & 255) + (((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t));
    uint32_t g = (uint32_t)(((a >> 8) & 255) + (((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t));
    uint32_t bl = (uint32_t)((a & 255) + (((int)(b & 255) - (int)(a & 255)) * t));
    return r << 16 | g << 8 | bl;
}

/* a knob's pointer: a 3 x len point bar from `inner` to `outer` points out from the centre, turned by deg */
static void pointer(Panel *pn, Rect k, float deg, float inner, float outer, uint32_t col, int glow)
{
    float cx = (k.x + k.w / 2.0f) * PANEL_PX, cy = (k.y + k.h / 2.0f) * PANEL_PX;
    float a = deg * 3.14159265f / 180.0f, sx = sinf(a), cy_ = -cosf(a);
    float half = 1.5f * PANEL_PX, r0 = inner * PANEL_PX, r1 = outer * PANEL_PX;
    int x0 = (int)(cx - r1 - 8), x1 = (int)(cx + r1 + 8), y0 = (int)(cy - r1 - 8), y1 = (int)(cy + r1 + 8), x, y;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float along = dx * sx + dy * cy_, across = fabsf(dx * cy_ - dy * sx);
            float d, cover;
            /* the distance from the bar (a capsule from r0 to r1), less its half width */
            float t = along < r0 ? r0 : along > r1 ? r1 : along;
            float ex = along - t;
            d = sqrtf(ex * ex + across * across) - half;
            cover = d <= -0.5f ? 1.0f : d >= 0.5f ? 0.0f : 0.5f - d;
            if (glow && cover < 1.0f) {        /* MASTER's pointer glows, as in the emulator */
                float g = d < 0 ? 0 : d;
                float gl = 0.55f * expf(-g / (3.0f * PANEL_PX));
                if (gl > cover)
                    cover = gl * 0.8f + cover * 0.2f;
            }
            if (cover > 0 && x >= 0 && y >= 0 && x < IW && y < IH)
                pn->img[(size_t)y * IW + x] = mix(pn->img[(size_t)y * IW + x], col, cover);
        }
}

static void screen(Panel *pn, const Frame *f)
{
    int y, x;
    uint32_t *row;
    for (y = 0; y < (int)S101_FB_H; y++)
        for (x = 0; x < (int)S101_FB_W; x++) {
            uint16_t w = f->fb[y * S101_FB_W + x], v = (uint16_t)((w & 0xFF) << 8 | w >> 8);   /* (the panel's byte order) */
            uint8_t r = (uint8_t)(((v >> 11) & 31) * 255 / 31), g = (uint8_t)(((v >> 5) & 63) * 255 / 63), b = (uint8_t)((v & 31) * 255 / 31);
            uint32_t c = pack(r, g, b);
            row = pn->img + (size_t)(SCREEN.y * PANEL_PX + y * 2) * IW + SCREEN.x * PANEL_PX + x * 2;
            row[0] = row[1] = c;
            row[IW] = row[IW + 1] = c;
        }
}

void panel_draw(Panel *pn)
{
    int32_t seq;
    const Frame *f = ui_frame(pn->p, &seq);
    int i;
    memcpy(pn->img, ART.base, (size_t)IW * IH * 4);
    for (i = 0; i < NBTN; i++) {
        int down = (pn->btnMask >> i) & 1u, lit = (f->lit >> i) & 1u, dim = (f->dim >> i) & 1u;
        int st = down ? (lit ? ST_DOWNLIT : dim ? ST_DOWNDIM : ST_DOWN) : lit ? ST_LIT : dim ? ST_DIM : ST_BASE;
        if (st != ST_BASE)
            blit(pn, &ART.btn[i], st);
    }
    for (i = 0; i < NKEY; i++) {
        int down = (pn->keyMask >> i) & 1u, lit = (f->litk >> i) & 1u, dim = (f->dimk >> i) & 1u;
        int st = down ? (lit ? ST_DOWNLIT : dim ? ST_DOWNDIM : ST_DOWN) : lit ? ST_LIT : dim ? ST_DIM : ST_BASE;
        if (st != ST_BASE)
            blit(pn, &ART.key[i], st);
    }
    screen(pn, f);
    for (i = 0; i < EN_N; i++) {
        int small = KNOB[i].w == 50;
        /* (the emulator's bar: 14 points from 5 in on a 60-point knob, 11 from 4 in on a 50; its ends rounded) */
        pointer(pn, KNOB[i], pn->angle[i], small ? 11.5f : 12.5f, small ? 19.5f : 23.5f, pack(0xE9, 0xE9, 0xE9), 0);
    }
    pointer(pn, MASTER, -135.0f + 270.0f * pn->master / 4096.0f, 12.5f, 23.5f, pack(0xFF, 0x5A, 0x3C), 1);
    pn->dirty = 0;
}

/* ---- the mouse ---- */
static void turn(Panel *pn, int enc, int d)
{
    pn->angle[enc] += 15.0f * d;
    ui_send(pn->p, UI_ENC, (uint32_t)enc, d);
    pn->dirty = 1;
}

static void set_master(Panel *pn, float v)
{
    int32_t m = (int32_t)(v + 0.5f);
    m = m < 0 ? 0 : m > 4096 ? 4096 : m;
    pn->master = (uint32_t)m;
    ui_send(pn->p, UI_MASTER, 0, m);
    pn->dirty = 1;
}

static int key_at(float x, float y)
{
    int i;
    for (i = 0; i < NKEY; i++)
        if (inside(KEY[i], x, y))
            return i;
    return -1;
}

void panel_mouse_down(Panel *pn, float x, float y)
{
    int i;
    pn->drag = DRAG_NONE;
    if (inside(MASTER, x, y)) {
        pn->drag = DRAG_MASTER;
        pn->dragY = y;
        return;
    }
    for (i = 0; i < EN_N; i++)
        if (inside(KNOB[i], x, y)) {
            pn->drag = DRAG_KNOB;
            pn->dragWhat = i;
            pn->dragY = y;
            pn->acc = 0;
            return;
        }
    for (i = 0; i < NBTN; i++)
        if (inside(BTN[i], x, y)) {
            pn->drag = DRAG_BUTTON;
            pn->dragWhat = i;
            set_btn(pn, i, 1);
            return;
        }
    i = key_at(x, y);
    if (i >= 0) {
        pn->drag = DRAG_KEY;
        pn->dragWhat = i;
        set_key(pn, i, 1);
    }
}

void panel_mouse_move(Panel *pn, float x, float y)
{
    if (pn->drag == DRAG_MASTER) {
        set_master(pn, pn->master + (pn->dragY - y) * 24.0f);
        pn->dragY = y;
    } else if (pn->drag == DRAG_KNOB) {
        pn->acc += pn->dragY - y;
        pn->dragY = y;
        while (fabsf(pn->acc) >= 8.0f) {          /* a click every 8 points, as in the emulator */
            int d = pn->acc > 0 ? 1 : -1;
            pn->acc -= 8.0f * d;
            turn(pn, pn->dragWhat, d);
        }
    } else if (pn->drag == DRAG_KEY) {                /* sliding along the keys plays each */
        int k = key_at(x, y);
        if (k >= 0 && k != pn->dragWhat) {
            set_key(pn, pn->dragWhat, 0);
            set_key(pn, k, 1);
            pn->dragWhat = k;
        }
    }
}

void panel_mouse_up(Panel *pn)
{
    if (pn->drag == DRAG_BUTTON)
        set_btn(pn, pn->dragWhat, 0);
    else if (pn->drag == DRAG_KEY)
        set_key(pn, pn->dragWhat, 0);
    pn->drag = DRAG_NONE;
}

void panel_wheel(Panel *pn, float x, float y, float dy)
{
    int i;
    if (dy == 0)
        return;
    if (inside(MASTER, x, y)) {
        set_master(pn, pn->master + (dy > 0 ? 128.0f : -128.0f));
        return;
    }
    for (i = 0; i < EN_N; i++)
        if (inside(KNOB[i], x, y))
            turn(pn, i, dy > 0 ? 1 : -1);
}
