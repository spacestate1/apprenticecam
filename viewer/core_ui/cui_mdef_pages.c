/* cui_mdef_pages.c - the values the Machine Component Manager's pages (sheet 1178, formats/machine_def_ui.md 4.1) show, read-only
 * (MDU-6): for each page, what its fill function (the page class's vtable +0x380 "MapToDlg", called from OnInitDialog +0x2f8; the
 * controls bound by DoDataExchange +0x210) puts in each control, from the component's machine_component_type (MdvNode.params =
 * CMachineComponent::Params, object +0x20 = ASSOC 12 ent +0x68; ClassEnt: mdef_a38_params). The per-control decode with its
 * citations (function @ address, mcmachinedef_all.c line) is formats/machine_def_pages.tsv; formats/machine_def_ui.md 4.3 lists
 * what is left out. Offsets below are Params offsets (P = ent - 0x68).
 *
 * Numbers: MCReal edits show make_mcreal_str (ecp_real_str); MCByte / MCShort / MCLong edits the integer. Where a fill writes a
 * corrected value back to the component (1188 OD / thickness, 1220 angles, 1266 length, ...) the page shows the corrected value and
 * the record is not changed here (read-only, MDU-2). Not shown (NOT DECODED or outside the record): see machine_def_ui.md 4.3. */
#include "core_ui.h"
#include "../mdef_view.h"
#include "../mcam_load.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cui_mdef_str.inc"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *S(int id) { for (int i = 0; MD_STR[i].id; i++) if (MD_STR[i].id == id) return MD_STR[i].text; return ""; }
static double D(const unsigned char *p, int o) { double v; memcpy(&v, p + o, 8); return v; }
static int I32(const unsigned char *p, int o) { int32_t v; memcpy(&v, p + o, 4); return v; }
static int I16(const unsigned char *p, int o) { int16_t v; memcpy(&v, p + o, 2); return v; }

/* ---- the plain fields: page, control, kind (r MCReal double, b MCByte, s MCShort, l MCLong / int, c check byte), Params offset */
enum { Z0 = 1, NOEXT = 2, MIN1 = 4, G1 = 8 };   /* 0 when GeoType 0 (1224) / only without Mastercam Extensions (1180) /
                                                   <= 0.001 -> 1.0 (1188) / 0 unless GeoType 1 (1181 981, 1182 480) */
typedef struct { short idd; unsigned short ctl; char k; short p; unsigned char fl; } PV;
static const PV PVS[] = {
    /* 1224 Position Orientation Page: FUN_18015b610 l.268718-268822 - RefPt (object +0xa8), InitPt (+0xd8); GeoType 0 zeroes both */
    { 1224, 940, 'r', 0x88, Z0 }, { 1224, 942, 'r', 0x90, Z0 }, { 1224, 944, 'r', 0x98, Z0 },
    { 1224, 762, 'r', 0xb8, Z0 }, { 1224, 763, 'r', 0xc0, Z0 }, { 1224, 764, 'r', 0xc8, Z0 },
    /* 1277 Stock Position Page (A: CStockPosnOrientPg) */
    { 1277, 940, 'r', 0x88, 0 }, { 1277, 942, 'r', 0x90, 0 }, { 1277, 944, 'r', 0x98, 0 },
    { 1277, 762, 'r', 0xb8, 0 }, { 1277, 763, 'r', 0xc0, 0 }, { 1277, 764, 'r', 0xc8, 0 }, { 1277, 920, 'c', 0x4a0, 0 },
    /* 1273 / 1275 router spindle / piggyback position pages */
    { 1273, 1087, 'r', 0x4a8, 0 }, { 1273, 1088, 'r', 0x4b0, 0 }, { 1273, 1089, 'r', 0x4b8, 0 },
    { 1275, 1087, 'r', 0x4a8, 0 }, { 1275, 1088, 'r', 0x4b0, 0 }, { 1275, 1089, 'r', 0x4b8, 0 },
    /* 1219 Linear axis (CLinearAxisComponent UParams = Params +0x4a0): the physical set (radio 1852 at open), FUN_1800f0e20 l.191897 */
    { 1219, 790, 'r', 0x4b8, 0 }, { 1219, 792, 'r', 0x4c0, 0 }, { 1219, 960, 'r', 0x4c8, 0 }, { 1219, 965, 'r', 0x4d0, 0 },
    { 1219, 795, 'r', 0x4d8, 0 }, { 1219, 969, 'r', 0x4e0, 0 },
    /* 1220 Rotary axis: 950 / 859 travel limits, 483 max angular move, 477 / 485 checks, 1035-1037 position (object +0xc0..) */
    { 1220, 950, 'r', 0x5a8, 0 }, { 1220, 859, 'r', 0x5b0, 0 }, { 1220, 483, 'r', 0x560, 0 }, { 1220, 477, 'c', 0x55c, 0 },
    { 1220, 485, 'c', 0x55d, 0 }, { 1220, 1035, 'r', 0xa0, 0 }, { 1220, 1036, 'r', 0xa8, 0 }, { 1220, 1037, 'r', 0xb0, 0 },
    /* 1225 ATC */
    { 1225, 489, 'r', 0x4a8, 0 }, { 1225, 498, 'r', 0x7a8, 0 }, { 1225, 492, 's', 0x4b0, 0 },
    /* 1226 Tool spindle */
    { 1226, 496, 'l', 0x4a0, 0 }, { 1226, 968, 'l', 0x4a4, 0 }, { 1226, 423, 'r', 0xa0, 0 }, { 1226, 430, 'r', 0xa8, 0 },
    { 1226, 1106, 'r', 0xb0, 0 }, { 1226, 876, 's', 0x4c0, 0 },
    /* 1180 / 2519 Turret (CTurretComponentPg) */
    { 1180, 296, 's', 0x4b0, NOEXT }, { 1180, 1002, 'r', 0x4a8, 0 }, { 1180, 946, 'c', 0x548, NOEXT }, { 1180, 911, 'r', 0x538, NOEXT },
    { 1180, 949, 'c', 0x549, NOEXT }, { 1180, 912, 'r', 0x540, NOEXT }, { 1180, 915, 'r', 0x550, NOEXT }, { 1180, 906, 'r', 0x530, 0 },
    { 1180, 496, 'l', 0x520, 0 }, { 1180, 968, 'l', 0x524, 0 }, { 1180, 423, 'r', 0xa0, 0 }, { 1180, 430, 'r', 0xa8, 0 },
    { 1180, 1106, 'r', 0xb0, 0 },
    { 2519, 906, 'r', 0x530, 0 }, { 2519, 496, 'l', 0x520, 0 }, { 2519, 968, 'l', 0x524, 0 }, { 2519, 423, 'r', 0xa0, 0 },
    { 2519, 430, 'r', 0xa8, 0 }, { 2519, 1106, 'r', 0xb0, 0 }, { 2519, 1002, 'r', 0x4a8, 0 },
    /* 1187 Turret geometry */
    { 1187, 304, 's', 0x4c8, 0 }, { 1187, 1123, 'r', 0x4c0, 0 }, { 1187, 218, 'r', 0x4b8, 0 },
    /* 1181 Chuck */
    { 1181, 496, 'l', 0x4a0, 0 }, { 1181, 968, 'l', 0x4a4, 0 }, { 1181, 981, 'c', 0x4e0, G1 }, { 1181, 813, 'r', 0x4b0, 0 },
    { 1181, 982, 'c', 0x4e1, 0 }, { 1181, 815, 'r', 0x4f0, 0 }, { 1181, 814, 'r', 0x4e8, 0 },
    /* 1188 Chuck geometry */
    { 1188, 257, 'r', 0x4b8, MIN1 }, { 1188, 256, 'r', 0x4c0, 0 }, { 1188, 255, 'r', 0x4c8, MIN1 }, { 1188, 260, 'r', 0x4d0, 0 },
    { 1188, 254, 'r', 0x4d8, 0 },
    /* 1182 Tailstock */
    { 1182, 480, 'c', 0x4c0, G1 }, { 1182, 950, 'r', 0x4a0, 0 }, { 1182, 859, 'r', 0x4a8, 0 }, { 1182, 335, 'r', 0x4b0, 0 },
    { 1182, 458, 'r', 0x4b8, 0 }, { 1182, 1035, 'r', 0xa0, 0 }, { 1182, 1036, 'r', 0xa8, 0 }, { 1182, 1037, 'r', 0xb0, 0 },
    /* 1189 Tailstock geometry */
    { 1189, 272, 'r', 0x4e0, 0 }, { 1189, 271, 'r', 0x4d8, 0 }, { 1189, 268, 'r', 0x4f0, 0 }, { 1189, 269, 'r', 0x4f8, 0 },
    { 1189, 270, 'r', 0x4e8, 0 }, { 1189, 274, 'r', 0x4c8, 0 }, { 1189, 276, 'r', 0x4d0, 0 },
    /* 1197 Lathe center geometry */
    { 1197, 273, 'r', 0x4a8, 0 }, { 1197, 279, 'r', 0x4b0, 0 }, { 1197, 277, 'r', 0x4b8, 0 }, { 1197, 1106, 'r', 0x4a0, 0 },
    /* 1198 Steady rest */
    { 1198, 1035, 'r', 0xa0, 0 }, { 1198, 1036, 'r', 0xa8, 0 }, { 1198, 1037, 'r', 0xb0, 0 },
    /* 1199 Chuck jaws geometry */
    { 1199, 1114, 'r', 0x538, 0 }, { 1199, 1115, 'r', 0x548, 0 }, { 1199, 1118, 'r', 0x560, 0 }, { 1199, 1116, 'r', 0x540, 0 },
    { 1199, 1117, 'r', 0x550, 0 }, { 1199, 1119, 'r', 0x518, 0 }, { 1199, 25511, 'r', 0x520, 0 }, { 1199, 1122, 'c', 0x533, 0 },
    /* 1232 Router spindle / 1248 piggyback (CMultiHead*: MinRPM / MaxRPM UParams +0 / +4), work offset */
    { 1232, 496, 'l', 0x4a0, 0 }, { 1232, 968, 'l', 0x4a4, 0 }, { 1232, 1090, 'l', 0x4c4, 0 },
    { 1248, 496, 'l', 0x4a0, 0 }, { 1248, 968, 'l', 0x4a4, 0 }, { 1248, 1090, 'l', 0x4c0, 0 },
    /* 1253 Upper wire guide */
    { 1253, 755, 'r', 0x4a0, 0 }, { 1253, 756, 'c', 0x4a8, 0 },
    /* 1268 Gang tool (906 slant angle stored in degrees) */
    { 1268, 496, 'l', 0x4a0, 0 }, { 1268, 968, 'l', 0x4a4, 0 }, { 1268, 906, 'r', 0x4a8, 0 }, { 1268, 876, 's', 0x4b0, 0 },
    /* 1269 Tool geometry: holder colour */
    { 1269, 241, 'b', 0x558, 0 },
    /* geometry pages by GeoType: 1184 Block, 1185 Extrude */
    { 1184, 190, 'r', 0x250, 0 }, { 1184, 218, 'r', 0x258, 0 }, { 1184, 242, 'r', 0x260, 0 }, { 1184, 762, 'r', 0x268, 0 },
    { 1184, 763, 'r', 0x270, 0 }, { 1184, 764, 'r', 0x278, 0 }, { 1185, 136, 'r', 0x270, 0 },
    { 1266, 762, 'r', 0x278, 0 }, { 1266, 763, 'r', 0x280, 0 }, { 1266, 764, 'r', 0x288, 0 },
    { 0, 0, 0, 0, 0 } };

/* the pages with the shared geometry controls (FUN_180083250 l.100549 / the No Geometry page): 137 GeoType, 843 ChordTol (Params
   +0x178), 239 Color (+0x80, MCByte) */
static int geo_base(int idd) {
    static const short G[] = { 1260, 1187, 1188, 1189, 1197, 1199, 1233, 1249, 1229, 1230, 1269, 0 };
    for (int i = 0; G[i]; i++) if (G[i] == idd) return 1;
    return 0;
}
/* the class's geo-type list (InitGeoTypes; item data = type): -1 = NOT DECODED (CLatheCenterComponent l.131521 depends on
   sld_solids_ok) */
static int geo_list(int type, int *t) {
    static const int BASE[] = { 0, 1, 2, 7, 3, 4, 5, 6, -9 }, NO1[] = { 0, 2, 7, 3, 4, 5, 6, -9 }, FIX[] = { 2, 7, 3, 4, 5, 6, -9 },
                     STK[] = { 0, 2, 3, 4, 5, 6, -9 }, ONE[] = { 1, -9 }, MT[] = { 0, 2, 7, 5, -9 };
    const int *l;
    switch (type) {
    case 106: case 303: l = BASE; break;                  /* CChuckComponent / CTurretComponent: CMachineComponent's l.108950 */
    case 1: l = STK; break;                               /* CStockComponent l.150576 */
    case 107: case 401: case 201: l = ONE; break;         /* CChuckJaws l.116706 / CTailstock l.153300 / CTool l.157677 */
    case 307: l = MT; break;                              /* MTTurretComponent l.324520 */
    case 402: return -1;                                  /* CLatheCenterComponent l.131521: NOT DECODED here */
    case 103: l = FIX; break;                             /* CFixtureComponent l.121852 (factory type 103, cui_mdef.c CT) */
    default: l = NO1; break;                              /* every other class's own list (the axes, ATC, spindles, ...: 4.3) */
    }
    int n = 0; while (l[n] != -9) { t[n] = l[n]; n++; }
    return n;
}
static const char *geo_text(int g) {
    static const int T[8] = { 1865, 1866, 1867, 1868, 1869, 1870, 1871, 1859 };
    return g >= 0 && g < 8 ? S(T[g]) : "";
}

static const MdvNode *node(void) { const MdvNode *n = md_cur_node(); return n && n->params ? n : 0; }
static int type_of(const MdvNode *n) { return n->kind == MDV_BASE ? 3 : n->type; }

/* CMachineComponent::DefinedInMachinePosition @180088dd0 l.105554, after 1224's GeoType-0 reset (InitPt = RefPt = 0, InitXform =
   mcViews[1] = Top, the identity) */
static int defined_in_position(const MdvNode *n) {
    if (n->geo_type == 0) return 1;
    const unsigned char *p = n->params; double t = fabs(mc_systol.tol);
    for (int k = 0; k < 3; k++) if (fabs(D(p, 0x88 + 8 * k) - D(p, 0xb8 + 8 * k)) > t) return 0;
    return fabs(D(p, 0xd0) - 1) < t && fabs(D(p, 0xf0) - 1) < t && fabs(D(p, 0x110) - 1) < t;
}
/* CLinearAxisComponent::ProgrammedDirEqualsPhysicalDir @1800a8b60 l.134047: Common(1) (Params +0x530) against Common(0) (+0x4a0) */
static int programmed_eq_physical(const unsigned char *p) {
    const int a = 0x4a0, b = 0x530; double t = fabs(mc_systol.tol);
    if (I32(p, a) != I32(p, b) || I32(p, a + 8) != I32(p, b + 8) || p[a + 4] != p[b + 4]) return 0;
    static const int DO[] = { 0x10, 0x18, 0x30, 0x38, 0x40, 0x48 };
    for (int i = 0; i < 6; i++) if (fabs(D(p, a + DO[i]) - D(p, b + DO[i])) > t) return 0;
    return 1;
}
/* 1219 / 1220 machine-axis combo 955: item data per item (FUN_1800f10b0 l.192054; 1220 FUN_18015f900) */
static int axis_items(int idd, int mtype, int *data, const char **txt) {
    if (idd == 1219) {
        static const int D5[] = { 1, 2, 3, 13, 14, -1 }, S5[] = { 1790, 1791, 1792, 1793, 1794, 1799 }, DN[] = { 1, 2, 3, -1 },
                         SN[] = { 1790, 1791, 1792, 1799 };
        int five = mtype == 5 || mtype == 0, n = five ? 6 : 4;
        for (int i = 0; i < n; i++) { data[i] = five ? D5[i] : DN[i]; txt[i] = S(five ? S5[i] : SN[i]); }
        return n;
    }
    static const int DR[] = { 4, 5, 6, -1 }, SR[] = { 1796, 1797, 1798, 1799 };
    for (int i = 0; i < 4; i++) { data[i] = DR[i]; txt[i] = S(SR[i]); }
    return 4;
}
static int axis_sel(int idd, const MdefView *v, const unsigned char *p) {   /* the index whose data == MachineAxis, else 0 */
    int d[8]; const char *t[8]; int n = axis_items(idd, v->machine_type, d, t), ma = I32(p, idd == 1219 ? 0x638 : 0x518);
    for (int i = 0; i < n; i++) if (d[i] == ma) return i;
    return 0;
}
static int label_sel(const unsigned char *p, int off, const int *ids, int n) {   /* DDX_CBString: the item equal to the label */
    char l[0x3d]; memcpy(l, p + off, 0x3c); l[0x3c] = 0;
    for (int i = 0; i < n; i++) if (!strcmp(S(ids[i]), l)) return i;
    return -1;
}
static int clampd(double *v, double lo, double hi) { if (*v < lo) *v = lo; if (*v > hi) *v = hi; return 0; }

/* ---- mdef-ui4: the fields read from other records / components / the part (machine_def_ui.md 4.3, 6.3) */
static const char *CS(int id) { for (int i = 0; MD_CSTR[i].id; i++) if (MD_CSTR[i].id == id) return MD_CSTR[i].text; return ""; }
static int nidx(const MdefView *v, const MdvNode *n) { return (int)(n - v->node); }
/* get_assoc_ent_ent_idn(sub, idn): the record, NULL when idn is 0, it is missing or shorter than MINLEN */
static const unsigned char *rec_find(const MdefView *v, int sub, int idn, unsigned minlen) {
    if (!idn) return NULL;
    for (int i = 0; i < v->nrec; i++) if (v->rec[i].sub == sub && v->rec[i].idn == idn) return v->rec[i].len >= minlen ? v->rec[i].ent : NULL;
    return NULL;
}
static void rec_name(char *o, size_t n, const unsigned char *e, int max) {   /* a NUL-terminated name at ent +0x68 */
    int k = 0; while (k < max && e[0x68 + k]) k++;
    snprintf(o, n, "%.*s", k, (const char *)e + 0x68);
}
/* CMachineComponent::FindParentComponentByType: up the parent chain (IMdComponent vtable +0x40) to the first component of TYPE;
   -1 none. The machine base / the groups end the walk */
static int parent_of_type(const MdefView *v, int i, int type) {
    for (int j = v->node[i].parent; j > 0 && j < v->nnode && v->node[j].kind == MDV_COMP; j = v->node[j].parent)
        if (v->node[j].type == type) return j;
    return -1;
}
/* the type-400 ATCs in CMachineComponent::FindComponentsByType's order from the machine base (= the node order) */
static int atc_list(const MdefView *v, int *out, int max) {
    int c = 0; for (int i = 0; i < v->nnode; i++) if (v->node[i].kind == MDV_COMP && v->node[i].type == 400 && v->node[i].params && c < max) out[c++] = i;
    return c;
}
/* CToolSpindleComponent::ATC(true) (1226 / 2378 combo 879, l.282990.. FUN_1801714c0): the ATC whose MdComponentId (Params +0x218,
   16 bytes: CMachineComponent::FindComponentByID / UidEquals) equals the spindle's (UParams +8 = Params +0x4a8, the id at object
   +0xc78), else the first ATC (SetATC: the record is not changed here, MDU-2); -1 = no ATC on the machine */
static int spindle_atc(const MdefView *v, int sp) {
    int a[64], n = atc_list(v, a, 64); if (!n) return -1;
    const unsigned char *p = v->node[sp].params;
    if (p) for (int i = 0; i < n; i++) if (!memcmp(v->node[a[i]].params + 0x218, p + 0x4a8, 16)) return a[i];
    return a[0];
}

/* ---- the axis pickers (CAxisPickerCtrl, vtable 0x1801f4078: ctor FUN_180020e10 l.23922, DrawItem FUN_1800216f0): six slots */
static const int AX_CODE[6] = { 2, 3, 7, 8, 9, 1 }, AX_STR[6] = { 1967, 1969, 1966, 1968, 1970, 1965 };
static const int AX_DX[6] = { 4, -7, -14, -14, -6, 4 }, AX_DY[6] = { -10, -16, -10, -2, 4, -2 };
void md_axis_slot(int k, int *code, double *angle, int *dx, int *dy, const char **caption) {
    static const double A[6] = { M_PI / 6, M_PI / 2, 5 * M_PI / 6, 7 * M_PI / 6, 3 * M_PI / 2, -M_PI / 6 };
    if (k < 0 || k > 5) k = 0;
    *code = AX_CODE[k]; *angle = A[k]; *dx = AX_DX[k]; *dy = AX_DY[k]; *caption = S(AX_STR[k]);
}
static int vtl_remap(const MdefView *v, int c) {           /* FUN_1800f0b40 (1219) / FUN_18015f900 l.271163 (1220) */
    if (!v->vtl) return c;
    switch (c) { case 1: return 3; case 3: return 2; case 7: return 9; case 8: return 7; case 9: return 8; default: return 1; }
}
static int slot_of(int code) { for (int k = 0; k < 6; k++) if (AX_CODE[k] == code) return k; return -1; }
/* the value (code) and the shown slots (bit k = slot k, the picker's +0xf34.. flags) after the page's first paint */
int md_page_axis(unsigned ctl, int *code, int *shown) {
    const MdvNode *n = node(); if (!n) return 0;
    const unsigned char *p = n->params; const MdefView *v = md_cur_view(); int idd = md_props_page();
    *shown = 0x3f;
    if (idd == 1219 && ctl == 450) { *code = vtl_remap(v, I32(p, 0x4a0)); return 1; }
    if (idd == 1220 && (ctl == 336 || ctl == 340)) {
        int rot = vtl_remap(v, I32(p, 0x51c)), z = vtl_remap(v, I32(p, 0x520));
        if (ctl == 336) { *code = rot; return 1; }
        /* FUN_180160d10 (OnDrawItem FUN_1801608e0 after picker 336 is drawn): the zero-degree picker leaves out the rotation's axis */
        if (rot == 1 || rot == 7) { if (z == 1 || z == 7) z = 2; *shown &= ~((1 << 5) | (1 << 2)); }
        else if (rot == 2 || rot == 8) { if (z == 2 || z == 8) z = 1; *shown &= ~((1 << 3) | (1 << 0)); }
        else if (rot == 3 || rot == 9) { if (z == 3 || z == 9) z = 1; *shown &= ~((1 << 4) | (1 << 1)); }
        *code = z; return 1;
    }
    if ((idd == 1180 || idd == 2519) && (ctl == 336 || ctl == 338)) {
        int rot = I32(p, 0x4a0), ita = I32(p, 0x4a4);  /* CTurretComponent::RotaryAxis / IndexedToolAxis (UParams +0 / +4) */
        if (ctl == 336) { *code = rot; return 1; }
        /* FUN_1801732c0 (MapToDlg): IndexedToolAxis normalised, then the code by VTL */
        int r28 = rot == 2 || rot == 8, c;
        if (r28) { if (ita != 1 && ita != 7) ita = 7; } else if (ita != 2 && ita != 8) ita = 8;
        if (v->vtl) c = !r28 ? (ita == 2 ? 1 : 7) : (ita == 1 ? 3 : 9);
        else c = !r28 ? (ita == 2 ? 2 : 8) : (ita == 1 ? 1 : 7);
        /* FUN_180174030 (OnDrawItem FUN_180173bc0 after picker 336): two slots left, the code forced into them */
        if (!v->vtl && !r28) { *shown = (1 << 0) | (1 << 3); if (c != 2 && c != 8) c = 8; }
        else if (v->vtl && (rot == 1 || rot == 7)) { *shown = (1 << 1) | (1 << 4); if (c != 3 && c != 9) c = 3; }
        else { *shown = (1 << 2) | (1 << 5); if (c != 1 && c != 7) c = 7; }
        *code = c; return 1;
    }
    return 0;
}

/* ---- the aggregate page 1228 (CAggregateCompPg): the A16 aggregate record by UParams +0 (Params +0x4a0) */
static const unsigned char *agg_rec(const MdefView *v, const unsigned char *p) { return rec_find(v, 16, I32(p, 0x4a0), 0x190); }
static int agg_map(int b) {                                  /* FUN_18000efe0 (flag 1): the combo byte -> string 0x22ce + k */
    static const int M[10] = { 0, 1, 2, 4, 5, 6, 7, 8, 9, 3 };
    return b >= 0 && b < 10 ? M[b] : b;
}
/* the tree 192 (FUN_18000f430 l.10723 root, FUN_18000f5c0 stations, the tools under them): label and depth per item; the
   mill tool label is tl_make_description (upper-cased: cui_tm_describe); a lathe tool's (ltl_make_description) is NOT DECODED:
   left out. With no A16 Mastercam creates one (read-only here: the tree stays empty) */
static int tool_desc(const MdefView *v, int idn, char *o, size_t n, int upper) {
    const unsigned char *e = rec_find(v, 3, idn, 0x68 + 0xce);
    if (!e) return 0;
    Tool t; memset(&t, 0, sizeof t); const unsigned char *b = e + 0x68;
    t.num = I32(b, 0); t.type = I16(b, 4); t.dia = D(b, 8); t.pitch = D(b, 0x18);   /* TL_ID: mcam_load.c, the op_tool_info layout */
    int k = 0; while (k < 0x77 && b[0x56 + k]) k++;
    snprintf(t.name, sizeof t.name, "%.*s", k, (const char *)b + 0x56);
    cui_tm_describe(&t, o, n, upper);
    return 1;
}
int md_page_tree(unsigned ctl, char (*label)[160], int *depth, int max) {
    const MdvNode *n = node(); if (!n || md_props_page() != 1228 || ctl != 192) return 0;
    const MdefView *v = md_cur_view(); const unsigned char *a = agg_rec(v, n->params); if (!a) return 0;
    int c = 0; char nm[0x80];
    rec_name(nm, sizeof nm, a, 0x78);
    if (c < max) { snprintf(label[c], 160, "%3d - %s - %s - %s", I32(a, 0x188), CS(a[0xe3] == 0 ? 5463 : 5462), CS(0x22ce + agg_map(a[0xe1])), nm); depth[c] = 0; }
    c++;
    int guard = 0;
    for (const unsigned char *s = rec_find(v, 17, I32(a, 0x168), 0x150); s && guard < 256; s = rec_find(v, 17, I32(s, 0x130), 0x150), guard++) {
        rec_name(nm, sizeof nm, s, 0x78);
        if (c < max) { snprintf(label[c], 160, "%5.2f / %5.2f - %s", D(s, 0x140), D(s, 0x148), nm); depth[c] = 1; }
        c++;
        char td[160];
        if (tool_desc(v, I32(s, 0x138), td, sizeof td, 1)) { if (c < max) { snprintf(label[c], 160, "%s", td); depth[c] = 2; } c++; }
    }
    return c < max ? c : max;
}

/* the Tool Comp Page 1267 (CToolComponentPg, MapToDlg l.280335): the tool entity by UParams +0 (Params +0x4a0); its ATC / turret /
   gang tool by the parent walk (CToolComponent::ATC / Turret(0) / GangTool(0)) */
typedef struct { int sp, atc, tur, gang; const unsigned char *mill, *lathe; } ToolCtx;
static ToolCtx tool_ctx(const MdefView *v, const MdvNode *n) {
    ToolCtx t; int i = nidx(v, n);
    t.sp = parent_of_type(v, i, 301);                        /* CToolComponent::Spindle: the CToolSpindleComponent parent (0x12d) */
    t.atc = t.sp >= 0 ? spindle_atc(v, t.sp) : -1;           /* ATC = Spindle()->ATC(true) */
    t.tur = parent_of_type(v, i, 303); if (t.tur < 0) t.tur = parent_of_type(v, i, 307);   /* vtable +0x150: 0x12f, else 0x133 */
    t.gang = parent_of_type(v, i, 306);                      /* vtable +0x158: 0x132 */
    int idn = I32(n->params, 0x4a0);
    t.mill = rec_find(v, 3, idn, 0x68 + 0xce); t.lathe = t.mill ? NULL : rec_find(v, 8, idn, 0x68);
    return t;
}
static int md_tool_value(const MdefView *v, const MdvNode *n, unsigned ctl, char *text, int tn) {
    ToolCtx t = tool_ctx(v, n); const unsigned char *p = n->params; char nm[0x80];
    switch (ctl) {
    case 119: snprintf(text, (size_t)tn, "%s", v->tool_lib[mcam_is_metric(&F) ? 1 : 0]); return MDPV_TEXT;   /* ToolLibFile(IsMetric) */
    case 861:
        if (t.mill) { tool_desc(v, I32(p, 0x4a0), text, (size_t)tn, 1); return MDPV_TEXT; }
        if (t.lathe) return MDPV_TEXT;                       /* ltl_make_description: NOT DECODED, left empty */
        snprintf(text, (size_t)tn, "%s", S(1836)); return MDPV_TEXT;
    case 867: snprintf(text, (size_t)tn, "%s", S(t.mill ? (v->machine_type == 2 ? 1838 : 1837) : t.lathe ? 1839 : 1836)); return MDPV_TEXT;
    case 886: if (t.atc < 0) { snprintf(text, (size_t)tn, "%s", S(1936)); return MDPV_TEXT; }
        snprintf(nm, sizeof nm, "%s", v->node[t.atc].name); snprintf(text, (size_t)tn, "(%s)", nm); return MDPV_TEXT;
    case 890: if (t.tur < 0) { snprintf(text, (size_t)tn, "%s", S(1937)); return MDPV_TEXT; }
        snprintf(text, (size_t)tn, "(%s)", v->node[t.tur].name); return MDPV_TEXT;
    case 896: if (t.gang < 0) { snprintf(text, (size_t)tn, "%s", S(1938)); return MDPV_TEXT; }
        snprintf(text, (size_t)tn, "(%s)", v->node[t.gang].name); return MDPV_TEXT;
    case 881: {                                              /* ATCPocket(1) @1800bf0e0: 0 without a spindle / ATC; out of range:
                                                                SetATCPocket(0) (FindOpenPocket) NOT DECODED, left empty */
        int k = I16(p, 0x508);
        if (t.sp < 0 || t.atc < 0) k = 0;
        else if (k <= 0 || k > I16(v->node[t.atc].params, 0x4b0)) return MDPV_NONE;
        snprintf(text, (size_t)tn, "%d", k); return MDPV_TEXT; }
    case 876: {                                              /* TurretFaceNumber @1800c83b0: 1 without a turret; 0 -> FindOpenFace ND */
        int k = t.tur < 0 ? 1 : I16(p, 0x50a);
        if (k == 0) return MDPV_NONE;
        snprintf(text, (size_t)tn, "%d", k); return MDPV_TEXT; }
    case 883: {                                              /* GangToolPos @1800c1c80: 1 without a gang; 0 -> FindOpenPosition ND */
        int k = t.gang < 0 ? 1 : I16(p, 0x50c);
        if (k == 0) return MDPV_NONE;
        snprintf(text, (size_t)tn, "%d", k); return MDPV_TEXT; }
    }
    return MDPV_NONE;
}

/* the view names: 1224 134 CMachineComponent::SetViewStr @18008fc00 (InitXform, Params +0xd0; GeoType 0: Top, the 1224 reset);
   1226 / 2379 924 CToolSpindleComponent::SetToolOrientViewStr @1800ca560 (ToolXformID Params +0x510 short: GetPlanePtrByID when
   not 0, else SearchPlanePtr(ToolXform Params +0x4c8)). The name when a plane is found, else "" (the page's ctor) */
static int view_name(unsigned idd, const MdvNode *n, char *text, int tn) {
    const unsigned char *p = n->params; double m[9]; int id;
    if (idd == 1224) {
        if (n->geo_type == 0) { static const double I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; memcpy(m, I, sizeof m); }
        else for (int k = 0; k < 9; k++) m[k] = D(p, 0xd0 + 8 * k);
        id = plane_search_matrix(m);
    } else {
        int x = I16(p, 0x510);
        if (x) id = plane_exists(x) ? x : 0;
        else { for (int k = 0; k < 9; k++) m[k] = D(p, 0x4c8 + 8 * k); id = plane_search_matrix(m); }
    }
    if (id) snprintf(text, (size_t)tn, "%s", plane_name(id));
    return MDPV_TEXT;
}

int md_page_items(unsigned ctl, const char **items, int max) {
    const MdvNode *n = node(); if (!n) return 0;
    int idd = md_props_page(), c = 0;
    const MdefView *v = md_cur_view();
#define ADD(s) do { if (c < max) items[c] = (s); c++; } while (0)
    if (ctl == 137 && geo_base(idd)) { int t[16]; int k = geo_list(type_of(n), t); for (int i = 0; i < k; i++) ADD(geo_text(t[i])); return c; }
    if ((idd == 1219 || idd == 1220) && ctl == 955) { int d[8]; const char *t[8]; int k = axis_items(idd, v->machine_type, d, t); for (int i = 0; i < k; i++) ADD(t[i]); return c; }
    if (idd == 1219 && (ctl == 538 || ctl == 541)) { for (int i = 1790; i <= 1795; i++) ADD(S(i)); return c; }
    if (idd == 1220 && (ctl == 538 || ctl == 541)) { for (int i = 1796; i <= 1798; i++) ADD(S(i)); return c; }
    if (idd == 1225 && ctl == 486) { for (int i = 2108; i <= 2111; i++) ADD(S(i)); return c; }
    if (idd == 1188 && ctl == 258) { for (int i = 1802; i <= 1806; i++) ADD(S(i)); return c; }
    if ((idd == 1226 || idd == 2378) && ctl == 879) { int a[64], k = atc_list(v, a, 64); for (int i = 0; i < k; i++) ADD(v->node[a[i]].name); return c; }
    if (idd == 1228 && ctl == 162) { static const int A[9] = { 8910, 8911, 8912, 8914, 994, 8916, 8917, 8918, 8919 }; for (int i = 0; i < 9; i++) ADD(CS(A[i])); return c; }
    if ((idd == 1232 || idd == 1248) && ctl == 1083) { static const int V6[] = { 1826, 1828, 1830, 1831, 1827, 1829 }; for (int i = 0; i < 6; i++) ADD(S(V6[i])); return c; }
#undef ADD
    return 0;
}

int md_page_value(unsigned ctl, char *text, int tn, int *state) {
    const MdvNode *n = node(); text[0] = 0; *state = 0;
    if (!n) return MDPV_NONE;
    const unsigned char *p = n->params; const MdefView *v = md_cur_view();
    int idd = md_props_page();
    for (const PV *e = PVS; e->idd; e++) {
        if (e->idd != idd || e->ctl != ctl) continue;
        if ((e->fl & NOEXT) && v->from_extensions) return MDPV_NONE;   /* not bound with Mastercam Extensions (1180) */
        switch (e->k) {
        case 'r': {
            double d = (e->fl & Z0) && n->geo_type == 0 ? 0 : D(p, e->p);
            if ((e->fl & MIN1) && d <= 0.001) d = 1.0;
            ecp_real_str(text, (size_t)tn, d); return MDPV_TEXT; }
        case 'b': snprintf(text, (size_t)tn, "%d", p[e->p]); return MDPV_TEXT;
        case 's': snprintf(text, (size_t)tn, "%d", I16(p, e->p)); return MDPV_TEXT;
        case 'l': snprintf(text, (size_t)tn, "%d", I32(p, e->p)); return MDPV_TEXT;
        case 'c': *state = (e->fl & G1) && n->geo_type != 1 ? 0 : p[e->p] != 0; return MDPV_CHECK;
        }
    }
    /* the shared geometry controls */
    if (geo_base(idd)) {
        if (ctl == 843) { ecp_real_str(text, (size_t)tn, D(p, 0x178)); return MDPV_TEXT; }
        if (ctl == 239) { snprintf(text, (size_t)tn, "%d", p[0x80]); return MDPV_TEXT; }
        if (ctl == 137) {                                 /* the item whose data == GeoType; none: no selection */
            int t[16], k = geo_list(type_of(n), t); *state = -1;
            for (int i = 0; i < k; i++) if (t[i] == n->geo_type) *state = i;
            return k < 0 ? MDPV_NONE : MDPV_COMBO;
        }
    }
    switch (idd) {
    case 1224:
        if (ctl == 829) { *state = defined_in_position(n); return MDPV_CHECK; }
        if (ctl == 346) { *state = 0; return MDPV_CHECK; }   /* DAT_1803683b5: .bss, 0 until a page's OK stores it */
        if (ctl == 134) return view_name(1224, n, text, tn);
        break;
    case 1219: {
        int sel = axis_sel(1219, v, p), d[8]; const char *t[8]; axis_items(1219, v->machine_type, d, t); int data = d[sel];
        static const int XYZ[] = { 1790, 1791, 1792, 1793, 1794, 1795 };
        if (ctl == 955) { *state = sel; return MDPV_COMBO; }
        if (ctl == 538) { *state = label_sel(p, 0x5c0, XYZ, 6); return MDPV_COMBO; }
        if (ctl == 541) { *state = label_sel(p, 0x5fc, XYZ, 6); return MDPV_COMBO; }
        if (ctl == 453) { *state = v->machine_type == 2 && data != -1 && data != 3 && p[0x63c]; return MDPV_CHECK; }   /* FUN_1800f1460 */
        if (ctl == 455) { *state = data == -1 && !p[0x650]; return MDPV_CHECK; }
        if (ctl == 1850) { *state = programmed_eq_physical(p); return MDPV_CHECK; }
        if (ctl == 1852) { *state = 1; return MDPV_CHECK; }   /* the physical set at open (ctor l.191491) */
        if (ctl == 1854) { *state = 0; return MDPV_CHECK; }
        if (ctl == 1863) { snprintf(text, (size_t)tn, "%s", S(2372)); return MDPV_TEXT; }
        if (ctl == 335 || ctl == 458) {                   /* MaxFeedrate (UParams +0x1a0 / +0x1a8), or the machine's when UseMaxLinearFeedrate */
            int k = ctl == 458; double d = v->use_max_lin_feed ? v->max_lin_feed[k] : D(p, 0x640 + 8 * k);
            ecp_real_str(text, (size_t)tn, d); return MDPV_TEXT;
        }
        break;
    }
    case 1220: {
        static const int ABC[] = { 1796, 1797, 1798 };
        int sel = axis_sel(1220, v, p), d[8]; const char *t[8]; axis_items(1220, v->machine_type, d, t);
        double mn = D(p, 0x5a8), mx = D(p, 0x5b0);
        if (ctl == 955) { *state = sel; return MDPV_COMBO; }
        if (ctl == 538) { *state = label_sel(p, 0x4a0, ABC, 3); return MDPV_COMBO; }
        if (ctl == 541) { *state = label_sel(p, 0x4dc, ABC, 3); return MDPV_COMBO; }
        if (ctl == 455) { *state = d[sel] == -1 && !p[0x5c8]; return MDPV_CHECK; }
        if (ctl == 527 || ctl == 529) { *state = (p[0x524] != 0) == (ctl == 529); return MDPV_CHECK; }
        if (ctl == 459 || ctl == 464) { *state = (p[0x548] == 0) == (ctl == 464); return MDPV_CHECK; }   /* page = (IndexingAxis == 0) */
        if (ctl == 472 || ctl == 476 || ctl == 479) {
            int o = I32(p, 0x558), k = o == 0 ? 0 : o == 1 ? 1 : 2; *state = k == (ctl == 472 ? 0 : ctl == 476 ? 1 : 2); return MDPV_CHECK; }
        if (ctl == 902) { double a = D(p, 0x5b8); clampd(&a, mn, mx); ecp_real_str(text, (size_t)tn, a); return MDPV_TEXT; }   /* InitAngle clamped */
        if (ctl == 959) { double a = D(p, 0x538); if (a < mn) a = mn; ecp_real_str(text, (size_t)tn, a); return MDPV_TEXT; }
        if (ctl == 964) { double a = D(p, 0x540); if (a > mx) a = mx; ecp_real_str(text, (size_t)tn, a); return MDPV_TEXT; }
        if (ctl == 468) {                                 /* IndexAngle: 0 unless indexing / |v| < tol; snapped to 360 / int(360 / v) */
            double a = D(p, 0x550), t0 = fabs(mc_systol.tol);
            if (!p[0x548] || fabs(a) < t0) a = 0;
            else if (fmod(360.0, a) >= t0) a = 360.0 / (int)(360.0 / a);
            ecp_real_str(text, (size_t)tn, a); return MDPV_TEXT;
        }
        break;
    }
    case 1226: case 2378: case 2379: case 1231:
        if (ctl == 924) return idd == 1231 ? MDPV_TEXT : view_name(1226, n, text, tn);   /* 1231: the tool's plane - NOT DECODED, left empty */
        if (ctl == 879 && idd != 2379) {                  /* the index of ATC(true) in the list; -1 (the ctor's) with no ATC */
            int a[64], k = atc_list(v, a, 64), at = spindle_atc(v, nidx(v, n)); *state = -1;
            for (int i = 0; i < k; i++) if (a[i] == at) *state = i;
            return MDPV_COMBO;
        }
        break;
    case 1228: {                                          /* CAggregateCompPg: the A16 record; the station fields wait for a selection */
        const unsigned char *a = agg_rec(v, p); if (!a) break;
        if (ctl == 162) { *state = a[0xe1]; return MDPV_COMBO; }
        if (ctl == 206) { snprintf(text, (size_t)tn, "%d", I32(a, 0x188)); return MDPV_TEXT; }
        if (ctl == 160 || ctl == 285) { *state = (a[0xe3] != 0) == (ctl == 285); return MDPV_CHECK; }
        if (ctl == 209 || ctl == 210 || ctl == 211) { *state = I32(a, 0x18c) == (int)(ctl - 209); return MDPV_CHECK; }
        break;
    }
    case 1272: case 1271: {                               /* anchors: FUN_18000f9b0 l.10925 (A16 +0xe8..) / FUN_1800de4c0 l.179322 (A17 +0xf0..) */
        static const unsigned C72[3] = { 201, 203, 205 }, C71[3] = { 25154, 25155, 25156 };
        const unsigned char *a = rec_find(v, 16, I32(p, 0x4a0), 0x190), *e = a;
        if (idd == 1271) e = a ? rec_find(v, 17, I32(a, 0x168), 0x150) : NULL;
        if (!e) break;                                    /* not set: the MCReal's default, NOT DECODED */
        for (int k = 0; k < 3; k++) if (ctl == (idd == 1272 ? C72[k] : C71[k])) { ecp_real_str(text, (size_t)tn, D(e, (idd == 1272 ? 0xe8 : 0xf0) + 8 * k)); return MDPV_TEXT; }
        break;
    }
    case 1267: return md_tool_value(v, n, ctl, text, tn);
    case 1225:
        if (ctl == 486) { int m = I32(p, 0x4a0); *state = m >= 1 && m <= 3 ? m : 0; return MDPV_COMBO; }   /* CATCComponent::IndexMethod */
        break;
    case 1180: case 2519:
        if (ctl == 306 || ctl == 307 || ctl == 309) { int m = I32(p, 0x4b4), k = m == 2 ? 1 : m == 3 ? 2 : 0; *state = k == (ctl == 306 ? 0 : ctl == 307 ? 1 : 2); return MDPV_CHECK; }
        break;
    case 1188:
        if (ctl == 258) { int j = I16(p, 0x4a8); *state = j == 2 ? 1 : j == 3 ? 2 : j == 4 ? 3 : j == 6 ? 4 : 0; return MDPV_COMBO; }
        break;
    case 1199: {
        int radio = p[0x558];
        if (ctl == 802 || ctl == 804) { *state = (radio == 1) == (ctl == 804); return MDPV_CHECK; }
        if (ctl == 1110) {                                /* cleared when the radio is not 0 or the machine has no stock component */
            int stock = 0; for (int i = 0; i < v->nnode; i++) stock |= v->node[i].kind == MDV_COMP && v->node[i].type == 1;
            *state = radio == 0 && stock && p[0x532]; return MDPV_CHECK; }
        if (ctl == 25500) { ecp_real_str(text, (size_t)tn, 2 * fabs(D(p, 0x528))); return MDPV_TEXT; }   /* the diameter (radius stored) */
        break;
    }
    case 1232: case 1248:
        if (ctl == 1083) { *state = p[idd == 1232 ? 0x4cc : 0x4c4]; return MDPV_COMBO; }   /* CB_SETCURSEL(view byte) */
        break;
    case 1266: {                                          /* Cylinder: radius +0x250, length +0x258, axis +0x260.., inner radius +0x290 */
        double r = D(p, 0x250), ri = D(p, 0x290), od = fabs(2 * r) < fabs(mc_systol.tol) ? 0.004 : fabs(2 * r);
        if (ctl == 1063) { ecp_real_str(text, (size_t)tn, od); return MDPV_TEXT; }
        if (ctl == 1100) { *state = ri > 0; return MDPV_CHECK; }
        if (ctl == 1064) { double d = fabs(2 * ri); if (d > od - 0.002) d = od - 0.002; ecp_real_str(text, (size_t)tn, d); return MDPV_TEXT; }
        if (ctl == 1065) { double l = D(p, 0x258); if (l < 0.002) l = 2.0; ecp_real_str(text, (size_t)tn, l); return MDPV_TEXT; }
        break;
    }
    }
    return MDPV_NONE;
}

/* enable rules decoded with the values: 1224 FUN_18015b240 / FUN_18015b380 / FUN_18015b490 (everything but 829 enabled iff 829 is
   unchecked; 829 disabled when GeoType 0, FUN_18015b610); 1219 627 shown iff UseMaxLinearFeedrate. -1 = no rule here */
int md_page_enabled(unsigned ctl) {
    const MdvNode *n = node(); if (!n) return -1;
    int idd = md_props_page();
    if (idd == 1224) {
        if (ctl == 829) return n->geo_type != 0;
        return !defined_in_position(n);
    }
    const MdefView *v = md_cur_view();
    if ((idd == 1226 || idd == 2378) && (ctl == 879 || ctl == 889)) { int a[1]; return atc_list(v, a, 1) > 0; }
    if (idd == 1228 && (ctl == 195 || ctl == 171 || ctl == 172 || ctl == 193 || ctl == 194 || ctl == 196 || ctl == 173)) return 0;   /* the root is selected at open */
    if (idd == 1267) {
        ToolCtx t = tool_ctx(v, n);
        if (ctl == 860 || ctl == 861 || ctl == 865 || ctl == 867) return t.mill || t.lathe;
        if (ctl == 880 || ctl == 886 || ctl == 881) return t.atc >= 0;
        if (ctl == 878 || ctl == 890 || ctl == 876) return t.tur >= 0;
        if (ctl == 882 || ctl == 896 || ctl == 883 || ctl == 898) return t.gang >= 0;
    }
    return -1;
}
int md_page_visible(unsigned ctl) {
    const MdvNode *n = node(); if (!n) return -1;
    if (md_props_page() == 1219 && ctl == 627) return md_cur_view()->use_max_lin_feed != 0;
    return -1;
}
