/* SPDX-License-Identifier: MPL-2.0 */
/* The Learning Hub as JSON (app/lessons.h), for the QA MCP server's qa_lessons: each chapter's steps, their type,
 * the page each opens, its event, its targets (parameter id = the control's number in app/remote.h, kind, value)
 * and a challenge's patch. Built and run by tools/make_lessons_json.sh; its output is tools/subtract-mcp/lessons.json. */
#include <stdio.h>
#include "sub_patch.h"
#include "../../app/lessons.h"

static void str(const char *s)
{
    putchar('"');
    for (; *s; s++)
        if (*s == '"' || *s == '\\')
            printf("\\%c", *s);
        else
            putchar(*s);
    putchar('"');
}

int main(void)
{
    unsigned c, s, i;
    printf("{\"chapters\":[");
    for (c = 0; c < NCHAPTERS; c++) {
        const lchap_t *ch = &CHAPTERS[c];
        printf("%s{\"title\":", c ? "," : "");
        str(ch->title);
        printf(",\"patch\":%u,\"steps\":[", ch->patch);
        for (s = 0; s < ch->ns; s++) {
            const lstep_t *st = &ch->s[s];
            printf("%s{\"type\":%u,\"focus\":%u,\"open\":%d,\"event\":%u,\"seq\":%s,\"ref\":%u,\"title\":", s ? "," : "",
                   st->type, st->focus, st->open ? st->open - 1 : -1, st->event, st->flags & LF_SEQ ? "true" : "false",
                   st->ref);
            str(st->title);
            printf(",\"allow\":[");
            for (i = 0; i < 64; i++)
                if (st->allow >> i & 1u)
                    printf("%s%u", (st->allow & ((1ull << i) - 1)) ? "," : "", i);
            printf("],\"targets\":[");
            for (i = 0; i < st->n; i++)
                printf("%s{\"p\":%u,\"kind\":%u,\"v\":%d,\"tol\":%u}", i ? "," : "", st->t[i].p, st->t[i].kind, st->t[i].v,
                       st->t[i].tol);
            printf("]}");
        }
        printf("]}");
    }
    printf("]}\n");
    return 0;
}
