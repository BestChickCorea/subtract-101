/* The Learning Hub's data (app/lessons.h) can be done: every target's parameter is one the step lets you change (the
 * A/R and D/S shortcuts count for the envelope parameters they set), every value is in its parameter's range, a
 * challenge names a factory patch, a DO step names an event, and every text fits. Run by tests/run_tests.sh. */
#include <stdio.h>
#include <string.h>
#include "sub_patch.h"
#include "../app/lessons.h"

int main(void)
{
    unsigned c, s, i, bad = 0, steps = 0;
    for (c = 0; c < NCHAPTERS; c++) {
        const lchap_t *ch = &CHAPTERS[c];
        if (ch->ns == 0 || ch->ns > 15 || ch->patch >= 16) { printf("chapter %u: steps or patch\n", c); bad++; }
        if (strlen(ch->title) > 22) { printf("chapter %u: title too long\n", c); bad++; }
        for (s = 0; s < ch->ns; s++) {
            const lstep_t *st = &ch->s[s];
            steps++;
            if (strlen(st->title) > 24) { printf("%u.%u: title too long\n", c, s + 1); bad++; }
            if (strlen(st->text) > 130) { printf("%u.%u: text too long (%zu)\n", c, s + 1, strlen(st->text)); bad++; }
            if (st->type == L_TARGET && st->n == 0) { printf("%u.%u: a target step with no target\n", c, s + 1); bad++; }
            if (st->type == L_DO && st->event == EV_NONE) { printf("%u.%u: a DO step with no event\n", c, s + 1); bad++; }
            if (st->type == L_CHALLENGE && (st->ref == 0 || st->ref >= 16)) { printf("%u.%u: challenge patch\n", c, s + 1); bad++; }
            for (i = 0; i < st->n; i++) {
                const lt_t *t = &st->t[i];
                const sub_param_t *d = sub_param(t->p);
                int ok = (st->allow >> t->p) & 1u;
                if ((st->allow & LA_AR) && (t->p == P_AMP_A || t->p == P_AMP_R))
                    ok = 1;
                if ((st->allow & LA_DS) && (t->p == P_AMP_D || t->p == P_AMP_S))
                    ok = 1;
                if (!ok) { printf("%u.%u: target %s is locked in its step\n", c, s + 1, d->name); bad++; }
                if (t->v < d->min || t->v > d->max) { printf("%u.%u: %s %d out of range\n", c, s + 1, d->name, t->v); bad++; }
            }
        }
    }
    printf("lessons: %u chapters, %u steps, %s\n", NCHAPTERS, steps, bad ? "PROBLEMS" : "all can be done");
    return bad != 0;
}
