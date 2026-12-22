/* lathe_axis.c - Mastercam 2017 lathe axis combinations and the default lathe Tplane of a new lathe op.
 * Spec: ../formats/lathe.md section 8 "Axis combination and default Tplane". Sources: mcmachinedef.dll
 * (~/mastercam-re/work/lathe/mdef/mdef_all.c), mclathe.dll (~/mastercam-re/work/lathe/dump/mclathe_all.c; PrevTurningOpSpindleReference
 * also from the disassembly). Record body = ent +0x68; a class object's "this + 8" is the body (CAxisCombination::GetFromDb
 * 0x180013ab0 copies the 0x1ea0-byte body to this+8; CComponentGroup / CComponentGroupParams: this+0x84 / +0x8 / +0xc read as body
 * +0x7c / +0 / +4 - matched to every record of lathe.mcam_8 / millturn.mcam_8), a component's Params (CMachineComponent::Params)
 * is its body (Type = Params +0x7c, as nci_write.c reads it). */
#include "lathe_axis.h"
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mdef_read.h"

static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int16_t rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

static const struct McMdRec *md(const McamFile *f, int sub, int32_t idn) {
    if (!idn) return NULL;
    for (int i = 0; i < f->nmdrec; i++) if (f->mdrec[i].sub == sub && f->mdrec[i].idn == idn) return &f->mdrec[i];
    return NULL;
}
int32_t la_machine_group_of(const McamFile *f, int32_t gid) {   /* OMgetGrpMachineGroup: the root of the +0x10c parent chain */
    for (int hop = 0; hop < 32; hop++) {
        int k = -1; for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == gid) k = i;
        if (k < 0) return 0;
        if (f->lgrp[k].parent == 0) return gid;
        gid = f->lgrp[k].parent;
    }
    return 0;
}
/* OMgetOpMachine: the machine record (ASSOC 22, CCNCMachine::InitFromDb 0x180057e30 get_assoc_ent_ent_idn(0x16): body = CCNCMachine
   this+0xd8) whose ent id is the machine group's +0x1170 */
static const uint8_t *machine_of(const McamFile *f, int32_t grp, char *err, size_t errn) {
    int k = -1; for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == grp) k = i;
    if (k < 0 || !f->lgrp_mach) { snprintf(err, errn, "machine group %d is not in the part", grp); return NULL; }
    const struct McMdRec *m = md(f, 22, f->lgrp_mach[k]);
    if (!m || m->n < 0xe40) { snprintf(err, errn, "machine group %d has no machine definition record (ent %d)", grp, f->lgrp_mach[k]); return NULL; }
    return m->body;
}

/* a component stored as an archive (ClassEnt, ASSOC 0x25..0x28: MdComponent::Serialize mccore 0x180186b70; formats/machine_def.md 2.2) as its Params
   struct (mdef_read.c mdef_a38_params: the layout of an ASSOC 12 body; UParams +0x4a0 is not read there and stays 0). The shared "Lathe Default MM"
   machine keeps its turrets so: without them its tool lists have no tool component. Only tool side components (type 200..0x133) are taken,
   and the linear axes (type 4) of a Mastercam 2018 part (ASSOC 0x2a; their UParams read from 2018 records, no decompile - user decision
   POST-2018, mdef_read.c a42_params): tien.mcam's combination 412 lists its Z / X / Y axes 377 .. 379 so (RapidFeedrate 25000 = the
   stored rapids) */
static _Thread_local struct { const uint8_t *key; uint8_t up; uint8_t p[MDEF_PARAMS_SIZE]; } ArchC[64];
static const uint8_t *arch_params(const McamFile *f, int32_t id) {
    static _Thread_local int nx;
    const struct McMdRec *r = NULL; for (int s = 0x25; s <= 0x2a && !r; s = MDEF_CLASSENT_NEXT(s)) r = md(f, s, id);
    if (!r) return NULL;
    int k = 0; while (k < 64 && ArchC[k].key != r->body) k++;
    if (k == 64) { k = nx; nx = (nx + 1) % 64; }
    uint8_t *e = calloc(1, 0x68 + (size_t)r->n); if (!e) return NULL;
    memcpy(e + 0x34, &id, 4); memcpy(e + 0x68, r->body, r->n);
    int ok = mdef_a38_params(e, 0x68 + r->n, ArchC[k].p); free(e);
    ArchC[k].key = ok ? r->body : NULL; ArchC[k].up = ok == 2;
    int t = rd32(ArchC[k].p + 0x7c);
    return ok && ((t >= 200 && t <= 0x133) || (t == 4 && ok == 2)) ? ArchC[k].p : NULL;
}
/* the component's UParams are known: an ASSOC 12 body long enough (0x4a0 + 0x1b0), or an archive whose UParams were read (arch_params) */
static int uparams_known(const McamFile *f, const uint8_t *c) {
    for (int k = 0; k < 64; k++) if (ArchC[k].key && ArchC[k].p == c) return ArchC[k].up;
    for (int q = 0; q < f->nmdrec; q++) if (f->mdrec[q].body == c) return f->mdrec[q].n >= 0x4a0 + 0x1b0;
    return 0;
}

/* ---- the machine's axis combinations (CCNCMachine::InitAxisCombinationsFromDb 0x1800628d0: the id list (ASSOC 15: +0 count, +8 ids)
   named by AxisComboList_ent_idn 0x180061a20 = machine this+0xf14 = body +0xe3c, in list order; each a CAxisCombination built from
   its ASSOC 26 record (GetFromDb 0x180013ab0); InitSuccf (this+0x3dbc) taken as set for a record that exists) */
typedef LaAc Ac;   /* (lathe_axis.h: op_compat.c reads them too) */
#define AC_MAX LA_AC_MAX
static int combos(const McamFile *f, const uint8_t *mach, Ac *out, int max) {
    const struct McMdRec *l = md(f, 15, rd32(mach + 0xe3c));
    if (!l || l->n < 8) return 0;
    int cnt = rd32(l->body), n = 0;
    for (int i = 0; i < cnt && n < max && 8 + 4 * (uint32_t)i + 4 <= l->n; i++) {
        const struct McMdRec *r = md(f, 26, rd32(l->body + 8 + 4 * i));
        if (!r || r->n < 0x1e78) continue;
        Ac *a = &out[n++]; memset(a, 0, sizeof *a); a->b = r->body; a->id = r->idn;
        /* GetFromDb: groups k = 0, 1 (k <= (Type == 5) + 1 - 1; Type 2 here): Group_ent_idn 0x180014510 = this+0x1de0 + 4k = body
           +0x1dd8; FindGroupFromByEntIdn -> the ASSOC 13 record; its component list CompList_ent_idn 0x180012960 = body +0x1de0 + 4k
           (ASSOC 15) -> FindComponentByEntIdn of each id (ASSOC 12; one not found is left out); no group -> an empty list */
        for (int k = 0; k < 2; k++) {
            const struct McMdRec *g = md(f, 13, rd32(r->body + 0x1dd8 + 4 * k));
            a->grp[k] = g && g->n >= 0x80 ? g->body : NULL;
            if (!a->grp[k]) continue;
            const struct McMdRec *cl = md(f, 15, rd32(r->body + 0x1de0 + 4 * k));
            if (!cl || cl->n < 8) continue;
            int cc = rd32(cl->body);
            for (int j = 0; j < cc && a->ncomp[k] < 32 && 8 + 4 * (uint32_t)j + 4 <= cl->n; j++) {
                const struct McMdRec *c = md(f, 12, rd32(cl->body + 8 + 4 * j));
                if (c && c->n >= 0x640) a->comp[k][a->ncomp[k]++] = c->body;
                else if (!c) { const uint8_t *q = arch_params(f, rd32(cl->body + 8 + 4 * j)); if (q) { a->comp[k][a->ncomp[k]++] = q; if (rd32(q + 0x7c) != 4) a->arch = 1; } }
            }
        }
    }
    return n;
}
static int ctype(const uint8_t *c) { return rd32(c + 0x7c); }   /* CMachineComponent::Type 0x18008fec0 = Params +0x7c */
/* CompListIsPart 0x1800126e0: the list's last component's type in [100, 108]; CompListIsTool 0x1800127a0: [200, 207] or [300, 307] */
static int list_is_part(const Ac *a, int k) { if (!a->ncomp[k]) return 0; int t = ctype(a->comp[k][a->ncomp[k] - 1]); return t > 99 && t < 0x6d; }
static int list_is_tool(const Ac *a, int k) { if (!a->ncomp[k]) return 0; int t = ctype(a->comp[k][a->ncomp[k] - 1]); return (t >= 200 && t <= 0xcf) || (t >= 300 && t <= 0x133); }
/* CompListIsTooling 0x180012890: the last component's type in [400, 0x194] */
static int list_is_tooling(const Ac *a, int k) { if (!a->ncomp[k]) return 0; int t = ctype(a->comp[k][a->ncomp[k] - 1]); return t >= 400 && t <= 0x194; }
/* GroupByClass 0x180014480: class 1 -> the group of the part list, 2 -> of the tool list (list 0 first); -1 none */
static int group_by_class(const Ac *a, int cls) {
    if (cls == 1) return list_is_part(a, 0) ? 0 : list_is_part(a, 1) ? 1 : -1;
    if (cls == 2) return list_is_tool(a, 0) ? 0 : list_is_tool(a, 1) ? 1 : -1;
    if (cls == 3) return list_is_tooling(a, 0) ? 0 : list_is_tooling(a, 1) ? 1 : -1;
    return -1;
}
/* CComponentGroup::MatchParams 0x1800a11e0 / IsClassAndType 0x1800a0940: the group's params chain (InitParamListFromDb 0x1800a0390:
   head = group this+0x84 = body +0x7c, each ASSOC 21 record: +0 class (CComponentGroupParams::Class = this+8), +4 type (+0xc), +0xc the
   next record's id) has class CLS and type TYPE (TYPE -1: class only, CComponentGroup::IsClass 0x1800a08b0 with param_2 0) */
static int grp_has(const McamFile *f, const uint8_t *g, int cls, int type) {
    if (!g) return 0;
    int32_t id = rd32(g + 0x7c);
    for (int hop = 0; id && hop < 64; hop++) {
        const struct McMdRec *p = md(f, 21, id);
        if (!p || p->n < 0x10) return 0;
        if (rd32(p->body) == cls && (type < 0 || rd32(p->body + 4) == type)) return 1;
        id = rd32(p->body + 0xc);
    }
    return 0;
}
/* CAxisCombination::IsMapped 0x180014940: a group of class 0x65 or 100 (CComponentGroup::IsMapped 0x1800a0d30) */
static int is_mapped(const McamFile *f, const Ac *a) {
    for (int k = 0; k < 2; k++) if (grp_has(f, a->grp[k], 0x65, -1) || grp_has(f, a->grp[k], 100, -1)) return 1;
    return 0;
}
/* GroupsMatchByClassAndType(int, int) 0x1800146b0 */
static int groups_match(const McamFile *f, const Ac *a, int cls, int type) {
    int k = group_by_class(a, cls);
    return k >= 0 && grp_has(f, a->grp[k], cls, type);
}
/* ActiveSpindle 0x180011a90 (PartGroup 0x1800171b0 = GroupByClass(1) for an unmapped combination) / ActiveTurret 0x180011b90
   (ToolGroup 0x180018a90 = GroupByClass(2)); machine Type 2 checked by the caller */
static int ac_spindle(const McamFile *f, const Ac *a) {
    int k = group_by_class(a, 1); if (k < 0) return -1;
    const uint8_t *g = a->grp[k];
    if (grp_has(f, g, 1, 1000) || grp_has(f, g, 2, 0x3ea) || grp_has(f, g, 2, 0x3eb)) return 0;
    if (grp_has(f, g, 1, 0x3e9) || grp_has(f, g, 2, 1000) || grp_has(f, g, 2, 0x3e9)) return 1;
    return -1;
}
static int ac_turret(const McamFile *f, const Ac *a) {
    int k = group_by_class(a, 2); if (k < 0) return -1;
    return grp_has(f, a->grp[k], 2, 0x3e9) || grp_has(f, a->grp[k], 2, 0x3eb) ? 0 : 1;
}
static void fill(const McamFile *f, const Ac *a, int index, LaCombo *o) {
    memset(o, 0, sizeof *o);
    o->id = a->id; o->index = index; snprintf(o->name, sizeof o->name, "%.63s", (const char *)a->b);
    o->spindle = ac_spindle(f, a); o->turret = ac_turret(f, a);
    int s = rd32(a->b + 0x1e74); o->stream = s < 0 ? 0 : s > 7 ? 7 : s;   /* StreamIdx 0x180018950: this+0x1e7c */
    /* RotAxComp(3 / 9, NULL, NULL, 0, 0) 0x180017840: the rotary axis components (type 5, FindListComponentsByType(k, .., 5, -1)) of
       lists 0, 1 whose WCSAxis (CRotaryAxisComponent::WCSAxis 0x1800afcd0 = UParams +0x7c, UParams = Params +0x4a0) is the axis */
    for (int k = 0; k < 2; k++) for (int j = 0; j < a->ncomp[k]; j++)
        if (ctype(a->comp[k][j]) == 5) { int w = rd32(a->comp[k][j] + 0x4a0 + 0x7c); if (w == 3 || w == 9) o->rot39 = 1; }
}
/* EXT 1: a machine from MC extensions (CCNCMachine::FromMCExtensions, this +0x1c8 = body +0xf0) as well - LatheACTplanes::InitAll asks it the same way. The tool
   pick does not (CLtlPgCmn::GetToolProperty 0x1801ab7f0: there the op keeps its own combination, lathe_newop.c) */
static int combo_from_id(const McamFile *f, const uint8_t *mach, int32_t id, Ac *acs, int *idx);
static int combo_lookup(const McamFile *f, int32_t grp, int p1, int p2, int ext, LaCombo *out, Ac *acs, int *nac, char *err, size_t errn) {
    const uint8_t *mach = machine_of(f, grp, err, errn);
    if (!mach) return 0;
    if (rd32(mach) != 2) { snprintf(err, errn, "the machine is not a lathe (type %d)", rd32(mach)); return 0; }
    if (mach[0xf0] && !ext) { snprintf(err, errn, "new lathe operations in a Mill-Turn machine group are not supported yet"); return 0; }
    int n = combos(f, mach, acs, AC_MAX); *nac = n;
    for (int i = 0; i < n; i++) if (is_mapped(f, &acs[i])) { snprintf(err, errn, "axis combination %d is mapped to another one, which is not supported yet", acs[i].id); return 0; }   /* CAxisCombination::IsMapped NOT DECODED */
    /* AxisComboFromLatheToolInfo 0x180066d60 (p1 = spindle, p2 = turret, fallback 1) */
    int part = p1 == 0 ? 1000 : 0x3e9, tt[3];
    int top = ((unsigned)(p2 - 1) & 0xfd) == 0;
    if (p1 == 0) { tt[0] = top ? 1000 : 0x3e9; tt[1] = top ? 0x3ea : 0x3eb; }
    else { tt[0] = top ? 0x3ea : 0x3eb; tt[1] = top ? 1000 : 0x3e9; }
    tt[2] = 0x3ec;
    for (int s = 0; s < 3; s++)
        for (int i = 0; i < n; i++)
            if (groups_match(f, &acs[i], 1, part) && groups_match(f, &acs[i], 2, tt[s])) { fill(f, &acs[i], i, out); return 1; }
    if (n < 1) { snprintf(err, errn, "the machine has no axis combination"); return 0; }
    fill(f, &acs[0], 0, out);                                          /* NumAxisCombinations >= 1 and param_3: index 0 */
    return 1;
}
int la_axis_combo_tp(const McamFile *f, int32_t grp, int spindle, int turret, LaCombo *out, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int n;
    return combo_lookup(f, grp, spindle, turret, 0, out, acs, &n, err, errn);
}
int la_axis_combo_for_tool(const McamFile *f, int32_t grp, const uint8_t *ltl, uint32_t n, LaCombo *out, char *err, size_t errn) {
    if (!ltl || n < 0x75b) { snprintf(err, errn, "the lathe tool record is short"); return 0; }
    /* CCNCMachine::AxisComboFromLatheToolInfo(LATHETOOL &) 0x180066d40: (+0x75a, +0x759) = LATHETOOLCLASS::ActiveSpindle 0x18014c2c0
       (this+0x762) / ActiveTurret 0x18014c2d0 (this+0x761), the LATHETOOL body = this+8 (GetInfo 0x18014e990) */
    return la_axis_combo_tp(f, grp, ltl[0x75a], ltl[0x759], out, err, errn);
}

/* ---- default Tplane */
static int op_is_lathe(int c) { return (unsigned)(c - 0x3c) <= 0xc || (unsigned)(c - 0xc9) <= 0x23; }   /* mccore op_is_lathe 0x1800c6060 */
static int op_is_notool(int c) {   /* mccore op_is_notool: feedspeed.c's port of op_is_notool(c, 1); here called with 0 - the
                                      difference of the second argument NOT DECODED (no lathe op of these parts is affected) */
    switch (c) { case 0: case 4: case 0x11: case 0x1e: case 0x1f: case 0x20: case 0x21: case 0x22: case 0x23: case 0x2f: case 0x4a:
    case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: case 0x50: case 0x51: case 0x52: case 0x53: case 0x67: case 0x6c:
    case 0x8b: case 0x9a: case 0xd6: case 0xd7: case 0xd9: case 0xda: case 0xdb: case 0xe6: case 0xe8: case 0xe9: case 0xea:
    case 0xeb: case 0xec: return 1; }
    return 0;
}
/* a Mill-Turn group's own Tplane of a combination: MTPg3Params::AxisComboTplaneVId 0x180249770 = TplaneVId 0x180252f50 (0, ACToIndex): the four plane ids
   of the group's MC Extensions block (op_group +0x18a0) +0x90, by spindle and turret: left / lower, left / upper, right / lower, right / upper. -1 when the
   machine is not from MC extensions, or the combination has no spindle / turret */
static int mt_tplane(const McamFile *f, int32_t grp, const LaCombo *c) {
    char e[200]; const uint8_t *mach = machine_of(f, grp, e, sizeof e);
    if (!mach || !mach[0xf0] || c->spindle < 0 || c->turret < 0) return -1;
    for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == grp) return rd16(f->lgrp[i].mcx + 0x90 + 2 * ((c->spindle ? 2 : 0) + (c->turret == 1)));
    return -1;
}
/* MTPg3Params::PrevTurningOpSpindleReference 0x1802509c0 (disassembly 0x180250a50..0x180250b25): from the new op's index in the main op
   list downwards; an op that is not of this machine group / not lathe / has no tool / another axis combination steps the index down
   once more (dec rbx at 0x180250b18 + the loop's dec at 0x180250a59: the op before it is not looked at - as the code does) */
static int prev_turning_ref(const McamFile *f, int32_t grp, int idx, const LaCombo *c) {
    int si = -1; long rbx = idx;
    for (;;) {
        if (rbx < 0) break;
        rbx--; if (rbx < 0) break;
        const Op *o = rbx < f->nops ? &f->ops[rbx] : NULL;
        if (!o || !o->raw || o->raw_n < 0x2938) { rbx--; goto next; }
        const uint8_t *op = o->raw + 0x68;
        int oc = rd16(op + 4);
        if (la_machine_group_of(f, rd32(op + 0x28c)) != grp || !op_is_lathe(oc)) { rbx--; goto next; }   /* OMgetOpMachineGroup(op, 0) */
        if (oc == 0xe9 && rd16(op + 0x11c2) == 0 && (rd16(op + 0x11fa) == 4 || rd16(op + 0x11fa) == 9)) {
            if (rd16(op + 0x11c0) != c->spindle) si = (((unsigned)(c->turret - 1)) & 0xfffd) == 0 ? (uint16_t)rd16(op + 0x11fe) : (uint16_t)rd16(op + 0x11fc);
        } else {
            if (op_is_notool(oc) || rd32(op + 0x11bc) != c->id) { rbx--; goto next; }
            si = (uint16_t)rd16(op + 0x5d8);
        }
    next:
        if ((int16_t)si != -1) return (int16_t)si;
        si = -1;
    }
    return mt_tplane(f, grp, c);
}
/* LatheACTplanes::GetACMatrix 0x1802b3c00: Z row = the axis vector of LinAxComp(1, .., 1, 0) (0x180015070: the first linear axis
   component (type 4) of lists 0, 1 whose WCSAxis (UParams +0) is 1 or ReversedAxis(1) = 7), X row = that of LinAxComp(2) (2 / 8),
   Y = Z x X (the v_cross_3D operand order is read from the result: it is the order that gives right-handed rows, and part plane 9 of
   lathe.mcam_8); GetAxisVec(.., 0, 0) 0x1800a7fa0: AxisDir(0) = UParams +0: 1 / 2 / 3 = +X / +Y / +Z, 7 / 8 / 9 = -X / -Y / -Z, other 0
   (no tilt: param_2 0). No component: the zero matrix (MCAssert) */
static int lin_vec(const Ac *a, int axis, double v[3]) {
    int rev = axis == 1 ? 7 : axis == 2 ? 8 : axis == 3 ? 9 : 1;
    for (int k = 0; k < 2; k++) for (int j = 0; j < a->ncomp[k]; j++) {
        const uint8_t *c = a->comp[k][j]; if (ctype(c) != 4) continue;
        int w = rd32(c + 0x4a0);
        if (w != axis && w != rev) continue;
        v[0] = v[1] = v[2] = 0;
        switch (w) { case 1: v[0] = 1; break; case 2: v[1] = 1; break; case 3: v[2] = 1; break; case 7: v[0] = -1; break; case 8: v[1] = -1; break; case 9: v[2] = -1; break; }
        return 1;
    }
    return 0;
}
static void ac_matrix(const Ac *a, double m[9]) {
    double z[3], x[3]; memset(m, 0, 9 * sizeof *m);
    if (!a || !lin_vec(a, 1, z) || !lin_vec(a, 2, x)) return;
    m[0] = x[0]; m[1] = x[1]; m[2] = x[2];
    m[3] = z[1] * x[2] - z[2] * x[1]; m[4] = z[2] * x[0] - z[0] * x[2]; m[5] = z[0] * x[1] - z[1] * x[0];
    m[6] = z[0]; m[7] = z[1]; m[8] = z[2];
}
static int m_eq(const double *a, const double *b) { for (int i = 0; i < 9; i++) if (fabs(a[i] - b[i]) > 1e-9) return 0; return 1; }
static int m_zero(const double *a) { for (int i = 0; i < 9; i++) if (a[i] != 0) return 0; return 1; }
/* the part's planes in MastercamPlanes::GetPlanes order (class 2, id order: formats/planes_archive.md "Planes manager"; Plane +0x120
   hidden is not stored, taken 0) */
int (*la_session_planes)(McamPlaneInfo *out, int max);   /* the planes made in this session that the part's list does not have (core_ui cui_planes.c) */
static int planes_sorted(const McamFile *f, const McamPlaneInfo **out, int max) {
    static _Thread_local McamPlaneInfo ses[256]; int n = 0, ns = la_session_planes ? la_session_planes(ses, 256) : 0;
    for (int i = 0; i < ns && n < max; i++) out[n++] = &ses[i];
    for (int i = 0; i < f->nplanes_list && n < max; i++) if (f->planes_list[i].cls == 2 && f->planes_list[i].is_plane) out[n++] = &f->planes_list[i];
    for (int i = 1; i < n; i++) { const McamPlaneInfo *k = out[i]; int j = i - 1; while (j >= 0 && out[j]->id > k->id) { out[j + 1] = out[j]; j--; } out[j + 1] = k; }
    return n;
}
/* LatheACTplanes::GenerateDefaultLatheTplane 0x1802b36d0 (InitAll 0x1802b41d0: for a list that has no plane): CCNCMachine::AxisComboTurningTplane 0x18007eab0
   with the op's Cplane (Top at the origin here) = TurningTplaneFromComponents 0x180082210: X row = LinAxComp(2), Z row = LinAxComp(1), Y = Z x X (the matrix
   ac_matrix gives); find_view_m's view other than 5 / 6 / 13 / 14 shows the warning 0x6a0 (refused here). Plane(matrix, PlaneType 1), SetName(GetReservedName
   (TypeID)): ReservedPlanes::BuildLatheTplaneNames 0x18041fce0, TypeID -> opmanres string, per ACToIndex: 0x1d 3186, 0x1b 3185, 0x1e 3188, 0x1c 3187 (the
   VTL names 0x29 / 0x27 / 0x2a / 0x28 are not read); work offset -1; MastercamPlanes::Add: id = GetNextID(2) = GetHighID(2) + 1 (formats/planes_archive.md
   4); origin = the active Cplane origin; coordinate display 0. CLToolPropBase::OnOK 0x180264530 removes the generated planes the op does not use, OnCancel
   0x1802632d0 all: so a plane is in the part only once an op is made (la_generated_tplane, core_ui) */
static int gen_tplane(const McamFile *f, int32_t grp, const double am[9], int ci, const McamPlaneInfo *const *pl, int np, int before, McamPlaneInfo *g, char *err, size_t errn) {
    static const char *NM[4] = { "Lathe lower left", "Lathe upper left", "Lathe lower right", "Lathe upper right" };
    if (!f->planes_ok && f->path[0]) { snprintf(err, errn, "the part's planes were not read (its MastercamPlanes archive): no lathe Tplane can be added"); return 0; }
    const uint8_t *mach = machine_of(f, grp, err, errn); if (!mach) return 0;
    if (mach[4]) { snprintf(err, errn, "the machine is a vertical lathe: its tool planes are not supported yet"); return 0; }   /* CCNCMachine::VTL NOT DECODED */
    if (fabs(fabs(am[6]) - 1) > 1e-9 || fabs(fabs(am[1]) - 1) > 1e-9) { snprintf(err, errn, "the tool plane of the axis combination is not one of the four lathe planes, which is not supported yet"); return 0; }   /* views 5, 6, 13, 14; TurningTplaneFromComponents warns 0x6a0: NOT PORTED */
    int hi = 0x33; if (np && !(f->planes_ok && f->planes_maxcls > 2) && pl[np - 1]->id > hi) hi = pl[np - 1]->id;
    memset(g, 0, sizeof *g); g->cls = 2; g->is_plane = 1; g->id = hi + 1 + before; g->wofs = -1; g->disp = 1; g->ptype = 1; g->made = 1;
    if (g->id >= 0x8000) { snprintf(err, errn, "the part has too many planes to add one"); return 0; }   /* GetNextID above 0x8000: NOT PORTED */
    for (int k = 0; k < 9; k++) g->m[k] = am[k] == 0 ? 0 : am[k];
    char nm[0x70]; snprintf(nm, sizeof nm, "%s", NM[ci]);
    snprintf(g->name, sizeof g->name, "%s", nm);                        /* EnsureUniqueName 0x1802b4ea0 */
    for (int n = 1, taken = 1; taken && n < 10000; n++) { taken = 0; for (int i = 0; i < np; i++) if (!strcmp(pl[i]->name, g->name)) taken = 1; if (taken) snprintf(g->name, sizeof g->name, "%s-%d", nm, n); }
    return 1;
}
static McamPlaneInfo la_gen; static int la_have_gen;
int la_generated_tplane(int id, McamPlaneInfo *out) { if (!la_have_gen || la_gen.id != id) return 0; *out = la_gen; return 1; }
/* the combination's ACT plane list (GetACTplaneListPtr): its planes to ACT (max 512), in id order. 0 = refused (ERR) */
static int act_list(const McamFile *f, int32_t grp, const LaCombo *c, const double cm[9], const double co[3], const McamPlaneInfo **act, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int nac = 0; LaCombo q[4];
    /* LatheACTplanes::InitAll 0x1802b41d0: the combinations (spindle, turret) (0,0) (0,1) (1,0) (1,1) = list indices 0..3 (ACToIndex
       0x1802b3660: spindle 0 -> (turret != 0), else 2 + (turret != 0)); a list whose AC matrix equals an earlier one's is that one */
    for (int i = 0; i < 4; i++) if (!combo_lookup(f, grp, i >> 1, i & 1, 1, &q[i], acs, &nac, err, errn)) return 0;
    const Ac *qa[4] = { 0 };
    for (int i = 0; i < 4; i++) for (int k = 0; k < nac; k++) if (acs[k].id == q[i].id) qa[i] = &acs[k];
    double am[4][9]; int map[4];
    for (int i = 0; i < 4; i++) {
        ac_matrix(qa[i], am[i]); map[i] = i;
        for (int j = 0; j < i; j++) if (m_eq(am[i], am[j])) { map[i] = map[j]; break; }
    }
    int ci = c->spindle == 0 ? (c->turret != 0) : 2 + (c->turret != 0);   /* ACToIndex */
    if (c->spindle < 0 || c->turret < 0) { snprintf(err, errn, "axis combination %d has no spindle / turret group", c->id); return 0; }
    int li = map[ci];
    /* InitACTplaneList 0x1802b4030: GetPlanes, ACSupportsToolplane 0x1802b3490 (plane +0x118 off, PlaneType +0x368 != 3, the plane
       minus the op's Cplane (op +0x6d8 / +0x720) has the AC matrix. Plane::operator-= (mastercam.dll 0x1803d74d0) = SubtractPlane 0x1803df620 ->
       0x1803df470: the transformation that takes the Cplane's frame to Top at the origin, applied to the plane: with the Cplane's axes = Top's the
       plane's matrix stays and only its origin moves - and only the matrix is compared, so the Cplane's origin does not matter. A turned Cplane is
       refused. Matrix33::operator!= 0x180428020: IsEqual with the matrix's own tolerance (GetTol): 1e-9 here, the matrices are exact) */
    static const double ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    if (!m_eq(cm, ID)) { snprintf(err, errn, "the operation's construction plane is not parallel to Top: choosing the tool plane for it is not supported yet"); return 0; }
    const McamPlaneInfo *pl[512]; int np = planes_sorted(f, pl, 512), na = 0;
    if (!m_zero(am[li])) for (int i = 0; i < np; i++) if (!pl[i]->b118 && pl[i]->ptype != 3 && m_eq(pl[i]->m, am[li])) act[na++] = pl[i];
    la_have_gen = 0;
    if (!na) {                                             /* InitAll: the empty lists get a generated plane, in list order */
        int before = 0;
        for (int i = 0; i <= li; i++) {
            if (map[i] != i) continue;
            if (m_zero(am[i])) { snprintf(err, errn, "axis combination %d has no X / Z axis component", q[i].id); return 0; }
            int have = 0; for (int k = 0; k < np; k++) if (!pl[k]->b118 && pl[k]->ptype != 3 && m_eq(pl[k]->m, am[i])) have = 1;
            if (have) continue;
            if (i == li && (co[0] != 0 || co[1] != 0 || co[2] != 0)) { snprintf(err, errn, "the part has no tool plane for the axis combination, and adding one for a construction plane away from the origin is not supported yet"); return 0; }
            if (i == li) { if (!gen_tplane(f, grp, am[i], i, pl, np, before, &la_gen, err, errn)) return 0; la_have_gen = 1; act[na++] = &la_gen; }
            before++;
        }
    }
    return na;
}
int la_default_tplane(const McamFile *f, int32_t grp, int insert_index, const LaCombo *c, const double cm[9], const double co[3],
                      int *plane_id, double m[9], double org[3], char *err, size_t errn) {
    const McamPlaneInfo *act[512]; int na = act_list(f, grp, c, cm, co, act, err, errn); if (!na) return 0;
    /* GetDefaultACTplaneId 0x1802b3ee0 (an MC extensions machine asks the group's own ids once more: as prev_turning_ref's end) */
    int id = prev_turning_ref(f, grp, insert_index, c);
    if (id == -1) {
        id = act[0]->id;                                   /* LatheTplane::GetIDLong 0x1802b4a30 (+0x44): taken as the plane's id */
    }
    /* GetACTplanePtr 0x1802b3e50: that id in the list */
    for (int i = 0; i < na; i++) if (act[i]->id == id) {
        *plane_id = id; memcpy(m, act[i]->m, 9 * sizeof *m); memcpy(org, act[i]->org, 3 * sizeof *org);
        return 1;                                          /* LatheTplane::GetOpTplane 0x1802b4ab0 = Plane::Convert into op +0x570 */
    }
    *plane_id = id;
    return 2;
}

int la_act_planes(const McamFile *f, int32_t grp, const LaCombo *c, const double cm[9], const double co[3], McamPlaneInfo *out, int max, char *err, size_t errn) {
    const McamPlaneInfo *act[512]; int na = act_list(f, grp, c, cm, co, act, err, errn);
    if (na > max) na = max;
    for (int i = 0; i < na; i++) out[i] = *act[i];
    return na;
}
/* the plane ID (the part's, the session's or the one last generated). 1 = *OUT */
int la_plane(const McamFile *f, int id, McamPlaneInfo *out) {
    const McamPlaneInfo *pl[512]; int np = planes_sorted(f, pl, 512);
    for (int i = 0; i < np; i++) if (pl[i]->id == id) { *out = *pl[i]; return 1; }
    return la_generated_tplane(id, out);
}
/* the machine's combinations in its own order */
int la_combo_list(const McamFile *f, int32_t grp, LaCombo *out, int max) {
    static Ac acs[AC_MAX]; char e[200]; const uint8_t *mach = machine_of(f, grp, e, sizeof e);
    int n = mach ? combos(f, mach, acs, AC_MAX) : 0; if (n > max) n = max;
    for (int i = 0; i < n; i++) fill(f, &acs[i], i, &out[i]);
    return n;
}
/* CCNCMachine::AxisCombinationsFromOpType 0x180066bb0 for a lathe op: the combinations with a part holding component (the last of the part list, 0x180017260)
   and a tool storage component (0x180018b40), not mapped, with enough axes (EnoughMachineAxes 0x1800689a0, op_is_lathe: an X and a Y axis) */
int la_combos_for_lathe(const McamFile *f, int32_t grp) {
    static Ac acs[AC_MAX]; char e[200]; double v[3]; const uint8_t *mach = machine_of(f, grp, e, sizeof e);
    int n = mach ? combos(f, mach, acs, AC_MAX) : 0, r = 0;
    for (int i = 0; i < n; i++) r += (list_is_part(&acs[i], 0) || list_is_part(&acs[i], 1)) && (list_is_tool(&acs[i], 0) || list_is_tool(&acs[i], 1)) && !is_mapped(f, &acs[i])
                                     && lin_vec(&acs[i], 1, v) && lin_vec(&acs[i], 2, v);
    return r;
}
/* CCNCMachine::SetOpAlternateTurretIndexPosition(SPINDLE, op) 0x18006d700: op +0x2b3 for the combination: 0 without a turret that has an alternate index position
   (CAxisCombination::HasAlternateIndexPositionTurret 0x1800147a0: the tool storage component a turret 0x12f / 0x133, SupportsAlternateIndexPosition 0x1800cf8f0:
   its RotaryAxis UParams +0 is 2 or 8); else by the first turret's IndexedToolAxis (UParams +4): 1 -> SPINDLE != 1, 7 -> SPINDLE != 0, other 0 */
int la_alt_turret(const McamFile *f, int32_t grp, int32_t combo_id, int spindle) {
    static Ac acs[AC_MAX]; int i = 0; char e[200]; const uint8_t *mach = machine_of(f, grp, e, sizeof e);
    if (!mach || rd32(mach) != 2 || !combo_from_id(f, mach, combo_id, acs, &i)) return 0;
    const Ac *a = &acs[i]; int k = list_is_tool(a, 0) ? 0 : list_is_tool(a, 1) ? 1 : -1; if (k < 0) return 0;
    const uint8_t *t = a->comp[k][a->ncomp[k] - 1]; int ty = ctype(t), ro = rd32(t + 0x4a0);
    if ((ty != 0x12f && ty != 0x133) || (ro != 2 && ro != 8)) return 0;
    static const int TY[2] = { 0x12f, 0x133 };
    for (int l = 0; l < 2; l++) for (int q = 0; q < 2; q++) for (int j = 0; j < a->ncomp[l]; j++) if (ctype(a->comp[l][j]) == TY[q]) {
        int ax = rd32(a->comp[l][j] + 0x4a4); return ax == 1 ? spindle != 1 : ax == 7 ? spindle != 0 : 0; }
    return 0;
}
int la_from_mcx(const McamFile *f, int32_t grp) { char e[200]; const uint8_t *m = machine_of(f, grp, e, sizeof e); return m && m[0xf0] != 0; }

/* ---- spindle speed and feed limits of the machine (L-12; formats/lathe.md 9) */
/* CCNCMachine::AxisCombinationFromID(id, '\0') 0x180061250: AxisComboIndexFromID, else (param_2 == 0) AxisCombinationFromIndex(0);
   NULL only for a machine without combinations. 1 = acs[*idx] is it; 0 = none */
static int combo_from_id(const McamFile *f, const uint8_t *mach, int32_t id, Ac *acs, int *idx) {
    int n = combos(f, mach, acs, AC_MAX);
    for (int i = 0; i < n; i++) if (acs[i].id == id) { *idx = i; return 1; }
    if (n < 1) return 0;
    *idx = 0; return 1;
}
static const uint8_t *active_lathe_machine(const McamFile *f, int32_t grp, char *err, size_t errn) {
    const uint8_t *mach = machine_of(f, grp, err, errn);       /* ToolPrmBase::Machine 0x1801b4b10 = OMgetActiveMachine */
    if (!mach) return NULL;
    if (rd32(mach) != 2) { snprintf(err, errn, "the machine is not a lathe (CCNCMachine::Type %d)", rd32(mach)); return NULL; }
    return mach;
}
int la_lathe_rpm_limits(const McamFile *f, int32_t grp, int32_t combo_id, long *mn, long *mx, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0;
    const uint8_t *mach = active_lathe_machine(f, grp, err, errn);
    if (!mach) return 0;
    /* CCNCMachine::MaxLatheSpindleRPM(operation &, NULL) 0x18006b6c0 / MinLatheSpindleRPM(operation &, NULL) 0x18006bb80: the op's
       combination (AxisCombinationFromID(op +0x11bc, 0)); none -> 0x7fffffff / 0 */
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { *mx = 0x7fffffff; *mn = 0; return 1; }
    const Ac *a = &acs[i];
    /* CAxisCombination::PartComps 0x180017160: CompListIsPart(0) -> CompList(0), else CompListIsPart(1) -> CompList(1), else NULL */
    int k = list_is_part(a, 0) ? 0 : list_is_part(a, 1) ? 1 : -1;
    if (k >= 0) {
        /* MaxLatheSpindleRPM(CObArray *) 0x18006b790: the list in order, a chuck (CMachineComponent::Type 0x6a) gives
           CChuckComponent::MaxSpindleSpeed 0x180092a50 = UParams +4 (UParams 0x180092f20 = Params +0x4a0); the first value other
           than 0x7fffffff is returned, none -> 0x7fffffff. MinLatheSpindleRPM(CObArray *) 0x18006bc40: MinSpindleSpeed 0x180092a80
           = UParams +0, the first value other than -1, none -> 0. The callers keep the list's value unless it is -1 */
        long v = 0x7fffffff, w = -1;
        for (int j = 0; j < a->ncomp[k]; j++) if (ctype(a->comp[k][j]) == 0x6a) { v = rd32(a->comp[k][j] + 0x4a4); if (v != 0x7fffffff) break; }
        for (int j = 0; j < a->ncomp[k]; j++) if (ctype(a->comp[k][j]) == 0x6a) { w = rd32(a->comp[k][j] + 0x4a0); if (w != -1) break; }
        if (w == -1) w = 0;
        if (v == -1) { snprintf(err, errn, "axis combination %d: the chuck has no maximum speed of its own, which is not supported yet", a->id); return 0; }   /* -1 sends MaxLatheSpindleRPM to the part group, CComponentGroup::MaxLatheSpindleRPM / FindComponentsByType: NOT DECODED */
        *mx = v; *mn = w;
        return 1;
    }
    /* no part list: PartGroup 0x1800171b0 of an unmapped combination = GroupByClass(1), the part list's group: NULL as well ->
       MaxLatheSpindleRPM(CComponentGroup *NULL) 0x18006b770 = 0x7fffffff, MinLatheSpindleRPM 0x18006bc30 = 0. A mapped one takes
       its class-100 group: CComponentGroup::MaxLatheSpindleRPM 0x1800a1370 (FindComponentsByType over the group's tree) NOT DECODED */
    if (is_mapped(f, a)) { snprintf(err, errn, "axis combination %d is mapped to another one: its spindle speed limits are not supported yet", a->id); return 0; }
    *mx = 0x7fffffff; *mn = 0;
    return 1;
}
/* CCNCMachine::MaxToolSpindleRPM(operation &, NULL) 0x18006b850 (mcmachinedef.dll; the clamp calc_op_fs applies to a calculated spindle speed): the
   op's combination (AxisCombinationFromID(op +0x11bc, 0); none -> 0x7fffffff), its tool component list (CAxisCombination::ToolComps 0x180018a40:
   CompListIsTool(0) -> list 0, else (1) -> list 1, else NULL): MaxToolSpindleRPM(CObArray *) 0x18006b920 = the first component's value other than
   0x7fffffff - multi-head 0xcb / piggy-back 0xcc MaxRPM, tool spindle 0x12d CToolSpindleComponent::MaxRPM 0x1800ca180 = Params +0x4a0 +4 (body +0x4a4),
   turret 0x12f / 0x133 MaxLiveToolRPM, aggregate 0x130 / drill block 0x131 100000 - none -> 0x7fffffff; a list value of -1 (or no tool list) goes to
   the tool group (ToolGroup 0x180018a90: unmapped = GroupByClass(2) = the tool list's group; none -> 0x7fffffff). With no machine calc_op_fs uses
   10000 (the caller: -1 here). A mapped combination's group (FindComponentsByType) is NOT DECODED here: 0 + ERR (the caller then applies no clamp). */
int la_tool_spindle_max(const McamFile *f, int32_t grp, int32_t combo_id, long *mx, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0;
    const uint8_t *mach = machine_of(f, grp, err, errn);
    if (!mach) return -1;                                      /* OMgetActiveMachine() NULL (no machine record) */
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { *mx = 0x7fffffff; return 1; }
    const Ac *a = &acs[i];
    int k = list_is_tool(a, 0) ? 0 : list_is_tool(a, 1) ? 1 : -1;
    if (k < 0) {
        if (is_mapped(f, a)) { snprintf(err, errn, "axis combination %d is mapped to another one: its tool spindle speed limit is not supported yet", a->id); return 0; }   /* CComponentGroup::MaxToolSpindleRPM / FindComponentsByType NOT DECODED */
        *mx = 0x7fffffff; return 1;   /* GroupByClass(2) = NULL -> MaxToolSpindleRPM(NULL group) */
    }
    long v = 0x7fffffff;
    for (int j = 0; j < a->ncomp[k]; j++) {
        int t = ctype(a->comp[k][j]); long w = 0x7fffffff;
        if (a->arch && t != 0x130 && t != 0x131) { snprintf(err, errn, "axis combination %d: the speed limit of its tool spindle cannot be read yet", a->id); return 0; }   /* a tool component stored as an archive, UParams */
        if (t == 0x12d) w = rd32(a->comp[k][j] + 0x4a4);
        else if (t == 0x130 || t == 0x131) w = 100000;
        else if (t == 0xcb || t == 0xcc) w = rd32(a->comp[k][j] + 0x4a4);                 /* CMultiHeadComponent / CMultiHeadPiggyComponent::MaxRPM: UParams (Params +0x4a0) +4 */
        else if (t == 0x12f || t == 0x133) w = rd32(a->comp[k][j] + 0x4a0 + 0x84);        /* CTurretComponent::MaxLiveToolRPM 0x1800ceae0: UParams (Params +0x4a0) +0x84 */
        if (w != 0x7fffffff) { v = w; break; }
    }
    if (v == -1) { snprintf(err, errn, "axis combination %d: the tool spindle has no maximum speed of its own, which is not supported yet", a->id); return 0; }   /* -1 sends the clamp to the tool group, FindComponentsByType NOT DECODED */
    *mx = v; return 1;
}
/* an op's machine group for the post (bnci_to_string @18008ac83: OMgetOpMachineGroup(op id)): op +0x554 = OP_ID record +0x5bc, as
   nci_write.c / mp/nci_ascii.c read it; its machine = the group's +0x1170 (machine_of). RAW = the OP_ID record (op = RAW + 0x68) */
int la_op_tool_spindle_max(const McamFile *f, const uint8_t *raw, uint32_t raw_n, int32_t *rpm, char *err, size_t errn) {
    if (!raw || raw_n < 0x68 + 0x11bc + 4) { snprintf(err, errn, "its operation record is short"); return 0; }
    long v = 0; int rc = la_tool_spindle_max(f, rd32(raw + 0x68 + 0x554), rd32(raw + 0x68 + 0x11bc), &v, err, errn);
    if (rc <= 0) return 0;                                        /* (-1: no machine; bnci_to_string then prints 0, @180089bd8 xor r13d: refused by the post here) */
    *rpm = (int32_t)v; return 1;
}
/* CAxisCombination::Id of CCNCMachine::AxisCombinationFromID(op +0x11bc, 0) 0x180061250 on the op's machine (an id the machine does not
   hold: AxisCombinationFromIndex(0), its first combination): 1 = *ID, 0 = none (ERR) */
int la_op_axis_comb_id(const McamFile *f, const uint8_t *raw, uint32_t raw_n, int32_t *id, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0;
    if (!raw || raw_n < 0x68 + 0x11bc + 4) { snprintf(err, errn, "its operation record is short"); return 0; }
    const uint8_t *mach = machine_of(f, rd32(raw + 0x68 + 0x554), err, errn);
    if (!mach) return 0;
    if (!combo_from_id(f, mach, rd32(raw + 0x68 + 0x11bc), acs, &i)) { snprintf(err, errn, "the machine has no axis combination"); return 0; }
    *id = acs[i].id; return 1;
}
int la_combo_spindle(const McamFile *f, int32_t grp, int32_t combo_id, int *spindle, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0;
    const uint8_t *mach = active_lathe_machine(f, grp, err, errn);
    if (!mach) return 0;
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { snprintf(err, errn, "the machine has no axis combination"); return 0; }
    *spindle = ac_spindle(f, &acs[i]);                          /* CAxisCombination::ActiveSpindle 0x180011a90 */
    return 1;
}
int la_combo_turret(const McamFile *f, int32_t grp, int32_t combo_id, int *turret, char *err, size_t errn) {   /* ActiveTurret 0x180011b90 of it */
    static Ac acs[AC_MAX]; int i = 0;
    const uint8_t *mach = active_lathe_machine(f, grp, err, errn);
    if (!mach) return 0;
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { snprintf(err, errn, "the machine has no axis combination"); return 0; }
    *turret = ac_turret(f, &acs[i]);
    return 1;
}
/* CCNCMachine::OpFeedPerMin(metric) 0x180077500 (+8 = the max) for any machine type - ToolPageHEM::GetHemCtrls / UpdateHemPrmsOnExit pass it to
   CalcHemFeedSpeed (formats/iscar_hem.md 3.1): OpFeedRates(metric) 0x180077550 = this +0x218 (inch) / +600 (metric) = record body +0x140 / +0x180
   (body = this +0xd8, as la_machine_feed_limits) -> the max at body +0x148 / +0x188. 0 = no machine record (the callers then use FLT_MAX) */
int la_machine_feed_max(const McamFile *f, int32_t grp, int metric, double *mx, char *err, size_t errn) {
    const uint8_t *mach = machine_of(f, grp, err, errn);
    if (!mach) return 0;
    memcpy(mx, mach + (metric ? 0x188 : 0x148), 8);
    return 1;
}
int la_machine_feed_limits(const McamFile *f, int32_t grp, int metric, double lim[3][2], char *err, size_t errn) {
    const uint8_t *mach = active_lathe_machine(f, grp, err, errn);
    if (!mach) return 0;
    /* CCNCMachine::OpFeedRates(metric) 0x180077550: this +0x218 (inch) / +600 (metric) = record body +0x140 / +0x180 (body = this
       +0xd8); OpFeedPerMin 0x180077500 = +0 (min, max), OpFeedPerRev 0x180077520 = +0x10 (min, max). ToolPrmBase::GetFeedMin /
       GetFeedMax 0x1801b3630 / 0x1801b3570 (IsMetric): mode 0 per rev, 1 per minute, 2 -> 0 / 1e30 */
    const uint8_t *b = mach + (metric ? 0x180 : 0x140);
    memcpy(&lim[0][0], b + 0x10, 8); memcpy(&lim[0][1], b + 0x18, 8);
    memcpy(&lim[1][0], b, 8); memcpy(&lim[1][1], b + 8, 8);
    lim[2][0] = 0; lim[2][1] = 1e30;
    return 1;
}
/* AxisCombinationFromID(op +0x11bc, 0) with everything the tool page reads of it (fill); the machine Type() in *TYPE */
int la_combo_info(const McamFile *f, int32_t grp, int32_t combo_id, LaCombo *c, int *type, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0;
    const uint8_t *mach = machine_of(f, grp, err, errn);
    if (!mach) return 0;
    *type = rd32(mach);
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { snprintf(err, errn, "the machine has no axis combination"); return 0; }
    fill(f, &acs[i], i, c); return 1;
}
/* Cnc::Tool::TurningOpUsesBAxis 0x1801780f0 (mclathe): a lathe op with a tool whose combination AxisCombinationFromID(op +0x11bc, 0)
   has RotAxComp(3) or RotAxComp(9) (fill's rot39) */
int la_combo_b_axis(const McamFile *f, int32_t grp, int32_t combo_id, int *b, char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0; LaCombo c;
    const uint8_t *mach = active_lathe_machine(f, grp, err, errn);
    if (!mach) return 0;
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { snprintf(err, errn, "the machine has no axis combination"); return 0; }
    fill(f, &acs[i], i, &c);
    *b = c.rot39;
    return 1;
}
/* CCNCMachine::GetToolChgPos(op, out, 2, NULL) 0x180069b20 (decomp/mdef_toolchgpos.c): the op's combination (AxisCombinationFromID(op
   +0x11bc, 0)) -> CAxisCombination::GetToolChgPos(out, IsMetric) 0x1800143b0: ToolChgPos = the MachinePosition this +0x1ec8 + 0x308 *
   (metric != 0) (VerifyUnitsAndIndex 0x180018d70), axes 1 / 2 / 3 = MachinePosition +0x100 / +0x120 / +0x140 (AxisCoordinateValue
   0x180116880). The CAxisCombination ctor 0x1800109e0 (~/mastercam-re/work/lathe/mdef/mdef_all.c l.11720-11733) builds those two
   MachinePositions from the machine_position structs at this +0x80 / +0x370 (0x2f0 bytes each; MachinePosition(machine, machine_position *)
   0x180116350 copies one to MachinePosition +8): the axes are this +0x80 +0xf8 / +0x118 / +0x138 = record body (this - 8) +0x170 /
   +0x190 / +0x1b0 (inch) and +0x460 / +0x480 / +0x4a0 (metric). Measured: lathe.mcam_8 combination 42 body +0x170 = 10, +0x190 = 5 =
   its ops' stored 1002 home field (+0x70: X 5, Z 10). AddWCSOriginToPt3D (the view origin) and param_3 = 2 (no conversion) are the
   caller's. 1 = out set */
int la_tool_chg_pos(const McamFile *f, int32_t grp, int32_t combo_id, int metric, double out[3], char *err, size_t errn) {
    static Ac acs[AC_MAX]; int i = 0;
    const uint8_t *mach = machine_of(f, grp, err, errn);       /* GetToolChgPos has no machine type test: a mill's too (formats/probe_newop.md) */
    if (!mach) return 0;
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { snprintf(err, errn, "the machine has no axis combination"); return 0; }   /* GetToolChgPos returns 0 */
    const uint8_t *b = acs[i].b + (metric ? 0x368 : 0x78);
    for (int k = 0; k < 3; k++) memcpy(&out[k], b + 0xf8 + 0x20 * k, 8);
    return 1;
}

/* LATHETOOLCLASS::ModifyToolOrientAutomatic 0x180152a90's machine lookups (formats/lathe.md 8.5): the group LToolMachineGroup(LATHETOOL +0x9dc)
   (mccore 0x1803cb940: an id < 1 -> OMgetActiveMachineGroup(1), else OMgetGrpMachineGroup(id) = la_machine_group_of), none -> the active machine
   group (ACTIVE_GRP); its machine (op_group +0x978); AxisCombinationFromID(COMBO_ID, 0) (combo_from_id); GroupByClass(2). Any of them missing:
   *AUTO = 0 (the function returns the orientation unchanged, after an assert for a missing group / machine). Else 1 when MatchParams(2, 0x3e9)
   or MatchParams(2, 0x3eb) finds a params record (bVar2 false), 2 when neither does. Always returns 1. */
int la_tool_auto_orient(const McamFile *f, int32_t tool_grp, int32_t active_grp, int32_t combo_id, int *auto_grp) {
    static Ac acs[AC_MAX]; int i = 0; char e[200];
    *auto_grp = 0;
    int32_t g = tool_grp < 1 ? active_grp : la_machine_group_of(f, tool_grp);
    if (!g) g = active_grp;                                    /* LToolMachineGroup NULL -> OMgetActiveMachineGroup(0) */
    if (!g) return 1;
    const uint8_t *mach = machine_of(f, g, e, sizeof e);
    if (!mach) return 1;
    if (!combo_from_id(f, mach, combo_id, acs, &i)) return 1;
    int k = group_by_class(&acs[i], 2);
    if (k < 0 || !acs[i].grp[k]) return 1;
    *auto_grp = (grp_has(f, acs[i].grp[k], 2, 0x3e9) || grp_has(f, acs[i].grp[k], 2, 0x3eb)) ? 1 : 2;
    return 1;
}
/* the LtCtx fields SetLToolAngles / Make_op_tool read from the op beyond the plain ones: b_axis (TurningOpUsesBAxis on the op's group GRP and
   op +0x11bc), op +0x520 / +0x528 / +0x530 / +0x531, and ModifyToolOrientAutomatic's lookups for the tool LTL. 1 = filled; 0 = ERR */
int la_lt_ctx_angles(const McamFile *f, int32_t grp, const uint8_t *op, const uint8_t *ltl, uint32_t ltl_n, LtCtx *cx, char *err, size_t errn) {
    int32_t combo; memcpy(&combo, op + 0x11bc, 4);
    int b = 0;
    if (!la_combo_b_axis(f, grp, combo, &b, err, errn)) return 0;
    cx->b_axis = b;
    memcpy(&cx->op_520, op + 0x520, 8); memcpy(&cx->op_528, op + 0x528, 8); cx->op_530 = op[0x530]; cx->op_531 = op[0x531];
    cx->prev_be0 = 0;
    int32_t tg = 0; if (ltl && ltl_n >= 0x9e0) memcpy(&tg, ltl + 0x9dc, 4);
    la_tool_auto_orient(f, tg, f->stock_grp, combo, &cx->auto_grp);
    return 1;
}


/* ---- CLCutoffProp::SetBackFaceStock 0x18001ee40 (Q-LNC5, formats/lathe.md 15.10): the page's machine (+0x18588) ->
   CCNCMachine::ActiveStock 0x180066470(OpActiveSpindle) = ActiveComp 0x180066190(type 1, spindle): FindComponentsByType 0x180069090 from MachineBase
   (Machine ent +0xe98 = body +0xe30, machine_def.md 2.1; CMachineComponent::FindComponentsByType 0x18008aca0: pre-order, self, the first child (ent
   idns +0xc), the next sibling (+4; not the base's own siblings)) -> the first component of Type (params +0x7c) 1 whose ActiveSpindle 0x1800663f0 is
   SPINDLE: its Group (+0xa80, set by CMachineComponent::SetGroup 0x18008f410 on a group's first component (ASSOC 13 ent +0xe8 = body +0x80) and all
   its descendants; the groups in their chain from Machine ent +0xe9c = body +0xe34, next ent +0xf0 = body +0x88, a later group winning) ->
   ActiveSpindle(CComponentGroup) 0x180066320: class 1 type 1000 / class 2 type 0x3ea / 0x3eb -> 0; class 1 type 0x3e9 / class 2 type 1000 / 0x3e9 -> 1;
   else 0xff. CMachineComponent::GeoType 0x18008b7c0 (params +0x248) == 4 and OMgetActiveMachineGroup -> group +0x1709 != 0 -> +0x1720 (spindle 0) /
   +0x1778 (else) into the page's +0x16c30 (903). 1 = set (*V), 0 = not (the function's 0: post_warning(0xed9) by OnBackStockPb) */
static const uint8_t *group_first_of(const McamFile *f, const uint8_t *mach, int32_t comp) {
    const uint8_t *w = NULL; int32_t id = rd32(mach + 0xe34);
    for (int hop = 0; id && hop < 256; hop++) {
        const struct McMdRec *g = md(f, 13, id);
        if (!g || g->n < 0x90) break;
        if (rd32(g->body + 0x80) == comp) w = g->body;
        id = rd32(g->body + 0x88);
    }
    return w;
}
static void stock_walk(const McamFile *f, const uint8_t *mach, int32_t id, const uint8_t *grp, int spindle, int with_sib, const uint8_t **hit, int depth) {
    if (!id || *hit || depth > 256) return;
    const struct McMdRec *c = md(f, 12, id);
    if (!c || c->n < 0x250) return;
    const uint8_t *p = c->body;
    const uint8_t *own = group_first_of(f, mach, id);
    const uint8_t *g = own ? own : grp;
    if (ctype(p) == 1) {
        int sp = !g ? 0xff : (grp_has(f, g, 1, 1000) || grp_has(f, g, 2, 0x3ea) || grp_has(f, g, 2, 0x3eb)) ? 0
               : (grp_has(f, g, 1, 0x3e9) || grp_has(f, g, 2, 1000) || grp_has(f, g, 2, 0x3e9)) ? 1 : 0xff;
        if (sp == spindle) { *hit = p; return; }
    }
    stock_walk(f, mach, rd32(p + 0x230 + 0xc), g, spindle, 1, hit, depth + 1);
    if (with_sib) stock_walk(f, mach, rd32(p + 0x230 + 4), grp, spindle, 1, hit, depth + 1);
}
int la_back_face_stock(const McamFile *f, int32_t grp, int spindle, double *v, char *err, size_t errn) {
    const uint8_t *mach = machine_of(f, grp, err, errn);
    if (!mach) return 0;
    const uint8_t *s = NULL;
    stock_walk(f, mach, rd32(mach + 0xe30), NULL, spindle, 0, &s, 0);
    if (!s) { snprintf(err, errn, "the machine has no stock component on spindle %d (ActiveStock)", spindle); return 0; }
    if (rd32(s + 0x248) != 4) { snprintf(err, errn, "the stock component's geometry type is %d, not 4 (GeoType)", rd32(s + 0x248)); return 0; }
    int k = -1; for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == f->stock_grp) k = i;
    if (k < 0) { snprintf(err, errn, "no active machine group"); return 0; }
    if (!f->lgrp[k].g1709) { snprintf(err, errn, "the machine group's +0x1709 is 0"); return 0; }
    *v = spindle == 0 ? f->lgrp[k].g1720 : f->lgrp[k].g1778;
    return 1;
}
/* (lathe-parthandling2) CCNCMachine::ActiveChuckJaws 0x180066140 = ActiveComp(0x6b, spindle) 0x180066190: FindComponentsByType(0x6b)
   in the machine's order (the component tree as CCNCMachine::InitFromFile walks it: mdef_machine_read's comp[] - mdef_view.h), the first
   whose CCNCMachine::ActiveSpindle(CMachineComponent *) 0x1800663f0 = ActiveSpindle(CMachineComponent::Group(comp)) 0x180066320 is
   SPINDLE: group class / type (1, 1000), (2, 0x3ea), (2, 0x3eb) -> 0; (1, 0x3e9), (2, 1000), (2, 0x3e9) -> 1; else 0xff
   (CComponentGroup::IsClassAndType over the group's ASSOC 21 params). Group(comp): the group whose first component (group ent +0xe8) is
   the component's top ancestor below the machine base (cui_mdef_file.c fill's derivation). The type: chuckjaws_component_type +0x90 =
   Params +0x4a0 +0x90 (CChuckJawsComponent::UParams 0x180098200 = Params +0x4a0). */
int la_active_chuck_jaws(const McamFile *f, int32_t grp, int spindle, int *type, char *err, size_t errn) {
    static uint8_t pr[MDEF_PARAMS_SIZE];
    *type = -1;
    int rc = la_active_comp_params(f, grp, 0x6b, spindle, pr, err, errn);
    if (rc == 1) *type = pr[0x530];
    return rc;
}
/* the same from the records in memory (f->mdrec): a part not saved yet, or one whose components were edited here (lathe_comp.c, the lathe Stock
   Setup). ASSOC 12 = the params + links at +0x230; a ClassEnt archive (ASSOC 37 .. 40) as mdef_read.c comp_links. 1 found */
static int mem_comp(const McamFile *f, const uint8_t *mach, int32_t id, const uint8_t *grp, int sib, int want, int spindle, uint8_t *params, int depth) {
    for (int hop = 0; id && hop < 512 && depth < 256; hop++) {
        const struct McMdRec *c = md(f, 12, id); static uint8_t pr[MDEF_PARAMS_SIZE]; int32_t next, child;
        for (int s = 0x25; !c && s <= 0x2a; s = MDEF_CLASSENT_NEXT(s)) c = md(f, s, id);
        if (!c) return 0;
        if (c->sub == 12) { if (c->n < MDEF_PARAMS_SIZE) return 0; memcpy(pr, c->body, MDEF_PARAMS_SIZE); next = rd32(c->body + 0x234); child = rd32(c->body + 0x23c); }
        else {
            uint8_t *e = calloc(1, (size_t)c->n + 0x68); if (!e) return 0;
            memcpy(e + 0x34, &c->idn, 4); memcpy(e + 0x68, c->body, c->n);
            int u = mdef_a38_uid_off(e, c->n + 0x68), ok = u >= 0 && mdef_a38_params(e, c->n + 0x68, pr);
            next = ok ? rd32(e + u + 0x20) : 0; child = ok ? rd32(e + u + 0x24) : 0; free(e); if (!ok) return 0;
        }
        const uint8_t *own = group_first_of(f, mach, id), *g = own ? own : grp;
        if (rd32(pr + 0x7c) == want) {
            int s = !g ? 0xff : (grp_has(f, g, 1, 1000) || grp_has(f, g, 2, 0x3ea) || grp_has(f, g, 2, 0x3eb)) ? 0 : (grp_has(f, g, 1, 0x3e9) || grp_has(f, g, 2, 1000) || grp_has(f, g, 2, 0x3e9)) ? 1 : 0xff;
            if (s == spindle) { memcpy(params, pr, MDEF_PARAMS_SIZE); return 1; }
        }
        if (mem_comp(f, mach, child, g, 1, want, spindle, params, depth + 1)) return 1;
        id = sib ? next : 0;
    }
    return 0;
}
int la_active_comp_params(const McamFile *f, int32_t grp, int want, int spindle, uint8_t *params, char *err, size_t errn) {
    static mdef_file mf; static mdef_machine m;
    int k = -1; for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == grp) k = i;
    if (k < 0 || !f->lgrp_mach || !f->lgrp_mach[k]) return 0;  /* no machine: CalcChuckAutoUnClampDist's OMgetOpMachine NULL */
    if (!f->path[0] || f->nlsc) {
        const uint8_t *mach = machine_of(f, grp, err, errn); if (!mach) return -1;
        return mem_comp(f, mach, rd32(mach + 0xe30), NULL, 0, want, spindle, params, 0);
    }
    if (!mdef_part_load(&mf, f->path, err, errn)) return -1;
    if (!mdef_machine_read_ro(&m, &mf, f->lgrp_mach[k])) { snprintf(err, errn, "the machine definition: %s", m.err); mdef_file_free(&mf); return -1; }
    int rc = 0;
    for (int c = 1; c < m.ncomp && !rc; c++) {
        uint8_t pr[MDEF_PARAMS_SIZE];
        if (!mdef_comp_params(&m.comp[c], pr) || rd32(pr + 0x7c) != want) continue;
        int top = c; for (int hop = 0; hop < 256 && m.comp[top].parent > 0; hop++) top = m.comp[top].parent;
        int g = -1; for (int j = 0; j < m.ngrp; j++) if (m.grp[j].grp->len >= 0xec && rd32(m.grp[j].grp->ent + 0xe8) == m.comp[top].r->idn) g = j;
        int s = 0xff;
        if (g >= 0) {
            int has[6] = { 0 }; static const int ct[6][2] = { { 1, 1000 }, { 2, 0x3ea }, { 2, 0x3eb }, { 1, 0x3e9 }, { 2, 1000 }, { 2, 0x3e9 } };
            for (int q = 0; q < m.grp[g].nparams; q++) {
                const mdef_rec *pp = m.grp[g].params[q];
                if (pp->len < 0x70) continue;
                for (int t = 0; t < 6; t++) if (rd32(pp->ent + 0x68) == ct[t][0] && rd32(pp->ent + 0x6c) == ct[t][1]) has[t] = 1;
            }
            if (has[0] || has[1] || has[2]) s = 0; else if (has[3] || has[4] || has[5]) s = 1;
        }
        if (s == spindle) { memcpy(params, pr, MDEF_PARAMS_SIZE); rc = 1; }
    }
    mdef_file_free(&mf);
    return rc;
}

/* ---- the machine's linear axes (lathe_axis.h la_linear_axis_rows). mcmachinedef (mdef_all.c):
   AxisCombinationFromIndex @180061310: entry 0 of the list InitAxisCombinationsFromDb fills in id-list order (combos());
   LinAxComp(n, .., 1, 1) @180015070: lists 0 then 1, FindListComponentsByType(k, .., 4, -1) @180013490 in list order; the first whose
     MachineAxis (@1800a88c0 = UParams +0x198; param_5 = 1) is n or ReversedAxis(n) @1800f9350 (1 / 2 / 3 -> 7 / 8 / 9);
   GetAxisVec(v, 0, 0) @1800a7fa0: AxisDir(0) (@1800a77c0 = UParams +0) 1 / 2 / 3 -> +X / +Y / +Z, 7 / 8 / 9 -> -X / -Y / -Z, else 0; the
     tilt part needs param_2 != 0. UParams = Params +0x4a0 (as RotAxComp above). */
int la_linear_axis_rows(const McamFile *f, int32_t grp, double V[9], char *why, size_t nwhy) {
    static Ac acs[AC_MAX];
    if (nwhy) why[0] = 0;
    const uint8_t *mach = machine_of(f, grp, why, nwhy);
    if (!mach) return 0;                                           /* OMgetActiveMachine() NULL */
    if (combos(f, mach, acs, AC_MAX) < 1) { snprintf(why, nwhy, "the machine has no axis combination"); return 0; }
    int got = 0;
    for (int n = 1; n <= 3; n++) {
        const uint8_t *c = NULL;
        for (int k = 0; k < 2 && !c; k++) for (int j = 0; j < acs[0].ncomp[k] && !c; j++) {
            const uint8_t *b = acs[0].comp[k][j];
            int ma = ctype(b) == 4 ? rd32(b + 0x4a0 + 0x198) : 0;
            if (ma == n || ma == n + 6) c = b;
        }
        if (!c) continue;
        int d = rd32(c + 0x4a0); double *v = V + 3 * (n - 1);
        v[0] = v[1] = v[2] = 0.0;
        if (d >= 1 && d <= 3) v[d - 1] = 1.0; else if (d >= 7 && d <= 9) v[d - 7] = -1.0;
        got |= 1 << (n - 1);
    }
    return got;
}
/* ---- for op_compat.c (the checks of an op dropped into another machine group) */
const uint8_t *la_machine_body(const McamFile *f, int32_t grp, char *err, size_t errn) { return machine_of(f, grp, err, errn); }
int la_ac_list(const McamFile *f, const uint8_t *mach, LaAc *out, int max) { return combos(f, mach, out, max); }
int la_ac_group(const LaAc *a, int cls) { return group_by_class(a, cls); }
int la_ac_grp_has(const McamFile *f, const uint8_t *g, int cls, int type) { return grp_has(f, g, cls, type); }
int la_ac_mapped(const McamFile *f, const LaAc *a) { return is_mapped(f, a); }
int la_ac_stream(const LaAc *a) { int s = rd32(a->b + 0x1e74); return s < 0 ? 0 : s > 7 ? 7 : s; }   /* StreamIdx 0x180018950 (fill) */
const struct McMdRec *la_mdrec(const McamFile *f, int sub, int32_t idn) { return md(f, sub, idn); }
/* GroupsMatchByClassAndType(int, CAxisCombination *) 0x1800146f0: a params record of class CLS of G1's chain whose type G2 has (MatchParams) */
int la_ac_grp_share(const McamFile *f, const uint8_t *g1, const uint8_t *g2, int cls) {
    if (!g1 || !g2) return 0;
    int32_t id = rd32(g1 + 0x7c);
    for (int hop = 0; id && hop < 64; hop++) {
        const struct McMdRec *p = md(f, 21, id);
        if (!p || p->n < 0x10) return 0;
        if (rd32(p->body) == cls && grp_has(f, g2, cls, rd32(p->body + 4))) return 1;
        id = rd32(p->body + 0xc);
    }
    return 0;
}

/* ---- RapidMoveTime's machine inputs (mcmachinedef RapidMoveTime @1800ffc80; formats/backplot.md 13.6) for the machine group GRP and
   the axis combination COMBO_ID (op +0x11bc; AxisCombinationFromID falls back to the first one). FEED[n-1] = the max feedrate of
   LinAxComp(n, .., 1, 1) - the first linear axis component (type 4) of list 0 then 1 whose MachineAxis (UParams +0x198) is n or
   ReversedAxis(n) (n + 6) - CLinearAxisComponent::MaxFeedrate(metric) @1800a8ab0 = UParams +0x1a0 (inch) / +0x1a8 (metric),
   UParams = Params +0x4a0; 0 when that axis is not there (RapidMoveTime skips an axis with a max feed <= 0). *TYPE =
   CCNCMachine::Type() (machine +0xd8 = body +0), which picks GetLinear / GetLinearMT for the control's first short.
   0 = no machine / combination, or the axis is a component kept as an archive (its UParams are not read: arch_params). */
static int la_rates(const McamFile *f, int32_t grp, int32_t combo_id, int metric, double feed[3], int *have, int *type, char *why, size_t nwhy);
int la_rapid_rates(const McamFile *f, int32_t grp, int32_t combo_id, int metric, double feed[3], int *type, char *why, size_t nwhy) {
    int have = 0; return la_rates(f, grp, combo_id, metric, feed, &have, type, why, nwhy);
}
/* RapidFeedrate(op, machine) 0x1800ffaa0 (mcmachinedef, decomp/mdef_lrapid.c l.195-262): the default 300 in/min / 7500 mm/min
   (0x4072c000 / 0x40bd4c00 <<32) by IsMetric; the op's machine, AxisCombinationFromID(op +0x11bc, 0) (none: the default);
   LinAxComp(n, NULL, NULL, 1, 0) 0x180015070 for n = 1 .. 3, the first linear axis component (type 4) of list 0 then 1 whose
   WCSAxis(0) 0x1800a9c60 (UParams +0; param_5 = 0 - not MachineAxis, which RapidMoveTime's la_rapid_rates uses) is n or ReversedAxis(n)
   (n + 6); the smallest CLinearAxisComponent::MaxFeedrate(metric) 0x1800a8ab0 (UParams +0x1a0 + 8 * metric) of axes 1 .. 2, 1 .. 3 when
   op_is_mill(opcode) (MILL); still 1e30 (within tol) -> the default. UParams = Params +0x4a0. 1 = *FEED set; 0 = not known (WHY): no
   readable machine record, or a matching axis kept as an archive (its UParams are not read) */
int la_rapid_feedrate(const McamFile *f, int32_t grp, int32_t combo_id, int metric, int mill, double *feed, char *why, size_t nwhy) {
    static Ac acs[AC_MAX]; int i = 0;
    double dflt = metric ? 7500.0 : 300.0, mn = 1e30;
    if (nwhy) why[0] = 0;
    *feed = dflt;
    const uint8_t *mach = machine_of(f, grp, why, nwhy);
    if (!mach) return 1;                                       /* OMgetOpMachine NULL: the default */
    if (!combo_from_id(f, mach, combo_id, acs, &i)) return 1;  /* no combination: the default */
    for (int n = 1; n <= (mill ? 3 : 2); n++) {
        const uint8_t *c = NULL;
        for (int k = 0; k < 2 && !c; k++) for (int j = 0; j < acs[i].ncomp[k] && !c; j++) {
            const uint8_t *b = acs[i].comp[k][j]; if (ctype(b) != 4) continue;
            int w = rd32(b + 0x4a0); if (w == n || w == n + 6) c = b;
        }
        if (!c) continue;
        if (!uparams_known(f, c)) { snprintf(why, nwhy, "RapidFeedrate: axis %d's component is stored as an archive: its max feedrate is not read", n); return 0; }
        double v; memcpy(&v, c + 0x4a0 + 0x1a0 + 8 * (metric != 0), 8);
        if (v < mn) mn = v;
    }
    *feed = mn != 1e30 ? mn : dflt;                            /* ABS(tol) <= ABS(m - 1e30): doubles next to 1e30 are ~1e14 apart */
    if (mn == 1e30 && nwhy)   /* as Mastercam, but noted */
        snprintf(why, nwhy, "RapidFeedrate: no linear axis component in axis combination %d as read here: the default %g", combo_id, dflt);
    return 1;
}
static int la_rates(const McamFile *f, int32_t grp, int32_t combo_id, int metric, double feed[3], int *have, int *type, char *why, size_t nwhy) {
    static Ac acs[AC_MAX]; int i = 0; *have = 0;
    if (nwhy) why[0] = 0;
    feed[0] = feed[1] = feed[2] = 0;
    const uint8_t *mach = machine_of(f, grp, why, nwhy);
    if (!mach) return 0;
    *type = rd32(mach);
    if (!combo_from_id(f, mach, combo_id, acs, &i)) { snprintf(why, nwhy, "the machine has no axis combination"); return 0; }
    for (int n = 1; n <= 3; n++) {
        const uint8_t *c = NULL;
        for (int k = 0; k < 2 && !c; k++) for (int j = 0; j < acs[i].ncomp[k] && !c; j++) {
            const uint8_t *b = acs[i].comp[k][j];
            int ma = ctype(b) == 4 ? rd32(b + 0x4a0 + 0x198) : 0;
            if (ma == n || ma == n + 6) c = b;
        }
        if (!c) continue;
        if (!uparams_known(f, c)) { snprintf(why, nwhy, "axis %d's component is stored as an archive: its max feedrate is not read", n); *have = -1; return 0; }
        double v; memcpy(&v, c + 0x4a0 + 0x1a0 + (metric ? 8 : 0), 8);
        feed[n - 1] = v; *have |= 1 << (n - 1);
    }
    return 1;
}
