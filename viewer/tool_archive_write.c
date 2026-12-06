/*
 * tool_archive_write.c - edits of the part's tool list that rewrite the TlMgr archive (ASSOC 33) and TL_ID records (ASSOC 3).
 * Spec: ../formats/part_tools.md 12. Mastercam (mccore.dll, Ghidra ~/mastercam-re/ghidra_core; decomp/mccore_tooladd.c,
 * decomp/mccore_tooledit.c and the functions dumped for part_tools.md 12):
 *   Groups > Delete -> TpGrpList::DeleteGroupNode (formats/machine_group.md 8.1 step 5) -> the internal tool system's vfunc +0x248
 *   (FUN_180a991f0 = TpPartToolList::DeleteByMachineGroup 0x1808f05e0) -> PartToolMgr vfunc +0x58 FUN_180ab2880: a transaction
 *   (FUN_180ab2b90) around the lambda FUN_180aacb90 (part_tools.c part_tools_delete_mgroup), whose FUN_180ab1c90(slot, 1) per
 *   deleted assembly is ta_tl_delete below.
 */
#include "platform.h"
#include "tool_archive_write.h"
#include "part_tools.h"
#include "mcam_saveops.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }

typedef struct {
    McwFile *m; TaDel *d; const int32_t *groups, *gone; int ngroups, ngone, feedlock;
} TaCtx;

static int dropped(const TaDel *d, size_t off) { for (int i = 0; i < d->ndrop; i++) if (d->drop[i] == off) return 1; return 0; }
static int in_list(const int32_t *v, int n, int32_t x) { for (int i = 0; i < n; i++) if (v[i] == x) return 1; return 0; }

/* FUN_180ab1c90(slot, 1) (decomp/mccore_tooledit.c l.11668), the PartToolMgr's +0x18 byte 0 (its DB branch; the same byte gates
   LogMastercamEvent in FUN_180ab3530 - NOT DECODED where it is set):
   - FUN_180ab1fd0(slot, 1): get_ent_assoc over the database from db_start, ASSOC type 3 (TL_ID), the first whose ent +0x2cc == slot
     (the 0x2938 buffer's +0x2cc, local_269c); none -> 0 (the caller's loop stops; the transaction rolls back);
   - with 1 (the caller's "delete ops" argument) no FirstOpUsingMillTool check; list_op_by_tl(slot) (ops whose op +0x544 = ent +0x5ac
     == slot, formats/renumber_tools.md 4): each op DatabaseRetrieve'd, ent +0xfc = 1 (local_286c), +0x1200 / +0x1208 (8 bytes each)
     and +0x1210 (4 bytes) = 0, then EnableFeedRateLock false: memset(op_tool_info ent +0x348, 0, 0x288) (local_2620), true: ent +0x5ac
     = 0 (local_23bc); UpdateListAndDB;
   - delete_ent(the TL_ID) (DAT_181376edf = 1 around it); false -> 0. The Toolpaths manager refresh after it is display only. */
static int ta_tl_delete(void *vctx, int32_t slot) {
    TaCtx *c = vctx; McwFile *m = c->m; TaDel *d = c->d;
    int tl = -1;
    for (int i = 0; i < m->nseg && tl < 0; i++) {
        const McwSeg *s = &m->seg[i];
        if (s->kind == SEG_ENT && s->cls == 0x4000 && s->sub == 3 && s->len >= 4 + 0x2d0 && !dropped(d, s->off)
            && (int32_t)rd32(m->d + s->off + 4 + 0x2cc) == slot) tl = i;
    }
    if (tl < 0) return 0;
    uint32_t o8 = m->major == 0x14 ? 8 : 0;                 /* a 2018 OP_ID record: the fields from +0xf0 on 8 later (mcam_2018.md) */
    for (int i = 0; i < m->nseg; i++) {
        const McwSeg *s = &m->seg[i];
        if (s->kind != SEG_ENT || s->cls != 0x4000 || s->sub != 1 || s->len < 4 + 0x1214 + o8 || dropped(d, s->off)) continue;
        uint8_t *e = m->d + s->off + 4;
        if ((int32_t)rd32(e + 0x5ac + o8) != slot) continue;
        if (in_list(c->gone, c->ngone, (int32_t)rd32(e + 0x68))) continue;
        e[0xfc + o8] = 1;
        memset(e + 0x1200 + o8, 0, 0x14);
        if (!c->feedlock) memset(e + 0x348 + o8, 0, 0x288);
        else memset(e + 0x5ac + o8, 0, 4);
        d->nops++;
    }
    d->drop = xrealloc(d->drop, sizeof *d->drop * (size_t)(d->ndrop + 1)); d->drop[d->ndrop++] = m->seg[tl].off;
    return 1;
}

int tool_archive_delete_by_mgroup(McwFile *m, const int32_t *groups, int ngroups, const int32_t *gone_ops, int ngone, int feedlock,
                                  TaDel *d, char *msg, size_t msgn) {
    memset(d, 0, sizeof *d); d->seg = -1;
    if (msg && msgn) msg[0] = 0;
    for (int i = 0; i < m->nseg && d->seg < 0; i++) {
        const McwSeg *s = &m->seg[i];
        if (s->kind == SEG_ENT && s->cls == 0x4000 && s->sub == 33 && s->len >= 4 + 0x57 && m->d[s->off + 4 + 0x56]) d->seg = i;
    }
    if (d->seg < 0) return 1;                               /* no tool archive: nothing of a group to delete */
    const McwSeg *s = &m->seg[d->seg];
    const uint8_t *cur = m->d + s->off + 4; size_t curn = s->len - 4;
    TaCtx c = { m, d, groups, gone_ops, ngroups, ngone, feedlock };
    for (int g = 0; g < ngroups; g++) {
        /* a dry run first: nothing of the image changes when the archive does not parse */
        uint8_t *o = NULL; size_t on = 0;
        int r = part_tools_delete_mgroup(cur, curn, groups[g], NULL, NULL, &o, &on, NULL, NULL);
        free(o);
        if (r == -1) {
            if (msg) snprintf(msg, msgn, "the part's tool manager archive could not be read: the deleted machine group's tools are kept");
            if (d->rec) free(d->rec);
            free(d->drop); free(d->slots); memset(d, 0, sizeof *d); d->seg = -1;
            return 0;
        }
        if (r == 0) continue;
        int32_t *sl = NULL; int ns = 0;
        r = part_tools_delete_mgroup(cur, curn, groups[g], ta_tl_delete, &c, &o, &on, &sl, &ns);
        if (r == -2) {                                      /* rolled back: the archive as before, the TL_IDs deleted so far stay deleted */
            d->rolled_back++;
            if (msg) snprintf(msg, msgn, "machine group %d: a tool of the group has no TL_ID record - Mastercam's \"Failed to delete all "
                              "tools in a machine group.\" (the tool archive is kept)", groups[g]);
        } else if (r > 0) {
            d->slots = xrealloc(d->slots, sizeof *d->slots * (size_t)(d->nslots + ns));
            memcpy(d->slots + d->nslots, sl, sizeof *sl * (size_t)ns); d->nslots += ns;
            free(d->rec); d->rec = o; d->recn = on; cur = o; curn = on; o = NULL;
        }
        free(o); free(sl);
    }
    return 1;
}

void ta_del_free(TaDel *d) { free(d->rec); free(d->drop); free(d->slots); memset(d, 0, sizeof *d); d->seg = -1; }

int tool_archive_feedlock(const McamFile *f) {
    char v[32]; const char *t = mcam_config_value(mcam_is_metric(f), 17027, v, sizeof v);
    return (t && t[0]) ? (t[0] == 'y' || t[0] == 'Y' || atoi(t) != 0) : 1;
}

int tool_archive_forget(McamFile *f, const TaDel *d) {
    int k = 0, n = 0;
    for (int i = 0; i < f->ntools; i++) {
        if (f->tools[i].slot >= 0 && in_list(d->slots, d->nslots, f->tools[i].slot)) { free(f->tools[i].holder_rz); n++; continue; }
        if (k != i) f->tools[k] = f->tools[i];
        k++;
    }
    f->ntools = k;
    return n;
}

/* the new offset of byte POS of M after KEEP / INS (mcw_build's layout; mcam_saveops.c new_pos) */
static size_t ta_new_pos(const McwFile *m, const char *keep, const McwInsert *ins, int nins, size_t pos) {
    size_t p = pos;
    for (int k = 0; k < nins; k++) { size_t at = ins[k].before < m->nseg ? m->seg[ins[k].before].off : m->n; if (at <= pos) p += ins[k].len; }
    for (int i = 0; i < m->nseg; i++) if (!keep[i] && m->seg[i].off < pos) p -= m->seg[i].len;
    return p;
}

int tool_archive_apply(McwFile *m, const TaDel *d, char *msg, size_t msgn) {
    if (!d->rec && !d->ndrop) return 1;
    char *keep = xmalloc((size_t)m->nseg + 1); memset(keep, 1, (size_t)m->nseg + 1);
    for (int i = 0; i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT && dropped(d, m->seg[i].off)) keep[i] = 0;
    McwInsert ins[1]; int nins = 0; uint8_t *rb = NULL;
    if (d->rec && d->seg >= 0) {
        rb = xmalloc(4 + d->recn);
        rb[0] = (uint8_t)d->recn; rb[1] = (uint8_t)(d->recn >> 8); rb[2] = (uint8_t)(d->recn >> 16); rb[3] = (uint8_t)(d->recn >> 24);
        memcpy(rb + 4, d->rec, d->recn);
        keep[d->seg] = 0; ins[0].before = d->seg; ins[0].bytes = rb; ins[0].len = 4 + d->recn; nins = 1;
    }
    size_t n; uint8_t *out = mcw_build(m, keep, ins, nins, &n);
    /* the header's setup / NCI positions (2017 u32 +0x74 / +0x78; 2018 +0x78 / +0x80, low halves), as mcam_saveops.c mga_apply */
    for (int i = 0; i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x200 && m->seg[i].sub == 0x0d && m->seg[i].len >= 4 + 0x80) {
        uint8_t *H = out + ta_new_pos(m, keep, ins, nins, m->seg[i].off) + 4;
        int y18 = m->major == 0x14;
        uint8_t *Hs = H + (y18 ? 0x78 : 0x74), *Hn = H + (y18 ? 0x80 : 0x78);
        uint32_t sp = rd32(Hs), np = rd32(Hn);
        if (sp && sp != 0xffffffffu) { uint32_t v = (uint32_t)ta_new_pos(m, keep, ins, nins, sp); memcpy(Hs, &v, 4); }
        if (np && np != 0xffffffffu) { uint32_t v = (uint32_t)ta_new_pos(m, keep, ins, nins, np); memcpy(Hn, &v, 4); }
        break;
    }
    free(keep); free(rb);
    char path[1024]; snprintf(path, sizeof path, "%s", m->path);
    mcw_close(m);
    char err[200];
    if (!mcw_open_mem(m, out, n, err, sizeof err)) { if (msg) snprintf(msg, msgn, "%s", err); return 0; }
    snprintf(m->path, sizeof m->path, "%s", path);
    return 1;
}
