/* cui_opdrag.c - drag and drop in the Toolpaths manager: operations and groups, with the left or the right button, and the menu Move
   before / Move after / Copy before / Copy after / Cancel (formats/opmanager_menu.md "Drag and drop"). Decoded from mastercam.dll
   COpMgrTree / COpMgrDrop (decomp/opman_tree_all.c, line numbers "l." below) and mccore; the front end sends the mouse
   (viewer-qt/src/managers.cpp), the rules and the drop are here.
   Drops into another machine group: Mastercam's checks and changes in cui_opxmach.c. Not ported (refused with a message or not draggable, never half done): Make subgroup / nested groups, the rows under an op and the Properties rows, the insert arrow. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "core_ui.h"
#include "../mcam_saveops.h"

typedef struct { int kind, op; int32_t gid; } OdRow;       /* OPDRAG_OP: tree op index; OPDRAG_TPG / OPDRAG_MACH: the group's id */
static struct { int on, right; OdRow src, tgt; } od;

static int od_camop(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
static int od_grp(int32_t id) { for (int i = 0; loaded && F.lgrp && i < F.nlgrp; i++) if (F.lgrp[i].id == id) return i; return -1; }
static int od_locked(int32_t id) { int k = od_grp(id); return k >= 0 && F.lgrp[k].lock; }    /* op_group +0x1ab8 */
/* the group a row without an id stands for (the tree of one machine group with one toolpath group) */
static int32_t od_gid(int kind, int32_t gid) {
    if (gid > 0) return gid;
    if (kind == OPDRAG_MACH) return F.grp_id;
    for (int i = 0; F.lgrp && i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent > 0) return F.lgrp[i].id;
    return 0;
}
static int32_t od_mach(const OdRow *r) { return r->kind == OPDRAG_OP ? cui_mg_op_machine(r->op) : r->kind == OPDRAG_MACH ? r->gid : mcam_mgroup_parent(&F, r->gid); }

/* COpMgrTree::OnBegindrag @180360580 (l.19629; OnBeginrdrag @180360d80 l.19938 does the same): not for the Design product (product bits & 6)
   and not from the toolpath row (-6). An op: no operation selected - the dragged one is selected; a selection the dragged op is not in -
   the FIRST selected op becomes the dragged item (l.19705-19722: the selection is what moves, not the op under the mouse). 1 = dragging */
int opdrag_begin(int kind, int op, int gid, int right) {
    memset(&od, 0, sizeof od);
    if (!loaded || prod_design() || (kind != OPDRAG_OP && kind != OPDRAG_TPG && kind != OPDRAG_MACH)) return 0;
    if (kind == OPDRAG_OP) {
        if (op < 0 || op >= F.nops) return 0;
        if (!op_nselected()) op_click(op, 0, 0);
        if (!op_selected(op)) for (op = 0; op < F.nops && !op_selected(op); op++) { }
        if (op >= F.nops) return 0;
    } else if (!(gid = od_gid(kind, gid))) return 0;
    od.on = 1; od.right = right != 0; od.src = (OdRow){ kind, kind == OPDRAG_OP ? op : -1, kind == OPDRAG_OP ? 0 : gid };
    return 1;
}
int opdrag_active(void) { return od.on; }
int opdrag_count(void) { return !od.on ? 0 : od.src.kind == OPDRAG_OP ? op_nselected() : 1; }   /* (the drag image: image 0x12 for more than one op) */
int opdrag_item(void) { return od.on && od.src.kind == OPDRAG_OP ? od.src.op : -1; }
void opdrag_end(void) { memset(&od, 0, sizeof od); }                                            /* InitDragInfo @18035f5a0 (l.18093) */

static int od_same(const OdRow *a, const OdRow *b) { return a->kind == b->kind && (a->kind == OPDRAG_OP ? a->op == b->op : a->gid == b->gid); }
/* COpMgrTree::CanDropOnItem @1803523d0 (l.10485) for an operation (default:, l.10682-10720) and a group (-1) */
static int od_can(const OdRow *t) {
    if (!od.right && od_same(&od.src, t)) return 0;                  /* l.10565: the left button never drops an item on itself */
    if (od.src.kind == OPDRAG_OP) {
        if (!od.right) for (int i = 0; i < F.nops; i++) if (op_selected(i) && od_locked(cui_mg_op_group(i))) return 0;   /* OpsInLockedGroup */
        if (t->kind == OPDRAG_OP) return !od_locked(cui_mg_op_group(t->op));
        return t->kind == OPDRAG_TPG && !od_locked(t->gid);          /* a group with a parent (+0x10c > 0): never a machine group */
    }
    if (t->kind == OPDRAG_OP) return 0;                              /* a group only onto a group */
    if (od.src.kind == OPDRAG_MACH) return t->kind == OPDRAG_MACH;
    for (int32_t g = t->gid, hop = 0; g > 0 && hop < 32; hop++) {    /* not into itself (its own row: the right button, above) */
        int k = od_grp(g); if (k < 0) break;
        if (g == od.src.gid && g != t->gid) return 0;
        g = F.lgrp[k].parent;
    }
    int a = od_grp(od_mach(&od.src)), b = od_grp(od_mach(t));
    return a >= 0 && b >= 0 && F.lgrp[a].gtype == F.lgrp[b].gtype;   /* the same machine type (+0x19e8) */
}
/* OnMouseMove @1803619c0 (l.20678-20684): an allowed row becomes the target and is highlighted (TVGN_DROPHILITE); over any other row nothing
   changes - the last allowed row stays the target */
int opdrag_over(int kind, int op, int gid) {
    if (!od.on || (kind != OPDRAG_OP && kind != OPDRAG_TPG && kind != OPDRAG_MACH)) return 0;
    if (kind == OPDRAG_OP ? op < 0 || op >= F.nops : !(gid = od_gid(kind, gid))) return 0;
    OdRow t = { kind, kind == OPDRAG_OP ? op : -1, kind == OPDRAG_OP ? 0 : gid };
    if (!od_can(&t)) return 0;
    od.tgt = t;
    return 1;
}
/* the button released: DropIt @1803461f0 -> DropOnOperation (l.7221) / DropOnGroup (l.6533). 0 nothing to drop, OPDRAG_MENU the menu comes
   first (GetCopyOrMoveMenu @180348ce0 l.7978: an op with the right button, a group with either), else the code to run */
int opdrag_release(void) {
    if (!od.on || !od.tgt.kind) return 0;
    if (od.src.kind == OPDRAG_OP) return od.right ? OPDRAG_MENU : OPDRAG_MOVE_AFTER;                  /* l.8115-8118 */
    if (od.src.kind == OPDRAG_TPG && od.tgt.kind == OPDRAG_MACH) return OPDRAG_SUB;                   /* l.6619-6622 */
    return OPDRAG_MENU;
}
/* the menu (opmanres 798) without the items GetCopyOrMoveMenu deletes (l.8028-8079); ON = 0: greyed here (not ported) */
int opdrag_menu(OpDragItem *out) {
    static const OpDragItem all[7] = { { OPDRAG_MOVE_BEFORE, "Move before", 1 }, { OPDRAG_MOVE_AFTER, "Move after", 1 }, { OPDRAG_COPY_BEFORE, "Copy before", 1 },
        { OPDRAG_COPY_AFTER, "Copy after", 1 }, { 0, "", 1 }, { OPDRAG_SUB, "Make subgroup", 0 }, { OPDRAG_CANCEL, "Cancel", 1 } };
    if (!od.on || !od.tgt.kind) return 0;
    int self = od.src.kind != OPDRAG_OP && od_same(&od.src, &od.tgt), lock = 0, n = 0;
    for (int i = 0; i < F.nops; i++) lock |= op_selected(i) && od_locked(cui_mg_op_group(i));
    for (int k = 0; k < 7; k++) {
        int c = all[k].code;
        if (c == OPDRAG_SUB && (od.src.kind != OPDRAG_TPG || self)) continue;
        if ((c == OPDRAG_MOVE_BEFORE || c == OPDRAG_COPY_BEFORE) && od.src.kind == OPDRAG_OP && od.tgt.kind == OPDRAG_TPG) continue;
        if ((c == OPDRAG_MOVE_BEFORE || c == OPDRAG_MOVE_AFTER) && (self || lock)) continue;
        out[n++] = all[k];
    }
    return n;
}

/* ---- the list */
/* F.ops in the order ORD (old indices); the ops made here keep their entries */
static void od_permute(const int *ord) {
    Op *n = malloc(sizeof(Op) * (size_t)(F.nops + 1)); int *inv = malloc(sizeof(int) * (size_t)(F.nops + 1));
    for (int k = 0; k < F.nops; k++) { n[k] = F.ops[ord[k]]; inv[ord[k]] = k; }
    memcpy(F.ops, n, sizeof(Op) * (size_t)F.nops);
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index >= 0 && camops[j]->op_index < F.nops) camops[j]->op_index = inv[camops[j]->op_index];
    free(n); free(inv);
}
/* COpMgrTree::SortOpListToMatchTree (l.33946; LoadOperations l.30373 calls it): the op list is the tree's order - the groups as they are
   listed, each group's ops in list order. 1 = changed. ORD (or NULL) follows the change */
static int od_tree_sort(int *ord) {
    CuiMgRow *r = calloc(512, sizeof *r); int nr = r ? cui_mg_rows(r, 512) : 0, n = F.nops, diff = 0;
    int *rank = malloc(sizeof(int) * (size_t)(n + 1)), *o = malloc(sizeof(int) * (size_t)(n + 1)), w = 0;
    for (int i = 0; i < n; i++) { int32_t g = nr ? cui_mg_op_group(i) : 0; rank[i] = i ? rank[i - 1] : 0; for (int k = 0; k < nr; k++) if (r[k].depth && r[k].id == g) rank[i] = k; }   /* (group not known: with the op before it) */
    for (int k = 0; k < (nr ? nr : 1); k++) for (int i = 0; i < n; i++) if (rank[i] == k) o[w++] = i;
    for (int i = 0; i < n; i++) diff |= o[i] != i;
    if (diff && w == n) {
        od_permute(o); F.op_order = 1;
        if (ord) { int *t = malloc(sizeof(int) * (size_t)(n + 1)); for (int i = 0; i < n; i++) t[i] = ord[o[i]]; memcpy(ord, t, sizeof(int) * (size_t)n); free(t); }
    }
    free(r); free(rank); free(o);
    return diff;
}
/* list_op_nslot(1) (mccore 1801bf340) after a change of the order: op +0x7e = 1..n. Op.seq orders the ops for the lathe stock and the Transform
   sources, the record's +0xe6 is what the post reads (parameter 15240); the save writes the same numbers (mcam_saveops.c op_order_patch) */
void ops_renumber(void) {
    for (int i = 0; loaded && F.op_order && i < F.nops; i++) {
        uint16_t v = (uint16_t)(i + 1); F.ops[i].seq = i + 1;
        if (F.ops[i].raw && F.ops[i].raw_n >= 0xe8) memcpy(F.ops[i].raw + 0xe6, &v, 2);
    }
}
/* a stored op's toolpath group and machine group: the table the tree reads and the record the post reads; the save writes them (McOpGrp.moved) */
void op_stored_group(int32_t id, int32_t tp, int32_t mg) {
    int q = 0; while (q < F.nopgrp && F.opgrp[q].id != id) q++;
    if (q == F.nopgrp) { F.opgrp = realloc(F.opgrp, sizeof *F.opgrp * (size_t)(F.nopgrp + 1)); F.nopgrp++; F.opgrp[q].id = id; }
    F.opgrp[q].tp = tp; F.opgrp[q].mg = mg; F.opgrp[q].moved = 1;
    for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id && F.ops[i].raw && F.ops[i].raw_n >= 0x5c0) { memcpy(F.ops[i].raw + 0x2f4, &tp, 4); memcpy(F.ops[i].raw + 0x5bc, &mg, 4); }
}
int ops_tree_order(void) { int r = loaded && od_tree_sort(NULL); ops_renumber(); return r; }

static void od_mark(int i) {                              /* op +0x94 = 1 */
    int k = od_camop(i);
    if (k >= 0) camops[k]->dirty |= CAM_DIRTY_PARAMS; else F.ops[i].regen = 1;
    xfop_mark_dependents(k, k >= 0 ? 0 : F.ops[i].id);
}
/* a 2D rest material op's source (0 all previous operations, 1 the previous one, 2 a roughing tool), -1 = not one: a contour of type
   Remachining (record 0x1308 = 5: 0x124a), a pocket of type Remachining (0x13fa = 3: 0x13b2) - the three opcodes FUN_1800ac1a0 tests */
static int od_rest(int i) {
    int k = od_camop(i); const uint8_t *r = F.ops[i].raw; int oc = F.ops[i].opcode; int16_t a, b;
    if (k >= 0) {
        const CamParams *p = &camops[k]->p;
        if (p->type == CAM_CONTOUR) return p->ct_rtype == 5 ? p->rm_src : -1;
        if (p->type != CAM_POCKET || !p->pk_ok) return -1;
        memcpy(&a, p->pk_p + 0x13fa - 0x1228, 2); memcpy(&b, p->pk_p + 0x13b2 - 0x1228, 2);
        return a == 3 ? b : -1;
    }
    if (!r || F.ops[i].raw_n < 0x1440 || (oc != 1 && oc != 0x85 && oc != 3)) return -1;
    memcpy(&a, r + (oc == 3 ? 0x13fa : 0x1308), 2); memcpy(&b, r + (oc == 3 ? 0x13b2 : 0x124a), 2);
    return a == (oc == 3 ? 3 : 5) ? b : -1;
}
/* mark_op_dependents @1800c0ff0 (decomp/align/geo_core_d.c) for a moved / copied op: the ops that name it (Transform, Stock Model), and by
   FUN_1800c1580 / FUN_1800ac1a0 (mccore): the op itself when it is a rest material op, and every later one whose source is all previous
   operations ("the previous operation" is compared with an index that never matches: 1800ac32f CMP R14,RBP, R14 = RBP - 1 - as decompiled,
   not marked there; od_mark_prev below) */
static void od_mark_dependents(int i) {
    int k = od_camop(i);
    xfop_mark_dependents(k, k >= 0 ? 0 : F.ops[i].id);
    if (od_rest(i) >= 0) od_mark(i);
    for (int j = i + 1; j < F.nops; j++) if (od_rest(j) == 0) od_mark(j);
}
/* OPD-3 (user 2026-12-16) - OURS, an approved deviation: Mastercam leaves an op set to "The previous operation" as it is when a drop changes which
   op that is (the test above never holds). Here it is marked when it has another previous op after the drop than before it.
   od_prev_op: the id of that op, 0 = there is none, -1 = op I has no such setting. The types that have it (the resources' radios): 2D contour
   Remachining (mcmillres 2999: 1954), Pocket Remachining (3146: 1954) and Engrave's Remachining (engraveres 1807: 1105). The other rest
   material pages name the op itself - "One other operation", an id, whatever the order - or all previous ones: 2D High Speed (mcmillres
   1337), the 3D High Speed rest material page (mcmsurfres 1340), Surface Rest Mill (234).
   Contour / Pocket: the generators' own list - the last op before it, over all groups (FUN_180053a70 mcmill_all.c l.57339-57405,
   FUN_1801ebc60 l.338072 on: the main op list up to the current op; cam2d_remach_gen.c rm_prev_cut SRC 1), which is the last entry of
   cui_prev_ops. Engrave: FUN_1802197a0 (decomp/engrave/full/dll_0200_0262.c; FUN_180219960 calls it with the op's own opcode, its +0x7e and no
   name) = the op of the same opcode with the highest list number (+0x7e) below its own; generating from it is refused (engrave.c) */
int cui_prev_ops(const McamFile *f, const CamOp *op, CamPrevOp **out, int *n);                  /* cui_ops.c */
static int32_t od_rec32(const CamOp *c, const uint8_t *r, int off) {   /* a record field with the dialog's edits over it */
    int32_t v; memcpy(&v, r + off, 4);
    for (int k = 0; c && k < c->p.nrpatch; k++) if (!c->p.rpatch[k].height && c->p.rpatch[k].off == off) memcpy(&v, c->p.rpatch[k].v, c->p.rpatch[k].n < 4 ? c->p.rpatch[k].n : 4);
    return v;
}
static int32_t od_prev_op(int i) {
    int k = od_camop(i); const CamOp *c = k >= 0 ? camops[k] : NULL;
    if (F.ops[i].opcode == 416 || (c && c->p.type == CAM_ENGRAVE)) {
        const uint8_t *r = F.ops[i].raw; uint32_t n = F.ops[i].raw_n;
        if (!r) r = cam_default_op_record(CAM_ENGRAVE, mcam_is_metric(&F), &n);
        for (int o = 0x12f0; r && o <= 0x12f8; o += 8) if ((uint32_t)o + 0x1d6 <= n && !memcmp(r + o + 0x128, "ENGR", 4)) {   /* (cam2d_engrave.c eg_s_off) */
            if (!od_rec32(c, r, o + 0x90) || od_rec32(c, r, o + 0xbc)) return -1;
            for (int j = i - 1; j >= 0; j--) { int q = od_camop(j); if (F.ops[j].opcode == 416 || (q >= 0 && camops[q]->p.type == CAM_ENGRAVE)) return F.ops[j].id; }
            return 0;
        }
        return -1;
    }
    if (od_rest(i) != 1) return -1;
    CamOp *t = c ? NULL : calloc(1, sizeof *t); if (t) { t->p.file_op_id = F.ops[i].id; t->op_index = i; }
    CamPrevOp *e = NULL; int n = 0; cui_prev_ops(&F, c ? c : t, &e, &n);
    int32_t id = n ? e[n - 1].id : 0;
    for (int q = 0; q < n; q++) free(e[q].nci);
    free(e); free(t);
    return id;
}
/* the list before a drop: N ids, then N od_prev_op values */
static int32_t *od_before(void) {
    int32_t *o = malloc(sizeof(int32_t) * 2 * (size_t)(F.nops + 1));
    for (int i = 0; i < F.nops; i++) { o[i] = F.ops[i].id; o[F.nops + i] = od_prev_op(i); }
    return o;
}
static void od_mark_prev(const int32_t *old, int nold) {
    for (int i = 0; i < F.nops; i++) for (int q = 0; q < nold; q++) if (old[q] == F.ops[i].id) {
        if (old[nold + q] >= 0 && old[nold + q] != od_prev_op(i)) od_mark(i);
        break;
    }
}
static int od_lathe(int i) {                              /* mccore op_is_lathe @1800c6060 */
    int k = od_camop(i), c = F.ops[i].opcode;
    if (k >= 0) return camops[k]->p.type == CAM_LFACE;
    return (unsigned)(c - 0x3c) <= 0xc || (unsigned)(c - 0xc9) <= 0x23;
}
/* the op's toolpath group (op +0x28c) and machine group; a stored op: its record is written by the save (McOpGrp.moved) */
static void od_set_group(int i, int32_t tp) {
    if (tp <= 0 || cui_mg_op_group(i) == tp) return;
    int k = od_camop(i); int32_t mg = mcam_mgroup_parent(&F, tp);
    if (k >= 0) { camops[k]->p.mg_tp = tp; if (camops[k]->edit) camops[k]->edit->p.mg_tp = tp; if (camops[k]->p.file_op_id > 0) op_stored_group(camops[k]->p.file_op_id, tp, mg); return; }
    op_stored_group(F.ops[i].id, tp, mg);
}
static void od_pin_groups(void) {                         /* an op made here in the part's default group names it, so the first stored op changing its group does not take it along */
    for (int j = 0; j < ncamops; j++) {
        int32_t g = camops[j]->op_index >= 0 && camops[j]->p.mg_tp <= 0 ? cui_mg_op_group(camops[j]->op_index) : 0;
        if (g > 0 && mcam_mgroup_parent(&F, g) > 0) { camops[j]->p.mg_tp = g; if (camops[j]->edit) camops[j]->edit->p.mg_tp = g; }
    }
}
/* Paste (cui_ops.c op_paste; PasteOperations @180380890 -> COperationsArray::Paste(.., the arrow's op, the arrow's group)): the ops AT .. AT + N - 1 just put in
   go into the group of the op they were pasted after (SRC; -1: the insert arrow's group). Ours: only inside their machine group - the checks for
   another one (cui_opxmach.c) are used by drops only, a pasted op keeps its group there. 1 = the list was sorted again (the pasted ops' places: op_msel is not set here) */
int op_paste_group(int at, int n, int src) {
    int32_t tp = src >= 0 ? cui_mg_op_group(src) : mg_active_tp(), mg = tp > 0 ? mcam_mgroup_parent(&F, tp) : 0;
    int diff = 0; for (int i = at; mg > 0 && i < at + n && i < F.nops; i++) diff |= cui_mg_op_machine(i) == mg && cui_mg_op_group(i) != tp;
    if (diff) { od_pin_groups(); for (int i = at; i < at + n && i < F.nops; i++) if (cui_mg_op_machine(i) == mg) od_set_group(i, tp); }
    return ops_tree_order();
}
/* OPMANRES warning / a refusal of ours */
static int od_refuse(const char *t) { cui_message("Toolpath Manager", "%s", t); return 0; }

/* RemoveTrimmedOpIDs (decomp/mcmill_all.c l.414702), copies only: an op that a selected Trim op (0x67) trims (op +0xec) is left out - its
   Trim op brings it. (A Trim op itself has no copy here, so such a set is refused as a whole) */
/* the copies of the ops IDX[0..N-1], all made before the list is touched: one that cannot be copied stops the whole drop */
static CamOp **od_copies(const int *idx, int n) {
    if (ncamops + n > MAX_CAMOPS) { od_refuse("Too many operations."); return NULL; }
    CamOp **c = calloc((size_t)n + 1, sizeof *c);
    for (int q = 0; q < n; q++) {
        char err[300] = "";
        if (!(c[q] = op_copy_make(idx[q], err, sizeof err))) {
            cui_message("Toolpath Manager", "Operation %d cannot be copied: %s. Nothing was changed.", idx[q] + 1, err);
            for (int k = 0; k < q; k++) cam_op_free(c[k]);
            free(c); return NULL;
        }
    }
    return c;
}
/* after a drop: the list in tree order, the dirty marks of DropIt's tail (l.6479-6523), the result ops selected (SelectOperations), no undo step
   (the drop code records none; formats/align_ops.md 4). RES[i] = op i is a result; OLD = od_before(); DEP = 0: a group moved
   or copied inside its machine group marks no dependents (l.6462-6467) */
static void od_finish(unsigned char *res, const int32_t *old, int nold, int dep) {
    int n = F.nops, *ord = malloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; i < n; i++) ord[i] = i;
    od_tree_sort(ord);
    unsigned char *r = calloc((size_t)n + 1, 1); for (int i = 0; i < n; i++) r[i] = res[ord[i]];
    F.op_order = 1; ops_renumber();
    /* MarkLOpsDirty @180348fd0 (l.8169), when a lathe op was dropped: from the first place where the list differs on, the lathe ops are dirty */
    int lathe = 0, first = 0;
    for (int i = 0; i < n; i++) lathe |= r[i] && od_lathe(i);
    while (first < n && first < nold && F.ops[first].id == old[first]) first++;
    for (int i = first; lathe && i < n; i++) if (od_lathe(i)) od_mark(i);
    for (int i = 0; dep && i < n; i++) if (r[i]) od_mark_dependents(i);
    od_mark_prev(old, nold);                              /* ours, OPD-3 */
    xfop_check_sources();
    sel = -1; msel_owner = -9; sim = -1; memset(op_msel, 0, sizeof op_msel);
    for (int i = 0; i < n && i < 1024; i++) if (r[i]) { op_msel[i] = 1; if (sel < 0) sel = msel_owner = i; }
    doc_dirty = 1; cam_msg[0] = 0; scene_reupload(); overlay_dirty = 1;
    free(r); free(ord);
    if (cui_hooks.ops_changed) cui_hooks.ops_changed();
}
/* DropOnOperation @180347a60 (l.7221) / DropOnGroup with ops (l.6750-6845): the dropped ops keep their order; on an op: before / after it and in
   its group; on a group: before the group's first op (MoveOperation(op, 0, 2, group), one after the other, reversed), an empty group: its place */
static int od_drop_ops(int code) {
    int n0 = F.nops, *idx = malloc(sizeof(int) * (size_t)(n0 + 1)), n = 0, copy = code == OPDRAG_COPY_BEFORE || code == OPDRAG_COPY_AFTER;
    int32_t tp = od.tgt.kind == OPDRAG_OP ? cui_mg_op_group(od.tgt.op) : od.tgt.gid, smg = od_mach(&od.src);
    for (int i = 0; i < n0; i++) if (op_selected(i) && cui_mg_op_machine(i) == smg) idx[n++] = i;   /* RemoveOpsNotInSourceMachineGroup @18034c980 (l.10026) */
    CamOp **cp = NULL; OpXm *xm = NULL; int32_t tmg = od_mach(&od.tgt);
    if (copy) {
        for (int q = 0; q < n; q++) if (F.ops[idx[q]].opcode == 0x67) { free(idx); return od_refuse("A copy of a Trimmed toolpath is not ported. Nothing was changed."); }
        if (tmg != smg && n && !(xm = opxm_begin(smg, tmg, idx, n, OPXM_COPY, od.tgt.kind != OPDRAG_OP))) { free(idx); return 0; }
        if (!(cp = od_copies(idx, n))) { opxm_end(xm, 0); free(idx); return 0; }
    } else {                                              /* an op dropped on itself does not move (MoveOperation l.9330) */
        int w = 0; for (int q = 0; q < n; q++) if (od.tgt.kind != OPDRAG_OP || idx[q] != od.tgt.op) idx[w++] = idx[q];
        n = w;
    }
    if (!n) { free(idx); free(cp); return 0; }
    if (!copy && tmg != smg && !(xm = opxm_begin(smg, tmg, idx, n, OPXM_MOVE, od.tgt.kind != OPDRAG_OP))) { free(idx); return 0; }
    int32_t *old = od_before();
    od_pin_groups();
    if (copy) for (int q = 0; q < n; q++) { if (tp > 0 && mcam_mgroup_parent(&F, tp) > 0) { cp[q]->p.mg_tp = tp; if (cp[q]->edit) cp[q]->edit->p.mg_tp = tp; } camop_put_at(cp[q], F.nops); idx[q] = F.nops - 1; }
    else for (int q = 0; q < n; q++) od_set_group(idx[q], tp);
    if (xm) { for (int q = 0; q < n; q++) opxm_apply(xm, q, idx[q]); opxm_end(xm, 1); }
    free(cp);
    int N = F.nops, *ord = malloc(sizeof(int) * (size_t)(N + 1)), w = 0, at = -1;
    unsigned char *mv = calloc((size_t)N + 1, 1), *res = calloc((size_t)N + 1, 1);
    for (int q = 0; q < n; q++) mv[idx[q]] = 1;
    if (od.tgt.kind == OPDRAG_OP) at = od.tgt.op;
    else for (int i = 0; i < N && at < 0; i++) if (!mv[i] && cui_mg_op_group(i) == tp) at = i;
    int before = od.tgt.kind != OPDRAG_OP || code == OPDRAG_MOVE_BEFORE || code == OPDRAG_COPY_BEFORE;
    for (int i = 0; i <= N; i++) {
        int here = i == (at < 0 ? N : at);
        if (here && before) for (int q = 0; q < n; q++) { res[w] = 1; ord[w++] = idx[q]; }
        if (i < N && !mv[i]) ord[w++] = i;
        if (here && !before) for (int q = 0; q < n; q++) { res[w] = 1; ord[w++] = idx[q]; }
    }
    od_permute(ord);
    od_finish(res, old, n0, 1);
    free(idx); free(old); free(ord); free(mv); free(res);
    return 1;
}
/* DropOnGroup with a group (l.6655-6747): MoveGroup @180349610 / CopyGroup @1803457b0 (cui_grpprops.c mg_group_move / mg_group_copy), the ops follow
   their group (LoadTree -> SortOpListToMatchTree) */
static int od_drop_group(int code) {
    int32_t s = od.src.gid, t = od.tgt.gid; int copy = code == OPDRAG_COPY_BEFORE || code == OPDRAG_COPY_AFTER, n0 = F.nops;
    if (od.src.kind == OPDRAG_MACH && copy) return od_refuse("Machine Groups cannot be copied.");                       /* l.6634-6638: opmanres 166 */
    if (!copy && s == t) return 0;
    if (od.src.kind == OPDRAG_TPG) {
        int32_t rs = od_mach(&od.src), rt = od_mach(&od.tgt);
        for (int i = 0; i < F.nlgrp; i++) if ((F.lgrp[i].id == s && F.lgrp[i].parent != rs) || (F.lgrp[i].id == t && t != rt && F.lgrp[i].parent != rt) || F.lgrp[i].parent == s)
            return od_refuse("Moving or copying a group inside another toolpath group is not ported. Nothing was changed.");
    }
    int *idx = malloc(sizeof(int) * (size_t)(n0 + 1)), n = 0; CamOp **cp = NULL; int32_t *old = od_before();
    for (int i = 0; i < n0; i++) { if (cui_mg_op_group(i) == s || (od.src.kind == OPDRAG_MACH && cui_mg_op_machine(i) == s)) idx[n++] = i; }   /* GroupIsParent */
    int ok = 0; unsigned char *res = NULL; OpXm *xm = NULL; char *left = NULL;
    /* into another machine group (l.6655-6747): the checks before anything moves. The group is moved / copied also after Cancel or with an op that cannot
       run there (OPD-5, as Mastercam: cui_opxmach.c opxm_begin) */
    int32_t smg = od_mach(&od.src), tmg = od_mach(&od.tgt); int other = od.src.kind == OPDRAG_TPG && smg != tmg;
    if (other && n && !(xm = opxm_begin(smg, tmg, idx, n, copy ? OPXM_GCOPY : code == OPDRAG_SUB ? OPXM_GMACH : OPXM_GMOVE, 0))) { free(idx); free(old); return 0; }
    if (copy) {
        int32_t g = 0;
        int *xq = malloc(sizeof(int) * (size_t)(n + 1)), w = 0;   /* without the copies Mastercam deletes again (none left: the new group is empty) */
        for (int q = 0; q < n; q++) if (!xm || !opxm_gone(xm, q)) { idx[w] = idx[q]; xq[w++] = q; }
        n = w;
        if ((cp = od_copies(idx, n)) && (g = mg_group_copy(s, t, code == OPDRAG_COPY_BEFORE, 0)) > 0) {
            od_pin_groups(); res = calloc((size_t)(n0 + n) + 1, 1);
            for (int q = 0; q < n; q++) { cp[q]->p.mg_tp = g; if (cp[q]->edit) cp[q]->edit->p.mg_tp = g; camop_put_at(cp[q], F.nops); res[F.nops - 1] = 1; idx[q] = F.nops - 1; }
            for (int q = 0; xm && q < n; q++) opxm_apply(xm, xq[q], idx[q]);
            ok = 1;
        } else if (cp) for (int q = 0; q < n; q++) cam_op_free(cp[q]);
        free(xq);
    } else {
        if (other) od_pin_groups();
        int32_t arrow = mg_arrow_group();
        if (mg_group_move(s, t, code == OPDRAG_MOVE_BEFORE, 0)) {
        if (other) {
            for (int q = 0; q < n; q++) if (!xm || !opxm_gone(xm, q)) { int k = od_camop(idx[q]); int32_t id = k >= 0 ? camops[k]->p.file_op_id : F.ops[idx[q]].id; if (id > 0) op_stored_group(id, s, tmg); }
            if (arrow == s) mg_switch(tmg, s);            /* the insert arrow stays in the moved group: its new machine group is the active one */
        }
        res = calloc((size_t)n0 + 1, 1); for (int q = 0; q < n; q++) res[idx[q]] = 1;
        ok = 1; }
    }
    int dep = other && !(xm && opxm_unchecked(xm));       /* (l.6462-6467: dependents are marked when the machine groups differ; none after an unchecked move) */
    if (xm) {
        for (int q = 0; ok && !copy && q < n; q++) if (!opxm_gone(xm, q)) opxm_apply(xm, q, idx[q]);
        if (ok && !copy) {                                /* the ops that cannot run there (the user said OK: opxm_begin): CMachineOpCompatibility::UpdateOperations(1) ->
                                                             DeleteListAndDB(id, true, false): for good, not into the delete buffer; their tools' copies stay */
            int *del = malloc(sizeof(int) * (size_t)(n + 1)), nd = 0, w = 0;
            for (int q = 0; q < n; q++) if (opxm_gone(xm, q)) del[nd++] = idx[q];   /* (idx is ascending) */
            for (int i = 0, d = 0; nd && i < n0; i++) { if (d < nd && del[d] == i) d++; else res[w++] = res[i]; }
            ops_delete_now(del, nd); free(del);
        }
        const char *mg, *g = opxm_gone_list(xm, &mg);
        if (ok && copy && g) { size_t l = strlen(g) + strlen(mg) + 300; left = malloc(l);
            snprintf(left, l, "The group was copied without these operations, which cannot run on the machine of the machine group \"%s\":\n%s\nThe original operations are unchanged.", mg, g); }
        opxm_end(xm, ok);
    }
    if (ok) od_finish(res, old, n0, dep);
    if (left) { cui_message("Toolpath Manager", "%s", left); free(left); }   /* ours (OPD-7): Mastercam leaves them out without a word */
    free(idx); free(cp); free(old); free(res);
    return ok;
}
/* the drop with the menu's answer (or opdrag_release's code). 1 = the list changed. The drag ends either way (OnLButtonUp @1803618a0 l.20477:
   DropIt, InitDragInfo) */
int opdrag_drop(int code) {
    int r = 0;
    if (od.on && od.tgt.kind && code >= OPDRAG_COPY_AFTER && code <= OPDRAG_SUB) {
        if (od.src.kind == OPDRAG_OP) r = code != OPDRAG_SUB && od_drop_ops(code);
        else if (code == OPDRAG_SUB && od.tgt.kind != OPDRAG_MACH) od_refuse("Make subgroup is not ported. Nothing was changed.");
        else r = od_drop_group(code);
    }
    opdrag_end();
    return r;
}

/* tests: opdrag:SRC:TGT:CODE - SRC / TGT = oN (the N-th op), gN (the N-th toolpath group of the tree), mN (the N-th machine group); CODE =
   left | before | after | cbefore | cafter | sub | cancel (left = the left button, no menu for ops). opmenu:SRC:TGT - the menu's items. oporder -
   the list. grplock:ID. 1 = handled */
static int od_parse(const char *s, OdRow *r) {
    int k = atoi(s + 1), tp = 0, mg = 0; memset(r, 0, sizeof *r);
    if (*s == 'o') { r->kind = OPDRAG_OP; r->op = k - 1; return 1; }
    CuiMgRow *w = calloc(512, sizeof *w); int n = cui_mg_rows(w, 512);
    if (!n) { r->kind = *s == 'g' ? OPDRAG_TPG : OPDRAG_MACH; free(w); return k == 1; }
    for (int i = 0; i < n; i++) if (w[i].depth ? *s == 'g' && ++tp == k : *s == 'm' && ++mg == k) { r->kind = w[i].depth ? OPDRAG_TPG : OPDRAG_MACH; r->gid = w[i].id; }
    free(w);
    return r->kind != 0;
}
int cui_opdrag_script(const char *st, const char *arg) {
    if (cui_opxmach_script(st, arg)) return 1;
    if (!strcmp(st, "oporder")) {
        for (int i = 0; loaded && i < F.nops; i++) {
            int k = od_camop(i);
            printf("    oporder %d %s%d group %d dirty %d%s | %s\n", i + 1, k >= 0 ? "C" : "S", k >= 0 ? k : F.ops[i].id, cui_mg_op_group(i), op_dirty(i), op_selected(i) ? " sel" : "", k >= 0 ? camops[k]->name : F.ops[i].comment);
        }
        return 1;
    }
    if (!strcmp(st, "grplock")) { int k = arg ? od_grp(atoi(arg)) : -1; if (k >= 0) F.lgrp[k].lock = 1; return 1; }   /* grplock:ID - the group as a part with a locked group has it (op_group +0x1ab8; not saved) */
    if (strcmp(st, "opdrag") && strcmp(st, "opmenu")) return 0;
    char a[16] = "", b[16] = "", c[16] = ""; OdRow s, t;
    if (!loaded || !arg || sscanf(arg, "%15[^:]:%15[^:]:%15s", a, b, c) < 2 || !od_parse(a, &s) || !od_parse(b, &t)) { printf("    (opdrag: no such row)\n"); return 1; }
    int left = !strcmp(c, "left");
    if (!opdrag_begin(s.kind, s.op, s.gid, !left)) { printf("    (opdrag: not draggable)\n"); return 1; }
    if (!opdrag_over(t.kind, t.op, t.gid)) { printf("    (opdrag: not droppable)\n"); opdrag_end(); return 1; }
    OpDragItem it[8]; int n = opdrag_menu(it), q = opdrag_release();
    if (!strcmp(st, "opmenu")) {
        printf("    opmenu"); if (q != OPDRAG_MENU) printf(" (none: code %d)", q); else for (int i = 0; i < n; i++) printf(" [%s]%s", it[i].text[0] ? it[i].text : "-", it[i].on ? "" : "(g)");
        putchar('\n'); opdrag_end(); return 1;
    }
    int code = !strcmp(c, "before") ? OPDRAG_MOVE_BEFORE : !strcmp(c, "after") ? OPDRAG_MOVE_AFTER : !strcmp(c, "cbefore") ? OPDRAG_COPY_BEFORE : !strcmp(c, "cafter") ? OPDRAG_COPY_AFTER
             : !strcmp(c, "sub") ? OPDRAG_SUB : OPDRAG_CANCEL;
    if (q != OPDRAG_MENU) code = q;
    else { int in = 0; for (int i = 0; i < n; i++) in |= it[i].code == code && it[i].on; if (!in) { printf("    (opdrag: not in the menu)\n"); opdrag_end(); return 1; } }
    printf("    opdrag %s %s %s: %d\n", a, b, c, opdrag_drop(code));
    return 1;
}
