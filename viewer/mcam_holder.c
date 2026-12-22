/* an operation's holder record, read-only (mcam_holder.h; formats/mw_engine.md 10.aj) */
#include <string.h>
#include "mcam_holder.h"

int mcam_op_holder(const McamFile *f, int op_index, double *sec, int max, int32_t *idn)
{
    *idn = 0;
    if (!f || op_index < 0 || op_index >= f->nops) return 0;
    const Op *o = &f->ops[op_index];
    if (!o->raw || o->raw_n < 0x1218) return 0;
    int64_t id; memcpy(&id, o->raw + 0x1210, 8);   /* op +0x11a8 (ent +0x1210) */
    if (id <= 0 || id > 0x7fffffff) return 0;
    for (int i = 0; i < f->nhold; i++) {
        const struct McHold *h = &f->hold[i];
        if (h->idn != (int32_t)id) continue;
        *idn = h->idn;
        if (h->n < 0x30) return -1;
        int16_t n3, n; memcpy(&n3, h->body, 2); memcpy(&n, h->body + 2, 2);
        if (n < 0 || n3 != 3 * n || n > max || 0x30 + (uint32_t)n * 24 > h->n) return -1;
        memcpy(sec, h->body + 0x30, (size_t)n * 24);
        return n;
    }
    return 0;
}
