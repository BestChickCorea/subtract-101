/* Instruction count per 128-frame block for the heaviest case, under valgrind:
 *   valgrind --tool=callgrind --callgrind-out-file=/dev/null build/engine/bench   (total Ir / blocks)
 * A rough guide to the FM-1's cost: its pi32v2 instructions differ, and memory waits dominate there. */
#include <stdio.h>
#include <stdlib.h>
#include "sub_engine.h"
static sub_fxmem_t mem;
static sub_engine_t e;
static float l[128], r[128];
int main(int argc, char **argv)
{
    Patch_t p;
    int i, blocks = 1000, voices = argc > 1 ? atoi(argv[1]) : 6, fx = argc > 2 ? atoi(argv[2]) : 1;
    sub_init(&e, &mem, 44117.647f);
    sub_patch_factory(4, &p);                 /* SYNC LEAD, made poly: sync, 24 dB, drive */
    p.voice_mono = 0;
    p.chorus_mode = fx ? CHORUS_II : CHORUS_OFF;
    p.reverb_mix = fx ? 100 : 0;
    p.delay_mix_fb = fx ? p.delay_mix_fb : 0;
    sub_patch_seal(&p);
    sub_post_patch(&e, &p);
    for (i = 0; i < voices; i++)
        sub_post_note(&e, 48 + 4 * i, 100);
    for (i = 0; i < blocks; i++)
        sub_render(&e, l, r, 128);
    printf("%d voices, fx %d: %d blocks\n", voices, fx, blocks);
    return 0;
}
