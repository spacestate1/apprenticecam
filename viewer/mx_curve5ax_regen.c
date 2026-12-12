/* mx_curve5ax_regen - Regenerate of a stored Multiaxis Curve op (opcode 29) for the decoded branch (user decision MC-4 (b), 2026-12-06:
 * regenerate with Mastercam 2017's code output; formats/mx_curve5ax.md 10). The cut points (mx_c5_points, mx_curve5ax_pts.c = the DLL's
 * FUN_180054440 on the same spline, 8.4) go through the pipeline port (mx_c5_pipe, mx_curve5ax_pipe.c = the DLL's FUN_180045ff0, 9), and
 * the g 11 records (bnci_wr_5ax layout, mx_rotary4.c mx_r4_encode / mx_r4_kind = wr_five_axis's kind rule) replace the stored ones in the
 * op's NCI section, as a Probe op's regeneration does (core_ui cui_dirty.c probe_regen_index: mcam_op_set_nci, Op.nci_regen).
 * Every setting outside the decoded branch is refused with its reason and the stored NCI stays. */
#include "mx_curve5ax_regen.h"
#include "mx_rotary4.h"
#include "mcam_load.h"
#include "mcspline_chain.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the op's role-0 chain as make_spline_from_chain's links (kind 7 references in index order, rev = the reference's rev; arcs with the
   centre in view coordinates, as core_ui/cui_spline.c sp_curv_run) - the same as tools/tests/mx_curve5ax_test.c op_chain; nchains =
   the op's chain count (kind 6 records) */
static int op_chain(const McamFile *F, int id, McscEnt *E, int cap, int *closed, int *nchains) {
    int role0 = -1, m = 0; *nchains = 0; *closed = 0;
    for (int k = 0; k < F->ntp; k++) if (F->tp[k].op_id == id && F->tp[k].kind == 6) { (*nchains)++; if (role0 < 0 && F->tp[k].role == 0) role0 = F->tp[k].chain; }
    int maxi = -1;
    for (int k = 0; k < F->ntp; k++) if (F->tp[k].op_id == id && F->tp[k].kind == 7 && F->tp[k].chain == role0 && F->tp[k].index > maxi) maxi = F->tp[k].index;
    for (int idx = 0; idx <= maxi && m < cap; idx++)
        for (int k = 0; k < F->ntp; k++) {
            const TpRef *t = &F->tp[k];
            if (t->op_id != id || t->kind != 7 || t->chain != role0 || t->index != idx) continue;
            for (int q = 0; q < F->nents; q++) if (F->ents[q].idn == t->ent && F->ents[q].type) {
                const Ent *en = &F->ents[q]; McscEnt *e = &E[m]; memset(e, 0, sizeof *e);
                e->cls = en->type == E_LINE ? 2 : en->type == E_ARC ? 4 : en->type == E_SPLINE ? (int)en->cls : 0;
                e->a[0] = en->a.x; e->a[1] = en->a.y; e->a[2] = en->a.z; e->b[0] = en->b.x; e->b[1] = en->b.y; e->b[2] = en->b.z;
                if (en->type == E_ARC) { e->r = en->r; e->a0 = en->a0; e->sw = en->sw; double w[3] = { en->c.x, en->c.y, en->c.z };
                    if (en->vw) { e->vm = en->vm; for (int r = 0; r < 3; r++) e->c[r] = en->vm[3 * r] * w[0] + en->vm[3 * r + 1] * w[1] + en->vm[3 * r + 2] * w[2]; } else memcpy(e->c, w, 24); }
                if (en->type == E_SPLINE && en->crv >= 0) { e->rec = F->crvs[en->crv].rec; e->n = F->crvs[en->crv].n; }
                e->reverse = t->rev == 1; m++; break;
            }
            break;
        }
    if (m) {
        const double *s = E[0].reverse ? E[0].b : E[0].a, *f = E[m - 1].reverse ? E[m - 1].a : E[m - 1].b;
        *closed = fabs(s[0] - f[0]) <= MX_C5_TOL && fabs(s[1] - f[1]) <= MX_C5_TOL && fabs(s[2] - f[2]) <= MX_C5_TOL;
    }
    return m;
}

static int16_t g16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }
static int32_t g32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static void p32(uint8_t *p, int32_t v) { memcpy(p, &v, 4); }

int mx_c5_regen_section(const McamFile *F, int index, uint8_t **secp, size_t *secn, MxC5Recs *recs, char *err, int errn) {
    *secp = NULL; *secn = 0; if (recs) { recs->r = NULL; recs->n = 0; }
    if (index < 0 || index >= F->nops) { snprintf(err, (size_t)errn, "no such operation"); return 0; }
    const Op *o = &F->ops[index];
    if (o->opcode != MX_C5_OPCODE || !o->raw) { snprintf(err, (size_t)errn, "not a stored Multiaxis Curve operation"); return 0; }
    MxC5Params P;
    if (!mx_c5_params(o->raw, o->raw_n, &P, err, errn)) return 0;
    /* the checked tool-axis kind: To point (the TO POINT ops: points 8.4 and pipeline 9 checked against the DLL); Plane / From point run
       through the gouge passes (op +0x136c) on every corpus op and were never checked end to end */
    if (P.axis_ctl != MX_C5_AX_TO_PT) { snprintf(err, (size_t)errn, "Multiaxis Curve: tool axis control %d (op +0x1300): only To point is checked end to end (formats/mx_curve5ax.md 10)", P.axis_ctl); return 0; }
    if (o->stale) { snprintf(err, (size_t)errn, "Multiaxis Curve: its tool was changed here (the op record's tool block, which the engine reads, is not updated here)"); return 0; }
    if (F->major == 0x14) { snprintf(err, (size_t)errn, "Multiaxis Curve: a 2018 part's g 11 section is not written here"); return 0; }
    if (mcam_is_metric(F)) { snprintf(err, (size_t)errn, "Multiaxis Curve: a metric part (tol_exref in mm) is not checked"); return 0; }
    for (int k = 0; k < F->ntp; k++) if (F->tp[k].op_id == o->id && F->tp[k].kind == 4) {
        snprintf(err, (size_t)errn, "Multiaxis Curve: the op has surfaces / solids (projection, gouge passes: NOT PORTED)"); return 0; }
    McscEnt *E = calloc(4096, sizeof *E); int closed = 0, nch = 0;
    int m = E ? op_chain(F, o->id, E, 4096, &closed, &nch) : 0;
    if (nch != 1 || !m) { free(E); snprintf(err, (size_t)errn, "Multiaxis Curve: %d chains (only one chain is ported)", nch); return 0; }
    /* the to point: FUN_180042e60 - the op's kind 8 reference with slot (+0xe4) 1, a point entity */
    double pt[3] = { 0, 0, 0 }; int have = 0;
    for (int k = 0; k < F->ntp && !have; k++) {
        const TpRef *t = &F->tp[k];
        if (t->op_id != o->id || t->kind != 8 || t->ref_idx != 1) continue;
        for (int e = 0; e < F->nents; e++) if (F->ents[e].idn == t->ent && F->ents[e].type && F->ents[e].cls == 1) { pt[0] = F->ents[e].a.x; pt[1] = F->ents[e].a.y; pt[2] = F->ents[e].a.z; have = 1; break; }
    }
    if (!have) { free(E); snprintf(err, (size_t)errn, "Multiaxis Curve: no point entity for the To point (other entities: NOT DECODED)"); return 0; }
    MxC5Pts pts; MxC5Recs R;
    int ok = mx_c5_points(&P, E, m, closed, pt, MX_C5_TOL, &pts, err, errn);
    free(E);
    if (!ok) return 0;
    ok = mx_c5_pipe(o->raw, o->raw_n, &pts, MX_C5_TOL, &R, err, errn);
    mx_c5_pts_free(&pts);
    if (!ok) return 0;
    /* the stored section: the g 11 records replaced in place, in order. The other records (-2 start, 1011.. 1029 / 20001 header, -3 end)
       stay as stored; each new record = bnci_wr_5ax's (memset 0, +0 = 11, +4 = op id, fields; kind = wr_five_axis's rule mx_r4_kind),
       +0x10 / +0x14 = bnci_write_to_disk's file position / byte count, positions continuing the stored first g 11 record's. A different
       g 11 count (the -2 record's fields for it) or records between the g 11 ones: NOT DECODED, refused. */
    uint8_t *s; size_t n;
    if (!mcam_op_nci_section(F, index, &s, &n)) { mx_c5_recs_free(&R); snprintf(err, (size_t)errn, "Multiaxis Curve: the op has no NCI section in the part"); return 0; }
    size_t first = 0; int ng = 0, after = 0, between = 0, badsz = 0;
    for (size_t off = 0; off + 2 <= n;) {
        unsigned sz = s[off] | s[off + 1] << 8; if (sz < 2 || off + 2 + sz > n) break;
        if (g16(s + off + 2) == 11) { if (!ng) first = off; if (after) between = 1; ng++; if (sz != MX_R4_NCI_N) badsz = 1; }
        else if (ng) after = 1;
        off += 2 + sz;
    }
    if (badsz || between || ng != R.n) {
        snprintf(err, (size_t)errn, "Multiaxis Curve: %s (the section's other records for it: NOT DECODED) - %d records, stored %d g 11",
                 badsz ? "a g 11 record of another size" : between ? "records between the g 11 records" : "a g 11 count different from the stored one",
                 R.n, ng);
        free(s); mx_c5_recs_free(&R); return 0;
    }
    int32_t pos = g32(s + first + 2 + 0x10);
    for (int k = 0; k < R.n; k++) {
        uint8_t *q = s + first + (size_t)k * (2 + MX_R4_NCI_N) + 2;
        MxR4Move mv; memset(&mv, 0, sizeof mv);
        memcpy(mv.tip, R.r[k].tip, 24); memcpy(mv.axp, R.r[k].axp, 24); memcpy(mv.u, R.r[k].u, 24);
        mv.feed = R.r[k].feed; mv.code = R.r[k].code; mv.kind = mx_r4_kind(R.r[k].code, (int16_t)R.r[k].kind);
        mx_r4_encode(&mv, o->id, q);
        p32(q + 0x10, pos + k * (2 + MX_R4_NCI_N)); p32(q + 0x14, 2 + MX_R4_NCI_N);
    }
    *secp = s; *secn = n;
    if (recs) *recs = R; else mx_c5_recs_free(&R);
    return 1;
}

int mx_c5_regen_index(McamFile *F, int index, char *err, int errn) {
    uint8_t *s; size_t n;
    if (!mx_c5_regen_section(F, index, &s, &n, NULL, err, errn)) return 0;
    mcam_op_set_nci(F, index, s, n);
    F->ops[index].regen = 0; F->ops[index].stale = 0; F->ops[index].nci_regen = 1;
    return 1;
}
