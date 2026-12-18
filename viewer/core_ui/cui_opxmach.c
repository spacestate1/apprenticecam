/* cui_opxmach.c - operations dropped into another machine group (cui_opdrag.c): Mastercam's checks and what they change on the op
   (formats/opmanager_menu.md 8.3). The order is DropOnOperation's (decomp/opman_tree_all.c l.7221): ValidateDroppedOps (mcmachinedef 1800fb400 ->
   ValidatePastedOps 1800fb900: op_compat.c on every op, dialog 1237) before anything moves; per op MoveOperation's tool step (l.9210-9990) or
   list_op_copy's (mccore FUN_1800bb680), both FUN_180a98a10; DroppedOpCompatibility again, UpdateOperations, UpdateAxisCombinations (mcmachinedef).
   Whole groups: DropOnGroup (l.6655-6747), MoveGroup (l.8261: OMsetOperationToMachine 1803259d0 per op) and CopyGroup (l.5691).
   Everything is decided before the list is touched (opxm_begin); a case that is not ported refuses the whole drop with its reason.
   Refused: what op_compat.c refuses (lathe / wire, machines from MC extensions, mapped axis combinations ..), Transform / Stock Model ops made here,
   FBM Drill parents and their children, 2018 parts, multiaxis ops of a moved group, the cases marked "refuse" below. */
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "platform.h"
#include "core_ui.h"
#include "../mcam_saveops.h"
#include "../op_compat.h"
#include "../cam_fileop.h"
#include "../tool_archive_write.h"
#include "../bnci_update.h"
#include "../nci_write.h"

typedef struct { uint8_t *rec, *nr; uint32_t n; int tool, cand, gone, nocombo; OpCompat c; } XmOp;   /* gone: an op / a copy Mastercam deletes after the move (it cannot run there); the op's record before, after; F.tools index of its new tool (-1 = as it was) */
struct OpXm { int32_t smg, tmg; int copy, grp, unch, n, nt0, tl_own; McamFile TL; XmOp *o; char *gtx, mgn[200]; };   /* gtx: the ops of GONE, one per line (NULL = none); mgn: the target machine group's name */

int cui_prev_ops(const McamFile *f, const CamOp *op, CamPrevOp **out, int *n);                  /* cui_ops.c */
static int xm_camop(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
static int32_t ri(const uint8_t *r, int o) { int32_t v; memcpy(&v, r + o, 4); return v; }
static int16_t rs(const uint8_t *r, int o) { int16_t v; memcpy(&v, r + o, 2); return v; }
static double rd(const uint8_t *r, int o) { double v; memcpy(&v, r + o, 8); return v; }

static int xm_refuse(int i, const char *why) {
    if (i >= 0) cui_message("Toolpath Manager", "Operation %d cannot go into the other machine group: %s. Nothing was changed.", i + 1, why);
    else cui_message("Toolpath Manager", "The operations cannot go into the other machine group: %s. Nothing was changed.", why);
    return 0;
}
/* the part with machine group TMG active (its control's comp flags, coolant, tool registers) */
static int xm_load(OpXm *x) {
    char tmp[1100], msg[600] = ""; const char *td = getenv("TMPDIR");
    snprintf(tmp, sizeof tmp, "%s/apprenticecam-opdrop-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
    if (!mcam_post_image(&F, tmp, msg, sizeof msg)) { remove(tmp); return xm_refuse(-1, msg[0] ? msg : "the part cannot be read"); }
    mcam_load_active_grp = x->tmg; int ok = mcam_load(&x->TL, tmp); mcam_load_active_grp = 0; remove(tmp);
    if (ok && x->TL.grp_id != x->tmg) { mcam_free(&x->TL); ok = 0; }
    x->tl_own = ok;
    return ok ? 1 : xm_refuse(-1, "its group is not read back from the part");
}
/* the op's record as it stands (Mastercam's op list holds a dirty op's changed parameters): stored, or what the save would write */
static uint8_t *xm_record(int i, uint32_t *n, char *why, size_t wn) {
    int k = xm_camop(i); CamOp *e = op_dirty_edit(i), *c = e ? e : k >= 0 ? camops[k] : NULL; const Op *o = &F.ops[i];
    if (!c) {
        if (!o->raw || o->raw_n < 0x2938) { snprintf(why, wn, "its operation record is not in the part"); return NULL; }
        uint8_t *r = malloc(o->raw_n); memcpy(r, o->raw, o->raw_n); *n = o->raw_n; return r;
    }
    uint8_t *rec = NULL, *tl = NULL; uint32_t tln = 0; char msg[700] = "";
    if (!mcam_op_records(F.path[0] ? F.path : NULL, &F, &c, 1, &rec, n, &tl, &tln, msg, sizeof msg) || !rec) { free(rec); free(tl); snprintf(why, wn, "its record is not written (%.200s)", msg); return NULL; }
    free(tl);
    return rec;
}
/* TlAssembly::GetMachineGroup of a part tool (op_tool_info +0x274); one added here: the group of the op that uses it */
static int32_t xm_tool_group(const Tool *t, int32_t dflt) {
    if (t->has_asm_id || t->xmg) return t->asm_mgroup;
    if (t->tool_mgroup > 0) return t->tool_mgroup;
    int32_t g = t->has_op_info ? ri(t->op_info, 0x274) : 0;
    for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent == 0 && F.lgrp[i].id == g) return g;
    return dflt;
}
static int xm_op_tool(int i, const uint8_t *rec) {
    int k = xm_camop(i), t; CamOp *e = op_dirty_edit(i); const CamParams *p = e ? &e->p : k >= 0 ? &camops[k]->p : NULL; int slot = ri(rec, 0x5ac);
    if (p) {
        for (t = 0; t < F.ntools; t++) if (p->tool_slot > 0 && F.tools[t].slot == p->tool_slot && F.tools[t].num == p->tool_num) return t;
        for (t = 0; t < F.ntools; t++) if (F.tools[t].num == p->tool_num) return t;
        return -1;
    }
    for (t = 0; slot > 0 && t < F.ntools; t++) if (F.tools[t].slot == slot) return t;
    return -1;
}
/* FUN_180a98a10 (mccore, the tool system's +0x228): the op's assembly cloned; not of the target group: that group set, FindId(GetOpToolInfo, group) -
   a similar tool there: asked (caption string 0x80a4, text 8926); No with the ACTIVE group's "Assign tool numbers sequentially" (+0x11b8) gives the
   clone the next number (SetToolNumber: refused, its D / H and the NCI's tool number follow rules that are not decoded). *FOUND = an existing tool */
static int xm_tool_to_group(OpXm *x, int i, int t, int *found) {
    const Tool *s = &F.tools[t]; *found = 0;
    if (xm_tool_group(s, x->smg) != x->tmg) {
        uint8_t B[0x288]; tool_op_info(s, B);
        int *ord = malloc(sizeof(int) * (size_t)(F.ntools + 1)), hit = -1; cam_tool_order(F.tools, F.ntools, ord);
        for (int k = 0; k < F.ntools && hit < 0; k++) if (xm_tool_group(&F.tools[ord[k]], F.grp_id) == x->tmg && cam_tool_like(&F.tools[ord[k]], B)) hit = ord[k];
        free(ord);
        if (hit >= 0) {
            char d[400], q[700]; cui_tm_describe(&F.tools[hit], d, sizeof d, 1);
            snprintf(q, sizeof q, "A similar tool already exists in the tool list.\n\n%s\n\nYES - Use the existing tool\nNO - Create a new tool", d);
            if (cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Tool Manager", q) : cui_script_yes) { *found = 1; return hit; }
            if (grp_assign_seq()) { xm_refuse(i, "a new tool would get the next tool number (Tool Settings: Assign tool numbers sequentially), which is not ported"); return -1; }
        }
    }
    if (F.ntools >= 256) { xm_refuse(i, "the tool list is full (256 tools)"); return -1; }
    int slot = 1; for (int k = 0; k < F.ntools; k++) if (F.tools[k].slot == slot) { slot++; k = -1; }   /* PartToolMgr's lowest free slot */
    for (int k = 0; k < F.nops; k++) if (F.ops[k].raw && F.ops[k].raw_n >= 0x5b0 && ri(F.ops[k].raw, 0x5ac) == slot) { slot++; k = -1; }   /* (ours: not one an op names without a tool) */
    for (int k = 0; k < F.ntools; k++) if (F.tools[k].slot == slot) { slot++; k = -1; }
    Tool *d = &F.tools[F.ntools]; tool_copy(d, s);
    memset(d->asm_id, 0, sizeof d->asm_id); d->has_asm_id = 0; d->slot = slot; d->xmg = d->asm_mgroup = d->tool_mgroup = x->tmg;
    return F.ntools++;
}
static void xm_w16(uint8_t *b, int o, int16_t v) { memcpy(b + o, &v, 2); }
static void xm_wi(uint8_t *b, int o, int32_t v) { memcpy(b + o, &v, 4); }

/* CMachineOpCompatibility's error log (dialog 1237's "Details..."): per op that is not level 5 */
static void xm_details(const OpXm *x, const int *idx, char *b, size_t bn) {
    size_t w = 0; b[0] = 0;
#define P_(...) do { if (w < bn) w += (size_t)snprintf(b + w, bn - w, __VA_ARGS__); } while (0)
    for (int q = 0; q < x->n; q++) if (x->o[q].c.level != 5) {
        const OpCompat *c = &x->o[q].c; int k = xm_camop(idx[q]); char cm[0x79]; memcpy(cm, x->o[q].rec + 0x6e, 0x78); cm[0x78] = 0;
        if (k >= 0) P_("Operation:       %s\n", cm[0] ? cm : cam_op_label(camops[k])); else P_("Operation:       %s (id = %d)\n", cm[0] ? cm : F.ops[idx[q]].type, F.ops[idx[q]].id);
        P_("General Problem: %s\n\nDetails:\n", op_compat_level_text(c->level));
        for (int j = 0; j < c->ncode; j++) { if (c->code[j].combo[0]) P_("Axis combination:  %s\n", c->code[j].combo); P_("    %s\n", op_compat_code_text(c->code[j].code)); }
        P_("\n");
    }
#undef P_
}
/* "N - type - comment" of op I, a line (the comment is ANSI: op +6; here UTF-8, as the messages are) */
static size_t xm_line(int i, char *b, size_t bn) {
    char t[400]; int k = xm_camop(i); size_t w = 0; const char *c = k >= 0 ? camops[k]->name : F.ops[i].comment;
    snprintf(t, sizeof t, "%d - %s%s%s", i + 1, k >= 0 ? cam_op_type_label(&camops[k]->p) : F.ops[i].type, c[0] ? " - " : "", c);
    for (const unsigned char *p = (const unsigned char *)t; *p && w + 4 < bn; p++) {
        if (*p < 0x80) b[w++] = (char)(*p < 0x20 ? ' ' : *p); else if (*p < 0xa0) b[w++] = '?'; else { b[w++] = (char)(0xc0 | *p >> 6); b[w++] = (char)(0x80 | (*p & 0x3f)); }
    }
    b[w++] = '\n'; b[w] = 0;
    return w;
}
/* OURS (the user's request, OPD-7): the warning before Mastercam's deletion of the ops GONE of a group dropped on a machine group's row. It names every op, the
   machine group and the Transforms / Stock Models that lose a source (DeleteListAndDB's param_3 = false: mark_op_dependents is not called for them).
   1 = OK. Cancel is the default button; Esc and closing the window are Cancel */
static int xm_warn_delete(const OpXm *x, const int *idx) {
    size_t bn = 500 * (size_t)F.nops + 600, w = 0; char in[700], *no = malloc(bn);
    snprintf(in, sizeof in, "These operations cannot run on the machine of the machine group \"%s\".\nThey will be DELETED from the part when their group is dropped there:", x->mgn);
    no[0] = 0;
    for (int j = 0; j < F.nops; j++) {
        int hit = 0; if (xm_camop(j) >= 0 || (F.ops[j].opcode != 4 && F.ops[j].opcode != 0x8b)) continue;
        for (int q = 0; q < x->n; q++) if (x->o[q].gone && idx[q] == j) hit = 2;   /* (deleted itself) */
        for (int t = 0; !hit && t < F.ntp; t++) if (F.tp[t].kind == 23 && F.tp[t].op_id == F.ops[j].id) {
            int s = xfop_src_row(&F.tp[t]); for (int q = 0; s >= 0 && q < x->n; q++) hit |= x->o[q].gone && idx[q] == s; }
        if (hit != 1) continue;
        if (!w) w = (size_t)snprintf(no, bn, "These operations are made from an operation deleted here and lose it as a source:\n");
        w += xm_line(j, no + w, bn - w);
    }
    snprintf(no + w, bn - w, "%sThis cannot be undone: neither Undo nor Undelete brings the operations back.\n\nOK: delete them and move the group. Cancel: nothing is changed.", w ? "\n" : "");
    int ok = cui_hooks.warn_ok_cancel ? cui_hooks.warn_ok_cancel("Toolpath Manager", in, x->gtx, no) : cui_script_ok;
    free(no);
    return ok;
}
/* everything a drop of the ops IDX[0..N-1] into machine group TMG changes, decided: NULL = nothing is dropped (the reason was shown, or Cancel).
   A whole group (DropOnGroup @180346c30 l.6655-6747): its ops' ids are in this+0x10, a copy of that list goes to ValidateDroppedOps, which empties the copy
   on Cancel or when one op cannot run there (level 0 / 1). What follows does not look at the emptied copy (OPD-5, as Mastercam):
   - before / after a group, moved: this+0x10 is emptied too (RemoveAll), MoveGroup runs whole (NCI name, program / sequence numbers, coolant, tool copy), the
     second check and what hangs on it have no ops: no corrections, axis combination as it was (UNCH), no dependents marked;
   - copied: CopyGroup fills this+0x10 with the copies: checked and changed as after OK; UpdateOperations(1) deletes the copies that cannot run there (GONE;
     TpPartOpList::DeleteListAndDB; their tools stay);
   - on the machine group's row: this+0x10 is never emptied: as after OK, also when dialog 1237 was cancelled. UpdateOperations(1) (mcmachinedef 1801018d0: level
     0 / 1 -> TpPartOpList::DeleteListAndDB(id, true, false) @180907f50) deletes the moved ops that cannot run there (GONE, cui_opdrag.c). OURS (the user's request,
     OPD-7, 2026-12-17): xm_warn_delete asks first; Cancel = the drop does not happen.
   REV = the tools are copied from the last op to the first (a drop on a group moves them in that order) */
OpXm *opxm_begin(int32_t smg, int32_t tmg, const int *idx, int n, int mode, int rev) {
    int copy = mode == OPXM_COPY || mode == OPXM_GCOPY;
    OpXm *x = calloc(1, sizeof *x); x->smg = smg; x->tmg = tmg; x->copy = copy; x->grp = mode == OPXM_GMOVE || mode == OPXM_GMACH; x->n = n; x->nt0 = F.ntools; x->o = calloc((size_t)n + 1, sizeof *x->o);
    const McamFile *T = &F; char why[400] = ""; int bad = -1;
    for (int q = 0; q < n; q++) x->o[q].tool = -1;
    if (F.major == 0x14) { xm_refuse(-1, "a Mastercam 2018 part is not ported"); goto no; }
    for (int q = 0; q < n; q++) {                           /* what is not handled here at all */
        int i = idx[q], k = xm_camop(i), oc = F.ops[i].raw ? F.ops[i].opcode : 0;
        if (F.ops[i].made) snprintf(why, sizeof why, "a Transform / Stock Model operation made here is not ported");
        else if ((k >= 0 && camops[k]->fbm) || oc == 0x68 || (oc >= 0x88 && oc <= 0x8a)) snprintf(why, sizeof why, "an operation of a feature based (FBM) toolpath is not ported");
        if (why[0]) { xm_refuse(i, why); goto no; }
    }
    if (tmg != F.grp_id) { if (!xm_load(x)) goto no; T = &x->TL; }
    /* ---- ValidatePastedOps 1800fb900 -> PastedOpCompatibility 18006cb90 */
    int level = 5, worst = 5;
    for (int i = 0; i < F.nlgrp && i < F.ngrp_names; i++) if (F.lgrp[i].id == tmg) snprintf(x->mgn, sizeof x->mgn, "%s", F.grp_names[i]);
    for (int q = 0; q < n; q++) {
        XmOp *o = &x->o[q];
        if (!(o->rec = xm_record(idx[q], &o->n, why, sizeof why))) { bad = idx[q]; break; }
        op_compat(&F, T, smg, tmg, o->rec, o->n, &o->c);
        if (o->c.nd[0]) { snprintf(why, sizeof why, "%s", o->c.nd); bad = idx[q]; break; }
        if (o->c.level < level) level = o->c.level;
        if (o->c.data < worst) worst = o->c.data;
    }
    if (bad >= 0) { xm_refuse(bad, why); goto no; }
    if (level != 5) {                                       /* FUN_1800dea20: OK -> WorstCompatibility, Cancel -> 0 */
        char *det = malloc(65536); xm_details(x, idx, det, 65536);
        int ok = cui_hooks.drop_compat ? cui_hooks.drop_compat(x->mgn, T->grp_mdef, T->mach_comment, det) : cui_script_yes;
        free(det);
        if (!ok) { if (mode == OPXM_MOVE || mode == OPXM_COPY) goto no; if (mode == OPXM_GMOVE) x->unch = 1; }
    } else worst = level;
    if (worst < 2) {                                        /* l.: (iVar12 < 2) -> RemoveAll: one op that cannot run there takes all of them out */
        if (mode == OPXM_MOVE || mode == OPXM_COPY) goto no;
        if (mode == OPXM_GMOVE) x->unch = 1;
    }
    /* ---- the tools */
    for (int s = 0; s < n; s++) {
        int q = rev ? n - 1 - s : s; XmOp *o = &x->o[q]; int oc = (uint16_t)rs(o->rec, 0x6c), i = idx[q], del = mode == OPXM_GMACH && o->c.data < 2;   /* DEL: deleted after the move - only a mill / router tool's copy stays */
        o->nr = malloc(o->n); memcpy(o->nr, o->rec, o->n);
        if (x->grp) {                                       /* MoveGroup: OMsetOperationToMachine(op, true) @1803259d0 before the tool */
            if (op_compat_is_multiax(oc) && !del) { xm_refuse(i, "the rotary axes of a multiaxis operation would be set again (FixOpRotAxes), which is not ported"); goto no; }
            char nm[0x210], base[0x105]; snprintf(nm, sizeof nm, "%.260s", (const char *)o->nr + 0x1d8);
            for (int p = i - 1; xm_camop(i) >= 0 && p >= 0; p--) if (F.ops[p].raw && F.ops[p].raw_n > 0x2dc && F.ops[p].raw[0x1d8]) { if (camops[xm_camop(i)]->p.file_op_id <= 0 && !camops[xm_camop(i)]->p.nci_name[0]) snprintf(nm, sizeof nm, "%.260s", (const char *)F.ops[p].raw + 0x1d8); break; }   /* (an op made here: the name nci_write.c gives it) */
            char dir[0x400]; if (nm[0] && mcam_nci_dir(T, dir, sizeof dir)) {   /* build_filename_s(name, 0x104, NCIPrefix(group), ".nci") @1806f1f00; ours: a folder not known on this host - the name stays */
                const char *b = nm; for (const char *c = nm; *c; c++) if (*c == '\\' || *c == '/' || *c == ':') b = c + 1;
                snprintf(base, sizeof base, "%.260s", b); char *dot = strrchr(base, '.'); if (dot) *dot = 0;
                size_t l = strlen(dir);
                snprintf(nm, 0x104, "%s%s%s.nci", dir, l && dir[l - 1] == '\\' ? "" : "\\", base);
                memset(o->nr + 0x1d8, 0, 0x104); memcpy(o->nr + 0x1d8, nm, strlen(nm));
            }
            xm_wi(o->nr, 0x160, T->grp_prog); xm_wi(o->nr, 0x164, T->ctl_ok ? (int32_t)T->ctl_seq[0] : 1); xm_wi(o->nr, 0x168, T->ctl_ok ? (int32_t)T->ctl_seq[1] : 1);
            op_compat_coolant(T, o->nr);
        }
        if ((x->unch || (mode == OPXM_GCOPY && o->c.data >= 2)) && !op_compat_notool(oc, 0) && (op_compat_is_lathe(oc) || op_compat_is_wire(oc))) { xm_refuse(i, "the copy of a lathe or wire tool for the other machine group is not ported"); goto no; }
        /* (a lathe / wire op that is deleted, or whose copy is left out: OPD-7b, the user 2026-12-17 - an approved deviation: its tool is NOT copied into the target group;
           Mastercam leaves a copy there that no op uses (MoveGroup / CopyGroup -> list_ltl_copy)) */
        if (!op_compat_notool(oc, x->grp ? 0 : 1) && (op_compat_is_mill(oc) || op_compat_is_router(oc))) {
            int t = xm_op_tool(i, o->rec), found = 0, to = -1;
            o->cand = t;
            if (t >= 0 && (mode == OPXM_COPY || x->grp)) for (int p = 0; p < n; p++) if (p != q && x->o[p].tool >= 0 && x->o[p].cand == t) { to = x->o[p].tool; break; }   /* list_op_copy's IDmap, MoveGroup's two lists: one copy of a tool per drop (CopyGroup passes no map: l.5931) */
            if (t >= 0 && to < 0 && (to = xm_tool_to_group(x, i, t, &found)) < 0) goto no;
            if (to >= 0) {
                Tool *nt = &F.tools[to]; uint8_t *b = o->nr + 0x348, old[0x288]; memcpy(old, b, sizeof old);
                /* (the toolpath kept / copied with the op has the old number in its 1002 records: bnci_copy_section FUN_180085370 changes ids and slots only) */
                if (nt->num != ri(old, 0) && !del && !(xm_camop(i) >= 0 && op_dirty(i))) { xm_refuse(i, "the existing tool has another tool number than the one in the operation's toolpath, which is not ported"); goto no; }
                tool_op_info(nt, b); xm_wi(b, 0x274, tmg);
                if (nt->has_asm_id) memcpy(o->nr + 0x1200, nt->asm_id, 16); else memset(o->nr + 0x1200, 0, 16);
                if (copy) {                                 /* init_op_tool_info(op, tool, 1, 0, 0, 0, true) (decomp/mccore_toolfilt.c l.5371) */
                    memcpy(b + 0x50, old + 0x50, 2); b[0x4c] = old[0x4c];
                    int mode = T->have_grp ? T->grp_fs_mode : FS_TOOL;
                    if (tool_archive_feedlock(&F) || mode == FS_USER) { memcpy(b + 0x30, old + 0x30, 24); memcpy(b + 0x48, old + 0x48, 4); b[0x4e] = b[0x4f] = old[0x4e]; }
                    else if (mode != FS_TOOL) { xm_refuse(i, "its feeds and speeds would be calculated again from the group's material or defaults (Lock Feedrates is off), which is not ported"); goto no; }
                    if (T->ctl_found && T->ctl_addreg == 0) { xm_wi(b, 0x2c, T->ctl_lofs + nt->num); xm_wi(b, 0x28, T->ctl_dofs + nt->num); }   /* tp_tool_offset (mccore 1800dc270) */
                }
                o->tool = to;
            }
        }
        if (x->unch) { o->nocombo = 1; o->c.data = 5; continue; }                              /* the group moved although its user said Cancel / an op cannot run there: nothing more */
        /* ---- DroppedOpCompatibility once more (the op with its new tool), UpdateOperations and UpdateAxisCombinations by its data level */
        op_compat_free(&o->c); op_compat(&F, T, smg, tmg, o->nr, o->n, &o->c);
        if (o->c.nd[0]) { xm_refuse(i, o->c.nd); goto no; }
        if (o->c.data < 2 && (copy || mode == OPXM_GMACH)) { o->gone = 1; continue; }
        if (del) { xm_refuse(i, "its check changes with its new tool, which is not ported"); goto no; }
        if (o->c.data < 3) { xm_refuse(i, op_compat_level_text(o->c.data)); goto no; }   /* (2: lathe threads / points only) */
        if (o->c.data == 3 && op_compat_cross_face(oc)) { xm_refuse(i, "a cross / face operation's planes would be set again (SetMillingOpPlanes), which is not ported"); goto no; }
        if (o->c.data < 5 && (xm_camop(i) < 0 && !copy) && op_dirty_edit(i)) { xm_refuse(i, "it has changed parameters and must be changed for the machine: regenerate it first"); goto no; }
        if (o->c.data == 3 && (xm_camop(i) >= 0 || copy)) { xm_refuse(i, "the machine does not support its compensation type or axis substitution; changing a copy or an operation made here for it is not ported"); goto no; }
        if (o->c.has_combo) { xm_wi(o->nr, 0x1224, o->c.combo_id); xm_wi(o->nr, 0x1220, o->c.stream); o->nr[0xff] = 0; }
    }
    {   int ng = 0; size_t w = 0; for (int q = 0; q < n; q++) ng += x->o[q].gone;
        if (ng) { x->gtx = malloc(500 * (size_t)ng + 1); for (int q = 0; q < n; q++) if (x->o[q].gone) w += xm_line(idx[q], x->gtx + w, 500); }
        if (ng && mode == OPXM_GMACH && !xm_warn_delete(x, idx)) goto no;   /* (the last step: nothing has changed yet, and no refusal comes after the answer) */
    }
    return x;
no: opxm_end(x, 0);
    return NULL;
}
int opxm_gone(const OpXm *x, int q) { return x->o[q].gone; }
int opxm_unchecked(const OpXm *x) { return x->unch; }
const char *opxm_gone_list(const OpXm *x, const char **mg) { *mg = x->mgn; return x->gtx; }   /* the ops of opxm_gone, one per line; NULL = none */
void opxm_end(OpXm *x, int ok) {
    if (!x) return;
    if (!ok) while (F.ntools > x->nt0) { F.ntools--; free(F.tools[F.ntools].holder_rz); memset(&F.tools[F.ntools], 0, sizeof F.tools[0]); }
    for (int q = 0; q < x->n; q++) { free(x->o[q].rec); free(x->o[q].nr); op_compat_free(&x->o[q].c); }
    if (x->tl_own) mcam_free(&x->TL);
    free(x->gtx); free(x->o); free(x);
}

/* ---- the change on a stored op: its record fields, the slot in its NCI (the tool step rewrites every 1016 record, +0x60), and the project's line */
static void xm_nci_slot(Op *o) {
    for (size_t at = 0; o->nci && at + 2 <= o->nci_n; ) {
        uint16_t z = (uint16_t)(o->nci[at] | o->nci[at + 1] << 8); if (z == 0 || at + 2 + z > o->nci_n) break;
        if (z >= 0x64 && rs(o->nci, (int)at + 2) == 1016) xm_wi(o->nci, (int)at + 2 + 0x60, o->slot);
        at += 2 + (size_t)z;
    }
}
static void xm_log(Op *o, char kind, double minarc, const uint8_t *r) {
    size_t len = 0; for (int q = 0; q < MCAM_NXMACH; q++) len += mcam_xmach_rng[q][1];
    size_t l0 = o->xm_log ? strlen(o->xm_log) : 0; char *s = o->xm_log = realloc(o->xm_log, l0 + 2 * len + 100); s += l0;
    s += sprintf(s, "XMACH %d %d %c %a ", o->id, o->xmach, kind, minarc);
    for (int q = 0; q < MCAM_NXMACH; q++) for (uint32_t b = 0; b < mcam_xmach_rng[q][1]; b++) s += sprintf(s, "%02x", r[mcam_xmach_rng[q][0] + b]);
    strcpy(s, "\n");
}
/* R's fields into the stored op I: KIND T as they are, B with the NCI patched (bnci_update, bnci_update.c). 0 = B failed, nothing changed */
static int xm_set(int i, char kind, double minarc, const uint8_t *r, int xmach, int grp) {
    Op *o = &F.ops[i];
    if (kind == 'B') {
        uint8_t *nr = malloc(o->raw_n); memcpy(nr, o->raw, o->raw_n); BnciuStats st; char m[300];
        for (int q = 0; q < MCAM_NXMACH; q++) memcpy(nr + mcam_xmach_rng[q][0], r + mcam_xmach_rng[q][0], mcam_xmach_rng[q][1]);
        int ok = bnciu_apply(&F, i, nr, o->raw_n, minarc, &st, m, sizeof m);
        free(nr); if (!ok) return 0;
        o = &F.ops[i];
    } else for (int q = 0; q < MCAM_NXMACH; q++) memcpy(o->raw + mcam_xmach_rng[q][0], r + mcam_xmach_rng[q][0], mcam_xmach_rng[q][1]);
    o->xmach = xmach | (grp ? 4 : 0); o->slot = ri(o->raw, 0x5ac); if (!grp) { o->nci_slot = o->slot; xm_nci_slot(o); }
    xm_log(o, grp ? kind | 32 : kind, minarc, r);
    return 1;
}
/* ... on an op of ours (and on a stored op's pending edit): its tool and axis combination; the values the save takes from the parameters. 1 = VALUES of
   P differ from the record R (feeds, speed, coolant: they belong to the toolpath) */
static void xm_rp_drop(CamParams *p, int off) { int j = 0; for (int k = 0; k < p->nrpatch; k++) if (p->rpatch[k].off != off || p->rpatch[k].height) p->rpatch[j++] = p->rpatch[k]; p->nrpatch = j; }
static void xm_set_dh(CamParams *p, const uint8_t *b, int off, int32_t v) { xm_rp_drop(p, off); if (v != ri(b, off - 0x348)) cam_rpatch_set(p, off, &v, 4); }
/* DH: the diameter / length offset to keep (an op whose NCI is kept posts the ones in it), NULL = the record's */
static void xm_params(CamParams *p, const XmOp *o, int grp, const int32_t *dh) {
    const uint8_t *r = o->nr;
    if (o->tool >= 0) {
        const Tool *t = &F.tools[o->tool]; uint8_t b[0x288]; tool_op_info(t, b);
        p->tool_num = t->num; p->tool_slot = t->slot;
        for (int k = 0; k < 2; k++) xm_set_dh(p, b, k ? 0x374 : 0x370, dh ? dh[k] : ri(r, k ? 0x374 : 0x370));
    }
    if (grp) { snprintf(p->nci_name, sizeof p->nci_name, "%.260s", (const char *)r + 0x1d8); for (int k = 0x160; k < 0x16c; k += 4) cam_rpatch_set(p, k, r + k, 4); }
    if (o->c.has_combo && !o->nocombo) { cam_rpatch_set(p, 0x1224, r + 0x1224, 4); cam_rpatch_set(p, 0x1220, r + 0x1220, 4); cam_rpatch_set(p, 0xff, r + 0xff, 1); }   /* 0xff: op +0x97 = 0 (a copy's record is its source's) */
}
static int xm_values_differ(const XmOp *o) {
    static const int R[][2] = { { 0x378, 8 }, { 0x380, 8 }, { 0x388, 8 }, { 0x390, 4 }, { 0x398, 2 }, { 0xb50, 1 }, { 0xb52, 40 } };
    for (int k = 0; k < 7; k++) if (memcmp(o->rec + R[k][0], o->nr + R[k][0], (size_t)R[k][1])) return 1;
    return 0;
}
static void xm_values(CamParams *p, const XmOp *o) {
    const uint8_t *r = o->nr; double f0 = p->feed;
    p->feed = rd(r, 0x378); p->plunge_feed = rd(r, 0x380); if (rd(r, 0x388) > 0) p->mc_rrate = rd(r, 0x388); p->rpm = ri(r, 0x390);
    if (p->back_feed > 0 && fabs(p->back_feed - f0) < 1e-9 && fabs(rd(o->rec, 0x1248)) <= 1e-5) p->back_feed = p->feed;   /* 2D High Speed: back feed 0 = the op's feed (cam_fileop.c) */
    int w = rs(r, 0x398), tw = w; if (o->tool >= 0) { uint8_t b[0x288]; tool_op_info(&F.tools[o->tool], b); tw = rs(b, 0x50); }
    xm_rp_drop(p, 0x398); p->coolant = w == 16;
    if ((w == 16) != (tw == 16)) tw = w == 16 ? 16 : 8;     /* (the word mcam_saveops.c writes) */
    if (tw != w) cam_rpatch_set(p, 0x398, r + 0x398, 2);
    if (memcmp(o->rec + 0xb50, r + 0xb50, 42)) { cam_rpatch_set(p, 0xb50, r + 0xb50, 1); for (int k = 0; k < 20; k++) cam_rpatch_set(p, 0xb52 + 2 * k, r + 0xb52 + 2 * k, 2); }
}
/* the diameter / length offset op C posts: its own, else its tool's */
static void xm_dh(const CamOp *c, int32_t v[2]) {
    int t = -1; for (int k = 0; k < F.ntools && t < 0; k++) if (c->p.tool_slot > 0 && F.tools[k].slot == c->p.tool_slot && F.tools[k].num == c->p.tool_num) t = k;
    for (int k = 0; k < F.ntools && t < 0; k++) if (F.tools[k].num == c->p.tool_num) t = k;
    uint8_t b[0x288]; memset(b, 0, sizeof b); if (t >= 0) tool_op_info(&F.tools[t], b);
    for (int k = 0; k < 2; k++) { int off = k ? 0x374 : 0x370; v[k] = ri(b, off - 0x348); for (int r = 0; r < c->p.nrpatch; r++) if (c->p.rpatch[r].off == off && !c->p.rpatch[r].height) memcpy(&v[k], c->p.rpatch[r].v, 4); }
}
/* the NCI section op C (made here, at I) is posted / saved with, and the record it is written from; NULL = not written */
static uint8_t *xm_section(int i, CamOp *c, size_t *n, uint8_t **rec) {
    NciwView v; char e[600] = ""; uint8_t *s = NULL; CamOp *ed = c->edit; *rec = NULL; c->edit = NULL; c->op_index = i;
    if (nciw_view(&F, &c, 1, mcam_is_metric(&F), &v, e, sizeof e)) {
        const Op *o = &v.G.ops[i];
        if (o->nci && o->nci_n && o->raw_n >= 0x2938) { *n = o->nci_n; s = malloc(o->nci_n); memcpy(s, o->nci, o->nci_n); *rec = malloc(o->raw_n); memcpy(*rec, o->raw, o->raw_n); }
        nciw_view_free(&v);
    }
    c->edit = ed; return s;
}
/* level 4: bnci_update(the op after its tool step = NT, the op corrected = O->nr) on the NCI C is posted with: a value is replaced where the NCI holds the op's
   old one (bnci_update.c; a plunge at the feed's value takes the feed's new one when the plunge feed itself does not change). C's parameters get the same
   replacements and its toolpath is computed from them, as the project does on open; they are kept only when the section written from them is, byte by byte,
   the patched one - so the session, the project and the saved part post the same. 0 = not patched, nothing changed */
static int xm_patch_camop(int i, CamOp *c, const XmOp *o, const uint8_t *nt, double ma) {
    for (int t = 0; t < F.ntp; t++) {                       /* DontAllow: an op a Transform / Stock Model is made from (xfop_has_dependents, for an op made here) */
        const TpRef *r = &F.tp[t]; if (r->kind != 23 || !(r->src_uid ? c->p.xf_uid == r->src_uid : c->p.file_op_id > 0 && c->p.file_op_id == r->chain)) continue;
        for (int j = 0; j < F.nops; j++) if (F.ops[j].id == r->op_id && F.ops[j].raw && xm_camop(j) < 0) return 0;
    }
    size_t an = 0, bn = 0; uint8_t *ra = NULL, *rb = NULL, *a = xm_section(i, c, &an, &ra), *b = NULL; BnciuStats st; char m[300]; int ok = 0;
    if (a && bnciu_patch(a, an, nt + 0x68, o->n - 0x68, o->nr + 0x68, o->n - 0x68, ma, &st, m, sizeof m)) {
        XmOp t = *o; t.rec = ra; t.nr = malloc(o->n); memcpy(t.nr, ra, o->n);
        for (int k = 0; k < 3; k++) {                       /* feed, plunge, retract */
            int at = 0x378 + 8 * k; double v = rd(ra, at);
            if (rd(nt, at) != rd(o->nr, at) && rd(nt, at) == v) memcpy(t.nr + at, o->nr + at, 8);
            else if (k && rd(nt, 0x378) != rd(o->nr, 0x378) && rd(nt, 0x378) == v) memcpy(t.nr + at, o->nr + 0x378, 8);
        }
        if (!memcmp(ra + 0x390, nt + 0x390, 4)) memcpy(t.nr + 0x390, o->nr + 0x390, 4);
        if (!memcmp(ra + 0x398, nt + 0x398, 2)) memcpy(t.nr + 0x398, o->nr + 0x398, 2);
        CamOp *d = camop_clone(c); xm_values(&d->p, &t);
        free(d->m); d->m = NULL; d->nm = 0; cam_set_prev_ops_fn(cui_prev_ops);
        int src_tp = d->p.src_tp, okg = cam_generate(&F, d); d->p.src_tp = src_tp;
        if (okg) b = xm_section(i, d, &bn, &rb);
        if (b && an == bn && !memcmp(a, b, an)) { ok = 1; c->p = d->p; Move *mv = c->m; int nm = c->nm; c->m = d->m; c->nm = d->nm; d->m = mv; d->nm = nm; }
        free(t.nr); cam_op_free(d);
    }
    free(a); free(b); free(ra); free(rb);
    return ok;
}
/* op Q of the plan applied: I = its place in F.ops now (a moved op, or the copy made of it) */
void opxm_apply(OpXm *x, int q, int i) {
    XmOp *o = &x->o[q]; int k = xm_camop(i); const McamFile *T = x->tl_own ? &x->TL : &F; const uint32_t (*cr)[2]; int ncr = op_compat_ranges(&cr);
    int hst = !x->copy && !x->grp && rs(o->rec, 0x6c) == 0x86 && o->rec[0x1228] < 2 && o->rec[0x17c8];   /* MoveOperation's tail: a 2D High Speed op of these two styles -> op +0x94 = 1 (moves only) */
    if (k < 0) {                                            /* a stored op, moved */
        int xm = F.ops[i].xmach | 1; if (memcmp(o->rec + 0xb50, o->nr + 0xb50, 42)) xm |= 2;
        if (o->c.data == 4) {                               /* the corrections: bnci_update(old op, new op); it fails -> dirty as at level 3 */
            double ma = T->ctl_ok && T->ctl_arcfeed && T->mach_ok ? T->mach_minarc[mcam_is_metric(T) != 0] : -1;
            xm_set(i, 'T', 0, o->nr, xm, x->grp);
            for (int c = 0; c < ncr; c++) memcpy(o->nr + cr[c][0], o->c.cor + cr[c][0], cr[c][1]);
            if (xfop_has_dependents(F.ops[i].id) || !xm_set(i, 'B', ma, o->nr, xm | 2, x->grp)) {   /* (DontAllow: an op with dependents) */
                o->nr[0xba3] = 0; xm_set(i, 'T', 0, o->nr, xm | 2, x->grp); hst = 1; }
        } else {
            if (o->c.data == 3) { for (int c = 0; c < ncr; c++) memcpy(o->nr + cr[c][0], o->c.cor + cr[c][0], cr[c][1]); o->nr[0xba3] = 0; hst = 1; xm |= 2; }
            xm_set(i, 'T', 0, o->nr, xm, x->grp);
        }
        CamOp *e = op_dirty_edit(i);                        /* (its parameters not regenerated yet) */
        if (e) { xm_params(&e->p, o, x->grp, NULL); if (xm_values_differ(o)) xm_values(&e->p, o); }
        if (hst) F.ops[i].regen = 1;
        return;
    }
    /* an op made here (OPD-6, as Mastercam): its record gets the new values, its NCI keeps the ones it was made with - the op itself (posted) stays, EDIT holds the
       record's (cam2d.h CamOp.edit); at level 4 the NCI is patched; a dirty op stays dirty */
    CamOp *c = camops[k]; int32_t dh[2]; xm_dh(c, dh);
    uint8_t *nt = NULL; if (o->c.data == 4) { nt = malloc(o->n); memcpy(nt, o->nr, o->n); for (int r = 0; r < ncr; r++) memcpy(o->nr + cr[r][0], o->c.cor + cr[r][0], cr[r][1]); }
    int dv = xm_values_differ(o) || dh[0] != ri(o->nr, 0x370) || dh[1] != ri(o->nr, 0x374);
    xm_params(&c->p, o, x->grp, dh);
    if (c->edit) { xm_params(&c->edit->p, o, x->grp, NULL); if (dv) xm_values(&c->edit->p, o); }
    else if (dv) { CamOp *e = camop_clone(c); xm_params(&e->p, o, x->grp, NULL); xm_values(&e->p, o); op_keep_edit(i, e); }
    if (nt && !c->dirty) { double ma = T->ctl_ok && T->ctl_arcfeed && T->mach_ok ? T->mach_minarc[mcam_is_metric(T) != 0] : -1; if (!xm_patch_camop(i, c, o, nt, ma)) { uint8_t z = 0; cam_rpatch_set(&(c->edit ? c->edit : c)->p, 0xba3, &z, 1); hst = 1; } }   /* it fails: dirty as at level 3 */
    free(nt);
    if (hst) c->dirty |= CAM_DIRTY_PARAMS;
}

/* ---- the project: the stored ops' changes, in the order they were made */
void opxm_project_write(FILE *f) { for (int i = 0; i < F.nops; i++) if (F.ops[i].xm_log && F.ops[i].raw) fputs(F.ops[i].xm_log, f); }
void opxm_project_read(const char *ln) {
    if (!strncmp(ln, "NCIEDIT ", 8)) {                       /* a stored op's feeds / speed edited in its dialog (cui_ops.c pp_ok_bnciu) */
        int q = atoi(ln + 8); char m[300];
        for (int i = 0; i < F.nops; i++) if (F.ops[i].id == q && F.ops[i].raw && xm_camop(i) < 0) {
            if (!bnciu_replay(&F, i, ln, m, sizeof m)) fprintf(stderr, "project: NCIEDIT of operation %d not applied: %s\n", q, m);
            return; }
        return;
    }
    int id = 0, xm = 0, pos = 0; char kind = 0; double ma = 0;
    if (sscanf(ln, "XMACH %d %d %c %la %n", &id, &xm, &kind, &ma, &pos) < 4) return;
    for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id && F.ops[i].raw && F.ops[i].raw_n >= 0x1228 && xm_camop(i) < 0) {
        uint8_t *r = calloc(1, F.ops[i].raw_n); const char *h = ln + pos; int bad = 0;
        for (int q = 0; q < MCAM_NXMACH && !bad; q++) for (uint32_t b = 0; b < mcam_xmach_rng[q][1]; b++) { if (!hex_byte(h, &r[mcam_xmach_rng[q][0] + b])) { bad = 1; break; } h += 2; }
        if (bad || !xm_set(i, (char)(kind & ~32), ma, r, xm, (kind & 32) != 0)) fprintf(stderr, "project: XMACH of operation %d not applied\n", id);
        free(r); return;
    }
}

/* tests: opxm - per op what a drop into another machine group changes (record fields as stored / as the save would write them, the slots in its NCI),
   then the tools; opxmset:OP:OFF:HEX - bytes of a stored op's record as a part could hold them (synthetic cases); opxmlim:GROUP:OFF:VALUE - a double in
   a machine group's machine record */
int cui_opxmach_script(const char *st, const char *arg) {
    if (!strcmp(st, "opxmset") || !strcmp(st, "opxmlim")) {
        int a = 0, off = 0; char v[80] = "";
        if (!loaded || !arg || sscanf(arg, "%d:%x:%79s", &a, (unsigned *)&off, v) != 3) return 1;
        if (st[4] == 's') { if (a >= 1 && a <= F.nops && F.ops[a - 1].raw) for (int k = 0; v[2 * k] && v[2 * k + 1] && (uint32_t)(off + k) < F.ops[a - 1].raw_n; k++) { unsigned b = 0; sscanf(v + 2 * k, "%2x", &b); F.ops[a - 1].raw[off + k] = (uint8_t)b; } return 1; }
        double d = atof(v); int32_t m = 0; for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].id == a) m = F.lgrp_mach[i];
        for (int k = 0; k < F.nmdrec; k++) if (F.mdrec[k].sub == 22 && F.mdrec[k].idn == m && (uint32_t)off + 8 <= F.mdrec[k].n) memcpy(F.mdrec[k].body + off, &d, 8);
        return 1;
    }
    if (strcmp(st, "opxm")) return 0;
    for (int i = 0; loaded && i < F.nops; i++) {
        uint32_t n = 0; char why[300] = ""; uint8_t *r = xm_record(i, &n, why, sizeof why); int k = xm_camop(i);
        printf("    opxm %d %s%d", i + 1, k >= 0 ? "C" : "S", k >= 0 ? k : F.ops[i].id);
        if (!r) { printf(" %s\n", why); continue; }
        printf(" group %d/%d slot %d T%d D%d H%d tmg %d combo %d stream %d F%g P%g R%g S%d cool %d can %d comp %d 97=%d dirty %d xm %d", ri(r, 0x2f4), ri(r, 0x5bc), ri(r, 0x5ac), ri(r, 0x348), ri(r, 0x370), ri(r, 0x374),
               ri(r, 0x348 + 0x274), ri(r, 0x1224), ri(r, 0x1220), rd(r, 0x378), rd(r, 0x380), rd(r, 0x388), ri(r, 0x390), rs(r, 0x398), r[0xb50], rs(r, 0x5d0), r[0xff], op_dirty(i), F.ops[i].xmach);
        printf(" prog %d seq %d %d '%.260s'", ri(r, 0x160), ri(r, 0x164), ri(r, 0x168), (const char *)r + 0x1d8);
        uint8_t *c = NULL; size_t cn = 0;   /* the slots in its stored toolpath (the 1016 records), as they would be saved */
        if (mcam_op_nci_section(&F, i, &c, &cn)) { int ns = 0, bad = 0, sl = 0, own = F.ops[i].nci_slot;
            for (size_t at = 0; at + 2 <= cn; ) { uint16_t z = (uint16_t)(c[at] | c[at + 1] << 8); if (!z || at + 2 + z > cn) break;
                if (z >= 0x64 && rs(c, (int)at + 2) == 1016) { int v = own > 0 ? own : ri(c, (int)at + 2 + 0x60); if (ns++ && v != sl) bad++; sl = v; }
                at += 2 + (size_t)z; }
            printf(" nci %d x slot %d%s", ns, sl, bad ? " MIXED" : ""); free(c); }
        putchar('\n'); free(r);
    }
    for (int t = 0; loaded && t < F.ntools; t++) printf("    opxm tool T%d slot %d group %d%s %s\n", F.tools[t].num, F.tools[t].slot, xm_tool_group(&F.tools[t], -1), F.tools[t].xmg ? " copied" : "", F.tools[t].name);
    for (int t = 0; loaded && t < F.nltl; t++) if (!F.ltl[t].lib && F.ltl[t].n >= 0x9e0) printf("    opxm lathe tool slot %d group %d\n", ri(F.ltl[t].body, 0), ri(F.ltl[t].body, 0x9dc));   /* (lathe_tool.h) */
    return 1;
}
