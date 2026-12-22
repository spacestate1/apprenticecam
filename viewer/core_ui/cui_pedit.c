/* cui_pedit.c - editing an op of a PART solid's stored history (user decision 2026-11-29 "Yes, start"; formats/solid_history.md 10):
 * Edit Parameters / a double-click on a stored Extrude / Cut / Boss op row of the Solids manager.
 *
 * Mastercam (decoded, formats/solid_history.md 9 / 10): the Solids manager's Edit Parameters and its double-click both call
 * mc_op_modifyOpParams(solid, op index); for an SldExtrudeOp that is the Extrude command started on the op (SolidsExtrudeApp with the op,
 * app+0x20 = 1, slot 1 FUN_1800dec40 loads the op's P, chains and chain data - formats/extrude.md 1.7, the same path as an op made in the
 * session). There is no difference between a stored op and a new one: the op is the solid's McOperation, and after the edit the history is
 * replayed (FUN_18026b6b0: each op's regenerate, the replayed records matched to the stored ones by content, FUN_1802645c0 / FUN_18002abd0).
 * The save then writes the solid as every solid: SOLIDXMT + the XT of the current body (PK_PART_transmit) + the name + the McOpsFile
 * (sld_save_solids -> FUN_1800c6d20, mc_save_opsfile); the ops header +0x0c stays as it is (0: Mastercam trusts the XT on the next open).
 *
 * Here: the part solid's stored history is replayed on OpenCASCADE (viewer/sld_names.cpp, SS-5) with the edited op's P bytes patched; the
 * replay must give every op's names exactly as stored (n1 / n2 / n3 as multisets of content) - then the stored records stay valid as they
 * are (the record ids are save-time tokens: solid_history.md 3.2.1 "Ids", FUN_18026a240 resolves them by value), and only P and the XT
 * change. Refused (NOT PORTED, the edit stays open with the reason): an edit that changes the op's chains or a chain's direction (the stored
 * chain records / SLD_EXT_CHAIN_DATA would change), an edit after which the replayed names differ from the stored ones (Mastercam's
 * renaming of the records on such a regen, FUN_180265240, is not ported), a solid whose history does not replay here (formats/
 * surface_selection.md 7.9). "ours" marks glue.
 * (Since then: 10.2 - 10.6 lifted several of those refusals; SPE-3 item 4 (10.7) adds stored Revolve / Cut / Boss ops - pe_rv_patch.) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "scene.h"
#include "sld_ops.h"
#include "sld_names.h"
#include "occt_solid.h"
#include "occt_mesh.h"

ExFeat ex_pe_f; int ex_pe_si = -1, ex_pe_op = -1;
static int pe_inval;                                     /* SPE-3 (3): the last regen's toolpath ops whose picks lost their face */   /* the part solid's op being edited (ex_edit_idx == EX_PE_IDX) */
static uint8_t *pv_xt; static size_t pv_xt_n; static int pv_si = -1;   /* ours: the XT shown while previewing (the stored one kept here) */

/* the stored op K of solid S, read (sld_op_read); 0 + why */
static int pe_read_op(const Solid *S, int k, SldOp *op, char *why, size_t wn) {
    if (!S->hist_ok || !S->ops_raw || k < 0 || k >= S->nops) { snprintf(why, wn, "the history does not parse"); return 0; }
    const SolidOp *so = &S->ops[k]; char err[200] = "";
    if (!sld_op_read(so->type, S->ops_raw + so->off, so->size, S->ver, op, err, sizeof err)) { snprintf(why, wn, "op %d: %s", k + 1, err); return 0; }
    return 1;
}
/* the replay verdict per solid (ours: a cache - the replay takes a while and the menu asks on every right click); keyed by the ops block */
static struct { const uint8_t *raw; size_t n; int ok; char why[300]; } pe_cache[512];
/* ours (a guard): the strict replay compares names, which carry no sizes. A Boolean's tools are other solids of the part, so a history with one can have
   the stored names and another shape (a tool changed after the Boolean was made): its volume and box must be the stored body's too; a Sweep's names do not say which way its path runs. 1 = the same, or no such op */
static int pe_bool_geom(const Solid *S, const SldNames *N, char *why, size_t wn) {
    int has = 0; for (int k = 0; k < S->nops; k++) { int t = S->ops[k].type; has |= t == SLD_OP_BOOL_REMOVE || t == SLD_OP_BOOL_COMMON || t == SLD_OP_BOOL_ADD || (t >= SLD_OP_SWEEP_CUT && t <= SLD_OP_SWEEP); }
    if (!has || !S->xt || !S->xt_size) return 1;         /* (a tool solid: no body in the part) */
    char e[200] = ""; OcsBody *a = ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), e, sizeof e), *b = sld_names_body(N); double p[6], q[6]; int same = 0;
    if (a && b && ocs_bbox(a, p, p + 3) && ocs_bbox(b, q, q + 3)) {
        double d = 0, va = ocs_volume(a), vb = ocs_volume(b); for (int i = 0; i < 3; i++) d += p[i + 3] - p[i];
        same = fabs(va - vb) <= 1e-5 * fabs(va); for (int i = 0; i < 6; i++) if (fabs(p[i] - q[i]) > 1e-4 * d) same = 0; }
    if (a) ocs_unref(a);
    if (b) ocs_unref(b);
    if (!same) snprintf(why, wn, "its size differs; a tool body of its Boolean may have been changed afterwards");
    return same;
}
/* the solid that keeps solid SI as a tool (op->tool = the eptr in SI's ops header) and the index of that op (FUN_180269f20: every op of every history,
   slot 3 asked with the tool's eptr); -1 when there is none */
static int pe_tool_parent(int si, int *opk) {
    const Solid *S = &F.solids[si]; uint64_t me; if (!S->ops_raw || S->ops_n < 18) return -1;
    memcpy(&me, S->ops_raw + 10, 8); if (!me) return -1;
    for (int s = 0; s < F.nsolids; s++) { const Solid *T = &F.solids[s]; if (s == si || T->deleted) continue;
        for (int k = 0; k < T->nops; k++) { int t = T->ops[k].type, hit = 0; SldOp op; char w[200];
            if (t != SLD_OP_BOOL_REMOVE && t != SLD_OP_BOOL_COMMON && t != SLD_OP_BOOL_ADD && t != SLD_OP_PATTERN) continue;
            if (!pe_read_op(T, k, &op, w, sizeof w)) continue;
            for (int i = 0; i < op.ntool; i++) if (op.tool[i] == me) hit = 1;
            sld_op_free(&op); if (hit) { if (opk) *opk = k; return s; } } }
    return -1;
}
/* a solid by its eptr (the ops header's +0x0a), and back; -1 / 0 when there is none */
int pe_solid_of(uint64_t eptr) { for (int s = 0; eptr && s < F.nsolids; s++) { const Solid *q = &F.solids[s]; uint64_t e; if (q->deleted || !q->ops_raw || q->ops_n < 18) continue; memcpy(&e, q->ops_raw + 10, 8); if (e == eptr) return s; } return -1; }
uint64_t pe_eptr_of(int si) { const Solid *q = &F.solids[si]; uint64_t e = 0; if (q->ops_raw && q->ops_n >= 18) memcpy(&e, q->ops_raw + 10, 8); return e; }
/* can part solid Q be picked as a tool body of a Boolean of solid SI (the panel's Add Selection: sld_pick_one_ent mask 1, any body): shown, with a history of its
   own, and not a solid that itself uses SI (ours: that would be a circle) */
int pe_tool_cand(int si, int q) {
    const Solid *T = &F.solids[q]; if (q == si || T->deleted || T->tool || T->brep || T->xnew || !T->xt_size || !pe_eptr_of(q)) return 0;
    for (int s = si, d = 0; d < 8; d++) { s = pe_tool_parent(s, NULL); if (s < 0) break; if (s == q) return 0; }
    return 1;
}
int pe_parent(int si, int *opk) { return loaded && si >= 0 && si < F.nsolids && F.solids[si].tool ? pe_tool_parent(si, opk) : -1; }
/* the tool solids the Solids manager lists under op K of solid SI (mc_add_solid_to_dialog asks the op's slot 38 with 0): a Boolean's (FUN_180276e10) and a
   body Pattern's; the copies a Pattern of operations keeps are not listed (FUN_180283f40: P+0 != 0 -> none). The count */
int pe_op_tools(int si, int k, int *ts, int max) {
    const Solid *S = &F.solids[si]; int n = 0; if (!S->hist_ok || k < 0 || k >= S->nops) return 0;
    int t = S->ops[k].type; if (t != SLD_OP_BOOL_REMOVE && t != SLD_OP_BOOL_COMMON && t != SLD_OP_BOOL_ADD && t != SLD_OP_PATTERN) return 0;
    SldOp op; char w[200]; if (!pe_read_op(S, k, &op, w, sizeof w)) return 0;
    int32_t p0 = 0; if (t == SLD_OP_PATTERN) memcpy(&p0, op.PT, 4);
    for (int i = 0; !p0 && i < op.ntool && n < max; i++) for (int q = 0; q < F.nsolids; q++) { const Solid *T = &F.solids[q]; uint64_t e = 0;
        if (q == si || T->deleted || !T->tool || !T->ops_raw || T->ops_n < 18) continue;
        memcpy(&e, T->ops_raw + 10, 8); if (e && e == op.tool[i]) { ts[n++] = q; break; } }
    sld_op_free(&op); return n;
}
/* the name an op's panel opens with: FUN_180263c40 - the stored one (op +0x20); an empty one = the type's name (GetOpInfoFromOpType: opmanres 27601 + type),
   which it also stores in the op. Every slot 27 calls it. (Here it is stored by the OK, not by the opening: a cancelled edit changes nothing) */
static const char *pe_opname(const SldOp *op) { return op->name[0] || op->type < 0 || op->type >= 32 ? op->name : SLD_OPNAME[op->type]; }
static int pe_replays(int si, char *why, size_t wn) {
    const Solid *S = &F.solids[si];
    if (si < 512 && pe_cache[si].raw == S->ops_raw && pe_cache[si].n == S->ops_n && pe_cache[si].raw) { snprintf(why, wn, "%s", pe_cache[si].why); return pe_cache[si].ok; }
    char w[300] = ""; SldNames *N = sld_names_make_raw(&F, S, S->ops_raw, S->ops_n, -1, 1, w, sizeof w); int ok = N != NULL;
    if (ok && !pe_bool_geom(S, N, w, sizeof w)) ok = 0;
    sld_names_free(N);
    if (!ok && sld_slow_cancelled()) { snprintf(why, wn, "cancelled"); return 0; }   /* the progress window's Cancel: no verdict */
    if (si < 512) { pe_cache[si].raw = S->ops_raw; pe_cache[si].n = S->ops_n; pe_cache[si].ok = ok; snprintf(pe_cache[si].why, sizeof pe_cache[si].why, "%s", w); }
    snprintf(why, wn, "%s", w); return ok;
}
/* the stored op types whose panel opens here (formats/solid_history.md 10.3 - 10.12); the rest: no replay (Loft, Trim, Impression, ..) */
#define PE_TYPES "Extrude, Extrude Cut and Boss; Revolve, Revolve Cut and Boss; Sweep, Sweep Cut and Boss (along lines and arcs); Fillet (constant, variable, face to face); Chamfer; Shell; Thicken; Draft (to face, plane or edge); Block, Cylinder, Cone, Sphere and Torus; Boolean (type and name); circular Pattern (its numbers and name)"
static int pe_type_ok(int t) {
    return t == SLD_OP_EXTRUDE || t == SLD_OP_EXTRUDE_CUT || t == SLD_OP_EXTRUDE_BOSS || t == SLD_OP_FILLET || t == SLD_OP_CHAMFER || t == SLD_OP_FXF
        || t == SLD_OP_REVOLVE || t == SLD_OP_REVOLVE_CUT || t == SLD_OP_REVOLVE_BOSS   /* SPE-3 (4), 10.7 */
        || t == SLD_OP_SWEEP || t == SLD_OP_SWEEP_CUT || t == SLD_OP_SWEEP_BOSS         /* 10.15 */
        || t == SLD_OP_BOOL_REMOVE || t == SLD_OP_BOOL_COMMON || t == SLD_OP_BOOL_ADD   /* 10.13 */
        || t == SLD_OP_PATTERN                                                          /* 10.14 */
        || t == SLD_OP_SHELL || t == SLD_OP_DRAFT || t == SLD_OP_THICKEN || (t >= SLD_OP_PRIM_BLOCK && t <= SLD_OP_PRIM_TORUS);   /* 10.12 */
}
static const char *pe_type_name(int t) { return t >= 0 && t < 32 ? SLD_OPNAME[t] : "solid"; }
/* Pattern op Q of solid SI repeats op id FID (*IN = 1): the tool solid it keeps of that op (op +0x188: FUN_1800e5470 made it, one SldExtrudeOp whose
   records carry the op's id), -1 when there is none */
static int pe_pat_tool(int si, int q, int fid, int *in) {
    SldOp po; char w[200]; int r = -1; *in = 0;
    if (!pe_read_op(&F.solids[si], q, &po, w, sizeof w)) return -1;
    for (int i = 0; i < po.npf; i++) if (po.pf[i] == fid) *in = 1;
    for (int i = 0; *in && r < 0 && i < po.ntool; i++) for (int s = 0; s < F.nsolids && r < 0; s++) {
        const Solid *T = &F.solids[s]; uint64_t e = 0; if (T->deleted || !T->hist_ok || T->nops != 1 || !T->ops_raw || T->ops_n < 18) continue;
        memcpy(&e, T->ops_raw + 10, 8); if (!e || e != po.tool[i]) continue;
        SldOp to; if (!pe_read_op(T, 0, &to, w, sizeof w)) continue;
        if (to.cls == SLD_CLS_EXTRUDE && to.n1 > 0 && (int)to.e1[0].op == fid) r = s;
        sld_op_free(&to); }
    sld_op_free(&po); return r;
}
/* the solids above tool solid SI, the nearest first (FUN_18026c590: an edited tool marks the op that uses it dirty, and so on upwards; FUN_18026a640: up to the
   first solid that is not a tool, which sld_regen_solid rebuilds - a Boolean's regen, FUN_180277340, makes each tool again from its own history,
   mc_recreate_tool). The count, -1 + why */
#define PE_MAXUP 8
static int pe_chain_up(int si, int *par, char *why, size_t wn) {
    int n = 0, s = si;
    for (;;) { int k = -1, u = pe_tool_parent(s, &k); if (u < 0) return n;
        if (F.solids[u].ops[k].type == SLD_OP_PATTERN) { snprintf(why, wn, "This solid is the copy of an operation that a Pattern in another solid of the part keeps; change the operation itself."); return -1; }
        if (n >= PE_MAXUP) { snprintf(why, wn, "The tool bodies are nested too deep."); return -1; }
        par[n++] = u; s = u; }
}
/* can op K of part solid SI be edited here; why when not */
int pe_can_edit(int si, int k, char *why, size_t wn) {
    if (why && wn) why[0] = 0;
    char w[300] = "";
    if (!loaded || si < 0 || si >= F.nsolids || F.solids[si].deleted) { snprintf(why, wn, "There is no such solid."); return 0; }
    const Solid *S = &F.solids[si];
    if (!S->xt) { snprintf(why, wn, "This solid has no body of its own in the part (it is the tool body of a Boolean, or not saved yet): its operations cannot be changed here yet."); return 0; }
    if (k < 0 || k >= S->nops || !sm_pop_editable(si, k)) { snprintf(why, wn, "This operation has no parameters to change."); return 0; }
    int t = S->ops[k].type;
    if (!pe_type_ok(t)) {
        snprintf(why, wn, "A %s operation stored in the part cannot be changed here yet. These can: " PE_TYPES ".", pe_type_name(t)); return 0; }
    if (S->ver != 0x1a && S->ver != 0x1c) { snprintf(why, wn, "This solid was saved by an older Mastercam (solid version 0x%x), which is not written here: its operations cannot be changed.", S->ver); return 0; }
    /* a tool solid: the solid that uses it is rebuilt with it (pe_commit_raw). The copies a Pattern of operations keeps are not in Mastercam's tree (pe_op_tools) */
    int par[PE_MAXUP], npar = pe_chain_up(si, par, w, sizeof w); if (npar < 0) { snprintf(why, wn, "%s", w); return 0; }
    /* an op a Pattern repeats: the Pattern's tool solid for it follows the edit (pe_pat_sync); it must be there */
    for (int q = k + 1; q < S->nops; q++) if (S->ops[q].type == SLD_OP_PATTERN) { int in = 0, ts = pe_pat_tool(si, q, (int)S->ops[k].id, &in);
        if (in && ts < 0) { snprintf(why, wn, "A Pattern in this solid repeats this operation, and the copy of it the Pattern keeps is not in the part; it cannot be changed here."); return 0; } }
    /* the right click menu (no WHY): a replay of 20 s (the Booleans of TUTORIAL #1 TURNING) must not hold the menu back; the click itself asks again and says why */
    if (!wn && !(si < 512 && pe_cache[si].raw == S->ops_raw && pe_cache[si].n == S->ops_n)) return 1;
    if (!pe_replays(si, w, sizeof w)) { snprintf(why, wn, "This solid's operations cannot be changed here: rebuilding it from its history does not give the stored solid (%s).", w); return 0; }
    for (int i = 0; i < npar; i++) if (!pe_replays(par[i], w, sizeof w)) { snprintf(why, wn, "This solid is a tool body, and the solid that uses it would not follow a change: rebuilding that one from its history does not give the stored solid (%s).", w); return 0; }
    return 1;
}

/* SPE-3 (4), formats/solid_history.md 10.7: a stored SldRevolveOp's axis as the panel holds it. SLD_REVOLVE_PARAMS +0x10 = the axis line's eptr,
   +0x18 = the pick parameter on it; sld_revolve (0x1800e8fc0, ~/mastercam-re/work/occt/plan/sld_core.c l.1283) passes both to FUN_180111cb0,
   which starts the axis at the line's end nearest the pick (>= 0.5: the second end) and points it to the other (formats/solid_revolve.md
   "Checked", surface_selection.md 7.11; as cui_extrude.c ex_axis_from_line). 0 when the line is not in the part; else the line's index + 1 (the
   panel's raxl: the dialog keeps the line and the parameter, SolidsRevolveManagerDialog +0x16c0 / +0x16c8, FUN_1801392f0 / FUN_1801388b0) */
static int pe_rv_axis(const SldOp *op, double rax[6]) {
    uint64_t axe; double pk; memcpy(&axe, op->RP + 0x10, 8); memcpy(&pk, op->RP + 0x18, 8);
    for (int i = 0; i < F.nents; i++) if (F.ents[i].type == E_LINE && (uint64_t)F.ents[i].eptr == axe) {
        V3 s0 = pk >= 0.5 ? F.ents[i].b : F.ents[i].a, s1 = pk >= 0.5 ? F.ents[i].a : F.ents[i].b;
        rax[0] = s0.x; rax[1] = s0.y; rax[2] = s0.z; rax[3] = s1.x; rax[4] = s1.y; rax[5] = s1.z; return i + 1; }
    return 0;
}
/* the op as the Extrude command's feature (FUN_1800dec40's load: P, the chains, per chain its direction) */
static int pe_feat(int si, int k, ExFeat *f, char *why, size_t wn) {
    const Solid *S = &F.solids[si]; SldOp op;
    if (!pe_read_op(S, k, &op, why, wn)) return 0;
    memset(f, 0, sizeof *f);
    if (op.cls == SLD_CLS_REVOLVE) {
        /* SPE-3 (4): a SldRevolveOp is the Revolve command (the Extrude command with ex_p.rev, formats/solid_revolve.md) on the op, as a session
           revolve is loaded (ex_edit): the type (op 5 / 3 / 4 = Create / Cut / Boss, SLD_REVOLVE_PARAMS +0 = 0 / 1 / 2 - sld_ops.h, measured on the
           corpus), the axis (+0x10 / +0x18, pe_rv_axis: the line and its pick parameter as the dialog holds them), start / end angle (+0x20 /
           +0x28 radians -> the panel's degrees; SetParams FUN_1801394c0 x 57.29577951308233). SPE-5, decoded (SetParams / GetParams FUN_1801394c0 /
           FUN_1801388b0): +0x38 Thin Wall (byte, model 0xe8 / 0xf0), +0x3c its direction (int, 0x118 / 0x120), +0x40 / +0x48 Direction 1 / 2
           (ThinWallInwardDistance / OutwardDistance); +0x30 (the reverse byte FUN_180039730 reads) is no panel field - pe_rv_patch keeps all
           of them as stored (thin wall is not on this port's Revolve panel) */
        double rax[6]; int axl = pe_rv_axis(&op, rax);
        if (!axl) { sld_op_free(&op); snprintf(why, wn, "the revolve's axis is not a line of the part"); return 0; }
        f->p.type = op.type == SLD_OP_REVOLVE ? EX_CREATE : op.type == SLD_OP_REVOLVE_CUT ? EX_CUT : EX_BOSS;
        f->p.rev = 1; memcpy(f->p.rax, rax, sizeof rax);
        f->p.raxl = axl; memcpy(&f->p.raxt, op.RP + 0x18, 8);
        double a0, a1; memcpy(&a0, op.RP + 0x20, 8); memcpy(&a1, op.RP + 0x28, 8);
        f->p.ra0 = a0 * 57.29577951308232; f->p.ra1 = a1 * 57.29577951308232;
        f->p.target = f->p.type == EX_CREATE ? -1 : 0;
    } else if (op.cls == SLD_CLS_SWEEP) {                  /* 10.15: the Sweep command (the Extrude command with ex_p.sweep, formats/solid_sweep.md) on the op: the type and the path (Along Chain) */
        f->p.type = op.type == SLD_OP_SWEEP ? EX_CREATE : op.type == SLD_OP_SWEEP_CUT ? EX_CUT : EX_BOSS; f->p.sweep = 1; f->p.target = f->p.type == EX_CREATE ? -1 : 0;
        Chain *ch = &f->path; ch->n = op.npath; ch->ent = calloc(ch->n ? ch->n : 1, sizeof(int)); ch->rev = calloc(ch->n ? ch->n : 1, sizeof(int)); V3 at = { 0, 0, 0 }, st = { 0, 0, 0 };
        for (int q = 0; q < op.npath; q++) {               /* the first entity's direction is stored (+0xf4), the others follow from meeting the one before */
            int e = -1; for (int i = 0; i < F.nents; i++) if (F.ents[i].type && (uint64_t)F.ents[i].eptr == op.path[q]) { e = i; break; }
            if (e < 0) { cam_chain_free(ch); memset(ch, 0, sizeof *ch); snprintf(why, wn, "a path entity of the op is not in the part"); sld_op_free(&op); return 0; }
            const Ent *E = &F.ents[e]; V3 a = E->a;
            ch->ent[q] = e; ch->rev[q] = q == 0 ? op.path0 == 1 : fabs(a.x - at.x) + fabs(a.y - at.y) + fabs(a.z - at.z) > 1e-4;
            if (q == 0) st = ch->rev[q] ? E->b : E->a;
            at = ch->rev[q] ? E->a : E->b;
        }
        ch->closed = op.npath && fabs(st.x - at.x) < 1e-6 && fabs(st.y - at.y) < 1e-6 && fabs(st.z - at.z) < 1e-6;
    } else {
    SldExtP P; sld_extp_get(op.P, &P);
    f->p.type = P.type; f->p.method = P.method; f->p.dist = P.dist; f->p.trim = P.trim; f->p.reverse = P.reverse; f->p.both = P.both; f->p.split = P.split;
    f->p.draft = P.draft; f->p.draft_rev = P.draft_rev; f->p.draft_ang = P.draft_ang / 0.01745329251994329;   /* radians in P, degrees on the panel (FUN_1801308a0) */
    f->p.thin = P.thin; f->p.thin_dir = P.thin_dir; f->p.thick = P.thick; f->p.thick2 = P.thick2; f->p.draft_ends = P.draft_ends;
    f->p.target = P.type == EX_CREATE ? -1 : 0;           /* ours: a Cut / Boss's target is the solid itself (P+8 = its eptr); the panel's target button is greyed in edit mode */
    }
    f->single = 1; snprintf(f->name, sizeof f->name, "%s", pe_opname(&op));
    f->nch = op.nch; f->ch = calloc(op.nch ? op.nch : 1, sizeof(Chain)); f->cdir = calloc(op.nch ? op.nch : 1, sizeof(int));
    int ok = 1;
    for (int c = 0; c < op.nch && ok; c++) {
        Chain *ch = &f->ch[c]; ch->n = op.cnt[c]; ch->ent = calloc(ch->n ? ch->n : 1, sizeof(int)); ch->rev = calloc(ch->n ? ch->n : 1, sizeof(int));
        for (int q = 0; q < ch->n; q++) {
            int e = -1; for (int i = 0; i < F.nents; i++) if (F.ents[i].type && (uint64_t)F.ents[i].eptr == op.ent[c][q]) { e = i; break; }
            if (e < 0) { snprintf(why, wn, "a chain entity of the op is not in the part"); ok = 0; break; }
            ch->ent[q] = e; ch->rev[q] = op.rev[c][q] ? 1 : 0;
        }
        if (!ok) break;
        /* closed: the last entity's end meets the first's start (ours: Chain.closed for the panel) */
        const Ent *a = &F.ents[ch->ent[0]], *b = &F.ents[ch->ent[ch->n - 1]];
        V3 s = ch->rev[0] ? a->b : a->a, e = ch->rev[ch->n - 1] ? b->a : b->b;
        ch->closed = fabs(s.x - e.x) < 1e-6 && fabs(s.y - e.y) < 1e-6 && fabs(s.z - e.z) < 1e-6;
        f->cdir[c] = op.cls == SLD_CLS_REVOLVE || op.cls == SLD_CLS_SWEEP ? 1 : op.cdata[c][2] < 0 ? -1 : 1;   /* SLD_EXT_CHAIN_DATA +0: the chain's direction (Top plane chains: 0, 0, +-1); a revolve: 1 (ours - the panel's per-chain flag, which sld_revolve does not use; pe_rv_patch refuses a change of it) */
    }
    sld_op_free(&op);
    if (!ok) { for (int c = 0; c < f->nch; c++) cam_chain_free(&f->ch[c]); free(f->ch); free(f->cdir); memset(f, 0, sizeof *f); }
    return ok;
}

/* the ops block with op K's P from feature F (the edited panel values); NULL + why when the edit is one this port cannot write */
static uint8_t *pe_splice_op(const Solid *S, int k, const SldOp *op, size_t *n, char *why, size_t wn);
/* SPE-3 (4), formats/solid_history.md 10.7: a stored Revolve / Cut / Boss written back from the Revolve panel. SldRevolveOp's write (FUN_1802895b0) is
   the McOperation base, the McChainOp, then SLD_REVOLVE_PARAMS 0x58 bytes (sld_ops.c); the op is read, changed and written again (pe_splice_op):
   +0x20 / +0x28 = start / end angle in radians (the panel's degrees; sld_revolve passes them to ps_swing_sheet, sld_core.c l.1320), Cut <-> Boss =
   the op type 3 <-> 4 (op header + the base's type, as the factory makes them: SLD_OPNAME / sld_optype, cui_extrude.c) and +0 = 1 <-> 2 (sld_ops.h;
   measured: +0 = 0 / 1 for every corpus op 5 / 3). Everything else as stored. Refused (NOT DECODED / NOT PORTED):
   - Create <-> Cut / Boss: greyed in edit mode (the Revolve panel's Create body radio IsEnabled = !ModifyParams, BAML solidsrevolvemanagerview);
   - new chains / a chain reversed: the McChainOp chain data of a revolve chain is NOT DECODED (its SLD_EXT_CHAIN_DATA meaning is the extrude's).
   SPE-5 (formats/solid_revolve.md "Axis, Reverse Axis, flags"): the axis is written as the panel holds it - GetParams (FUN_1801388b0) copies the
   dialog's line (+0x16c0) and pick parameter (+0x16c8) to +0x10 / +0x18; Select Axis (FUN_180151660) sets both from the picked line's event,
   Reverse Axis (FUN_180151030) sets +0x18 = (+0x18 <= 0.5 ? 1.0 : 0.0), ex_reverse_axis. Refused: an axis that is not a line (cannot happen since SPE-8
   removed the two-point mode - kept as a guard) and a line made after the part was opened (ours: its eptr is given only at
   save, mcam_saveops.c, and the edited ops block refers to stored entities). +0x30..+0x57 stay as stored (no panel field writes +0x30; thin wall
   is not on this port's panel). */
static uint8_t *pe_splice_op(const Solid *S, int k, const SldOp *op, size_t *n, char *why, size_t wn);
static uint8_t *pe_rv_patch(const Solid *S, int k, SldOp *op, const ExFeat *f, size_t *n, char *why, size_t wn) {
    int same = f->nch == op->nch;
    for (int c = 0; same && c < op->nch; c++) {
        if (f->ch[c].n != op->cnt[c] || f->cdir[c] != 1) same = 0;
        for (int q = 0; same && q < op->cnt[c]; q++) if ((uint64_t)F.ents[f->ch[c].ent[q]].eptr != op->ent[c][q] || (f->ch[c].rev[q] != 0) != (op->rev[c][q] != 0)) same = 0;
    }
    if (!same) { snprintf(why, wn, "changing a revolve's chains or a chain's direction is NOT PORTED (the revolve's chain data is NOT DECODED)"); return NULL; }
    int t0 = op->type == SLD_OP_REVOLVE ? EX_CREATE : op->type == SLD_OP_REVOLVE_CUT ? EX_CUT : EX_BOSS;
    if ((f->p.type == EX_CREATE) != (t0 == EX_CREATE)) { snprintf(why, wn, "an op's type changes between Create and Cut / Boss only in a new op (edit mode: the Create body radio is greyed, BAML solidsrevolvemanagerview)"); return NULL; }
    double rax[6]; int axl = pe_rv_axis(op, rax);
    if (!axl) { snprintf(why, wn, "the revolve's axis is not a line of the part"); return NULL; }
    double pk0; memcpy(&pk0, op->RP + 0x18, 8);
    if (f->p.raxl != axl || f->p.raxt != pk0) {           /* Select Axis / Reverse Axis (SPE-5) */
        int l = f->p.raxl - 1;
        if (l < 0 || l >= F.nents || F.ents[l].type != E_LINE) { snprintf(why, wn, "a revolve's axis is a line (Mastercam's Select Axis: get_event type mask 2, sld 456; SLD_REVOLVE_PARAMS +0x10)"); return NULL; }
        if (F.ents[l].created || !F.ents[l].eptr) { snprintf(why, wn, "the axis line was made after the part was opened: its eptr is given only when the part is saved (NOT PORTED for an edit of a part solid)"); return NULL; }
        uint64_t ax = (uint64_t)F.ents[l].eptr; double pk = f->p.raxt; memcpy(op->RP + 0x10, &ax, 8); memcpy(op->RP + 0x18, &pk, 8);
    }
    double a0 = f->p.ra0 * 0.01745329251994329, a1 = f->p.ra1 * 0.01745329251994329; memcpy(op->RP + 0x20, &a0, 8); memcpy(op->RP + 0x28, &a1, 8);
    if (f->p.type != t0) {                                 /* Cut <-> Boss: the type in the op header and in the McOperation base (FUN_1802895b0 -> the base write), P+0 */
        int32_t pt = f->p.type == EX_CUT ? 1 : 2; op->type = f->p.type == EX_CUT ? SLD_OP_REVOLVE_CUT : SLD_OP_REVOLVE_BOSS; memcpy(op->RP, &pt, 4);
    }
    if (f->name[0] && strncmp(f->name, op->name, sizeof f->name - 1)) snprintf(op->name, sizeof op->name, "%.*s", (int)sizeof op->name - 1, f->name);   /* the panel's name (FUN_180265610 after the dialog) */
    return pe_splice_op(S, k, op, n, why, wn);             /* sld_op_write: the base, McChainOp and the 0x58 bytes as read (the same writer as sld_names_rewrite's) */
}
/* 10.15: a stored Sweep / Cut / Boss written back (SldSweepOpV8's write FUN_18028bbe0): the name, Cut <-> Boss as for the Revolve (op type 6 <-> 7 and
   SLD_SWEEP_PARAMS_V8 +0, FUN_18028b960), the path's entities and the first one's direction (FUN_18028b9a0). The section chains stay as stored */
static uint8_t *pe_sw_patch(const Solid *S, int k, SldOp *op, const ExFeat *f, size_t *n, char *why, size_t wn) {
    int same = f->nch == op->nch;
    for (int c = 0; same && c < op->nch; c++) {
        if (f->ch[c].n != op->cnt[c] || f->cdir[c] != 1) same = 0;
        for (int q = 0; same && q < op->cnt[c]; q++) if ((uint64_t)F.ents[f->ch[c].ent[q]].eptr != op->ent[c][q] || (f->ch[c].rev[q] != 0) != (op->rev[c][q] != 0)) same = 0;
    }
    if (!same) { snprintf(why, wn, "changing a sweep's section chains is NOT PORTED (their chain data is NOT DECODED)"); return NULL; }
    int t0 = op->type == SLD_OP_SWEEP ? EX_CREATE : op->type == SLD_OP_SWEEP_CUT ? EX_CUT : EX_BOSS;
    if ((f->p.type == EX_CREATE) != (t0 == EX_CREATE)) { snprintf(why, wn, "an op's type changes between Create and Cut / Boss only in a new op"); return NULL; }
    if (f->p.type != t0) { int32_t pt = f->p.type == EX_CUT ? 1 : 2; op->type = f->p.type == EX_CUT ? SLD_OP_SWEEP_CUT : SLD_OP_SWEEP_BOSS; memcpy(op->RP, &pt, 4); }
    if (f->path.n < 1) { snprintf(why, wn, "no path chain"); return NULL; }
    for (int q = 0; q < f->path.n; q++) { const Ent *e = &F.ents[f->path.ent[q]];
        if (e->created || !e->eptr) { snprintf(why, wn, "a path entity was made after the part was opened: its eptr is given only when the part is saved (NOT PORTED for an edit of a part solid)"); return NULL; } }
    free(op->path); op->path = malloc(sizeof(uint64_t) * (size_t)f->path.n); op->npath = f->path.n;
    for (int q = 0; q < f->path.n; q++) op->path[q] = (uint64_t)F.ents[f->path.ent[q]].eptr;
    op->path0 = f->path.rev[0] ? 1 : 0;
    if (f->name[0] && strncmp(f->name, op->name, sizeof f->name - 1)) snprintf(op->name, sizeof op->name, "%.*s", (int)sizeof op->name - 1, f->name);
    return pe_splice_op(S, k, op, n, why, wn);
}
static uint8_t *pe_patch(int si, int k, const ExFeat *f, size_t *n, char *why, size_t wn) {
    const Solid *S = &F.solids[si]; SldOp op;
    if (!pe_read_op(S, k, &op, why, wn)) return NULL;
    if (op.cls == SLD_CLS_REVOLVE) { uint8_t *b = pe_rv_patch(S, k, &op, f, n, why, wn); sld_op_free(&op); return b; }
    if (op.cls == SLD_CLS_SWEEP) { uint8_t *b = pe_sw_patch(S, k, &op, f, n, why, wn); sld_op_free(&op); return b; }
    if (f->p.rev || f->p.sweep) { sld_op_free(&op); snprintf(why, wn, "the op is not a revolve / sweep"); return NULL; }
    int same = f->nch == op.nch;
    for (int c = 0; same && c < op.nch; c++) {
        if (f->ch[c].n != op.cnt[c] || (f->cdir[c] < 0) != (op.cdata[c][2] < 0)) same = 0;
        for (int q = 0; same && q < op.cnt[c]; q++) if ((uint64_t)F.ents[f->ch[c].ent[q]].eptr != op.ent[c][q] || (f->ch[c].rev[q] != 0) != (op.rev[c][q] != 0)) same = 0;
    }
    SldExtP P; sld_extp_get(op.P, &P);
    if ((f->p.type == EX_CREATE) != (P.type == EX_CREATE)) { sld_op_free(&op); snprintf(why, wn, "an op's type changes between Create and Cut / Boss only in a new op (edit mode: the Create button is greyed, extrude.md 1.7)"); return NULL; }
    int retype = f->p.type != P.type;
    P.type = f->p.type; P.method = f->p.method; P.dist = f->p.dist; P.trim = f->p.trim; P.reverse = f->p.reverse; P.both = f->p.both; P.split = f->p.split;
    P.draft = f->p.draft; P.draft_rev = f->p.draft_rev; P.draft_ang = f->p.draft_ang * 0.01745329251994329;
    P.thin = f->p.thin; P.thin_dir = f->p.thin_dir; P.thick = f->p.thick; P.thick2 = f->p.thick2; P.draft_ends = f->p.draft_ends;
    int renamed = f->name[0] && strncmp(f->name, op.name, sizeof f->name - 1);   /* the panel's name (slot 27: FUN_180265610 after the dialog; ignored here until 2026-12-17) */
    if (renamed) snprintf(op.name, sizeof op.name, "%.*s", (int)sizeof op.name - 1, f->name);
    if (same && !retype && renamed) { sld_extp_put(op.P, &P); uint8_t *b = pe_splice_op(S, k, &op, n, why, wn); sld_op_free(&op); return b; }
    if (same && !retype) {                                /* the P bytes patched in place (the padding as stored) */
        uint8_t np[0x70]; memcpy(np, op.P, sizeof np); sld_extp_put(np, &P);
        size_t at = S->ops[k].off + op.p_off; sld_op_free(&op);
        if (at + 0x70 > S->ops_n) { snprintf(why, wn, "the op's P is outside its history block"); return NULL; }
        uint8_t *b = malloc(S->ops_n); memcpy(b, S->ops_raw, S->ops_n); memcpy(b + at, np, 0x70);
        *n = S->ops_n; return b;
    }
    /* SPE-3 (1): Rechain / a chain's direction / Cut <-> Boss - the op written as sld_extrude writes one (cui_sldsave.c build_op, formats/solid_history.md
       2.4 / 2.5): per chain the entities' eptrs and reversed flags, op+0xa0 = the first entity's flag, op+0xc0 / +0xa8 0 for a chain not stored as it is,
       SLD_EXT_CHAIN_DATA = the direction then the Top plane; P's vector = the first chain's direction; the op type = Cut 0 / Boss 1 (factory
       FUN_180267440). A stored chain whose data is not the Top plane cannot be rewritten here (this kernel extrudes along Z): refused. */
    for (int c = 0; c < op.nch; c++) { const double *d = op.cdata[c];
        if (!(fabs(d[0]) < 1e-12 && fabs(d[1]) < 1e-12 && fabs(fabs(d[2]) - 1) < 1e-12 && fabs(d[8] - 1) < 1e-12 && fabs(d[9] - 1) < 1e-12)) {
            sld_op_free(&op); snprintf(why, wn, "a stored chain of the op is not in the Top plane (SLD_EXT_CHAIN_DATA): rewriting its chains is NOT PORTED"); return NULL; } }
    int nc = f->nch ? f->nch : 1;
    int *cnt = calloc(nc, sizeof(int)); int32_t *xa0 = calloc(nc, sizeof(int32_t)); uint64_t **ent = calloc(nc, sizeof(uint64_t *)); uint8_t *xc0 = calloc(nc, 1), *xa8 = calloc(nc, 1);
    uint8_t **rev = calloc(nc, sizeof(uint8_t *)); double (*cd)[12] = calloc(nc, sizeof *cd);
    for (int c = 0; c < f->nch; c++) {
        const Chain *ch = &f->ch[c]; cnt[c] = ch->n; ent[c] = calloc(ch->n ? ch->n : 1, 8); rev[c] = calloc(ch->n ? ch->n : 1, 1);
        for (int q = 0; q < ch->n; q++) { ent[c][q] = (uint64_t)F.ents[ch->ent[q]].eptr; rev[c][q] = ch->rev[q] ? 1 : 0; }
        xa0[c] = ch->n && ch->rev[0] ? 1 : 0;
        int keep = -1;                                    /* the same chain stored: its +0xc0 / +0xa8 bytes as stored */
        for (int s2 = 0; s2 < op.nch && keep < 0; s2++) { if (op.cnt[s2] != ch->n) continue; int eq = 1; for (int q = 0; q < ch->n && eq; q++) if (op.ent[s2][q] != ent[c][q]) eq = 0; if (eq) keep = s2; }
        if (keep >= 0) { xc0[c] = op.xc0[keep]; xa8[c] = op.xa8[keep]; }
        double z = f->cdir[c] < 0 ? -1 : 1, v[12] = { 0, 0, z, 0, 0, 0, 0, 0, 1, 1, 0, 0 }; memcpy(cd[c], v, sizeof v);
    }
    for (int c = 0; c < op.nch; c++) { free(op.ent[c]); free(op.rev[c]); }
    free(op.cnt); free(op.xa0); free(op.ent); free(op.xc0); free(op.xa8); free(op.rev); free(op.cdata);
    op.nch = f->nch; op.cnt = cnt; op.xa0 = xa0; op.ent = ent; op.xc0 = xc0; op.xa8 = xa8; op.rev = rev; op.cdata = cd;
    P.vec[0] = P.vec[1] = 0; P.vec[2] = f->nch && f->cdir[0] < 0 ? -1 : 1;
    sld_extp_put(op.P, &P);
    if (retype) op.type = P.type == EX_CUT ? SLD_OP_EXTRUDE_CUT : SLD_OP_EXTRUDE_BOSS;
    uint8_t *b = pe_splice_op(S, k, &op, n, why, wn); sld_op_free(&op); return b;
}

/* the replay of RAW for solid SI and the XT of its body (key = the solid's name, Parasolid by the solid version: sld_save_solids' table
   0x1a -> 27.0, 0x1c -> 28.0, formats/solid_history.md 8); NULL + why */
/* SPE-2 (2): RAW is replaced by the rewritten history when the replay changes names (sld_names_rewrite: FUN_18026b6b0 / FUN_1802645c0's
   matching, formats/solid_history.md 10.2); the rewritten one must then replay with exactly its own names */
static int pe_want_body;                             /* pe_regen: the XT is made although the part holds the solid's history only (a tool body that becomes a solid again) */
static uint8_t *pe_regen_d(int si, uint8_t **rawp, size_t *rnp, size_t *xn, double box[6], char *why, size_t wn) {
    const Solid *S = &F.solids[si]; char w[300] = "";
    SldNames *N = sld_names_make_body(&F, S, *rawp, *rnp, 1, w, sizeof w);
    pe_inval = 0;
    if (!N && ocs_aborted()) { snprintf(why, wn, "cancelled"); return NULL; }   /* ours: the progress window's Cancel */
    if (!N) {
        size_t nn = 0; int ren = 0, inval = 0; char w2[300] = "";
        uint8_t *nr = sld_names_rewrite(&F, S, *rawp, *rnp, &nn, &ren, &inval, w2, sizeof w2);
        pe_inval = inval;                                 /* SPE-3 (3): toolpath ops that lost a picked face (sld 307 on OK) */
        if (!nr) { snprintf(why, wn, "the edited history does not replay (%s)", w2); return NULL; }
        N = sld_names_make_body(&F, S, nr, nn, 1, w2, sizeof w2);
        if (!N) { free(nr); snprintf(why, wn, "the rewritten history does not replay with its own names (%s)", w2); return NULL; }
        free(*rawp); *rawp = nr; *rnp = nn;
    }
    OcsBody *b = sld_names_body(N); sld_names_free(N);
    if (!b) { snprintf(why, wn, "no body"); return NULL; }
    if (!S->xt_size && !pe_want_body) { ocs_unref(b); *xn = 0; if (box) memcpy(box, S->hbox, sizeof S->hbox); return calloc(1, 1); }   /* a tool solid: the part holds its history only (no body, SOLID_ID flag 4) */
    if (box && !ocs_bbox(b, box, box + 3)) { ocs_unref(b); snprintf(why, wn, "the replayed body is empty"); return NULL; }
    char e[300] = ""; uint8_t *xt = ocs_xt(b, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, S->ver >= 0x1c ? 28 : 27, S->name, xn, e, sizeof e);
    ocs_unref(b);
    if (!xt) { snprintf(why, wn, "the XT is not written: %s", e); return NULL; }
    /* SPE-3 (4), ours (a guard): the written XT must read back here (xt_occt, as the reopened part will read it). Measured on the corpus revolves
       (formats/solid_history.md 10.7): occt_xt writes some replayed revolve bodies with an edge curve off its face's surface by more than the edge
       tolerance (CAMSHAFT, WORM GEAR, IMPELLER) - such an XT would be saved and then not open; refused instead (NOT PORTED: the XT writer's case) */
    { double *t = NULL; char e2[300] = ""; int nt = occt_mesh_xt(xt, *xn, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, 0.5, &t, e2, sizeof e2); free(t);
      if (nt <= 0) { free(xt); snprintf(why, wn, "the replayed body's XT does not read back here (%s): writing it is NOT PORTED (occt_xt)", e2); return NULL; } }
    return xt;
}

/* ours: the whole of it off the GUI thread with Cancel when it takes long (sld_names.h sld_slow_run): the XT writing and reading back take as long as
   the replay on a body of a thousand faces */
typedef struct { int si; uint8_t **rawp; size_t *rnp, *xn; double *box; char *why; size_t wn; uint8_t *xt; } PeRg;
static void pe_regen_run(void *u) { PeRg *g = u; g->xt = pe_regen_d(g->si, g->rawp, g->rnp, g->xn, g->box, g->why, g->wn); }
static uint8_t *pe_regen(int si, uint8_t **rawp, size_t *rnp, size_t *xn, double box[6], char *why, size_t wn) {
    PeRg g = { si, rawp, rnp, xn, box, why, wn, NULL };
    sld_slow_run(pe_regen_run, &g, "Rebuilding the solid...");
    if (sld_slow_cancelled()) { free(g.xt); g.xt = NULL; snprintf(why, wn, "cancelled"); }
    return g.xt;
}

static void pe_reshow(void) { scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; }
static int pe_tools_apply(int si, const uint8_t *raw, size_t rn, int commit, char *why, size_t wn); static void pe_tx_back(int t0); static int pe_tx_n(void);
/* the preview (ex_preview in edit mode): the solid shown with the edited history's XT; the stored XT is kept and restored by pe_preview_end */
/* a new op appended by pe_append_op: the number of the history's toolpath ops (SldToolPOp 0x18) that Mastercam's add regenerates
   (FUN_180267170, decomp/sld_regen/regen_rename.c l.1102-1222): the op goes in at FUN_180268fd0 (decomp/mcgeomsld_basic_primitive.c) = the
   active count, stepped back over the trailing toolpath ops when config 8000 (sldAddBeforeToolp, cui_dirty.c cfg_sld_add_before_toolp) is
   set; every op after it below the active count that is a toolpath op is regenerated (vfunc 200 = FUN_18028f030 -> list_op_check_ent: the
   solid's users dirty). -1 = not a new op (an edit: the replay's rule, pe_dirty_toolpaths). Ours: the op is still appended at the end of the
   block, after the toolpath ops (NOT PORTED: the insert before them and the renumbering of the later ops' records, FUN_1802654e0) */
static int pe_new_regen = -1;
static int pe_new_regen_of(const Solid *S) {
    int a = S->pos < S->nops ? S->pos : S->nops, i = a;
    if (cfg_sld_add_before_toolp()) while (i > 0 && S->ops[i - 1].type == 0x18) i--;
    return a - i;
}
static int pe_preview_raw(int si, uint8_t *raw, size_t rn, char *why, size_t wn) {   /* takes RAW */
    pe_new_regen = -1;
    int t0 = pe_tx_n(); if (!pe_tools_apply(si, raw, rn, 0, why, wn)) { free(raw); return 0; }
    size_t xn = 0; uint8_t *xt = pe_regen(si, &raw, &rn, &xn, NULL, why, wn); free(raw); pe_tx_back(t0); if (!xt) return 0;
    Solid *S = &F.solids[si];
    if (S->tool) { free(xt); return 1; }                 /* a tool body is not shown */
    if (pv_si != si) { pv_xt = S->xt; pv_xt_n = S->xt_size; pv_si = si; } else free(S->xt);
    S->xt = xt; S->xt_size = xn; pe_reshow();
    return 1;
}
void pe_preview_end(void) {
    if (pv_si < 0 || pv_si >= F.nsolids) { pv_si = -1; return; }
    Solid *S = &F.solids[pv_si]; free(S->xt); S->xt = pv_xt; S->xt_size = pv_xt_n; pv_xt = NULL; pv_si = -1; pe_reshow();
}

/* SPE-2 (3): the toolpaths after the replay. FUN_18026b6b0 regenerates every active op of the history (vfunc 200); an SldToolPOp's (type 0x18,
   mcgeomsld FUN_18028f030, decomp/sld_regen/regen_rename.c) re-resolves its stored face lists (FUN_180269310; one that does not resolve: op +9 / +0xa
   = 1 and message sld 307) and then, with op +0x16c set (its ctor FUN_18028c700 sets it to 1), calls mccore list_op_check_ent(solid entity, its eptr,
   the toolpath op id +0xf4) (decomp/dirty/core_tooldirty.c 822-1130, formats/align_geo.md 3): for a SOLID_ID there is no geometry compare, and
   CAssocUtils::GetOperationsByGeometry -> GetToolpathEntitiesByGeometry takes every TP record (0x4000 sub 2) of the solid's idn (the op id only
   matters for -2) - each of those ops not dirty yet gets op +0x94 = 1 (+0x97 = 0, +0xac4 = 1; opcode 0x89 also +0x2880). So: a replayed history
   with at least one active toolpath op dirties every operation that uses the solid = dirty_solid_users (cui_dirty.c, the SS-3 rule: stored ops
   with a TP record of the solid, ops made / taken over here with a reference to it). Not ported: the filters for opcodes 0x88 / FBM / 0x8b (stock
   model: mark_stockmodel_dirty, FUN_18029f5a0) - those ops are dirtied like the others here */
static void pe_dirty_toolpaths(int si) {
    const Solid *S = &F.solids[si]; int ntp = 0;
    for (int k = 0; k < S->nops && k < S->pos; k++) if (S->ops[k].type == 0x18 && !S->ops[k].f12) ntp++;   /* active (before the Stop Op), not suppressed */
    if (ntp) dirty_solid_users(0, si, 1);
}

/* undo records (U_PEDIT idx): the solid's XT / ops before and after */
typedef struct { int si; uint8_t *xt[2], *ops[2]; size_t xn[2], on[2]; int hedit[2]; double box[2][6]; int more; int tool[2]; } PeTx;   /* more: the records after it that belong to the same step (a Pattern's tool solids) */
static PeTx *pe_tx; static int npe_tx;
static int pe_prim_kind(int t); static int pe_prim_nd(int kind); static void pe_prim_get(const SldOp *op, int *kind, double pv[16]);
static void pe_set(int si, uint8_t *xt, size_t xn, uint8_t *ops, size_t on, int hedit, const double box[6]) {
    Solid *S = &F.solids[si]; S->xt = xt; S->xt_size = xn; S->ops_raw = ops; S->ops_n = on; S->hedit = hedit; memcpy(S->hbox, box, sizeof S->hbox);
    mcam_solid_reindex(S, S->ver);                       /* (a rewritten history moves the ops: SPE-2 (2)) */
}
static void pe_tx_add(int si, uint8_t *xt, size_t xn, uint8_t *ops, size_t on, int hedit, const double box[6]) {
    Solid *S = &F.solids[si]; pe_tx = realloc(pe_tx, sizeof *pe_tx * (size_t)(npe_tx + 1)); PeTx *t = &pe_tx[npe_tx++]; memset(t, 0, sizeof *t);
    t->si = si; t->xt[0] = S->xt; t->xn[0] = S->xt_size; t->ops[0] = S->ops_raw; t->on[0] = S->ops_n; t->hedit[0] = S->hedit; memcpy(t->box[0], S->hbox, sizeof t->box[0]); memcpy(t->box[1], box, sizeof t->box[1]);
    t->tool[0] = t->tool[1] = S->tool; t->xt[1] = xt; t->xn[1] = xn; t->ops[1] = ops; t->on[1] = on; t->hedit[1] = hedit;
    pe_set(si, xt, xn, ops, on, hedit, box);
    if (si < 512) { pe_cache[si].raw = ops; pe_cache[si].n = on; pe_cache[si].ok = 1; pe_cache[si].why[0] = 0; }   /* it was just replayed with its own names (pe_regen) */
}
/* the steps from T0 on taken back (nothing is changed) */
static void pe_tx_back(int t0) {
    while (npe_tx > t0) { PeTx *t = &pe_tx[--npe_tx]; pe_set(t->si, t->xt[0], t->xn[0], t->ops[0], t->on[0], t->hedit[0], t->box[0]); F.solids[t->si].tool = t->tool[0];
        if (t->xt[1] != t->xt[0]) free(t->xt[1]); free(t->ops[1]); if (t->si < 512) memset(&pe_cache[t->si], 0, sizeof pe_cache[0]); }
}
/* the solids a Boolean of SI's history lists in RAW and not in the stored history (T = 1), or the other way round (T = 0). The count */
static int pe_bool_diff(int si, const uint8_t *raw, size_t rn, int *q, int *t, int max) {
    const Solid *S = &F.solids[si]; int n = 0; size_t o = 22;
    for (int k = 0; k < S->nops; k++) {
        int ty; uint32_t z; if (o + 8 > rn) break;
        memcpy(&ty, raw + o, 4); memcpy(&z, raw + o + 4, 4); o += 8; if (o + z > rn) break;
        SldOp a, b; char w[200];
        if ((ty == SLD_OP_BOOL_REMOVE || ty == SLD_OP_BOOL_COMMON || ty == SLD_OP_BOOL_ADD) && pe_read_op(S, k, &a, w, sizeof w)) {
            if (sld_op_read(ty, raw + o, z, S->ver, &b, w, sizeof w)) {
                for (int m = 0; m < 2; m++) { const SldOp *x = m ? &b : &a, *y = m ? &a : &b;
                    for (int i = 0; i < x->ntool; i++) { int in = 0; for (int j = 0; j < y->ntool; j++) in |= y->tool[j] == x->tool[i];
                        int sq = in ? -1 : pe_solid_of(x->tool[i]); if (sq >= 0 && n < max) { q[n] = sq; t[n++] = m; } } }
                sld_op_free(&b); }
            sld_op_free(&a); }
        o += z; }
    return n;
}
/* FUN_1801a1ed0's OK for a Boolean's tool list in RAW that is not the stored one: the bodies added are tools (sld_solid_is_tool), the ones taken off the list are
   solids again (sld_solid_is_not_tool; COMMIT: a part holds a tool's history only, so its body is made again). One transaction record each. The record names of a solid
   added must not be the target's or another tool's (Mastercam's are addresses; the bodies of a part saved here share theirs, cui_sldsave.c body_base): they are
   shifted then, above every other. 0 + why, nothing changed */
static int pe_tools_apply(int si, const uint8_t *raw, size_t rn, int commit, char *why, size_t wn) {
    int q[64], t[64], n = pe_bool_diff(si, raw, rn, q, t, 64), t0 = npe_tx;
    for (int i = 0; i < n; i++) {
        Solid *T = &F.solids[q[i]]; size_t on = T->ops_n, xn = T->xt_size; double b[6]; memcpy(b, T->hbox, sizeof b);
        uint8_t *o = malloc(on), *x = T->xt; memcpy(o, T->ops_raw, on); int he = T->hedit ? T->hedit : 2; char w[300] = "";
        if (t[i]) {
            size_t me; uint64_t *id = sld_opsblock_ids(T->ops_raw, T->ops_n, T->ver, &me), top = 0; int clash = 0;
            for (int s = 0; s < F.nsolids; s++) { const Solid *O = &F.solids[s]; if (s == q[i] || O->deleted || !O->ops_raw || (s != si && !O->tool)) continue;
                size_t m; uint64_t *v = sld_opsblock_ids(O->ops_raw, O->ops_n, O->ver, &m); if (m && v[m - 1] > top) top = v[m - 1];
                for (size_t a = 0, c = 0; a < me && c < m && !clash;) { if (id[a] == v[c]) clash = 1; else if (id[a] < v[c]) a++; else c++; }
                free(v); }
            free(id);
            if (clash) { uint8_t *r = sld_opsblock_shift(o, on, T->ver, ((top >> 32) + 1) << 32, &on, w, sizeof w); free(o); o = r;
                if (!o) { pe_tx_back(t0); snprintf(why, wn, "the added body cannot be a tool here: %s", w); return 0; } }
        } else if (commit && !T->xt_size) {
            pe_want_body = 1; x = pe_regen(q[i], &o, &on, &xn, b, w, sizeof w); pe_want_body = 0; he = 1;
            if (!x) { free(o); pe_tx_back(t0); snprintf(why, wn, "the body taken off the list does not rebuild as a solid of its own (%s)", w); return 0; }
        }
        pe_tx_add(q[i], x, xn, o, on, he, b); pe_tx[npe_tx - 1].tool[1] = t[i]; T->tool = t[i]; T->toolchg = 1;
    }
    return 1;
}
static int pe_tx_n(void) { return npe_tx; }
/* OK with changed values: the edited history replayed, the solid's XT and ops replaced (one undo step); 0 + why (the edit stays open) */
int pe_preview(const ExFeat *f, char *why, size_t wn) {
    int si = ex_pe_si; if (si < 0) return 0;
    size_t rn = 0; uint8_t *raw = pe_patch(si, ex_pe_op, f, &rn, why, wn); if (!raw) return 0;
    return pe_preview_raw(si, raw, rn, why, wn);
}
static int pe_commit_raw(int si, uint8_t *raw, size_t rn, char *why, size_t wn);
int pe_accept(const ExFeat *f, char *why, size_t wn) {
    int si = ex_pe_si; if (si < 0) return 0;
    pe_preview_end();
    size_t rn = 0; uint8_t *raw = pe_patch(si, ex_pe_op, f, &rn, why, wn); if (!raw) return 0;
    return pe_commit_raw(si, raw, rn, why, wn);
}
/* the tool solids of the Patterns that repeat op K of solid SI, after the edit (its new op in RAW / RN). Mastercam makes them again at each regen (FUN_1800e4ad0,
   FUN_1800e5470: the op's chains and SLD_EXTRUDE_PARAMS with the type 0 Create, FUN_1800e5da0), the old ones deleted. Ours: the stored tool solid stays (its
   eptr and record ids are what the Pattern op names) and gets the op's new parameters and name: measured on the 6 TUTORIAL #1 TURNING parts, a tool's op is
   its feature op with type 2, id 0, P+0 = 0. Its records name the chain entities, not sizes; an edit that would change them (other chains, other counts) is
   refused. TS / TR / TN: the tool solids and their new ops; the count, -1 + why */
#define PE_MAXTOOL 16
static int pe_pat_sync(int si, const uint8_t *raw, size_t rn, int *ts, uint8_t **tr, size_t *tn, char *why, size_t wn) {
    const Solid *S = &F.solids[si]; int n = 0;
    for (int k = 0; k < S->nops; k++) {
        SldOp a, b; char w[200] = ""; int rep = 0;
        for (int q = k + 1; q < S->nops && !rep; q++) if (S->ops[q].type == SLD_OP_PATTERN) pe_pat_tool(si, q, (int)S->ops[k].id, &rep);
        if (!rep) continue;
        size_t o = 22; int t = 0; uint32_t z = 0; for (int j = 0; j <= k; j++) { if (o + 8 > rn) return -1; memcpy(&t, raw + o, 4); memcpy(&z, raw + o + 4, 4); o += 8; if (j < k) o += z; }
        if (o + z > rn || !sld_op_read(t, raw + o, z, S->ver, &b, w, sizeof w)) { snprintf(why, wn, "the edited operation does not read back (%s)", w); goto bad; }
        if (!pe_read_op(S, k, &a, w, sizeof w)) { sld_op_free(&b); snprintf(why, wn, "%s", w); goto bad; }
        int ok = 1, same = a.cls == SLD_CLS_EXTRUDE && b.cls == SLD_CLS_EXTRUDE && !memcmp(a.P, b.P, sizeof a.P) && !strcmp(a.name, b.name);
        int ch = a.nch == b.nch; for (int c = 0; ch && c < a.nch; c++) ch = a.cnt[c] == b.cnt[c] && !memcmp(a.ent[c], b.ent[c], 8 * (size_t)a.cnt[c]) && !memcmp(a.rev[c], b.rev[c], (size_t)a.cnt[c]) && !memcmp(a.cdata[c], b.cdata[c], sizeof a.cdata[c]);
        int rec = a.n2 == b.n2; for (int i = 0; rec && i < a.n2; i++) rec = a.e2[i].kind == b.e2[i].kind;   /* n2 = the tool body's records (FUN_1800c6580) */
        if (!ch || !rec) { ok = 0; snprintf(why, wn, "a Pattern in this solid repeats this operation: its chains, and options that give it other faces, cannot be changed here yet"); }
        for (int q = k + 1; ok && !same && q < S->nops; q++) if (S->ops[q].type == SLD_OP_PATTERN) { int in = 0, s = pe_pat_tool(si, q, (int)S->ops[k].id, &in); if (!in) continue;
            SldOp to; if (s < 0 || n >= PE_MAXTOOL || !pe_read_op(&F.solids[s], 0, &to, w, sizeof w)) { ok = 0; snprintf(why, wn, "the Pattern's copy of the operation is not in the part"); break; }
            memcpy(to.P, b.P, sizeof to.P); memset(to.P, 0, 4); snprintf(to.name, sizeof to.name, "%s", b.name);
            ts[n] = s; tr[n] = pe_splice_op(&F.solids[s], 0, &to, &tn[n], why, wn); sld_op_free(&to); if (!tr[n]) ok = 0; else n++; }
        sld_op_free(&a); sld_op_free(&b); if (!ok) goto bad;
    }
    return n;
bad: for (int i = 0; i < n; i++) free(tr[i]);
    return -1;
}
/* is RAW the solid's history with nothing changed but operations' names: the body is the same one then, nothing is rebuilt (ours: Mastercam's regeneration
   gives the same body; here it would take the time of a whole replay) */
static int pe_names_only(const Solid *S, const uint8_t *raw, size_t rn) {
    size_t o = 22; int same = rn > 22 && S->ops_n > 22 && !memcmp(raw, S->ops_raw, 22);
    for (int k = 0; same && k < S->nops; k++) {
        int t; uint32_t z; if (o + 8 > rn) return 0;
        memcpy(&t, raw + o, 4); memcpy(&z, raw + o + 4, 4); o += 8; if (o + z > rn || t != S->ops[k].type) return 0;
        if (z != S->ops[k].size || memcmp(raw + o, S->ops_raw + S->ops[k].off, z)) {
            SldOp a, b; char w[200]; if (!pe_read_op(S, k, &a, w, sizeof w)) return 0;
            if (!sld_op_read(t, raw + o, z, S->ver, &b, w, sizeof w)) { sld_op_free(&a); return 0; }
            memcpy(a.name, b.name, sizeof a.name); size_t an = 0; uint8_t *ab = sld_op_write(&a, &an);
            same = ab && an == z && !memcmp(ab, raw + o, z); free(ab); sld_op_free(&a); sld_op_free(&b); }
        o += z; }
    return same && o == rn;
}
/* the edited history RAW (taken) replayed and set: one undo step, the toolpaths (10.1). A tool solid: then each solid above it (pe_chain_up) is rebuilt from its
   own history with the changed tool, up to the first that is not a tool; when one of them does not rebuild, nothing is changed (ours: Mastercam leaves it
   marked invalid, FUN_180277340 op +0xa) */
static int pe_force;                                 /* Regen Solid: the history replayed although nothing in it changed (pe_regen_solid) */
static int pe_commit_raw(int si, uint8_t *raw, size_t rn, char *why, size_t wn) {
    Solid *S = &F.solids[si]; int t0 = npe_tx, names = !pe_force && pe_names_only(S, raw, rn), newr = pe_new_regen; pe_new_regen = -1;
    size_t xn = 0; double box[6]; uint8_t *xt;
    if (!names && !pe_tools_apply(si, raw, rn, 1, why, wn)) { free(raw); return 0; }   /* a Boolean's changed tool list: the solids' flags (and names) first */
    if (names) { xt = S->xt; xn = S->xt_size; memcpy(box, S->hbox, sizeof box); pe_inval = 0; if (!pe_replays(si, why, wn)) { free(raw); return 0; } }
    else if (!(xt = pe_regen(si, &raw, &rn, &xn, box, why, wn))) { pe_tx_back(t0); free(raw); return 0; }
    int ts[PE_MAXTOOL]; uint8_t *tr[PE_MAXTOOL]; size_t tn[PE_MAXTOOL]; int nts = pe_pat_sync(si, raw, rn, ts, tr, tn, why, wn); if (nts < 0) { pe_tx_back(t0); free(raw); if (!names) free(xt); return 0; }
    int par[PE_MAXUP], npar = names ? 0 : pe_chain_up(si, par, why, wn), inval = pe_inval;
    if (npar < 0) { pe_tx_back(t0); free(raw); free(xt); for (int i = 0; i < nts; i++) free(tr[i]); return 0; }
    pe_tx_add(si, xt, xn, raw, rn, names ? S->hedit ? S->hedit : 2 : 1, box);   /* hedit 2: only names changed - the save keeps the SOLID_ID's stored box */
    for (int i = 0; i < nts; i++) { Solid *T = &F.solids[ts[i]]; pe_tx_add(ts[i], T->xt, T->xt_size, tr[i], tn[i], 1, T->hbox); }   /* a Pattern's copies have no body in the part: the history only */
    for (int i = 0; i < npar; i++) {
        Solid *P = &F.solids[par[i]]; size_t pn = P->ops_n, pxn = 0; double pb[6]; uint8_t *pr = malloc(pn); memcpy(pr, P->ops_raw, pn); char w[300] = "";
        uint8_t *px = pe_regen(par[i], &pr, &pn, &pxn, pb, w, sizeof w);
        if (!px) {                                       /* back to what it was */
            free(pr); pe_tx_back(t0);
            snprintf(why, wn, "the solid that uses this tool body does not rebuild with the change (%s)", w); return 0; }
        pe_tx_add(par[i], px, pxn, pr, pn, 1, pb); inval |= pe_inval;
    }
    pe_tx[t0].more = npe_tx - t0 - 1;
    URec r; memset(&r, 0, sizeof r); r.kind = U_PEDIT; r.idx = t0; undo_push(r);
    if (newr >= 0) { if (newr > 0) dirty_solid_users(0, si, 1); }   /* a new op: FUN_180267170 (pe_new_regen) */
    else pe_dirty_toolpaths(si);
    for (int i = 0; i < npar; i++) pe_dirty_toolpaths(par[i]);
    doc_dirty = 1; pe_reshow();
    if (inval) cui_message(ex_sld(201), "%s", ex_sld(307));   /* FUN_18028f030: message_box_ok(0x133, 0xc9) - "Toolpath input edge(s)/face(s) not found." */
    return 1;
}
/* the Solids manager's Regen Solid (command 0x8115 -> mastercam.dll FUN_180231d60 -> FUN_180233700: the selected row's solid -> sld_regen_solid(eptr, 1),
   mcgeomsld 0x1800c5290, decomp/mcgeomsld_read.c l.2552; formats/solid_history.md 4): a live solid entity (sel bit 1) with a history (FUN_18002a5a0) that
   is not rolled back (SOLID_ID +0x70 bit 4) gets its ops header "needs regen" byte set (FUN_18026c590(ops, 1, 0)) and FUN_1802677f0 replays every
   active op (FUN_18026b6b0: each op's vfunc 200, the names, the toolpath ops' re-check which dirties the toolpaths that use the solid - 10.1).
   Here the stored history replayed as an edit's OK replays it (pe_commit_raw with nothing changed: sld_names, OCCT; one undo step, the solid's
   XT and history replaced, the solids that use it as a tool rebuilt). A history this program cannot replay is refused with the reason (NOT PORTED
   op kinds, PE_TYPES); Mastercam's own failure path (the op's box, sld 255, the rollback) is the replay's failure here. 1 = done */
int pe_regen_solid(int si, char *why, size_t wn) {
    if (!loaded || si < 0 || si >= F.nsolids || F.solids[si].deleted) { snprintf(why, wn, "no such solid"); return 0; }
    Solid *S = &F.solids[si];
    if (!S->ops_raw || !S->ops_n || !S->hist_ok) { why[0] = 0; return 1; }   /* FUN_18002a5a0: no history - nothing to replay (no message) */
    if (!S->xt_size && !S->tool) { why[0] = 0; return 1; }                   /* rolled back / no body (bit 4): sld_regen_solid skips it */
    uint8_t *raw = malloc(S->ops_n); if (!raw) { snprintf(why, wn, "out of memory"); return 0; }
    memcpy(raw, S->ops_raw, S->ops_n);
    S->regen = 1;                                                          /* FUN_18026c590(ops, 1, 0) */
    pe_force = 1; int ok = pe_commit_raw(si, raw, S->ops_n, why, wn); pe_force = 0;
    if (ok) F.solids[si].regen = 0;                                        /* FUN_1802677f0: cleared only after a good replay (else Regen All tries again) */
    return ok;
}
void pe_undo(int tx, int undo) {                       /* U_PEDIT (cui_undo.c) */
    if (tx < 0 || tx >= npe_tx) return;
    int s = undo ? 0 : 1, m = pe_tx[tx].more;
    for (int i = 0; i <= m; i++) { PeTx *t = &pe_tx[tx + i]; if (t->si < 0 || t->si >= F.nsolids) continue;
        pe_set(t->si, t->xt[s], t->xn[s], t->ops[s], t->on[s], t->hedit[s], t->box[s]); F.solids[t->si].tool = t->tool[s]; }
    pe_reshow();
}
/* a project's SOLIDHIST (cui_doc.c): the solid's edited history replayed and set, as after an OK (no undo step); takes RAW on success */
int pe_load_ops(int si, uint8_t *raw, size_t n, char *why, size_t wn) {
    if (si < 0 || si >= F.nsolids || F.solids[si].deleted) { snprintf(why, wn, "no such solid"); return 0; }
    if (!F.solids[si].xt_size && F.solids[si].tool) { double hb[6]; memcpy(hb, F.solids[si].hbox, sizeof hb); pe_set(si, F.solids[si].xt, 0, raw, n, 1, hb); return 1; }   /* a Pattern's tool solid: no body in the part */
    if (pe_names_only(&F.solids[si], raw, n)) { Solid *S = &F.solids[si]; double hb[6]; memcpy(hb, S->hbox, sizeof hb); pe_set(si, S->xt, S->xt_size, raw, n, S->hedit ? S->hedit : 2, hb); return 1; }
    pe_want_body = !F.solids[si].xt_size; size_t xn = 0; double box[6]; uint8_t *xt = pe_regen(si, &raw, &n, &xn, box, why, wn); pe_want_body = 0; if (!xt) return 0;   /* (a project's history is already the rewritten one) */
    pe_set(si, xt, xn, raw, n, 1, box); pe_reshow();
    return 1;
}
/* tests (step pedump): per part solid its edited flag, the XT's triangles' box (the XT read back through the translator: occt_mesh_xt) and each
   stored Extrude / Cut / Boss op's type / distance as its history block holds them */
void pe_dump(void) {
    for (int i = 0; loaded && i < F.nsolids; i++) {
        const Solid *S = &F.solids[i]; if (!S->xt || S->deleted) continue;
        double *t = NULL; char e[200] = ""; int n = occt_mesh_xt(S->xt, S->xt_size, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, 0.05, &t, e, sizeof e);
        double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
        for (int k = 0; k < 3 * n; k++) for (int a = 0; a < 3; a++) { double v = t[3 * k + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
        free(t);
        int ntp = 0; for (int k = 0; k < S->nops; k++) if (S->ops[k].type == 0x18) ntp++;
        printf("    pedit solid %d '%s' hedit %d xt %s box (%.4f,%.4f,%.4f)-(%.4f,%.4f,%.4f) ops %d pos %d toolpath ops %d users %d\n", i, S->name, S->hedit, n > 0 ? "ok" : e, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2],
               S->nops, S->pos, ntp, dirty_solid_users(0, i, 0));
        for (int k = 0; k < S->nops; k++) { SldOp op; char w[200];
            int t2 = S->ops[k].type;
            if (t2 == SLD_OP_FXF) {
                if (!pe_read_op(S, k, &op, w, sizeof w)) { printf("      op %d: %s\n", k, w); continue; }
                SldFxfP xp; sld_fxfp_get(op.XP, &xp); char why2[300] = ""; int can2 = pe_can_edit(i, k, why2, sizeof why2);
                printf("      op %d '%s' face-face type %d hold %d radius %.4f width %.4f ratio %.4f picks %d(%d)/%d editable %d%s%s\n", k, op.name, xp.type, xp.hold, xp.radius, xp.width, xp.ratio, op.na, op.xn1, op.nb, can2, can2 ? "" : ": ", why2);
                sld_op_free(&op); continue;
            }
            if (t2 == SLD_OP_FILLET || t2 == SLD_OP_CHAMFER) {
                if (!pe_read_op(S, k, &op, w, sizeof w)) { printf("      op %d: %s\n", k, w); continue; }
                char why2[300] = ""; int can2 = pe_can_edit(i, k, why2, sizeof why2);
                if (op.cls == SLD_CLS_CHAMFER) { SldChamP cp; sld_champ_get(op.FP, &cp); printf("      op %d '%s' chamfer type %d d1 %.4f d2 %.4f b18 %d b19 %d picks %d/%d editable %d%s%s\n", k, op.name, cp.type, cp.d1, cp.d2, cp.b18, cp.b19, op.na, op.nb, can2, can2 ? "" : ": ", why2); }
                else { SldFilP fp; sld_filp_get(op.FP, &fp); printf("      op %d '%s' fillet type %d radius %.4f overflow %d mitered %d propagate %d picks %d/%d editable %d%s%s\n", k, op.name, fp.type, fp.radius, fp.overflow, fp.mitered, fp.propagate, op.na, op.nb, can2, can2 ? "" : ": ", why2);
                       for (int v = 0; v < op.nvr; v++) { printf("        vr edge %d:", v); for (int q = 0; q < op.vrk[v]; q++) { double a, b; memcpy(&a, &op.vra[v][q], 8); memcpy(&b, &op.vrb[v][q], 8); printf(" %.4f/%.4f", a, b); } printf("\n"); } }
                sld_op_free(&op); continue;
            }
            if (t2 == SLD_OP_REVOLVE || t2 == SLD_OP_REVOLVE_CUT || t2 == SLD_OP_REVOLVE_BOSS) {
                if (!pe_read_op(S, k, &op, w, sizeof w)) { printf("      op %d: %s\n", k, w); continue; }
                if (op.cls != SLD_CLS_REVOLVE) { printf("      op %d revolve: kept raw\n", k); sld_op_free(&op); continue; }
                int32_t pt; uint64_t axe; double pk, a0, a1; memcpy(&pt, op.RP, 4); memcpy(&axe, op.RP + 0x10, 8); memcpy(&pk, op.RP + 0x18, 8); memcpy(&a0, op.RP + 0x20, 8); memcpy(&a1, op.RP + 0x28, 8);
                char why2[300] = ""; int can2 = pe_can_edit(i, k, why2, sizeof why2);
                printf("      op %d '%s' revolve type %d P+0 %d axis %llx pick %.4f angles %.4f %.4f chains %d editable %d%s%s\n", k, op.name, t2, pt, (unsigned long long)axe, pk, a0 * 57.29577951308232, a1 * 57.29577951308232, op.nch, can2, can2 ? "" : ": ", why2);
                sld_op_free(&op); continue;
            }
            if (t2 >= SLD_OP_SWEEP_CUT && t2 <= SLD_OP_SWEEP) {
                if (!pe_read_op(S, k, &op, w, sizeof w)) { printf("      op %d: %s\n", k, w); continue; }
                char why2[300] = "", e2[200]; int can2 = pe_can_edit(i, k, why2, sizeof why2); OcsBody *b = S->xt_size ? ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), e2, sizeof e2) : NULL;
                printf("      op %d '%s' sweep type %d chains %d path %d dir %d volume %.3f editable %d%s%s\n", k, op.name, t2, op.nch, op.npath, op.path0, b ? ocs_volume(b) : 0.0, can2, can2 ? "" : ": ", why2);
                if (b) ocs_unref(b);
                sld_op_free(&op); continue;
            }
            if (t2 == SLD_OP_BOOL_REMOVE || t2 == SLD_OP_BOOL_COMMON || t2 == SLD_OP_BOOL_ADD || t2 == SLD_OP_SHELL || t2 == SLD_OP_DRAFT || t2 == SLD_OP_THICKEN || t2 == SLD_OP_PATTERN || pe_prim_kind(t2) >= 0) {   /* 10.12 */
                if (!pe_read_op(S, k, &op, w, sizeof w)) { printf("      op %d: %s\n", k, w); continue; }
                char why2[300] = ""; int can2 = pe_can_edit(i, k, why2, sizeof why2); printf("      op %d '%s' ", k, op.name);
                if (t2 == SLD_OP_SHELL) { SldShellP p; sld_shellp_get(op.FP, &p); printf("shell whole %d dir %d t1 %.4f t2 %.4f open faces %d", op.ex90, p.dir, p.t1, p.t2, op.na); }
                else if (t2 == SLD_OP_DRAFT) { SldDraftP p; sld_draftp_get(op.TP, &p); printf("draft type %d angle %.4f dir %.4f %.4f %.4f propagate %d reverse %d picks %d/%d", p.type, p.angle, p.dir[0], p.dir[1], p.dir[2], p.propagate, p.reverse, op.na, op.nb); }
                else if (op.cls == SLD_CLS_BOOL) { char e2[200]; OcsBody *b = S->xt_size ? ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), e2, sizeof e2) : NULL;   /* (the stored body's volume) */
                    printf("boolean type %d tools %d volume %.3f", t2, op.ntool, b ? ocs_volume(b) : 0.0); if (b) ocs_unref(b); }
                else if (t2 == SLD_OP_PATTERN) { int32_t p0, kd, ni; double v[3]; memcpy(&p0, op.PT, 4); memcpy(&kd, op.PT + 8, 4); memcpy(&ni, op.PT + 0x68, 4); memcpy(v, op.PT + 0x58, 16); memcpy(v + 2, op.PT + 0x70, 8);
                    printf("pattern of %s kind %d instances %d centre %.4f %.4f angle %.4f full %d limit %d reverse %d ops", p0 == 1 ? "ops" : "bodies", kd, ni, v[0], v[1], v[2], op.PT[0x78], op.PT[0x79], op.PT[0x7a]); for (int q = 0; q < op.npf; q++) printf(" %d", op.pf[q]);
                    printf(" removed %d tools %d", op.npx, op.ntool); }
                else if (t2 == SLD_OP_THICKEN) { int32_t d; double a, b; memcpy(&d, op.FP + 4, 4); memcpy(&a, op.FP + 8, 8); memcpy(&b, op.FP + 0x10, 8); printf("thicken direction %d t1 %.4f t2 %.4f", d, a, b); }
                else { double pv[16]; int kind; pe_prim_get(&op, &kind, pv); printf("primitive type %d org %.4f %.4f %.4f axis %.4f %.4f %.4f d", t2, pv[0], pv[1], pv[2], pv[3], pv[4], pv[5]); for (int q = 0; q < pe_prim_nd(kind) + (kind == 2); q++) printf(" %.4f", pv[9 + q]); }
                uint32_t h1 = 2166136261u; int dt = 0;
                for (size_t q = 0; q < S->ops_n; q++) {          /* an OK without a change leaves it as it was; without the DATE= of a Body op's XT header (the time it was written) */
                    if (q >= 5 && !memcmp(S->ops_raw + q - 5, "DATE=", 5)) dt = 1;
                    if (dt && S->ops_raw[q] == ';') dt = 0;
                    if (!dt) h1 = (h1 ^ S->ops_raw[q]) * 16777619u; }
                printf(" history %08x editable %d%s%s\n", h1, can2, can2 ? "" : ": ", why2); sld_op_free(&op); continue;
            }
            if (t2 != SLD_OP_EXTRUDE && t2 != SLD_OP_EXTRUDE_CUT && t2 != SLD_OP_EXTRUDE_BOSS) continue;
            if (!pe_read_op(S, k, &op, w, sizeof w)) { printf("      op %d: %s\n", k, w); continue; }
            SldExtP P; sld_extp_get(op.P, &P); char why[300] = ""; int can = pe_can_edit(i, k, why, sizeof why);
            printf("      op %d '%s' type %d method %d dist %.4f reverse %d both %d draft %d %.4f editable %d%s%s\n", k, op.name, P.type, P.method, P.dist, P.reverse, P.both, P.draft, P.draft_ang, can, can ? "" : ": ", why);
            sld_op_free(&op);
        }
    }
}
/* a new part (the buffers belong to the solids of the part they were made for): forget the records (ours) */
void pe_reset(void) {
    /* (the buffers are not freed here: the ones the solids held went with the part (mcam_free); the others are left - ours, a small leak per part
       rather than tracking which side each solid held) */
    free(pe_tx); pe_tx = NULL; npe_tx = 0; memset(pe_cache, 0, sizeof pe_cache); pv_si = -1; pv_xt = NULL;
}

/* SPE-2 item 1: a stored Constant Fillet / Chamfer op (formats/solid_history.md 10.3) */
/* the body before op K (the stored history replayed up to it, names checked) and the replay to resolve the op's stored picks; NULL + why */
OcsBody *pe_body_before(int si, int k, SldNames **np, char *why, size_t wn) {
    const Solid *S = &F.solids[si]; char w[300] = "";
    SldNames *N = sld_names_make_raw(&F, S, S->ops_raw, S->ops_n, k, 1, w, sizeof w);
    if (!N) { snprintf(why, wn, "the history before the op does not replay (%s)", w); return NULL; }
    OcsBody *b = sld_names_body(N); if (!b) { sld_names_free(N); snprintf(why, wn, "no body before the op"); return NULL; }
    *np = N; return b;
}
/* the stored op's values for the panel: fillet radius / overflow / mitered / propagate, chamfer type / d1 / d2 / +0x18 / +0x19 (solid_chamfer.md 1;
   the +0x18 / +0x19 -> mitered / propagate mapping is cui_sldsave.c's [ASSUMED]); and its picks: list A (faces) / list B (edges) record ids + box
   centres, op+0x90 the whole body */
int pe_fl_read(int si, int k, int *cham, double *radius, double *d2, int *overflow, int *mitered, int *propagate, char *name, size_t nn,
               int *whole, int *na, uint64_t **ida, double (**pta)[3], int *nb, uint64_t **idb, double (**ptb)[3], char *why, size_t wn) {
    const Solid *S = &F.solids[si]; SldOp op;
    if (!pe_read_op(S, k, &op, why, wn)) return 0;
    if (op.cls == SLD_CLS_CHAMFER) { SldChamP cp; sld_champ_get(op.FP, &cp); *cham = cp.type + 1; *radius = cp.d1; *d2 = cp.d2; *overflow = 0; *mitered = cp.b18; *propagate = cp.b19; }
    else if (op.cls == SLD_CLS_SHELL) { SldShellP sp; sld_shellp_get(op.FP, &sp); *cham = FL_SHELL; *radius = sp.t1; *d2 = sp.t2; *overflow = sp.dir; *mitered = 0; *propagate = 1; }
    else if (op.cls == SLD_CLS_BOOL) { *cham = FL_BOOL; *radius = *d2 = 0; *overflow = op.type == SLD_OP_BOOL_REMOVE ? 1 : op.type == SLD_OP_BOOL_COMMON ? 2 : 0; *mitered = *propagate = 0; }   /* FUN_180276e70 */
    else if (op.cls == SLD_CLS_PATTERN) {                /* FUN_180283f70: SolidPatternWithUI(op+0xf0 = P, ..); circular: centre +0x58 / +0x60, instances +0x68, angle +0x70, full +0x78, limit +0x79, reverse +0x7a */
        int32_t ni, ty; memcpy(&ni, op.PT + 0x68, 4); memcpy(&ty, op.PT + 4, 4); *cham = FL_PATC; *radius = *d2 = 0; *overflow = ty == 1; *mitered = 0; *propagate = 1;
        memset(fl_pat, 0, sizeof fl_pat); fl_pat[0] = ni; memcpy(&fl_pat[1], op.PT + 0x58, 16); memcpy(&fl_pat[3], op.PT + 0x70, 8); fl_pat[4] = op.PT[0x78] != 0; fl_pat[6] = (op.PT[0x7a] ? 1 : 0) | (op.PT[0x79] ? 2 : 0); }
    else if (op.cls == SLD_CLS_DRAFT) { SldDraftP dp; sld_draftp_get(op.TP, &dp); *cham = FL_DRAFT; *radius = dp.angle; *d2 = 0; *overflow = 0; *mitered = 0; *propagate = dp.propagate; }
    else { SldFilP fp; sld_filp_get(op.FP, &fp); *cham = 0; *radius = fp.radius; *d2 = 0; *overflow = fp.overflow; *mitered = fp.mitered; *propagate = fp.propagate; }
    snprintf(name, nn, "%s", pe_opname(&op)); *whole = op.ex90;
    *na = op.na; *ida = malloc(sizeof(uint64_t) * (op.na + 1)); *pta = malloc(sizeof(double) * 3 * (op.na + 1));
    memcpy(*ida, op.ida, sizeof(uint64_t) * op.na); memcpy(*pta, op.pta, sizeof(double) * 3 * op.na);
    *nb = op.nb; *idb = malloc(sizeof(uint64_t) * (op.nb + 1)); *ptb = malloc(sizeof(double) * 3 * (op.nb + 1));
    memcpy(*idb, op.idb, sizeof(uint64_t) * op.nb); memcpy(*ptb, op.ptb, sizeof(double) * 3 * op.nb);
    sld_op_free(&op); return 1;
}
/* the ops block with the edited op's FP from the panel values (the padding as stored); NULL + why */
static uint8_t *pe_fl_patch(int si, int k, int cham, double radius, double d2, int overflow, int mitered, int propagate, size_t *n, char *why, size_t wn) {
    const Solid *S = &F.solids[si]; SldOp op;
    if (!pe_read_op(S, k, &op, why, wn)) return NULL;
    uint8_t np[0x20]; memcpy(np, op.FP, sizeof np); size_t len;
    if (op.cls == SLD_CLS_CHAMFER) { SldChamP cp; sld_champ_get(op.FP, &cp); cp.type = cham - 1; cp.d1 = radius; cp.d2 = d2; cp.b18 = mitered; cp.b19 = propagate; sld_champ_put(np, &cp); len = 0x20; }
    else { SldFilP fp; sld_filp_get(op.FP, &fp); fp.radius = radius; fp.overflow = overflow; fp.mitered = mitered; fp.propagate = propagate; sld_filp_put(np, &fp); len = 0x18; }
    size_t at = S->ops[k].off + op.p_off; sld_op_free(&op);
    if (at + len > S->ops_n) { snprintf(why, wn, "the op's P is outside its history block"); return NULL; }
    uint8_t *b = malloc(S->ops_n); memcpy(b, S->ops_raw, S->ops_n); memcpy(b + at, np, len);
    *n = S->ops_n; return b;
}
/* SPE-3 (1): op K of S rewritten as OP (sld_op_write) and spliced into a copy of S's ops block (its type / size / bytes; the other ops and the
   header as stored); NULL + why */
static uint8_t *pe_splice_op(const Solid *S, int k, const SldOp *op, size_t *n, char *why, size_t wn) {
    size_t bn = 0; uint8_t *body = sld_op_write(op, &bn);
    if (!body) { snprintf(why, wn, "the op is not writable"); return NULL; }
    const SolidOp *so = &S->ops[k]; size_t head = so->off - 8, tail = so->off + so->size;
    if (tail > S->ops_n) { free(body); snprintf(why, wn, "the op is outside its history block"); return NULL; }
    *n = head + 8 + bn + (S->ops_n - tail);
    uint8_t *b = malloc(*n); memcpy(b, S->ops_raw, head);
    uint32_t t = (uint32_t)op->type, z = (uint32_t)bn; memcpy(b + head, &t, 4); memcpy(b + head + 4, &z, 4);
    memcpy(b + head + 8, body, bn); memcpy(b + head + 8 + bn, S->ops_raw + tail, S->ops_n - tail);
    free(body); return b;
}
/* SPE-3 (1): the fillet / chamfer op with new picks (Add / Reselect on the body before the op): as sld_fillet stores them (McSldEntOp lists:
   per picked face / edge the record naming it - its mcEptrPtr - and its box centre ps_get_bbox_center, FUN_180275980; op+0x90 the whole body;
   a chamfer's per-edge side byte = Switch All Reference Faces, as cui_sldsave.c writes a new chamfer); NA < 0 keeps the stored lists */
static uint8_t *pe_fl_patch2(int si, int k, int cham, double radius, double d2, int overflow, int mitered, int propagate,
                             int whole, int na, const uint64_t *ida, const double (*pta)[3], int nb, const uint64_t *idb, const double (*ptb)[3], int flip,
                             size_t *n, char *why, size_t wn) {
    const Solid *S = &F.solids[si]; SldOp op;
    if (!pe_read_op(S, k, &op, why, wn)) return NULL;
    if (op.cls == SLD_CLS_CHAMFER) { SldChamP cp; sld_champ_get(op.FP, &cp); cp.type = cham - 1; cp.d1 = radius; cp.d2 = d2; cp.b18 = mitered; cp.b19 = propagate; sld_champ_put(op.FP, &cp); }
    else { SldFilP fp; sld_filp_get(op.FP, &fp); fp.radius = radius; fp.overflow = overflow; fp.mitered = mitered; fp.propagate = propagate; sld_filp_put(op.FP, &fp); }
    if (na >= 0) {
        free(op.ida); free(op.pta); free(op.idb); free(op.ptb); free(op.bfl);
        op.ex90 = whole ? 1 : 0;
        op.na = whole ? 0 : na; op.ida = calloc(op.na + 1, 8); op.pta = calloc(op.na + 1, sizeof *op.pta);
        op.nb = whole ? 0 : nb; op.idb = calloc(op.nb + 1, 8); op.ptb = calloc(op.nb + 1, sizeof *op.ptb); op.bfl = calloc(op.nb + 1, 1);
        for (int i = 0; i < op.na; i++) { op.ida[i] = ida[i]; memcpy(op.pta[i], pta[i], sizeof op.pta[i]); }
        for (int i = 0; i < op.nb; i++) { op.idb[i] = idb[i]; memcpy(op.ptb[i], ptb[i], sizeof op.ptb[i]); }
        if (op.cls == SLD_CLS_CHAMFER) { op.exc0 = op.nb > 0; for (int i = 0; i < op.nb; i++) op.bfl[i] = flip ? 1 : 0; }
    }
    uint8_t *b = pe_splice_op(S, k, &op, n, why, wn); sld_op_free(&op); return b;
}
int pe_fl_apply2(int commit, int cham, double radius, double d2, int overflow, int mitered, int propagate,
                 int whole, int na, const uint64_t *ida, const double (*pta)[3], int nb, const uint64_t *idb, const double (*ptb)[3], int flip, char *why, size_t wn) {
    int si = ex_pe_si; if (si < 0) return 0;
    if (commit) pe_preview_end();
    size_t rn = 0; uint8_t *raw = pe_fl_patch2(si, ex_pe_op, cham, radius, d2, overflow, mitered, propagate, whole, na, ida, pta, nb, idb, ptb, flip, &rn, why, wn);
    if (!raw) return 0;
    return commit ? pe_commit_raw(si, raw, rn, why, wn) : pe_preview_raw(si, raw, rn, why, wn);
}
/* SPE-3 (2): the stored op ex_pe_op read, FILL (the fillet panel, cui_fillet.c) writes the panel's values / items / picks into it, the op spliced
   back (sld_op_write) and previewed (commit 0) / committed (commit 1). 2 = the op came out byte for byte as stored (nothing to rebuild) */
/* sld-xform-edit (formats/solid_xform.md 6): a NEW Constant Fillet / Chamfer on a part solid (ex_pe_op == its op count). Mastercam: sld_fillet / sld_chamfer
   with no op (the new-op path, formats/solid_fillet.md 6.2) - a new SldFilletOp / SldChamferOp appended to the solid's history (McOpsFile add, the op id the
   next one), its picks the records naming the picked faces / edges (mcEptrPtr) + their box centres, and the solid regenerated (FUN_18026b6b0: the new op's
   names made by its regen). Here: the op made as cui_sldsave.c makes a new one (base +0x40 / +0x41 = 0 / 12, the solid's eptr), filled by the panel (FILL),
   appended to a copy of the block (count + 1, the position + 1 when it was at the end), and replayed by pe_commit_raw / pe_preview_raw (pe_regen: the
   replay's own records for the new op, sld_names_rewrite) */
extern int fl_cham;
static int pe_new_blend(const Solid *S, SldOp *op, char *why, size_t wn) {
    memset(op, 0, sizeof *op);
    if (fl_cham < 0 || fl_cham > 3) { snprintf(why, wn, "only a Constant Fillet or a Chamfer is added to a part solid here (NOT PORTED: the others)"); return 0; }
    op->type = fl_cham ? SLD_OP_CHAMFER : SLD_OP_FILLET; op->cls = fl_cham ? SLD_CLS_CHAMFER : SLD_CLS_FILLET;
    snprintf(op->name, sizeof op->name, "%s", fl_cham == 1 ? "One Distance Chamfer" : fl_cham == 2 ? "Two Distance Chamfer" : fl_cham == 3 ? "Distance and Angle Chamfer" : "Constant Radius Fillet");
    { SldOp l; if (!S->nops || !pe_read_op(S, S->nops - 1, &l, why, wn)) return 0; op->fver = l.fver; op->ver = l.ver; sld_op_free(&l); }   /* the file / op version as the solid's last op (one McOpsFile) */
    op->x40 = 0; op->x41 = 12;
    uint32_t id = 0; for (int i = 0; i < S->nops; i++) if ((uint32_t)S->ops[i].id >= id) id = (uint32_t)S->ops[i].id + 1; op->id = id;
    if (S->ops_n >= 18) memcpy(&op->solid_eptr, S->ops_raw + 10, 8);
    op->e1 = calloc(1, sizeof *op->e1); op->e2 = calloc(1, sizeof *op->e2); op->p3 = calloc(1, 8);
    op->ida = calloc(1, 8); op->pta = calloc(1, sizeof *op->pta); op->idb = calloc(1, 8); op->ptb = calloc(1, sizeof *op->ptb); op->bfl = calloc(1, 1);
    op->r48 = calloc(1, 1); op->r60 = calloc(1, 1);
    return 1;
}
static uint8_t *pe_append_op(const Solid *S, const SldOp *op, size_t *n, char *why, size_t wn) {
    pe_new_regen = pe_new_regen_of(S);
    size_t bn = 0; uint8_t *body = sld_op_write(op, &bn);
    if (!body) { snprintf(why, wn, "the op is not writable"); return NULL; }
    if (S->ops_n < 22) { free(body); snprintf(why, wn, "no history block"); return NULL; }
    *n = S->ops_n + 8 + bn; uint8_t *b = malloc(*n); memcpy(b, S->ops_raw, S->ops_n);
    uint32_t t = (uint32_t)op->type, z = (uint32_t)bn, cnt, pos; memcpy(b + S->ops_n, &t, 4); memcpy(b + S->ops_n + 4, &z, 4); memcpy(b + S->ops_n + 8, body, bn);
    memcpy(&cnt, b + 18, 4); memcpy(&pos, b + 6, 4); if (pos == cnt) pos++; cnt++; memcpy(b + 18, &cnt, 4); memcpy(b + 6, &pos, 4);
    free(body); return b;
}
int pe_fl_apply_cb(int commit, int (*fill)(SldOp *op, char *why, size_t wn), char *why, size_t wn) {
    int si = ex_pe_si; if (si < 0) return 0;
    const Solid *S = &F.solids[si]; SldOp op; int app = ex_pe_op == S->nops;
    if (app ? !pe_new_blend(S, &op, why, wn) : !pe_read_op(S, ex_pe_op, &op, why, wn)) return 0;
    if (!fill(&op, why, wn)) { sld_op_free(&op); return 0; }
    size_t rn = 0; uint8_t *raw = app ? pe_append_op(S, &op, &rn, why, wn) : pe_splice_op(S, ex_pe_op, &op, &rn, why, wn); sld_op_free(&op);
    if (!raw) return 0;
    if (rn == S->ops_n && !memcmp(raw, S->ops_raw, rn)) { free(raw); if (commit) pe_preview_end(); return 2; }
    if (commit) pe_preview_end();
    return commit ? pe_commit_raw(si, raw, rn, why, wn) : pe_preview_raw(si, raw, rn, why, wn);
}
/* ---- sld-next: Solids > Modify > Thicken on a sheet solid (formats/solid_thicken.md 4). sld_do_thicken 0x18016b540: SolidsThickenApp (ctor
   FUN_18016bfa0) -> sld_new_thicken 0x18016b1e0 -> sld_thicken(body, P, name, NULL, 0x1c, false) 0x18016b250: PK_BODY_ask_type must be a sheet
   (0x15e2, else nothing); the solid's McOpsFile (sld_get_opfile); ps_thicken_sheet_op(new op id FUN_180268fd0, body, front, back, 0x1c); then a new
   SldThickenOp (FUN_18028c0b0, 0xb0 bytes) with the name (FUN_180265610), the id (FUN_1802654e0), +0x18 = the solid, P copied to op+0x90 (0x20
   bytes), its records from the tracking (FUN_180265420 / FUN_1802656b0) and added to the history (FUN_180262b50) - the same solid entity, one op
   more. Here: the op appended to the part solid's history block (as pe_new_blend / pe_append_op for a Fillet) and the history replayed with the
   names (pe_commit_raw -> pe_regen: the new op's records are the replay's own, sld_names_rewrite - as SXE-5). A sheet kept as an imported-style
   brick (Solid.brep: From Surfaces / Remove Faces / an import) is first given its brick history (pe_brick_hist), i.e. what the save writes for it. */

/* an imported-style brick (Solid.brep) as the solid the save would write (mcam_saveops.c's imported path, formats/solid_import_save.md 4): one
   SldBodyOp = the body's own XT copy with CNC/mcEntinfoPtr (FUN_18026fa70) and the records of ps_import_solid (FUN_1802656b0: one per edge, then
   one per face, kind 0 / 0x34, ids 0x30 apart); the solid's XT = the body. The solid becomes a history solid made here (Solid.xnew: saved through
   cui_sldsave.c add_xformed, its history replayed again) */
int pe_brick_hist(int si, char *why, size_t wn) {
    Solid *S = &F.solids[si];
    if (!S->brep) return 1;
    OcsBody *b = ocs_from_brep(S->brep, S->brep_n); if (!b) { snprintf(why, wn, "the solid's BRep cannot be read"); return 0; }
    int ver = F.major >= 0x13 ? 0x1c : 0x1a, pk = ver >= 0x1c ? 28 : 27;   /* sld_save_solids' table (mcam_saveops.c: 0x13 -> 0x1c / Parasolid 28, X9 0x12 -> 0x1a / 27) */
    double scale = mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4;
    char key[80], bkey[90], e[300] = ""; snprintf(key, sizeof key, "%s", S->name); snprintf(bkey, sizeof bkey, "%s_bo", key);
    int ne = 0, nf = 0, ne2 = -1, nf2 = -1; size_t xn = 0, bn = 0;
    uint8_t *xt = ocs_xt_ex(b, scale, pk, key, NULL, 0, &xn, &ne, &nf, e, sizeof e);
    uint8_t *bx = xt ? ocs_xt_ex(b, scale, pk, bkey, NULL, 1, &bn, &ne2, &nf2, e, sizeof e) : NULL;
    ocs_unref(b);
    if (!bx || ne != ne2 || nf != nf2) { free(xt); free(bx); snprintf(why, wn, "the solid's XT is not written (%s)", e[0] ? e : "the body op's copy differs"); return 0; }
    SldOp op; memset(&op, 0, sizeof op);
    op.type = SLD_OP_BODY; op.cls = SLD_CLS_BODY; op.name[0] = 0; op.id = 0; op.x40 = 0; op.x41 = 0x0c; op.fver = ver; op.ver = ver;   /* mc_create_body_op 0x18002b610 */
    op.bxt = bx; op.nbxt = bn;
    op.n1 = ne + nf; op.e1 = calloc((size_t)op.n1 + 1, sizeof *op.e1);
    for (int i = 0; i < op.n1; i++) { op.e1[i].id = 0x10000000ull + 0x30ull * (uint64_t)i; op.e1[i].kind = i < ne ? 0 : 0x34; }
    op.e2 = calloc(1, sizeof *op.e2); op.p3 = calloc(1, 8);
    op.ida = calloc(1, 8); op.pta = calloc(1, sizeof *op.pta); op.idb = calloc(1, 8); op.ptb = calloc(1, sizeof *op.ptb); op.bfl = calloc(1, 1);
    op.r48 = calloc(1, 1); op.r60 = calloc(1, 1);
    SldOpsHdr h = { 0, 1, 0, 1, 0 };
    size_t rn = 0; uint8_t *raw = sld_opsfile_write(&h, &op, 1, &rn);
    sld_op_free(&op);
    if (!raw) { free(xt); snprintf(why, wn, "the brick's history is not writable"); return 0; }
    free(S->brep); S->brep = NULL; S->brep_n = 0;
    S->xt = xt; S->xt_size = xn; S->ops_raw = raw; S->ops_n = rn; S->ver = ver; S->xnew = 1; S->vfile = 1; S->expanded = 1;
    mcam_solid_reindex(S, ver);
    return 1;
}
/* the SLD_THICKEN_PARAMS of a new op: +0 1 (the app's ctor sets app+0x2bf0 = 1), +4 direction (0 Direction 1, 1 Direction 2, 2 Both), +8 Direction 1
   thickness, +0x10 Direction 2 thickness, +0x18 0 (solid_thicken.md 1) */
static int pe_thicken1(int si, int dir, double t1, double t2, const char *name, char *why, size_t wn) {
    Solid *S = &F.solids[si];
    if (!S->hist_ok || !S->nops) { snprintf(why, wn, "its history is not readable here (ops version 0x19 or later)"); return 0; }
    SldOp op; memset(&op, 0, sizeof op);
    op.type = SLD_OP_THICKEN; op.cls = SLD_CLS_THICKEN;
    snprintf(op.name, sizeof op.name, "%s", name && name[0] ? name : "Thicken");   /* sld 722 */
    { SldOp l; if (!pe_read_op(S, S->nops - 1, &l, why, wn)) return 0; op.fver = l.fver; op.ver = l.ver; sld_op_free(&l); }
    op.x40 = 0; op.x41 = 12;
    uint32_t id = 0; for (int i = 0; i < S->nops; i++) if ((uint32_t)S->ops[i].id >= id) id = (uint32_t)S->ops[i].id + 1; op.id = id;   /* FUN_180268fd0 */
    if (S->ops_n >= 18) memcpy(&op.solid_eptr, S->ops_raw + 10, 8);
    op.FP[0] = 1; memcpy(op.FP + 4, &dir, 4); memcpy(op.FP + 8, &t1, 8); memcpy(op.FP + 0x10, &t2, 8);
    op.e1 = calloc(1, sizeof *op.e1); op.e2 = calloc(1, sizeof *op.e2); op.p3 = calloc(1, 8);
    op.ida = calloc(1, 8); op.pta = calloc(1, sizeof *op.pta); op.idb = calloc(1, 8); op.ptb = calloc(1, sizeof *op.ptb); op.bfl = calloc(1, 1);
    op.r48 = calloc(1, 1); op.r60 = calloc(1, 1);
    size_t rn = 0; uint8_t *raw = pe_append_op(S, &op, &rn, why, wn); sld_op_free(&op);
    if (!raw) return 0;
    return pe_commit_raw(si, raw, rn, why, wn);
}
/* (ours) a brick given its history for the Thicken and then refused goes back to the brick it was (the Thicken changes nothing then); after an OK
   the undo step (U_PEDIT) goes back to the brick's one-op history - the same solid as saved (formats/solid_thicken.md 4) */
int pe_thicken(int si, int dir, double t1, double t2, const char *name, char *why, size_t wn) {
    if (si < 0 || si >= F.nsolids || F.solids[si].deleted) { snprintf(why, wn, "no such solid"); return 0; }
    Solid *S = &F.solids[si];
    if (!S->brep && !S->xt) { snprintf(why, wn, "no such solid"); return 0; }
    Solid old = *S; uint8_t *ob = NULL;
    if (S->brep) { ob = malloc(S->brep_n ? S->brep_n : 1); memcpy(ob, S->brep, S->brep_n); if (!pe_brick_hist(si, why, wn)) { free(ob); return 0; } }
    if (pe_thicken1(si, dir, t1, t2, name, why, wn)) { free(ob); return 1; }
    if (ob) {
        S = &F.solids[si]; free(S->xt); free(S->ops_raw); free(S->ops);
        S->xt = NULL; S->xt_size = 0; S->ops_raw = NULL; S->ops_n = 0; S->ops = NULL; S->nops = 0; S->hist_ok = 0;
        S->brep = ob; S->brep_n = old.brep_n; S->ver = old.ver; S->xnew = old.xnew; S->expanded = old.expanded;
    }
    return 0;
}
/* the tool solids of a stored Boolean, each from its own history (by its eptr in the ops header); 0 + why */
int pe_bool_tools(const SldOp *op, OcsBody **tb, int max, int *nt, char *why, size_t wn) {
    *nt = 0;
    for (int i = 0; i < op->ntool; i++) {
        const Solid *T = NULL; for (int s = 0; s < F.nsolids && !T; s++) { const Solid *q = &F.solids[s]; uint64_t e; if (q->deleted || !q->ops_raw || q->ops_n < 18) continue; memcpy(&e, q->ops_raw + 10, 8); if (e == op->tool[i]) T = q; }
        char w[300] = ""; SldNames *N = T && i < max ? sld_names_make_raw(&F, T, T->ops_raw, T->ops_n, -1, 1, w, sizeof w) : NULL; OcsBody *b = N ? sld_names_body(N) : NULL; sld_names_free(N);
        if (!b) { for (int j = 0; j < *nt; j++) ocs_unref(tb[j]); *nt = 0; snprintf(why, wn, "tool body %d of the Boolean: %s", i + 1, T ? w : "its solid is not in the part"); return 0; }
        tb[(*nt)++] = b;
    }
    return 1;
}
int pe_read_stored_op(int si, int k, SldOp *op, char *why, size_t wn) { return si >= 0 && si < F.nsolids && pe_read_op(&F.solids[si], k, op, why, wn); }
/* the fillet panel's preview (commit 0) / OK (commit 1) of the edited op ex_pe_si / ex_pe_op */
int pe_fl_apply(int commit, int cham, double radius, double d2, int overflow, int mitered, int propagate, char *why, size_t wn) {
    int si = ex_pe_si; if (si < 0) return 0;
    if (commit) pe_preview_end();
    size_t rn = 0; uint8_t *raw = pe_fl_patch(si, ex_pe_op, cham, radius, d2, overflow, mitered, propagate, &rn, why, wn); if (!raw) return 0;
    return commit ? pe_commit_raw(si, raw, rn, why, wn) : pe_preview_raw(si, raw, rn, why, wn);
}

/* a stored SldPrimitiveOp (slot 27 FUN_1802878a0 -> sld_modify_primitive -> modify_sld_*): its P <-> the session primitive's pv (cui_sldsave.c
   build_prim_op, formats/solid_primitive_save.md 1): origin, A, ref, the numbers; pv[14] < 0 = C is not on A x ref's side (a negated axis) */
static int pe_prim_kind(int t) { return t == SLD_OP_PRIM_BLOCK ? 0 : t == SLD_OP_PRIM_CYL ? 1 : t == SLD_OP_PRIM_SPHERE ? 2 : t == SLD_OP_PRIM_CONE ? 3 : t == SLD_OP_PRIM_TORUS ? 4 : -1; }
static const int PP_VEC[2] = { 0x20, 0x28 };             /* A; ref +0x18, C +0x30 after it (the sphere's after its radius at +0x20) */
static int pe_prim_nd(int kind) { return kind == 0 ? 3 : kind == 3 ? 5 : kind == 2 ? 2 : 4; }
static void pe_prim_get(const SldOp *op, int *kind, double pv[16]) {
    memset(pv, 0, 16 * sizeof(double)); *kind = pe_prim_kind(op->type); int sp = *kind == 2, v = PP_VEC[sp]; double C[3];
    memcpy(pv, op->PP + 8, 24); memcpy(pv + 3, op->PP + v, 24); memcpy(pv + 6, op->PP + v + 0x18, 24); memcpy(C, op->PP + v + 0x30, 24);
    if (sp) memcpy(pv + 9, op->PP + 0x20, 8);
    memcpy(pv + 9 + sp, op->PP + (sp ? 0x70 : 0x68), 8 * (size_t)pe_prim_nd(*kind));
    double x[3] = { pv[4] * pv[8] - pv[5] * pv[7], pv[5] * pv[6] - pv[3] * pv[8], pv[3] * pv[7] - pv[4] * pv[6] };
    if (x[0] * C[0] + x[1] * C[1] + x[2] * C[2] < 0) pv[14] = -1;
}
static const double *pe_pv;   /* the primitive panels have no Name box: FUN_1802878a0 reads the name (FUN_180263c40) and stores it back */
static void pe_prim_put(uint8_t *p, const double *v, int n) {   /* ours: a value the panel gives back unchanged (to its rounding, 1e-12) keeps its stored bytes */
    for (int i = 0; i < n; i++) { double o; memcpy(&o, p + 8 * i, 8); if (!(fabs(o - v[i]) <= 1e-12 * (1 + fabs(o)))) memcpy(p + 8 * i, &v[i], 8); }
}
static int pe_prim_fill(SldOp *op, char *why, size_t wn) {
    (void)why; (void)wn; if (!op->name[0]) snprintf(op->name, sizeof op->name, "%s", pe_opname(op));   /* (never onto itself) */
    const double *pv = pe_pv; int kind = pe_prim_kind(op->type), sp = kind == 2, v = PP_VEC[sp];
    double s = pv[14] < 0 ? -1 : 1, C[3] = { s * (pv[4] * pv[8] - pv[5] * pv[7]), s * (pv[5] * pv[6] - pv[3] * pv[8]), s * (pv[3] * pv[7] - pv[4] * pv[6]) };
    double l = sqrt(C[0] * C[0] + C[1] * C[1] + C[2] * C[2]); if (l > 0) for (int i = 0; i < 3; i++) C[i] = C[i] / l + 0.0;
    pe_prim_put(op->PP + 8, pv, 3); pe_prim_put(op->PP + v, pv + 3, 3); pe_prim_put(op->PP + v + 0x18, pv + 6, 3); pe_prim_put(op->PP + v + 0x30, C, 3);
    if (sp) pe_prim_put(op->PP + 0x20, pv + 9, 1);
    pe_prim_put(op->PP + (sp ? 0x70 : 0x68), pv + 9 + sp, pe_prim_nd(kind));
    return 1;
}
int pe_prim_apply(const double pv[16], char *why, size_t wn) { pe_pv = pv; return pe_fl_apply_cb(1, pe_prim_fill, why, wn); }

/* Edit Parameters / double-click on op K of part solid SI: the Extrude command on the op (ex_edit's path, ex_edit_idx = EX_PE_IDX) */
int pe_start(int si, int k) {
    char why[400] = "";
    if (ex_mode || fl_mode) return 0;
    if (!pe_can_edit(si, k, why, sizeof why)) { cui_message("Edit Parameters", why); return 0; }
    int t = F.solids[si].ops[k].type;
    if (t == SLD_OP_THICKEN || pe_prim_kind(t) >= 0) {
        SldOp op; if (!pe_read_op(&F.solids[si], k, &op, why, sizeof why)) { cui_message("Edit Parameters", "%s", why); return 0; }
        int ok;
        if (t == SLD_OP_THICKEN) { int32_t d; double t1, t2; memcpy(&d, op.FP + 4, 4); memcpy(&t1, op.FP + 8, 8); memcpy(&t2, op.FP + 0x10, 8); ok = mpp_thk_edit(si, k, pe_opname(&op), d, t1, t2); }
        else { double pv[16]; int kind; pe_prim_get(&op, &kind, pv); ok = geo_prim_edit_op(si, k, kind, pv); }
        sld_op_free(&op); return ok;
    }
    if (t == SLD_OP_FILLET || t == SLD_OP_CHAMFER || t == SLD_OP_FXF || t == SLD_OP_SHELL || t == SLD_OP_DRAFT || t == SLD_OP_BOOL_REMOVE || t == SLD_OP_BOOL_COMMON || t == SLD_OP_BOOL_ADD || t == SLD_OP_PATTERN) {   /* SldFilletOp / SldChamferOp slot 27 -> the fillet / chamfer command (cui_fillet.c) */
        ex_pe_si = si; ex_pe_op = k;
        if (!fl_edit_part(si, k, why, sizeof why)) { ex_pe_si = ex_pe_op = -1; cui_message("Edit Parameters", why); return 0; }
        return fl_mode;
    }
    ExFeat f; if (!pe_feat(si, k, &f, why, sizeof why)) { cui_message("Edit Parameters", why); return 0; }
    if (ex_pe_f.ch) { for (int c = 0; c < ex_pe_f.nch; c++) cam_chain_free(&ex_pe_f.ch[c]); free(ex_pe_f.ch); free(ex_pe_f.cdir); }
    ex_pe_f = f; ex_pe_si = si; ex_pe_op = k;
    ex_edit_feat_load(&ex_pe_f, EX_PE_IDX);
    return ex_mode;
}
