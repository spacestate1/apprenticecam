/* op_compat.c - the check of an operation against another machine (op_compat.h). Sources: mcmachinedef.dll of Mastercam 2017
 * (CCNCMachine / CAxisCombination, addresses at each function; mdef_all.c in ~/mastercam-re/work/lathe/mdef), mccore.dll op_is_*
 * (decomp/mccore_bnci.c). op = OP_ID record + 0x68. */
#include "op_compat.h"
#include "lathe_axis.h"
#include "cam_postvals.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int16_t rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }
static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }

/* ---------------------------------------------------------------- operation classes (mccore op_is_*) */
int op_compat_is_lathe(int c) { return (unsigned)(c - 0x3c) <= 0xc || (unsigned)(c - 0xc9) <= 0x23; }                 /* @1800c6060 */
int op_compat_is_mill(int c) { return (unsigned)c <= 0x39 || (unsigned)(c - 100) <= 100 || c == 0x1a0 || (unsigned)(c - 0x1b8) <= 0x27; }   /* @1800c6150 */
int op_compat_is_router(int c) { return c == 0x132; }                                                                 /* @1800c6fe0 */
int op_compat_is_wire(int c) { return (unsigned)(c - 0x4a) <= 9; }                                                    /* @1800c76c0 (0x6c only in the wire product) */
static int op_is_caxis(int c) { return (unsigned)(c - 0x32) <= 7; }
int op_compat_cross_face(int c) { return c == 0x33 || c == 0x34 || c == 0x37 || c == 0x38 || c == 0x39; }             /* op_is_cross_or_face */
static int op_is_multiax(int c) {                                                                                     /* @1800c6700 */
    switch (c) { case 0x1c: case 0x1d: case 0x2d: case 0x2e: case 0x30: case 0x31: case 0x6e: case 0x70: case 0x71: case 0x9a: return 1; }
    return 0;
}
static int op_is_msurf(int c) {                                                                                       /* @1800c62b0 */
    switch (c) { case 5: case 6: case 7: case 8: case 9: case 10: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x1c: case 0x1d:
    case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x30: case 0x6b: case 0x6d:
    case 0x6e: case 0x70: case 0x71: case 0x83: case 0x84: return 1; }
    return 0;
}
static int op_is_chook(int c) { return c == 0x10 || c == 0xd5 || (unsigned)(c - 0x191) <= 0x62; }                     /* @1800c5d50 */
static int op_is_xform(int c) { return c == 4 || c == 0x50 || c == 0x6c || c == 0x9a; }                               /* @1800c7700 */
static int op_is_lathe_misc(int c) { return (unsigned)(c - 0xd6) <= 5 || c == 0xe2; }
static int op_is_mt_misc(int c) { return (unsigned)(c - 0xe6) <= 6; }
static int op_is_oldnci(int c) {                                                                                      /* @1800c6dd0 (feedspeed.c's table) */
    if (op_is_msurf(c) || op_is_chook(c)) return 0;
    if (c > 0x132) return 1;
    switch (c) {
    case 1: case 2: case 3: case 4: case 0x11: case 0x12: case 0x13: case 0x15: case 0x16: case 0x18: case 0x19: case 0x1a:
    case 0x1b: case 0x1c: case 0x1d: case 0x30: case 0x33: case 0x34: case 0x35: case 0x37: case 0x38: case 0x39: case 0x3c:
    case 0x3d: case 0x3e: case 0x3f: case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x47: case 0x48: case 0x4a:
    case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: case 0x50: case 0x51: case 0x53: case 100: case 0x65: case 0x66:
    case 0x67: case 0x68: case 0x69: case 0x6a: case 0x6c: case 0x6e: case 0x6f: case 0x70: case 0x82: case 0x85: case 0x86:
    case 0x87: case 0x88: case 0x89: case 0x8a: case 0x8b: case 0x96: case 0x9a: case 0xc9: case 0xca: case 0xce: case 0xd0:
    case 0xd2: case 0xd3: case 0xd4: case 0xd6: case 0xd7: case 0xd8: case 0xd9: case 0xda: case 0xdb: case 0xdc: case 0xe0:
    case 0xe1: case 0xe6: case 0xe7: case 0xe8: case 0xe9: case 0xea: case 0xeb: case 0xec: case 0x132: return 0;
    }
    return 1;
}
int op_compat_notool(int c, int p) {                                                                                  /* op_is_notool(opcode, char) */
    if (c == 0x68 || (unsigned)(c - 0x88) <= 2) return 1;                /* op_is_solid_ctrl */
    if (p && op_is_oldnci(c)) return 1;
    switch (c) { case 0: case 4: case 0x11: case 0x1e: case 0x1f: case 0x20: case 0x21: case 0x22: case 0x23: case 0x2f: case 0x4a:
    case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: case 0x50: case 0x51: case 0x52: case 0x53: case 0x67: case 0x6c:
    case 0x8b: case 0x9a: case 0xd6: case 0xd7: case 0xd9: case 0xda: case 0xdb: case 0xe6: case 0xe8: case 0xe9: case 0xea:
    case 0xeb: case 0xec: return 1; }
    return 0;
}
static int op_is_unrollable(int c) { return ((unsigned)c < 0x3a && ((0x33800000000000eULL >> c) & 1)) || c == 0x85 || c == 0x132; }

/* ---------------------------------------------------------------- texts (mcmachinedefres strings 0x... of GetCompatibilityMsg / GetErrorMsg) */
const char *op_compat_level_text(int l) {
    static const char *const T[6] = { "Machine does not support this operation type", "Machine does not have the correct axes for this operation",
        "Pinch turn operation will be converted to rough.", "Parameters must be modified and the operation regenerated before posting.",
        "Operation parameters must be modified before posting.", "Operation is compatible with this machine." };
    return l >= 0 && l <= 5 ? T[l] : "";
}
const char *op_compat_code_text(int c) {
    switch (c) {
    case 2: return "Machine does not support this operation type.";
    case 4: return "Machine does not have the correct linear axes.";
    case 5: return "Machine does not have the correct rotary axes.";
    case 6: return "No machine component group found to hold/drive the cutting tool.";
    case 7: return "No machine component group found to drive/hold the part.";
    case 0x14: return "Machine control does not support tool diameter compensation.";
    case 0x16: return "Machine control does not support wear compensation.";
    case 0x17: return "Machine control does not support reverse wear compensation.";
    case 0x18: return "Operation tool spindle speed is too low for machine.";
    case 0x19: return "Operation tool spindle speed exceeds maximum for machine.";
    case 0x1d: return "Operation feed rate is too low for machine.";
    case 0x1e: return "Operation feed rate exceeds maximum for machine.";
    case 0x2f: return "Coolant setting is invalid for the machine, and should be revisited.";
    case 0x36: return "Part holding component groups don't match.";
    case 0x37: return "Tool holding component groups don't match.";
    case 0x39: return "Direction may be reversed on some machine axes";
    case 0x42: return "Operation rotary axis zero angle will be updated to match the machine.";
    case 0x48: return "Axis substitution on the inner diameter is not supported.";
    case 1: case 0x4b: return "Machine is not compatible with op's toolpath group.";
    }
    return "";
}

/* ---------------------------------------------------------------- the check */
typedef struct {
    const McamFile *F, *T; const uint8_t *op; int oc; double tol;
    LaAc tac[LA_AC_MAX], sac[LA_AC_MAX]; int ntac, nsac, ttype; const LaAc *found;
    OpCompat *o; int rec;              /* rec = param CCompatibilityData given (codes are recorded) */
} Ck;
static void set(Ck *k, int level, int code, const LaAc *a) {         /* SetCompatibilityData @18006d550, AddErrorCode @1800fd440 (a pair once) */
    if (!k->rec) return;
    OpCompat *o = k->o;
    if (level < o->data) o->data = level;
    char nm[0x40] = ""; if (a) snprintf(nm, sizeof nm, "%.63s", (const char *)a->b);
    for (int i = 0; i < o->ncode; i++) if (o->code[i].code == code && !strcmp(o->code[i].combo, nm)) return;
    if (o->ncode < OPC_MAXCODE) { o->code[o->ncode].code = code; memcpy(o->code[o->ncode++].combo, nm, sizeof nm); }
}
static int ctype(const uint8_t *c) { return rd32(c + 0x7c); }         /* CMachineComponent::Type */
static int wcs_axis(const uint8_t *c) { return rd32(c + 0x4a0 + (ctype(c) == 5 ? 0x7c : 0)); }   /* CLinearAxisComponent / CRotaryAxisComponent::WCSAxis */
static int rev_axis(int i) { return i == 1 ? 7 : i == 2 ? 8 : i == 3 ? 9 : 1; }                  /* ReversedAxis */
/* LinAxComp 0x180015070 / RotAxComp 0x180017840: the first axis component of lists 0, 1 (*list) on AXIS (or its reverse) */
static const uint8_t *ax_comp(const LaAc *a, int type, int axis, int rev, int *list) {
    for (int l = 0; l < 2; l++) for (int j = 0; j < a->ncomp[l]; j++) {
        const uint8_t *c = a->comp[l][j];
        if (ctype(c) != type) continue;
        int w = wcs_axis(c);
        if (w == axis || (rev && w == rev_axis(axis))) { *list = l; return c; }
    }
    return NULL;
}
static int list_kind(const LaAc *a, int l) {                          /* 1 part, 2 tool, 3 tooling, 0 none (CompListIs*) */
    for (int c = 1; c <= 3; c++) { int g = la_ac_group(a, c); if (g == l) return c; }
    return 0;
}
static int num_axes(const LaAc *a, int type) { int n = 0; for (int l = 0; l < 2; l++) for (int j = 0; j < a->ncomp[l]; j++) if (ctype(a->comp[l][j]) == type) n++; return n; }
/* NumRotaryAxes(-1, 1) @1800167d0: the rotary axes and the aggregate heads (0x130) of the lists; FindToolChildren @1800135c0 (the
   aggregates under the tool storage component) is not ported: a count below WANT on a part that has an aggregate is refused */
static int num_rotary(Ck *k, const LaAc *a, int want) {
    int n = num_axes(a, 5) + num_axes(a, 0x130);
    if (n < want) for (int i = 0; i < k->F->nmdrec; i++) if (k->F->mdrec[i].sub == 12 && k->F->mdrec[i].n >= 0x80 && ctype(k->F->mdrec[i].body) == 0x130) {
        snprintf(k->o->nd, sizeof k->o->nd, "the machine has an aggregate head: CAxisCombination::FindToolChildren is NOT DECODED for a multiaxis operation"); break; }
    return n;
}
/* the op's multiaxis type (0 = 3 axis, 1 = 4 axis, 2 = 5 axis; -1 unknown) and 4th axis, as MachineAxisDataFromOp / AxisComboIsCompatibleWithOp read it */
static int mx_axes(const uint8_t *op, int oc, int *fourth) {
    *fourth = -1;
    switch (oc) {
    case 0x1c: case 0x71: *fourth = rd16(op + 0x1278); return rd32(op + 0x125c);
    case 0x1d: *fourth = rd16(op + 0x1378); return rd32(op + 0x12f8);
    case 0x2d: case 0x70: *fourth = rd16(op + 0x13e0); return rd32(op + 0x13d0) + 1;
    case 0x2e: *fourth = rd16(op + 0x1398); return rd32(op + 0x1488) + 1;
    case 0x30: case 0x31: *fourth = rd16(op + 0x13ca); return (op[0x1318] != 0) + 1;
    case 0x6e: *fourth = rd16(op + 0x14b0); return rd32(op + 0x12f8) + 1;
    case 0x6f: *fourth = rd16(op + 0x1378); return rd32(op + 0x12f8) + 1;
    }
    return -1;
}
/* CAxisCombination::MachineAxisDataFromOp @1800152c0: need[1..6] = X Y Z A B C */
static void need_axes(const Ck *k, int need[7]) {
    const uint8_t *op = k->op; int oc = k->oc, f;
    memset(need, 0, 7 * sizeof *need);
    if (op_compat_notool(oc, 1) && !op_compat_is_wire(oc)) return;
    if (op_compat_is_lathe(oc)) { need[1] = need[2] = 1; return; }
    if (op_is_caxis(oc)) { need[1] = need[2] = need[4] = 1; need[3] = rd16(op + 0x95a) == 2; return; }
    if (op_is_multiax(oc)) {
        int n = mx_axes(op, oc, &f);
        if (n == 0) need[1] = need[2] = need[3] = 1;
        else if (n == 1) { if (f >= 0 && f <= 2) need[4 + f] = 1; }
        else if (n == 2) need[4] = need[5] = need[6] = 1;
        return;
    }
    if (!op_compat_is_mill(oc) && !op_compat_is_router(oc)) { if (op_compat_is_wire(oc)) need[1] = need[2] = 1; return; }
    need[1] = need[2] = need[3] = 1;
    if (!op[0x958]) return;
    double v[3] = { 0, 0, 0 };
    if (rd16(op + 0x95a) == 1) {                                      /* axis substitution: the Tplane's matrix (get_view_matrix(op +0x572) = the matrix the op holds at +0x578) */
        int r = rd16(op + 0x99a);
        if (r == 1 || r == 2) for (int i = 0; i < 3; i++) v[i] = rdd(op + 0x578 + (r == 1 ? 24 : 0) + 8 * i);
    } else for (int i = 0; i < 3; i++) v[i] = rdd(op + 0x978 + 8 * i) - rdd(op + 0x960 + 8 * i);
    for (int i = 0; i < 3; i++) if (fabs(v[i]) >= fabs(k->tol)) need[4 + i] = 1;
}
/* CAxisCombination::AxesMatch @180012380 (this = the target machine's A, param_1 = the source machine's S) */
static int axes_match(const Ck *k, const LaAc *a, const LaAc *s, int f2, int f3) {
    int need[7]; need_axes(k, need);
    for (int i = 1; i <= 3; i++) {
        int la = 0, ls = 0;
        const uint8_t *ca = ax_comp(a, 4, i, 1, &la), *cs = ax_comp(s, 4, i, 0, &ls);
        if (need[i] && cs) {
            if (!ca) return 0;
            if (f2 && list_kind(a, la) != list_kind(s, ls)) return 0;
            if (f3 && wcs_axis(ca) != wcs_axis(cs)) return 0;
        }
        ca = ax_comp(a, 5, i, 0, &la); if (!ca) ca = ax_comp(a, 5, i + 6, 0, &la);
        cs = ax_comp(s, 5, i, 0, &ls); if (!cs) cs = ax_comp(s, 5, i + 6, 0, &ls);
        if (need[i + 3] && cs) {
            if (!ca) return 0;
            if (f2 && list_kind(a, la) != list_kind(s, ls)) return 0;
            if (f3 && wcs_axis(ca) != wcs_axis(cs)) return 0;
        }
    }
    return 1;
}
/* CAxisCombination::GroupsMatch @180014600: GroupsMatchByClassAndType(2 / 1 / 3) */
static int groups_match(const Ck *k, const LaAc *a, const LaAc *s) {
    static const int cls[3] = { 2, 1, 3 };
    for (int i = 0; i < 3; i++) {
        int ga = la_ac_group(a, cls[i]), gs = la_ac_group(s, cls[i]);
        const uint8_t *A = ga >= 0 ? a->grp[ga] : NULL, *S = gs >= 0 ? s->grp[gs] : NULL;
        if (!A && !S) continue;
        if (!A || !la_ac_grp_share(k->F, A, S, cls[i])) return 0;
    }
    return 1;
}
/* CCNCMachine::AxisComboIsCompatibleWithOp @180066ee0 */
static int combo_ok(Ck *k, const LaAc *a, const LaAc *src, int pt, int tt) {
    const uint8_t *op = k->op; int oc = k->oc;
    if (op_is_lathe_misc(oc) || op_is_mt_misc(oc) || op_is_xform(oc) || op_is_chook(oc) || (op_compat_notool(oc, 1) && !op_compat_is_wire(oc))) return 1;
    int gp = la_ac_group(a, 1), gt = la_ac_group(a, 2);               /* PartGroup @1800171b0 / ToolGroup @180018a90 of an unmapped combination */
    const uint8_t *P = gp >= 0 ? a->grp[gp] : NULL, *T = gt >= 0 ? a->grp[gt] : NULL;
    if (!P) set(k, 0, 7, a); else if (pt != -1 && !la_ac_grp_has(k->F, P, 1, pt)) set(k, 3, 0x36, a);
    if (!T) set(k, 0, 6, a); else if (tt != -1 && !la_ac_grp_has(k->F, T, 2, tt)) set(k, 3, 0x37, a);
    if (!P || !T) return 0;
    int ax[7] = { 0 };                                                /* AxesTo_machine_axis_data @180066990: 1..3 linear, 4..6 rotary */
    for (int l = 0; l < 2; l++) for (int j = 0; j < a->ncomp[l]; j++) {
        int t = ctype(a->comp[l][j]); if (t != 4 && t != 5) continue;
        int w = wcs_axis(a->comp[l][j]); if (w >= 7 && w <= 9) w -= 6;
        if (w >= 1 && w <= 3) ax[w + (t == 5 ? 3 : 0)]++;
    }
    int X = ax[1], Y = ax[2], Z = ax[3], A = ax[4], B = ax[5], C = ax[6];
    if (op_is_multiax(oc)) {
        int f, n = mx_axes(op, oc, &f);
        if (n == 0) { if (X && Y && Z) return 1; set(k, 1, 4, a); return 0; }
        if (n != 1 && n != 2) return 0;
        if (num_rotary(k, a, n) >= n) return 1;
        set(k, 1, 5, a); return 0;
    }
    if (op_compat_is_lathe(oc)) {
        if (!X || !Y) { set(k, 1, 4, a); return 0; }
        if (src && !axes_match(k, a, src, 0, 1)) set(k, 3, 0x39, a);
        return 1;
    }
    if (op_is_caxis(oc)) {
        if (!X || !Y || !A) {
            if (!X || !Y) set(k, 1, 4, a);
            if (!A) set(k, 1, 5, a);
            return 0;
        }
        if (src && op_compat_cross_face(oc) && !axes_match(k, a, src, 0, 1)) set(k, 3, 0x39, a);
        return 1;
    }
    if (!op_compat_is_mill(oc) && !op_compat_is_router(oc)) return 0;
    switch (oc) { case 4: case 0x10: case 0x11: case 0x14: case 0x2f: case 0x67: return 1; }
    if ((X && Y && Z) || (A && B && C) || (X && B && C) || (Y && A && C) || (Z && A && B) || (X && Y && (A || B)) || (X && Z && (A || C)) || (Y && Z && (B || C))) return 1;
    if (!op[0x958]) { set(k, 1, 4, a); return 0; }
    if (!((X && (Y || Z)) || (Y && Z))) set(k, 1, 4, a);
    if (!A && !B && !C) set(k, 1, 5, a);
    return 0;
}
/* CCNCMachine::CompatibleACNoOpAC @180067fa0: (machine Type 1 / 3: one try; others not handled here) */
static const LaAc *no_op_ac(Ck *k, int *lvl, int rec) {
    int pt = k->ttype == 1 ? 0 : 2000, ntry = k->ttype == 1 || k->ttype == 3, r0 = k->rec;
    const LaAc *a = NULL;
    *lvl = 0; k->rec = 0;
    if (ntry) for (int i = 0; i < k->ntac; i++) if (combo_ok(k, &k->tac[i], NULL, pt, pt)) { a = &k->tac[i]; *lvl = 4; break; }
    k->rec = rec;
    if (rec) {
        if (a) combo_ok(k, a, NULL, pt, pt);
        else for (int i = 0; i < k->ntac; i++) combo_ok(k, &k->tac[i], NULL, pt, pt);
    }
    k->rec = r0;
    return a;
}
static int str_ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) { int x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; }
    return *a == *b;
}
/* CCNCMachine::CompatibleACCompareACs @1800678d0 (a target that is not a lathe) */
static const LaAc *compare_acs(Ck *k, int *lvl) {
    const LaAc *src = NULL;
    for (int i = 0; i < k->nsac; i++) if (k->sac[i].id == rd32(k->op + 0x11bc)) { src = &k->sac[i]; break; }   /* AxisCombinationFromID(op +0x11bc, 0) @180061250 */
    if (!src && k->nsac) src = &k->sac[0];
    if (!src || k->ntac < 1) { *lvl = -1; return NULL; }
    const LaAc *l[LA_AC_MAX]; for (int i = 0; i < k->ntac; i++) l[i] = &k->tac[i];
    for (int i = 1; i < k->ntac; i++) if (str_ieq((const char *)l[i]->b, (const char *)src->b)) { const LaAc *t = l[0]; l[0] = l[i]; l[i] = t; break; }
    static const unsigned char f2[10] = { 0, 1, 1, 0, 0, 0, 1, 0, 1, 0 }, f3[10] = { 0, 1, 0, 1, 0, 1, 1, 1, 0, 0 };
    const LaAc *a = NULL, *fb = NULL; *lvl = 0;
    int r0 = k->rec; k->rec = 0;
    for (int pass = 1; pass <= 9 && !a; pass++) for (int i = 0; i < k->ntac && !a; i++) {
        int m = pass == 5 ? 0 : pass < 5 ? groups_match(k, l[i], src) && axes_match(k, l[i], src, f2[pass], f3[pass]) : axes_match(k, l[i], src, f2[pass], f3[pass]);
        if (m) { a = l[i]; *lvl = pass <= 2 ? 5 : op_compat_is_lathe(k->oc) || op_compat_cross_face(k->oc) ? 3 : 5; }
        else if (op_is_multiax(k->oc) && !fb && num_axes(l[i], 4) > 2 && num_rotary(k, l[i], 2) > 1) fb = l[i];
    }
    if (*lvl == 0 && fb) { *lvl = 5; a = fb; }
    k->rec = r0;
    if (*lvl == 0) { for (int i = 0; i < k->ntac; i++) combo_ok(k, &k->tac[i], src, -1, -1); return NULL; }
    combo_ok(k, a, src, -1, -1);
    return a;
}
/* CCNCMachine::CompatibleAxisCombination @1800682b0 */
static int compat_combo(Ck *k) {
    int lvl; const LaAc *a = no_op_ac(k, &lvl, 0);
    if (!a) lvl = -1; else a = compare_acs(k, &lvl);
    if (lvl == -1 || !a) a = no_op_ac(k, &lvl, 1);
    k->found = a;
    return lvl;
}
/* Min / MaxToolSpindleRPM(operation &, CAxisCombination *) @18006bd00 / @18006b850 over the tool list @18006bdc0 / @18006b920: the first
   component with a speed (UParams = Params +0x4a0): multi head / tool spindle min +0, max +4; turret live tool min +0x80, max +0x84;
   aggregate / drill block 0 / 100000; none: 0 / 0x7fffffff */
static long spindle_lim(const LaAc *a, int want_max) {
    int l = la_ac_group(a, 2); long none = want_max ? 0x7fffffff : -1, v = none;
    if (l >= 0) for (int j = 0; j < a->ncomp[l] && v == none; j++) {
        const uint8_t *u = a->comp[l][j] + 0x4a0;
        switch (ctype(a->comp[l][j])) {
        case 0xcb: case 0xcc: case 0x12d: v = rd32(u + (want_max ? 4 : 0)); break;
        case 0x12f: case 0x133: v = rd32(u + (want_max ? 0x84 : 0x80)); break;
        case 0x130: case 0x131: v = want_max ? 100000 : 0; break;
        }
    }
    return v == none && !want_max ? 0 : v;
}
static double sgn(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }
/* CoolantIsInCannedText / ValidateCoolant @18006e730: W = op +0x330, C = op +0xaea. 1 = changed */
static int is_cool(int v) { int r = v % 1000; return r <= -101 && r >= -120; }
static int in_canned(const int16_t c[20]) { for (int i = 0; i < 20; i++) if (is_cool(c[i])) return 1; return 0; }
static int validate_coolant(const McamFile *T, int16_t *w, int16_t c[20]) {
    int ch = 0;
    if (!pv_cool_frompost(T)) {
        int16_t l[20]; int n = 20; memcpy(l, c, sizeof l);
        if (*w != 8 && !in_canned(c)) { if (*w == 0x10) l[0] = -3101; else if (*w == 0x20) l[0] = -3103; else if (*w == 0x40) l[0] = -3105; ch = 1; }
        *w = 8;
        int any = 0; for (int k = 0; k < 10; k++) any |= pv_cool_enabled(T, k);          /* IsAnyCoolantOptionEnabled @180076110 */
        for (int i = 0; i < n && l[i]; ) {
            int keep = 1;
            if (is_cool(l[i])) {
                int r = -(l[i] % 1000), k = (r - 101) / 2;
                int on = r & 1;                                                             /* -0x75 (-117) and -0x76 (-118) both test CoolantOnCmd(8) */
                if (r == 118) on = 1;
                keep = any && (on ? pv_cool_on_cmd(T, k, NULL, 0) : pv_cool_off_cmd(T, k, NULL, 0));
            }
            if (keep) { i++; continue; }
            memmove(l + i, l + i + 1, (size_t)(n - i - 1) * sizeof *l); n--; ch = 1;
        }
        if (ch) for (int i = 0; i < 20; i++) c[i] = i < n ? l[i] : 0;
        return ch;
    }
    if (*w == 8) for (int i = 0; i < 3 && c[i]; i++) {
        int r = c[i] % 1000;
        if (r == -105) { *w = 0x40; break; }
        if (r == -103) { *w = 0x20; break; }
        if (r == -101) { *w = 0x10; break; }
    }
    int k = *w == 0x10 ? 0 : *w == 0x20 ? 1 : *w == 0x40 ? 2 : -1;
    if (k < 0) *w = 8; else if (!pv_cool_enabled(T, k)) { ch = 1; *w = 8; }
    if (in_canned(c)) {                                                                     /* MapCoolantToCannedText(op text, zeros): the coolant entries go */
        int n = 0; int16_t l[20] = { 0 };
        for (int i = 0; i < 20; i++) if (c[i] && !is_cool(c[i])) l[n++] = c[i];
        memcpy(c, l, sizeof l); ch = 1;
    }
    return ch;
}

static const uint32_t RANGES[][2] = { { 0x378, 8 }, { 0x390, 4 }, { 0x398, 2 }, { 0x5d0, 2 }, { 0xa10, 1 }, { 0xb50, 1 }, { 0xb52, 40 }, { 0xc82, 1 }, { 0xc84, 1 } };
int op_compat_is_multiax(int c) { return op_is_multiax(c); }
/* OMsetOperationToMachine @1803259d0: ValidateCoolant(op +0x330, op +0xaea), then op +0xae8 = the canned texts' sum != 0 */
void op_compat_coolant(const McamFile *T, uint8_t *rec) {
    int16_t w, c[20]; memcpy(&w, rec + 0x398, 2); memcpy(c, rec + 0xb52, 40);
    validate_coolant(T, &w, c);
    int s = 0; for (int i = 0; i < 20; i++) s += c[i];
    memcpy(rec + 0x398, &w, 2); memcpy(rec + 0xb52, c, 40); rec[0xb50] = s != 0;
}
int op_compat_ranges(const uint32_t (**r)[2]) { *r = RANGES; return (int)(sizeof RANGES / sizeof *RANGES); }
void op_compat_free(OpCompat *c) { free(c->cor); c->cor = NULL; }

#define ND(...) do { snprintf(o->nd, sizeof o->nd, __VA_ARGS__); return; } while (0)
void op_compat(const McamFile *F, const McamFile *T, int32_t smg, int32_t tmg, const uint8_t *rec, uint32_t n, OpCompat *o) {
    static Ck K; Ck *k = &K;
    memset(o, 0, sizeof *o); memset(k, 0, sizeof *k);
    if (!rec || n < 0x2938) ND("its operation record is short");
    o->level = o->data = 5; o->cor = malloc(n); o->n = n; memcpy(o->cor, rec, n);
    k->F = F; k->T = T; k->o = o; k->rec = 1; k->op = rec + 0x68; k->oc = (uint16_t)rd16(k->op + 4);
    int metric = mcam_is_metric(F); k->tol = mc_systol_units(metric)->tol;
    char err[200] = "";
    const uint8_t *tm = la_machine_body(F, tmg, err, sizeof err); if (!tm) ND("%s", err);      /* OMgetGrpMachine NULL: ValidateDroppedOps asserts and does nothing */
    const uint8_t *sm = la_machine_body(F, smg, err, sizeof err); if (!sm) ND("%s", err);
    if (smg == tmg) return;                                                                     /* 18006c220: the same TpGroup and machine -> 5 */
    if ((sm[0xf0] != 0) != (tm[0xf0] != 0)) { set(k, 0, 0x4b, NULL); o->level = 0; return; }    /* FromMCExtensions @180075dc0 differs */
    if (tm[0xf0]) ND("the machine is from MC extensions: its checks are NOT DECODED");
    int oc = k->oc; k->ttype = rd32(tm);
    int lathe = op_compat_is_lathe(oc), wire = op_compat_is_wire(oc), router = op_compat_is_router(oc);
    /* CCNCMachine::OpcodeIsValid @18006c990 */
    int bad = 0, code = 2;
    if (op_is_mt_misc(oc)) { bad = 1; code = 0x41; }
    else switch (k->ttype) {
    case 1: case 4: case 6: bad = lathe || wire || router; break;
    case 2: bad = wire || router; break;
    case 3: bad = lathe || wire; break;
    case 5: bad = oc != 0x68 && oc != 0x6c && (lathe || router || op_compat_is_mill(oc)); break;
    default: ND("a machine of type %d: its checks are NOT DECODED", k->ttype);
    }
    if (bad) { set(k, 0, code, NULL); o->level = 0; return; }
    if (k->ttype != 1 && k->ttype != 3) ND("the check of a %s machine (CCNCMachine::Type %d) is NOT PORTED", k->ttype == 2 ? "lathe" : k->ttype == 5 ? "wire" : "special", k->ttype);
    if (lathe || wire) ND("the check of a %s operation is NOT PORTED", lathe ? "lathe" : "wire");
    k->ntac = la_ac_list(F, tm, k->tac, LA_AC_MAX); k->nsac = la_ac_list(F, sm, k->sac, LA_AC_MAX);
    for (int i = 0; i < k->ntac; i++) if (la_ac_mapped(F, &k->tac[i])) ND("a mapped axis combination (CAxisCombination::IsMapped) is NOT DECODED");
    if (!T || !T->ctl_prm.ok) ND("the control definition of the machine group is not in the part");
    if (!T->mach_cool_ok) ND("the coolant definition of the machine group's machine was not read");

    int r = compat_combo(k); if (r > 5) r = 5;                                                  /* (min(5, its level): 18006c220) */
    if (o->nd[0]) return;
    if (k->found) { o->has_combo = 1; o->combo_id = k->found->id; snprintf(o->combo, sizeof o->combo, "%.63s", (const char *)k->found->b); o->stream = la_ac_stream(k->found); }
    const uint8_t *op = k->op; uint8_t *c = o->cor + 0x68;
    /* ToolCompOK @18006e280: op +0x568 = 1 control, 2 wear, 3 reverse wear; the corrected op gets 0 */
    int cp = rd16(op + 0x568);
    if (!op_compat_notool(oc, 1)) {
        const CtrlParams *q = &T->ctl_prm; int e = 0;
        if (cp == 1 && !q->comp_ctrl) e = 0x14;
        if (cp == 2 && !(q->comp_ctrl && q->comp_wear)) e = 0x16;
        if (cp == 3 && !(q->comp_ctrl && q->comp_revwear)) e = 0x17;
        if (e) { set(k, 3, e, NULL); memset(c + 0x568, 0, 2); if (r > 3) r = 3; }
    }
    /* SpindleSpeedOK @18006dc80, the tool spindle of the combination found (data +0x3228; none: AxisCombinationFromID(op +0x11bc, 0)). (Its
       first test: op_is_notool(opcode, 1) AND op_is_lathe_misc_no_tool -> 1: never both for a mill op) */
    int32_t rpm = rd32(op + 0x328); double feed = rdd(op + 0x310);
    long arpm = labs((long)rpm); double rs = sgn(rpm), fpr = rpm && fabs(feed) >= fabs(k->tol) ? fabs(feed) / (double)arpm : 0;
    if (rpm) {
        const LaAc *a = k->found;
        if (!a) { for (int i = 0; i < k->ntac && !a; i++) if (k->tac[i].id == rd32(op + 0x11bc)) a = &k->tac[i]; if (!a && k->ntac) a = &k->tac[0]; }
        long mn = a ? spindle_lim(a, 0) : 0, mx = a ? spindle_lim(a, 1) : 0x7fffffff;
        if (mx == -1) ND("a tool spindle's maximum speed -1 (CComponentGroup::MaxToolSpindleRPM) is NOT DECODED");
        for (int p = 0; p < 2; p++) if (p ? mx < arpm : arpm < mn) {
            long lim = p ? mx : mn; int32_t nr = (int32_t)(lim * (long)rs);
            set(k, 4, p ? 0x19 : 0x18, NULL); if (r > 4) r = 4;
            memcpy(c + 0x328, &nr, 4);
            if (fpr > 0) { double nf = sgn(feed) * fpr * rs * (double)nr; memcpy(c + 0x310, &nf, 8); }
        }
    }
    /* FeedRateOK @180068cd0: OpFeedPerMin(metric) @180077500 = {min, max} at machine body +0x140 / +0x180; the ORIGINAL op's values */
    if (!op_compat_notool(oc, 0) && fabs(feed) >= fabs(k->tol)) {
        const uint8_t *b = tm + (metric ? 0x180 : 0x140);
        for (int p = 0; p < 2; p++) {
            double lim = rdd(b + 8 * p);
            if (p ? !(lim < fabs(feed)) : !(fabs(feed) < lim)) continue;
            set(k, 4, p ? 0x1e : 0x1d, NULL); if (r > 4) r = 4;
            if (feed > 0) { memcpy(c + 0x310, &lim, 8); if (fpr > 0) { int32_t nr = (int32_t)(lim / fpr) * (int32_t)rs; memcpy(c + 0x328, &nr, 4); } }
        }
    }
    /* (ToolChgPosOK @18006e140, LatheMiscOpOK, PinchTurnOpOK, LatheQuickOpOK, LatheCannedCycleOK, LatheThreadCycleOK: lathe ops only) */
    {   /* CoolantOK @180068360 */
        int16_t w = rd16(op + 0x330), can[20]; memcpy(can, op + 0xaea, 40);
        if (validate_coolant(T, &w, can)) {
            memcpy(c + 0x330, &w, 2); memcpy(c + 0xaea, can, 40);
            int sum = 0; for (int i = 0; i < 20; i++) sum += can[i];
            c[0xae8] = sum != 0;
            set(k, 4, 0x2f, NULL); if (r > 4) r = 4;
        }
    }
    /* AxisSubstitutionOk @1800675f0 (a machine that is not from MC extensions) */
    if (op_compat_is_mill(oc) && !op_compat_notool(oc, 0) && rd16(op + 0x95a) == 1) for (int p = 0; p < 2; p++) {
        int at = p ? 0xc1c : 0xc1a; if (!op[at]) continue;
        set(k, 3, p ? 0x48 : 0x42, NULL); if (r > 3) r = 3;
        c[at] = 0; if (!op_is_unrollable(oc)) c[0x9a8] = 0;
    }
    /* (OpWCSOk @18006c8d0: 5 for a non-lathe op on a machine that is not from MC extensions) */
    o->level = r;
}
