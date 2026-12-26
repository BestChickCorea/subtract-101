/* SPDX-License-Identifier: MPL-2.0 */
/* Subtract 101 as a plugin (VST3, AU): what the audio side (plugin.c) and the window (panel.c, gui_*.c) share. */
#ifndef S101_PLUGIN_H
#define S101_PLUGIN_H
#include <stdint.h>
#include <stdbool.h>
#include "cplug.h"
#include "core.h"

typedef struct {
    uint32_t id;                   /* the host's id: a hash of key */
    uint16_t idx;                  /* the firmware's control number (app/remote.h) */
    const char *key, *label;       /* app/remote.h's key; the FM-1's name for it */
    int16_t lo, hi, def;           /* its range; F01's value */
    uint32_t words;                /* its values in the FM-1's words: S101_WORDS[words + v - lo] */
    uint8_t list;                  /* its values are names (a few choices) */
} S101Param;
#include "params.h"

#define S101_MASTER_ID 0x6d737472u /* 'mstr': the MASTER knob, the plugin's own (not the firmware's) */
#define S101_NHOST (S101_NPARAMS + 1)

/* the window's hands on the panel, to the audio thread */
enum { UI_BUTTONS, UI_KEYS, UI_ENC, UI_MASTER };
typedef struct {
    uint32_t type, a;
    int32_t b;
} UiEvent;
#define UI_QN 256

/* what the window draws, from the audio thread */
typedef struct {
    uint16_t fb[S101_FB_W * S101_FB_H];
    uint32_t lit, dim, litk, dimk;
    uint32_t dead;
} Frame;

/* the FM-1 runs at 44.1 kHz; the host may not: a windowed-sinc interpolator between */
#define RS_TAPS 16
#define RS_PHASES 256
#define RS_RING 2048
typedef struct {
    double step, pos;              /* input samples per output sample; where the next output falls */
    uint32_t have;                 /* input samples written to the ring, all told */
    int bypass;
    float h[RS_PHASES + 1][RS_TAPS];
    float l[RS_RING], r[RS_RING];
} Resampler;

typedef struct Plugin {
    CplugHostContext *host;
    S101Core *core;                            /* the audio thread's */
    S101Core *volatile incoming;               /* a loaded project's FM-1, waiting for the audio thread */
    S101Core *volatile retired;                /* the one it replaced, for the main thread to free */
    cplug_atomic_i32 swapLock;
    double sr;
    uint32_t maxBlock;
    Resampler rs;

    volatile int32_t val[S101_NPARAMS];        /* each control as the firmware has it (what the host reads) */
    int32_t want[S101_NPARAMS];                /* the host's change, waiting to be sent */
    volatile uint8_t dirty[S101_NPARAMS];
    volatile uint32_t master;                  /* 0..4096 */
    volatile uint32_t masterSent;

    /* the computer's messages (app/remote.h), one under way at a time */
    uint8_t waitCmd;
    uint32_t waitAt;
    uint8_t setIdx[S101_NPARAMS];
    uint32_t nSet;
    uint32_t nextDump;
    uint8_t sx[4096];
    uint32_t sxn;
    int32_t restore[S101_NPARAMS];             /* a loaded project's values, sent once its FM-1 has started */
    int restoreWanted;

    /* the window */
    cplug_atomic_i32 qHead, qTail;
    UiEvent q[UI_QN];
    Frame frames[2];
    cplug_atomic_i32 front, frameSeq;
    uint32_t lastBlits, lastLights;
    void *gui;
} Plugin;

int s101_param_index(uint32_t id);             /* -1: none */
void ui_send(Plugin *p, uint32_t type, uint32_t a, int32_t b);   /* (the window's thread) */
const Frame *ui_frame(Plugin *p, int32_t *seq);
#endif
