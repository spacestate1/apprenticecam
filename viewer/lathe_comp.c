/* lathe_comp.c - the lathe Stock Setup's components and boundaries (lathe_comp.h; formats/lathe_stock_setup.md). Sources: the Ghidra dumps
 * of mcmachinedef.dll / mclathe.dll 2017 (~/mastercam-re/work/lathe/mdef, decomp/mclathe_all.c, local); every rule cites its function. */
#include "lathe_comp.h"
#include "lathe_misc.h"
#include "mdef_read.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int32_t r32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static double rd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static void w32(uint8_t *p, int32_t v) { memcpy(p, &v, 4); }
static void wd(uint8_t *p, double v) { memcpy(p, &v, 8); }
/* machine_component_type's ent_idn_type (+0x230: CMachineComponent::Ent_idns 0x18008a800) and the machine's id */
enum { P_OWN = 0x230, P_NEXT = 0x234, P_PREV = 0x238, P_CHILD = 0x23c, P_MACH = 0x240, P_GEO = 0x248, P_CYL = 0x250 };

struct McGrpLathe *lc_group(const McamFile *f, int32_t gid) {
    for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == gid) return &f->lgrp[i];
    return NULL;
}
static struct McMdRec *md(const McamFile *f, int sub, int32_t idn) {
    if (idn) for (int i = 0; i < f->nmdrec; i++) if (f->mdrec[i].sub == sub && f->mdrec[i].idn == idn) return &f->mdrec[i];
    return NULL;
}
/* a machine component's record: ASSOC 12, or a ClassEnt archive (ASSOC 37 .. 40, mdef_read.h MDEF_CLASSENT_SUB), whose links lie at the
   archive's uid offset +0x18 (own, previous, next, child, machine; mdef_read.c comp_links) */
static struct McMdRec *comp_md(const McamFile *f, int32_t idn) {
    struct McMdRec *r = md(f, 12, idn);
    for (int s = 0x25; !r && s <= 0x2a; s = MDEF_CLASSENT_NEXT(s)) r = md(f, s, idn);
    return r;
}
/* the record as mdef_read.c wants it (the body is the record from +0x68 on) */
static uint8_t *as_ent(const struct McMdRec *r) { uint8_t *e = calloc(1, (size_t)r->n + 0x68); if (e) { w32(e + 0x34, r->idn); memcpy(e + 0x68, r->body, r->n); } return e; }
static int link_off(const struct McMdRec *r, int at) {   /* where link AT (P_..) is in the body, -1 not read */
    if (r->sub == 12) return r->n >= LC_PARAMS ? at : -1;
    uint8_t *e = as_ent(r); int u = e ? mdef_a38_uid_off(e, r->n + 0x68) : -1; free(e);
    if (u < 0) return -1;
    return u - 0x68 + (at == P_OWN ? 0x18 : at == P_PREV ? 0x1c : at == P_NEXT ? 0x20 : at == P_CHILD ? 0x24 : 0x28);
}
static int32_t link_get(const struct McMdRec *r, int at) { int o = r ? link_off(r, at) : -1; return o < 0 ? 0 : r32(r->body + o); }
/* ---- the tree */
static const struct McMdRec *mach_rec(const McamFile *f, int32_t gid) {
    for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == gid && f->lgrp_mach) { const struct McMdRec *m = md(f, 22, f->lgrp_mach[i]); return m && m->n >= 0xe40 ? m : NULL; }
    return NULL;
}
/* CComponentGroup::MatchParams 0x1800a11e0: the group's ASSOC 21 chain (body +0x7c, next +0xc) has class CLS, type TYPE */
static int grp_has(const McamFile *f, const uint8_t *g, int cls, int type) {
    int32_t id = r32(g + 0x7c);
    for (int hop = 0; id && hop < 64; hop++) {
        const struct McMdRec *p = md(f, 21, id); if (!p || p->n < 0x10) return 0;
        if (r32(p->body) == cls && r32(p->body + 4) == type) return 1;
        id = r32(p->body + 0xc);
    }
    return 0;
}
/* the groups in their chain (machine body +0xe34, next body +0x88), the one whose first component (+0x80) is COMP: CMachineComponent::SetGroup
   0x18008f410 sets it on the component and its descendants, a later group winning */
static const uint8_t *grp_first(const McamFile *f, const uint8_t *mach, int32_t comp) {
    const uint8_t *w = NULL; int32_t id = r32(mach + 0xe34);
    for (int hop = 0; id && hop < 256; hop++) { const struct McMdRec *g = md(f, 13, id); if (!g || g->n < 0x90) break; if (r32(g->body + 0x80) == comp) w = g->body; id = r32(g->body + 0x88); }
    return w;
}
static int grp_spindle(const McamFile *f, const uint8_t *g) {
    if (!g) return 0xff;
    if (grp_has(f, g, 1, 1000) || grp_has(f, g, 2, 0x3ea) || grp_has(f, g, 2, 0x3eb)) return 0;
    if (grp_has(f, g, 1, 0x3e9) || grp_has(f, g, 2, 1000) || grp_has(f, g, 2, 0x3e9)) return 1;
    return 0xff;
}
typedef struct { const McamFile *f; const uint8_t *mach; LcComp *out; int n, max; const char *bad; } Walk;
static void walk(Walk *w, int32_t id, int parent, const uint8_t *grp, int sib) {
    for (int hop = 0; id && hop < 512 && !w->bad; hop++) {
        struct McMdRec *c = comp_md(w->f, id);
        if (!c || link_off(c, P_NEXT) < 0) { w->bad = "a machine component's record is not read"; return; }
        if (w->n >= w->max) { w->bad = "the machine has too many components"; return; }
        const uint8_t *own = grp_first(w->f, w->mach, id), *g = own ? own : grp;
        int at = w->n++;
        uint8_t *p = c->body;
        if (c->sub != 12) {                              /* the archive's params (no geometry / user params: mdef_a38_params), in a pool the next lc_tree reuses */
            static uint8_t pool[256][LC_PARAMS]; uint8_t *e = as_ent(c), *t = calloc(1, MDEF_PARAMS_SIZE);
            if (at >= 256) { w->bad = "the machine has too many components"; free(t); free(e); return; }
            p = pool[at];
            int ok = e && t && mdef_a38_params(e, c->n + 0x68, t); if (ok) memcpy(p, t, LC_PARAMS);
            free(t); free(e);
            if (!ok) { w->bad = "a machine component's archive is not read"; return; }
        }
        w->out[at] = (LcComp){ id, r32(p + 0x7c), parent, grp_spindle(w->f, g), c->sub, g, p };
        walk(w, link_get(c, P_CHILD), at, g, 1);
        id = sib ? link_get(c, P_NEXT) : 0;
    }
}
int lc_tree(const McamFile *f, int32_t gid, LcComp *out, int max, char *err, size_t errn) {
    const struct McMdRec *m = mach_rec(f, gid);
    if (!m) { snprintf(err, errn, "the machine group has no machine definition"); return 0; }
    Walk w = { f, m->body, out, 0, max, NULL };
    walk(&w, r32(m->body + 0xe30), -1, NULL, 0);
    if (w.bad || !w.n) { snprintf(err, errn, "the machine's components: %s", w.bad ? w.bad : "none"); return 0; }
    return w.n;
}
int lc_find(const LcComp *c, int n, int type, int spindle) {
    for (int i = 0; i < n; i++) if (c[i].type == type && (spindle < 0 || c[i].spindle == spindle)) return i;
    return -1;
}
int lc_parent_of_type(const LcComp *c, int at, int type) { for (int k = at >= 0 ? c[at].parent : -1; k >= 0; k = c[k].parent) if (c[k].type == type) return k; return -1; }
int lc_child_of_type(const LcComp *c, int n, int at, int type) {
    for (int i = 0; i < n; i++) if (c[i].type == type) for (int k = c[i].parent; k >= 0; k = c[k].parent) if (k == at) return i;
    return -1;
}
/* PartHoldingGroup(1000 / 0x3e9, 0): a component group of class 1 (part holding) with that type */
static const uint8_t *side_group(const McamFile *f, int32_t gid, int side) {
    const struct McMdRec *m = mach_rec(f, gid); if (!m) return NULL;
    int32_t id = r32(m->body + 0xe34);
    for (int hop = 0; id && hop < 256; hop++) { const struct McMdRec *g = md(f, 13, id); if (!g || g->n < 0x90) break; if (grp_has(f, g->body, 1, side ? 0x3e9 : 1000)) return g->body; id = r32(g->body + 0x88); }
    return NULL;
}
int lc_has_spindle(const McamFile *f, int32_t gid, int side) { return side_group(f, gid, side) != NULL; }

/* ---- the chuck jaws (CChuckJawsComponent). GeoParams = params +0x538: +0 width W, +8 height H, +0x10 width step, +0x18 height step, +0x20 0 =
   parameters / else a chain's entities, +0x28 thickness; UParams = params +0x4a0: +0x78 grip length, +0x80 / +0x88 the grip position, +0x90
   the clamping method, +0x92 From stock, +0x93 Grip on maximum diameter */
enum { J_W = 0x538, J_H = 0x540, J_SW = 0x548, J_SH = 0x550, J_CHAIN = 0x558, J_X = 0x520, J_Y = 0x528, J_METHOD = 0x530 };
static int jaw_rect(const uint8_t *p) {                  /* ProfileIsRectangle 0x1800972a0 */
    return !(rd(p + J_SW) >= 0.001 && 0.001 <= (rd(p + J_W) - rd(p + J_SW)) * 0.5 && rd(p + J_SH) >= 0.001 && 0.001 <= (rd(p + J_H) - rd(p + J_SH)) * 0.5);
}
static void jaw_steps(const uint8_t *p, double s[4]) {   /* GetStepValues 0x180095550 */
    s[0] = rd(p + J_SW); s[1] = (rd(p + J_W) - s[0]) * 0.5;
    if (jaw_rect(p)) { s[2] = rd(p + J_H); s[3] = 0; } else { s[2] = rd(p + J_SH); s[3] = (rd(p + J_H) - s[2]) * 0.5; }
}
/* ---- defaults */
static uint8_t g_dflt[4][LC_PARAMS]; static int g_dflt_on[4], g_dflt_metric[4];
static int dflt_slot(int type) { return type == LC_STOCK ? 0 : type == LC_JAWS ? 1 : type == LC_CENTER ? 2 : 3; }
void lc_defaults_reset(void) { memset(g_dflt_on, 0, sizeof g_dflt_on); }
void lc_to_defaults(const uint8_t *p) { int s = dflt_slot(r32(p + 0x7c)); memcpy(g_dflt[s], p, LC_PARAMS); g_dflt_on[s] = 1; }
/* CMachineComponent::AddGroupNameToString 0x1800877a0: mcmachinedefres 0x757 "%1!s! (%2!s!)" with the group's name, cut before its last
   "Group" (0x742; ReverseFind-like search, the character before it dropped) */
static void add_group_name(char *s, size_t n, const uint8_t *grp) {
    if (!grp) return;
    char g[0x79]; snprintf(g, sizeof g, "%.120s", (const char *)grp);
    char *at = strstr(g, "Group"); long i = at ? at - g : -1;
    if (i > 1) g[i - 1] = 0;
    char t[0x100]; snprintf(t, sizeof t, "%s (%s)", s, g); snprintf(s, n, "%s", t);
}
/* InitUid 0x18008d200 -> MdComponentId::Init 0x18013f610: GenerateUUID + the machine group's id (+0x218 uid, +0x228 group). The uid's value
   carries no information (a fresh one): ours from a counter and the record's place, so that a saved part is reproducible */
static void new_uid(uint8_t *p, int32_t gid, int32_t serial) {
    uint32_t h = 2166136261u; for (int k = 0; k < 16; k++) { h = (h ^ (uint32_t)(serial + k * 131 + gid * 7919)) * 16777619u; p[0x218 + k] = (uint8_t)(h >> 13); }
    p[0x21f] = (uint8_t)((p[0x21f] & 0x0f) | 0x40); p[0x220] = (uint8_t)((p[0x220] & 0x3f) | 0x80);   /* (an RFC 4122 version 4 uuid's bits) */
    w32(p + 0x228, gid);
}
/* InitDefaultComponentParams 0x18008c900 without a .prm file (none is installed with Mastercam) + CMachineComponent::InitData 0x18008c630:
   the type, colour 7, the Top view's matrix twice (+0xd0, +0x118), view 1 (+0x182), in a toolpath group (+0x184), the chord tolerance */
void lc_base_params(const McamFile *f, uint8_t *p, int type);
void lc_base_params(const McamFile *f, uint8_t *p, int type) {
    memset(p, 0, LC_PARAMS);
    w32(p + 0x7c, type); p[0x80] = 7;
    for (int k = 0; k < 9; k += 4) { wd(p + 0xd0 + 8 * k, 1.0); wd(p + 0x118 + 8 * k, 1.0); }
    wd(p + 0x178, mcam_is_metric(f) ? 0.025 : 0.001); p[0x182] = 1; p[0x184] = 1;
}
/* CChuckComponent / CTailstockComponent::EventAxis 0x180091440 / 0x1800bd3d0: the nearest linear axis (type 4) above whose WCSAxis(0) (UParams
   +0x4a0, 0x1800a9c60) is 1 or 7 (X / -X of the machine = the lathe's Z); -1 none */
static int event_axis(const LcComp *c, int at) { for (int k = c[at].parent; k >= 0; k = c[k].parent) if (c[k].type == 4) { int a = r32(c[k].p + 0x4a0); if (a == 1 || a == 7) return k; } return -1; }
/* ChuckComponent::EventAxis of the machine's chuck (type 0x6a) on spindle SIDE (CMtSpindleMovePg's constructor 0x180215410: the flags +0x7938..+0x793b):
   -1 no chuck there, 0 it has no linear axis, 1 it has one */
int lc_chuck_event_axis(const McamFile *f, int32_t gid, int side) {
    static LcComp c[512]; char e[200]; int n = lc_tree(f, gid, c, 512, e, sizeof e), r = -1;
    for (int i = 0; i < n; i++) if (c[i].type == LC_CHUCK && c[i].spindle == side) { if (r < 0) r = 0; if (event_axis(c, i) >= 0) r = 1; }
    return r;
}
/* the chuck of the jaws J, where its jaws' back edge belongs: PutPointInMachinePosition 0x18008ddd0 of 0, X, + / - its UParams (+0x4a0) +0x10 */
static int jaw_chuck_x(const LcComp *c, int j, double *x) {
    int k = lc_parent_of_type(c, j, LC_CHUCK); if (k < 0 || (c[j].spindle != 0 && c[j].spindle != 1)) return -1;
    const uint8_t *p = c[k].p, *m = p + 0xd0;
    *x = rd(p + 0xb8) - (rd(p + 0x90) * rd(m + 24) + rd(p + 0x88) * rd(m) + rd(p + 0x98) * rd(m + 48)) + (c[j].spindle == 0 ? 1 : -1) * rd(p + 0x4b0);
    return k;
}
/* CChuckJawsComponent::TCAXRef 0x180098140(0, 1): the jaws' boundary at the chuck: its least X on the left spindle, its greatest on the right */
static int jaw_xref(LbClass *bc, int side, double *x) {
    int k = LC_K(2 + side) + 0x1b; if (!bc || !lb_polygon_defined(bc, k)) return 0;
    const LbPoly *P = &bc->p[k]; double lo = 1e38, hi = -1e38;
    for (int i = 0; i < P->n; i++) for (int e = 0; e < 2; e++) { double v = e ? P->e[i].e[0] : P->e[i].s[0]; if (v < lo) lo = v; if (v > hi) hi = v; }
    *x = side == 0 ? lo : hi; return 1;
}
/* CCNCMachine::GetMastercam2MachineVector 0x18007f6e0 for a component not SELF: the first that answers of the chuck jaws (the first two swapped
   when the first one's chuck moves on an axis), the tailstock center, the stock. Jaws (0x1800953a0): the chuck's X - the boundary's; the others
   (0x1800a5b70, 0x1800baa60): InitPt (+0xb8) - RefPt (+0x88) */
static int mach_vector(LbClass *bc, const LcComp *c, int n, int self, double v[3]) {
    int l[512], nl = 0, x, at;
    for (int i = 0; i < n; i++) if (c[i].type == LC_JAWS) l[nl++] = i;
    if (nl > 1 && (at = lc_parent_of_type(c, l[0], LC_CHUCK)) >= 0 && event_axis(c, at) >= 0) { x = l[0]; l[0] = l[1]; l[1] = x; }
    for (int i = 0; i < n; i++) if (c[i].type == LC_CENTER) l[nl++] = i;
    for (int i = 0; i < n; i++) if (c[i].type == LC_STOCK) l[nl++] = i;
    for (int i = 0; i < nl; i++) if (l[i] != self) {
        const LcComp *q = &c[l[i]]; double cx, r;
        if (q->type == LC_JAWS) { if (jaw_chuck_x(c, l[i], &cx) < 0 || !jaw_xref(bc, q->spindle, &r)) continue; v[0] = cx - r; v[1] = v[2] = 0; return 1; }
        for (int k = 0; k < 3; k++) v[k] = rd(q->p + 0xb8 + 8 * k) - rd(q->p + 0x88 + 8 * k);
        return 1;
    }
    return 0;
}
/* how far the jaws AT are from where the other components put the part: AdjustComponentsInitPtX 0x180093300's difference; 0 = nothing to do */
int lc_jaws_offset(const McamFile *f, int32_t gid, LbClass *bc, const LcComp *c, int n, int at, double *d) {
    const struct McMdRec *m = mach_rec(f, gid); double v[3], x, r;
    if (!m || m->body[0xf0] || jaw_chuck_x(c, at, &x) < 0 || !jaw_xref(bc, c[at].spindle, &r) || !mach_vector(bc, c, n, at, v)) return 0;   /* (not FromMCExtensions) */
    *d = v[0] + r - x; return 1;
}
/* CMachineComponent::AdjustInitPtX 0x1800b0d80: InitPt X of the component and everything below it, EXCL left as it is; SIB: its siblings too */
static void adjust_x(McamFile *f, int32_t gid, const LcComp *c, int n, int at, double dx, int excl) {
    for (int i = 0; i < n; i++) {
        int in = i == at; for (int k = c[i].parent; k >= 0 && !in; k = c[k].parent) in = k == at;
        if (!in || i == excl || c[i].sub != 12) continue;
        uint8_t p[LC_PARAMS]; memcpy(p, c[i].p, LC_PARAMS); wd(p + 0xb8, rd(p + 0xb8) + dx); lc_set_comp(f, gid, c[i].idn, p);
    }
}
/* after the jaws' boundary changed: CChuckJawsComponent::AdjustComponentsInitPtX 0x180093300: the chuck moves on an axis and the other spindle has
   jaws: that axis (AdjustParentsInitPtX 0x180093520, the stock of the jaws' group stays, without one the jaws); else the jaws' own children, the other chucks that hold
   jaws or a stock and the tailstocks with a center (AdjustStockAndTailstockInitPtX 0x180093640; fixtures, type 0x67: none on a lathe page) */
void lc_jaws_moved(McamFile *f, int32_t gid, LbClass *bc, int32_t jaws) {
    static LcComp c[512]; char e[200]; double d; int n = lc_tree(f, gid, c, 512, e, sizeof e), at = -1;
    for (int i = 0; i < n; i++) if (c[i].idn == jaws) at = i;
    if (at < 0 || !lc_jaws_offset(f, gid, bc, c, n, at, &d) || fabs(d) < fabs(bc->tol)) return;
    int ch = lc_parent_of_type(c, at, LC_CHUCK), ax = event_axis(c, ch);
    if (ax >= 0 && lc_find(c, n, LC_JAWS, !c[at].spindle) >= 0) { int st = at; for (int i = 0; i < n && st == at; i++) if (c[i].type == LC_STOCK && c[i].grp == c[at].grp) st = i; adjust_x(f, gid, c, n, ax, d, st); return; }
    for (int i = 0; i < n; i++) if (c[i].parent == at) adjust_x(f, gid, c, n, i, -d, -1);
    for (int i = 0; i < n; i++) if (i != ch && ((c[i].type == LC_CHUCK && (lc_child_of_type(c, n, i, LC_JAWS) >= 0 || lc_child_of_type(c, n, i, LC_STOCK) >= 0)) || (c[i].type == LC_TAIL && lc_child_of_type(c, n, i, LC_CENTER) >= 0))) { int a = event_axis(c, i); adjust_x(f, gid, c, n, a >= 0 ? a : i, -d, -1); }
}
void lc_stock_new(const McamFile *f, int32_t gid, const LcComp *c, int n, int side, uint8_t *p) {
    int metric = mcam_is_metric(f);
    if (g_dflt_on[0] && g_dflt_metric[0] == metric) memcpy(p, g_dflt[0], LC_PARAMS);      /* m_DfltParams / m_DfltGeo: the last stock of the session */
    else {                                                                                /* InitDflts 0x1800bab70 */
        lc_base_params(f, p, LC_STOCK);
        char nm[0x78] = "Stock";                                                          /* InitName 0x1800bae10: TypeStrID's text, + the group's name when the machine has both spindles */
        if (lc_has_spindle(f, gid, 0) && lc_has_spindle(f, gid, 1)) add_group_name(nm, sizeof nm, side_group(f, gid, side));
        snprintf((char *)p, 0x78, "%s", nm);
        w32(p + P_GEO, 4);                                                                /* a lathe: cylinder (SetGeoType 4) */
        wd(p + P_CYL, metric ? 25 : 1); wd(p + P_CYL + 8, metric ? 100 : 4);              /* m_DfltGeo +0x288.. (InitDefaultComponentParams) */
    }
    g_dflt_metric[0] = metric;
    memset(p + P_OWN, 0, 0x14);                                                           /* RestoreAndFixParams 0x18008e2e0: its own ids back (BackupParams), a new uid */
    new_uid(p, gid, f->ls_next + 1);
    double v[3]; LbClass *vb = lc_bc_open(f, gid); int vok = mach_vector(vb, c, n, -1, v); lc_bc_free(vb);   /* CStockComponent::RestoreAndFixParams 0x1800bba00 */
    if (vok) { memset(p + 0x88, 0, 24); for (int k = 0; k < 3; k++) wd(p + 0xb8 + 8 * k, v[k]); }
    int g = r32(p + P_GEO);
    if (g != 4 && g != 6 && g != 2 && g != 7) { w32(p + P_GEO, 4); g = 4; }
    if (g == 4) { const uint8_t *sg = side_group(f, gid, 1); int right = side == 1 && sg; wd(p + P_CYL + 0x10, right ? 1.0 : -1.0); wd(p + P_CYL + 0x18, 0); wd(p + P_CYL + 0x20, 0); }
    p[0x80] = 7;
    /* CStockComponent::SetAsMaster 0x1800bbd00 (Edit 0x1800ba4e0: when the machine has no master stock): UParams (+0x4a0) +0 */
    int master = 0; for (int i = 0; i < n; i++) if (c[i].type == LC_STOCK && c[i].p[0x4a0]) master = 1;
    p[0x4a0] = !master;
}

void lc_jaws_new(const McamFile *f, int32_t gid, const LcComp *c, int parent, uint8_t *p) {
    int metric = mcam_is_metric(f);
    if (g_dflt_on[1] && g_dflt_metric[1] == metric) memcpy(p, g_dflt[1], LC_PARAMS);      /* GetFromDflts 0x1800951b0: the session's last jaws */
    else {                                                                                /* InitDflts 0x1800958f0 without a Chuckjaws.prm */
        lc_base_params(f, p, LC_JAWS);
        char nm[0x78] = "Chuck Jaws";                                                     /* InitName 0x180095c40 */
        if (lc_has_spindle(f, gid, 0) && lc_has_spindle(f, gid, 1)) add_group_name(nm, sizeof nm, c[parent].grp);
        snprintf((char *)p, 0x78, "%s", nm);
        w32(p + P_GEO, 1);                                                                /* SetGeoType(1) */
        wd(p + 0x538, metric ? 37 : 1.5); wd(p + 0x540, metric ? 50 : 2); wd(p + 0x548, metric ? 6 : 0.25); wd(p + 0x550, metric ? 12.5 : 0.5); wd(p + 0x560, metric ? 15 : 0.625);
    }
    g_dflt_metric[1] = metric;
    memset(p + P_OWN, 0, 0x14); new_uid(p, gid, f->ls_next + 1);
    lc_jaws_fix(c, parent, c[parent].spindle, p);
}
/* InitDflts 0x1800a5c20 without a LatheCenter.prm; the name: TypeStrID 0x6ea */
void lc_center_new(const McamFile *f, int32_t gid, uint8_t *p) {
    int metric = mcam_is_metric(f);
    if (g_dflt_on[2] && g_dflt_metric[2] == metric) memcpy(p, g_dflt[2], LC_PARAMS);
    else { lc_base_params(f, p, LC_CENTER); snprintf((char *)p, 0x78, "Center"); w32(p + P_GEO, 1); wd(p + 0x4a0, 0); wd(p + 0x4a8, metric ? 30 : 1.25); wd(p + 0x4b8, metric ? 30 : 1.25); wd(p + 0x4b0, 60); }
    g_dflt_metric[2] = metric; memset(p + P_OWN, 0, 0x14); new_uid(p, gid, f->ls_next + 1);
}
void lc_center_moved(McamFile *f, int32_t gid, LbClass *bc, int32_t center) {
    static LcComp c[512]; char e[200]; int n = lc_tree(f, gid, c, 512, e, sizeof e), at = -1; uint8_t p[LC_PARAMS]; double v[3];
    for (int i = 0; i < n; i++) if (c[i].idn == center) at = i;
    int t = at >= 0 ? lc_parent_of_type(c, at, LC_TAIL) : -1; if (t < 0 || !lb_polygon_defined(bc, 0x23)) return;
    double s = lc_center_sign(c, t), ref = fabs(s - 1.0) < fabs(mc_systol.tol) ? lb_min_x(bc, 0x23, 1) : lb_max_x(bc, 0x23, 1);   /* TCAXRef(0, 1) 0x1800a6fb0 */
    memcpy(p, c[at].p, LC_PARAMS); memset(p + 0x88, 0, 24); wd(p + 0x88, ref); lc_set_comp(f, gid, center, p);                       /* CalcRefPt 0x1800a4df0 */
    if (mach_vector(bc, c, n, at, v)) {
        double d = v[0] + ref - (s * rd(c[t].p + 0x4e0) + rd(c[t].p + 0xb8)); int a = event_axis(c, t);
        if (fabs(d) >= fabs(mc_systol.tol)) adjust_x(f, gid, c, n, a >= 0 ? a : t, d, at);
    }
    const uint8_t *q = c[t].p; double g = -rd(q + 0x4e0); memcpy(p, c[at].p, LC_PARAMS);                                             /* CalcLatheCenterPos 0x1800bcc80 */
    for (int k = 0; k < 3; k++) wd(p + 0xb8 + 8 * k, g * rd(q + 0xd0 + 8 * k) + (rd(q + 0xb8 + 8 * k) - rd(q + 0x88 + 8 * k)));
    lc_set_comp(f, gid, center, p);
}
/* CalcJawPos 0x180093a80 on the stock's unscaled polygon (0x1b left, 0x1d right, or its mirror when YStatus is not 1), from UParams: the method
   +0x90 (4 .. 6 = inside), +0x93 Grip on maximum diameter, +0x78 the grip length; then the part of the jaw behind the reference point */
int lc_jaw_pos(LbClass *bc, int side, const uint8_t *p, int metric, double pos[2]) {
    pos[0] = pos[1] = 0;
    if (p[0x558]) return 1;                              /* a chain: 0, 0 */
    int k = side ? 0x1d : 0x1b, m = p[0x530], in = m == 4 || m == 5 || m == 6, w; double g = rd(p + 0x518), a, b, r = 0, s[4], e = metric ? 0.02 : 0.001;
    if ((side != 0 && side != 1) || !lb_polygon_defined(bc, k)) return 0;
    if (lb_ystatus(bc, k) != 1) k++;
    w = side + (p[0x533] ? 10 : 0) + (in ? 100 : 0);
    if (w == 10 || w == 11) {
        r = lb_max_y(bc, k, 1); lb_get_x_at(bc, k, r, w == 11, &a); pos[0] = w == 10 ? a + g : a; pos[1] = r;
    } else {
        if (side == 0) { a = lb_min_x(bc, k, 1); b = a + g; } else { b = lb_max_x(bc, k, 1); a = b - g; }
        if (w < 100) lb_get_max_y2(bc, k, side ? a + e : a, side ? b : b - e, &r, 1); else { lb_get_min_y2(bc, k, side ? a + e : a, side ? b : b - e, &r, 1); if (r < 0) r = 0; }
        pos[0] = side ? a : b; pos[1] = r;
    }
    jaw_steps(p, s);
    double d = m == 1 || m == 4 ? s[0] : m == 2 || m == 5 ? s[1] : 0;
    pos[0] -= side ? -d : d;
    return 1;
}
/* CChuckJawsComponent::RestoreAndFixParams 0x180097360: from its chuck: UParams +8 = 1 -> no steps, else its GeoParams +0x18 thickness (GeoType 1);
   its InitPt and RefPt; InitXform = mcViews[1] Top, or [4] Bottom (the right spindle, jaws from parameters; lathe.mcam_8's component 70 has it); From stock off */
void lc_jaws_fix(const LcComp *c, int chuck, int spindle, uint8_t *p) {
    const uint8_t *q = c[chuck].p; int16_t t; memcpy(&t, q + 0x4a8, 2);
    if (t == 1) { wd(p + 0x548, 0); wd(p + 0x550, 0); } else if (r32(q + P_GEO) == 1 && rd(q + 0x4d0) > mc_systol.tol) wd(p + 0x560, rd(q + 0x4d0));
    memcpy(p + 0xb8, q + 0xb8, 24); memcpy(p + 0x88, q + 0x88, 24);
    { static const double T[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, B[9] = { -1, 0, 0, 0, 1, 0, 0, 0, -1 }; memcpy(p + 0xd0, p[J_CHAIN] == 0 && spindle != 0 ? B : T, 72); }
    p[0x532] = 0;
}
int lc_stock_place(const McamFile *f, const LcComp *c, int n, int side, int *have, int *parent, char *err, size_t errn) {
    err[0] = 0; *have = *parent = -1;
    int ch = lc_find(c, n, LC_CHUCK, side); if (ch < 0) return 0;
    *have = lc_child_of_type(c, n, ch, LC_STOCK); if (*have >= 0) return 1;
    int j = lc_child_of_type(c, n, ch, LC_JAWS); *parent = j >= 0 ? j : ch;      /* CChuckComponent::Jaws */
    if (link_get(comp_md(f, c[*parent].idn), P_CHILD)) {                         /* CreateComponent 0x18007d1b0 -> FUN_1800493f0: a parent that has a child asks (dialog FUN_1800494f0) */
        snprintf(err, errn, "The chuck of this spindle already holds a component that is not a stock: Mastercam asks where to put the new one (not ported)."); return 0; }
    return 1;
}
/* ---- the boundary */
/* MakeLatheCylinderTCABdrys 0x1800b6210 */
static int cyl_bdry(LbClass *bc, int k, const uint8_t *p, const uint8_t *bar, char *err, size_t errn) {
    const uint8_t *c = p + P_CYL; double r = rd(c), len = rd(c + 8), ax = rd(c + 0x10), bx = rd(c + 0x28), ri = rd(c + 0x40);
    double p1[2], p2[2];
    p1[0] = ax < 0 ? bx - len : bx; p1[1] = ri; p2[0] = p1[0] + len; p2[1] = r;
    if (bar && bar[0x21]) {                              /* the stock's Use Margins (COMPONENTCLASS +0x469; +0x470 OD, +0x478 ID, +0x480 left, +0x488 right) */
        p1[0] -= rd(bar + 0x38); p1[1] -= rd(bar + 0x30); p2[0] += rd(bar + 0x40); p2[1] += rd(bar + 0x28);
        if (p1[1] < 0) p1[1] = 0;
    }
    if (fabs(p1[1]) < fabs(bc->tol)) p1[1] = 0;
    if (fabs(p2[1]) < fabs(bc->tol)) p2[1] = 0;
    if (p2[1] * p1[1] < 0) { snprintf(err, errn, "Invalid Boundary: Boundary crosses Z axis."); return 0; }   /* post_warning(0x696) */
    if (!lb_get_from_2pts(bc, k, p1, p2)) return 0;
    lb_mirror(bc, k, k + 1, 0); lb_mirror(bc, k + 0x1b, k + 0x1c, 0);
    return 1;
}
/* CalcRefPtVec 0x180093f00(v, 1) */
static void jaw_ref(const uint8_t *p, double v[2]) {
    double s[4], h = rd(p + J_H); jaw_steps(p, s); v[0] = v[1] = 0;
    switch (p[J_METHOD]) {
    case 1: v[0] = s[0]; v[1] = s[2]; break; case 2: v[0] = s[1] + s[0]; v[1] = s[3] + s[2]; break; case 3: v[0] = s[1] + s[0]; v[1] = h; break;
    case 4: v[0] = s[0]; v[1] = -s[2]; break; case 5: v[0] = s[1] + s[0]; v[1] = -(s[3] + s[2]); break; case 6: v[0] = s[1] + s[0]; v[1] = -h; break;
    }
    v[1] += fabs(rd(p + J_Y));
}
/* ProfileFromParams 0x180096df0: CL = the GeoParams (+0x4b8) +0x20 length of the chuck (GeoType 1) of a machine FromMCExtensions (0x180075dc0:
   the machine object +0x1c8 = its record +0xf0, formats/machine_def.md) */
double lc_chuck_len(const McamFile *f, int32_t gid, const LcComp *c, int at) {
    const struct McMdRec *m = mach_rec(f, gid); int k = lc_parent_of_type(c, at, LC_CHUCK);
    return m && m->body[0xf0] && k >= 0 && r32(c[k].p + P_GEO) == 1 ? rd(c[k].p + 0x4d8) : 0;
}
/* ... then MakeLatheTCABdrys 0x180096750: polygon 0x19, mirrored (right spindle) or copied into 0x1a, moved by (+0x80, 0) into
   k + 0x1b, scaled into k, both mirrored */
static int jaw_bdry(LbClass *bc, int k, const uint8_t *p, double cl, char *err, size_t errn) {
    if (p[J_CHAIN]) { snprintf(err, errn, "The jaws' boundary from a chain is not ported."); return 0; }
    double s[4], W = rd(p + J_W), H = rd(p + J_H), v[2], x[9] = { 0 }, y[9] = { 0 }, lo = 0; int rect = jaw_rect(p), n = rect ? 5 : 9;
    jaw_steps(p, s);
    double b = rect ? W : s[1], d = rect ? H : s[3];
    x[1] = -(W + cl); x[2] = x[1]; y[2] = H; x[3] = x[1] + b + cl; y[3] = H; x[4] = x[3]; y[4] = H - d;
    if (!rect) { x[5] = x[3] + b; y[5] = y[4]; x[6] = x[5]; y[6] = y[4] - d; x[7] = x[5] + s[0]; y[7] = y[6]; x[8] = x[7]; y[8] = y[6] - s[2]; }
    if (p[J_METHOD] >= 1 && p[J_METHOD] <= 3) for (int i = 0; i < n; i++) y[i] = -y[i];
    jaw_ref(p, v);
    for (int i = 0; i < n; i++) { x[i] += v[0]; y[i] += v[1]; }
    for (int i = 0; i < n; i++) if (y[i] < lo) lo = y[i];
    if (lo < 0) for (int i = 0; i < n; i++) y[i] -= lo;
    LbEnt e[8]; memset(e, 0, sizeof e); int ne = 0;
    for (int i = 0; i + 1 < n; i++) { e[ne].type = 2; e[ne].f04[2] = 3; e[ne].s[0] = x[i]; e[ne].s[1] = y[i]; e[ne].e[0] = x[i + 1]; e[ne].e[1] = y[i + 1]; ne++; }
    if (!lb_import_bdry_ents_as(bc, 0x19, e, ne, 1.0, 4)) return 0;
    if (k == 6) lb_mirror(bc, 0x19, 0x1a, 1); else lb_copy_geo(bc, 0x19, 0x1a);
    double t[2] = { rd(p + J_X), 0 };
    lb_translate(bc, 0x1a, k + 0x1b, t); lb_scale(bc, k + 0x1b, k, lb_math_scale(bc));
    lb_mirror(bc, k, k + 1, 0); lb_mirror(bc, k + 0x1b, k + 0x1c, 0);
    return 1;
}
/* ---- the tailstock center (CLatheCenterComponent). GeoParams = params +0x4a0: +0 the point's Z, +8 diameter, +0x10 point angle (degrees,
   included), +0x18 length. MakeParametricLatheTCABdrys 0x1800a64c0: polygon 0x23, scaled into 8, both mirrored */
double lc_center_sign(const LcComp *c, int tail) { return tail >= 0 ? -rd(c[tail].p + 0xd0) : -1.0; }
static double center_half(const uint8_t *p) { return rd(p + 0x4b0) * 0.01745329251994329 * 0.5; }
static int center_bdry(LbClass *bc, const uint8_t *p, double s) {
    double r = rd(p + 0x4a8) * 0.5, z = rd(p + 0x4a0), a = z - s * (r / tan(center_half(p))), b = a - s * rd(p + 0x4b8), x[5] = { z, a, b, b, z }, y[5] = { 0, r, r, 0, 0 };
    LbEnt e[4]; memset(e, 0, sizeof e);
    for (int i = 0; i < 4; i++) { e[i].type = 2; e[i].f04[2] = 3; e[i].s[0] = x[i]; e[i].s[1] = y[i]; e[i].e[0] = x[i + 1]; e[i].e[1] = y[i + 1]; }
    if (!lb_import_bdry_ents_as(bc, 0x23, e, 4, 1.0, 4)) return 0;
    lb_scale(bc, 0x23, 8, lb_math_scale(bc)); lb_mirror(bc, 8, 9, 0); lb_mirror(bc, 0x23, 0x24, 0);
    return 1;
}
int lc_center_from_stock(LbClass *bc, double s, const uint8_t *p, double *z) {
    if (!lb_polygon_defined(bc, 0x1b)) return 0;
    double t = fabs(mc_systol.tol), m, half = center_half(p); int left = fabs(s + 1.0) < t, k = left ? 0x1b : 0x1d;   /* (as the DLL: the right stock's polygon when the sign is not -1) */
    if (!lb_polygon_defined(bc, k)) return 0;
    if (lb_ystatus(bc, k) != 1) k++;
    double x = left ? lb_max_x(bc, k, 1) : lb_min_x(bc, k, 1), far_ = left ? -1e30 : 1e30;
    lb_get_min_y2(bc, k, x, x, &m, 1);
    if (fabs(m) < t) { *z = x; return 1; }
    const LbPoly *P = &bc->p[k]; int hit = -1;             /* a countersink of the center's angle: the line nearest to the end */
    for (int i = 0; i < P->n; i++) {
        const LbEnt *e = &P->e[i]; if (e->type != 2) continue;
        double a = atan2(e->s[1] - e->e[1], e->s[0] - e->e[0]); a = fmod(a, 2 * M_PI); if (a < 0) a += 2 * M_PI;
        if (fabs(s - 1.0) < t) a = 2 * M_PI - a;
        if (!(fabs(a - half) < t)) continue;
        if (fabs((left ? e->s[0] : e->e[0]) - x) < t) { hit = i; break; }
        if (left ? e->e[0] > far_ : e->s[0] < far_) { far_ = left ? e->e[0] : e->s[0]; hit = i; }
    }
    if (hit < 0) return 0;
    const LbEnt *e = &P->e[hit];
    *z = left ? e->s[0] - e->s[1] / tan(half) : e->e[1] / tan(half) + e->e[0];
    return 1;
}
void lc_map_group_tail(struct McGrpLathe *q, const uint8_t *p) {
    if (r32(p + P_GEO) != 1) return;
    uint8_t *b = LC_G(q, 0x1828); memset(b, 0, 0x48); wd(b, rd(p + 0x4a8)); wd(b + 0x20, rd(p + 0x4a8)); wd(b + 0x18, rd(p + 0x4b8)); wd(b + 0x38, rd(p + 0x4a0));
}
int lc_make_bdry(LbClass *bc, int k, const uint8_t *p, const uint8_t *bar, double chuck_len, char *err, size_t errn) {
    err[0] = 0;
    if (r32(p + 0x7c) == LC_CENTER && r32(p + P_GEO) == 1) return center_bdry(bc, p, chuck_len == 0 ? -1.0 : chuck_len);
    if (r32(p + 0x7c) == LC_JAWS) return jaw_bdry(bc, k, p, chuck_len, err, errn);
    int g = r32(p + P_GEO); const uint8_t *c = p + P_CYL; double t = fabs(bc->tol);
    if (g == 4 && t <= fabs(rd(c + 0x10)) && fabs(rd(c + 0x30)) < t && fabs(rd(c + 0x38)) < t) return cyl_bdry(bc, k, p, bar, err, errn);
    snprintf(err, errn, "The boundary of this geometry (type %d) is not ported.", g);   /* ours: MakeLatheRevolvedTCABdrys 0x1800b6400 / MakeLatheSolidTCABdrys 0x1800b6610 */
    return 0;
}
void lc_map_group_chuck(struct McGrpLathe *q, int side, const uint8_t *p) {
    if (r32(p + P_GEO) != 1 || p[J_CHAIN]) return;
    uint8_t *b = LC_GCHUCK(q, side); memset(b, 0, 0x50);
    memcpy(b, p + J_W, 0x20); memcpy(b + 0x20, p + 0x560, 8); memcpy(b + 0x30, p + J_X, 16); b[0x40] = p[J_METHOD]; b[0x41] = side != 0; b[0x43] = p[0x533];
}
void lc_map_group_stock(struct McGrpLathe *q, int side, const uint8_t *p) {
    if (r32(p + P_GEO) != 4) return;
    const uint8_t *c = p + P_CYL; uint8_t *b = LC_BAR(q, side); double t = fabs(mc_systol.tol);
    if (t <= fabs(rd(c + 0x10))) {                       /* (the margins are in the block already: COMPONENTCLASS +0x469.. is the live copy here) */
        b[0x22] = rd(c + 0x40) > mc_systol.tol;
        wd(b + 8, fabs(rd(c + 0x40) * 2.0)); wd(b + 0x10, rd(c + 8)); wd(b, rd(c) * 2.0); wd(b + 0x18, rd(c + 0x28));
        b[0x20] = rd(c + 0x10) <= 0.0;
        q->ls_shape = 1;
    }
    q->g1709 = *LC_G(q, 0x1709); q->g1720 = rd(LC_G(q, 0x1720)); q->g1778 = rd(LC_G(q, 0x1778));   /* the fields other readers keep apart */
}

/* ---- the session's boundaries */
LbClass *lc_bc_open(const McamFile *f, int32_t gid) {
    LbClass *bc = calloc(1, sizeof *bc); if (!bc) return NULL;
    int metric = mcam_is_metric(f); const McSysTol *st = mc_systol_units(metric);
    lb_init(bc, metric, st->tol, st->curve_chord_dev); bc->nc_tol = st->nc_tol; bc->min_arc_length = st->min_arc_length;
    const struct McGrpLathe *q = lc_group(f, gid); if (!q) return bc;
    for (int s = 0; s < 6; s++) for (int i = 0; q->comp[s] && i < f->nlbdry; i++) if (f->lbdry[i].idn == q->comp[s]) {   /* GetComponentsFromDb 0x18010d120 */
        int k = LC_K(s);
        lb_get_from_lbdry(bc, k, f->lbdry[i].rec, f->lbdry[i].n); lb_endpts_ok(bc, k, 0);
        lb_mirror(bc, k, k + 1, 0); lb_scale(bc, k, k + 0x1b, 1.0 / lb_math_scale(bc)); lb_mirror(bc, k + 0x1b, k + 0x1c, 0);
    }
    return bc;
}
void lc_bc_free(LbClass *bc) { if (bc) { lb_free(bc); free(bc); } }
int lc_defined(const LbClass *bc, int slot) { int k = LC_K(slot); return bc && lb_polygon_defined(bc, k) && lb_polygon_defined(bc, k + 1) && lb_polygon_defined(bc, k + 0x1b) && lb_polygon_defined(bc, k + 0x1c); }
void lc_undefine(LbClass *bc, int slot) { int k = LC_K(slot); lb_dealloc(bc, k); lb_dealloc(bc, k + 1); lb_dealloc(bc, k + 0x1b); lb_dealloc(bc, k + 0x1c); }

/* ---- the edits */
static int32_t prov(McamFile *f) { return LC_PROV + f->ls_next++; }
struct McLsGrp *lc_touch_group(McamFile *f, int32_t gid) {
    for (int i = 0; i < f->nlsg; i++) if (f->lsg[i].gid == gid) return &f->lsg[i];
    f->lsg = realloc(f->lsg, sizeof *f->lsg * (size_t)(f->nlsg + 1));
    struct McLsGrp *g = &f->lsg[f->nlsg++]; memset(g, 0, sizeof *g); g->gid = gid;
    const struct McGrpLathe *q = lc_group(f, gid); for (int s = 0; q && s < 6; s++) g->orig[s] = q->comp[s];
    return g;
}
static void touch_comp(McamFile *f, int32_t gid, int32_t idn, int st) {
    for (int i = 0; i < f->nlsc; i++) if (f->lsc[i].idn == idn) {
        if (st == 4 && f->lsc[i].st == 1) { memmove(f->lsc + i, f->lsc + i + 1, sizeof *f->lsc * (size_t)(f->nlsc - i - 1)); f->nlsc--; return; }   /* made and deleted here */
        if (st == 4 || (st == 2 && f->lsc[i].st == 3)) f->lsc[i].st = st;
        return;
    }
    f->lsc = realloc(f->lsc, sizeof *f->lsc * (size_t)(f->nlsc + 1)); f->lsc[f->nlsc++] = (struct McLsComp){ gid, idn, st };
}
static void md_add(McamFile *f, int32_t idn, const uint8_t *p) {
    f->mdrec = realloc(f->mdrec, sizeof *f->mdrec * (size_t)(f->nmdrec + 1));
    struct McMdRec *r = &f->mdrec[f->nmdrec++]; r->sub = 12; r->idn = idn; r->n = LC_PARAMS; r->body = malloc(LC_PARAMS); memcpy(r->body, p, LC_PARAMS);
}
static void link_set(McamFile *f, int32_t gid, int32_t idn, int at, int32_t v) {
    struct McMdRec *r = comp_md(f, idn); int o = r ? link_off(r, at) : -1; if (o < 0 || r32(r->body + o) == v) return;
    w32(r->body + o, v); touch_comp(f, gid, idn, 3);
}
int32_t lc_add_comp(McamFile *f, int32_t gid, int32_t parent, const uint8_t *p) {
    struct McMdRec *pr = comp_md(f, parent); const struct McMdRec *m = mach_rec(f, gid); if (!pr || !m) return 0;
    uint8_t b[LC_PARAMS]; memcpy(b, p, LC_PARAMS);
    int32_t id = prov(f), ch = link_get(pr, P_CHILD);    /* the parent's children become the new one's */
    w32(b + P_OWN, id); w32(b + P_NEXT, 0); w32(b + P_PREV, 0); w32(b + P_CHILD, ch); w32(b + P_MACH, m->idn);
    md_add(f, id, b); touch_comp(f, gid, id, 1);
    link_set(f, gid, parent, P_CHILD, id);
    return id;
}
void lc_set_comp(McamFile *f, int32_t gid, int32_t idn, const uint8_t *p) {
    struct McMdRec *r = md(f, 12, idn); if (!r || r->n < LC_PARAMS) return;
    uint8_t l[0x14]; memcpy(l, r->body + P_OWN, 0x14); memcpy(r->body, p, LC_PARAMS); memcpy(r->body + P_OWN, l, 0x14);
    touch_comp(f, gid, idn, 2);
}
/* CCNCMachine::DeleteComponent 0x180054910 (DeleteLatheTCAComponent 0x1800551e0: param_2 0): the component out of the tree, its children in its place */
void lc_del_comp(McamFile *f, int32_t gid, int32_t idn) {
    struct McMdRec *r = comp_md(f, idn); if (!r) return;
    int32_t nx = link_get(r, P_NEXT), pv = link_get(r, P_PREV), ch = link_get(r, P_CHILD), par = 0;
    for (int i = 0; i < f->nmdrec; i++) if ((f->mdrec[i].sub == 12 || MDEF_CLASSENT_SUB(f->mdrec[i].sub)) && link_get(&f->mdrec[i], P_CHILD) == idn) par = f->mdrec[i].idn;
    int32_t first = ch ? ch : nx, last = ch;
    for (int hop = 0; last && hop < 512; hop++) { int32_t q = link_get(comp_md(f, last), P_NEXT); if (!q) break; last = q; }
    if (pv) link_set(f, gid, pv, P_NEXT, first); else if (par) link_set(f, gid, par, P_CHILD, first);
    if (ch) { link_set(f, gid, ch, P_PREV, pv); link_set(f, gid, last, P_NEXT, nx); }
    if (nx) link_set(f, gid, nx, P_PREV, ch ? last : pv);
    touch_comp(f, gid, idn, 4);
    for (int i = 0; i < f->nmdrec; i++) if (&f->mdrec[i] == r) { free(f->mdrec[i].body); memmove(f->mdrec + i, f->mdrec + i + 1, sizeof *f->mdrec * (size_t)(f->nmdrec - i - 1)); f->nmdrec--; break; }
}
static void lb_put(McamFile *f, int32_t idn, uint8_t *rec, uint32_t n) {   /* takes REC */
    f->lbdry = realloc(f->lbdry, sizeof *f->lbdry * (size_t)(f->nlbdry + 1));
    f->lbdry[f->nlbdry++] = (struct McLbdry){ idn, rec, n };
}
static void lb_drop(McamFile *f, int32_t idn) {
    for (int i = 0; i < f->nlbdry; i++) if (f->lbdry[i].idn == idn) { free(f->lbdry[i].rec); memmove(f->lbdry + i, f->lbdry + i + 1, sizeof *f->lbdry * (size_t)(f->nlbdry - i - 1)); f->nlbdry--; return; }
}
static int op_is_lathe(int c) { return (unsigned)(c - 0x3c) <= 0xc || (unsigned)(c - 0xc9) <= 0x23; }   /* mccore op_is_lathe 0x1800c6060 */
int lc_save_bdrys(McamFile *f, int32_t gid, LbClass *bc) {
    static const int OFF[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };
    struct McGrpLathe *q = lc_group(f, gid); if (!q) return 0;
    lc_touch_group(f, gid);
    for (int s = 0; s < 6; s++) {                        /* SaveComponentsToDb: the group's six */
        if (q->comp[s]) lb_drop(f, q->comp[s]);          /* (an undefined polygon leaves its record in Mastercam's database with no reference: ours drops it) */
        q->comp[s] = 0;
        uint32_t n = 0; uint8_t *b = lmisc_lbdry_body(bc, LC_K(s), 0x7fffffff, &n);
        if (b) { q->comp[s] = prov(f); lb_put(f, q->comp[s], b, n); }
        w32(LC_G(q, 0x16ac + 8 * s), q->comp[s]);
    }
    int changed = 0;
    for (int i = 0; i < f->nops; i++) {
        Op *o = &f->ops[i]; if (!op_is_lathe(o->opcode) || !o->raw || o->raw_n < 0x68 + 0xb88) continue;
        int32_t g = r32(o->raw + 0x2f4); const struct McGrpLathe *og = lc_group(f, g);
        while (og && og->parent) og = lc_group(f, og->parent);
        if (!og || og->id != gid) continue;              /* GetOpsInGroup(group, 1) */
        int hit = 0;
        for (int s = 0; s < 6; s++) {                    /* a defined polygon: the copy replaced, valid byte 0, the op's +0xb3b = 0 */
            uint32_t n = 0; uint8_t *b = lmisc_lbdry_body(bc, LC_K(s), o->id, &n); if (!b) continue;
            b[5] = 0;
            int32_t old = r32(o->raw + 0x68 + OFF[s]), id = prov(f); if (old) lb_drop(f, old);
            lb_put(f, id, b, n); w32(o->raw + 0x68 + OFF[s], id); o->raw[0x68 + 0xb3b] = 0; hit = 1;
            int e = 0; while (e < f->nlso && !(f->lso[e].op == o->id && f->lso[e].slot == s)) e++;
            if (e == f->nlso) { f->lso = realloc(f->lso, sizeof *f->lso * (size_t)(f->nlso + 1)); f->lso[f->nlso++] = (struct McLsOp){ o->id, s, old, id }; } else f->lso[e].idn = id;
        }
        (void)hit; changed++;
    }
    return changed;
}

/* ---- the project file */
static void hex(FILE *o, const char *tag, const uint8_t *b, size_t n) { for (size_t k = 0; k < n; k += 400) { fprintf(o, "LSH %s ", tag); for (size_t j = k; j < k + 400 && j < n; j++) fprintf(o, "%02x", b[j]); fputc('\n', o); } }
void lc_project_write(const McamFile *f, FILE *o) {
    if (!f->nlsg && !f->nlsc) return;
    fprintf(o, "LSNEXT %d\n", f->ls_next);
    for (int i = 0; i < f->nlsc; i++) {
        const struct McMdRec *r = comp_md(f, f->lsc[i].idn);
        fprintf(o, "LSCOMP %d %d %d\n", f->lsc[i].gid, f->lsc[i].idn, f->lsc[i].st); if (r) hex(o, "c", r->body, r->n);
    }
    for (int i = 0; i < f->nlsg; i++) {
        const struct McLsGrp *g = &f->lsg[i]; const struct McGrpLathe *q = lc_group(f, g->gid); if (!q) continue;
        fprintf(o, "LSGRP %d %d %d %d %d\n", g->gid, g->plane, q->ls_fit, q->ls_disp, q->ls_shape); hex(o, "g", q->ls, sizeof q->ls); hex(o, "p", q->ls_gv, sizeof q->ls_gv);
        for (int s = 0; s < 6; s++) for (int j = 0; q->comp[s] >= LC_PROV && j < f->nlbdry; j++) if (f->lbdry[j].idn == q->comp[s]) { fprintf(o, "LSBDRY %d\n", q->comp[s]); hex(o, "b", f->lbdry[j].rec, f->lbdry[j].n); }
    }
    for (int i = 0; i < f->nlso; i++) {
        fprintf(o, "LSOP %d %d %d\n", f->lso[i].op, f->lso[i].slot, f->lso[i].idn);
        for (int j = 0; j < f->nlbdry; j++) if (f->lbdry[j].idn == f->lso[i].idn) { fprintf(o, "LSBDRY %d\n", f->lso[i].idn); hex(o, "b", f->lbdry[j].rec, f->lbdry[j].n); }
    }
}
int lc_project_line(McamFile *f, const char *line) {
    static const int OFF[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };
    static int32_t cur_comp, cur_grp, cur_bd; static size_t at; static int in_grp;
    int a, b, c, d, e;
    if (!strncmp(line, "LSNEXT ", 7)) { f->ls_next = atoi(line + 7); return 1; }
    if (sscanf(line, "LSCOMP %d %d %d", &a, &b, &c) == 3) {
        cur_comp = b; at = 0; in_grp = 0;
        if (c == 4) { const struct McMdRec *del = comp_md(f, b); for (int i = 0; del && i < f->nmdrec; i++) if (&f->mdrec[i] == del) { free(f->mdrec[i].body); memmove(f->mdrec + i, f->mdrec + i + 1, sizeof *f->mdrec * (size_t)(f->nmdrec - i - 1)); f->nmdrec--; break; } }
        else if (c == 1 && !md(f, 12, b)) { uint8_t z[LC_PARAMS] = { 0 }; md_add(f, b, z); }
        f->lsc = realloc(f->lsc, sizeof *f->lsc * (size_t)(f->nlsc + 1)); f->lsc[f->nlsc++] = (struct McLsComp){ a, b, c };
        return 1;
    }
    if (sscanf(line, "LSGRP %d %d %d %d %d", &a, &b, &c, &d, &e) == 5) {
        cur_grp = a; at = 0; in_grp = 1; struct McGrpLathe *q = lc_group(f, a); if (!q) return 1;
        lc_touch_group(f, a)->plane = b; q->ls_fit = (uint8_t)c; q->ls_disp = (uint8_t)d; q->ls_shape = e; return 1;
    }
    if (sscanf(line, "LSOP %d %d %d", &a, &b, &c) == 3) {
        for (int i = 0; b >= 0 && b < 6 && i < f->nops; i++) if (f->ops[i].id == a && f->ops[i].raw && f->ops[i].raw_n >= 0x68 + 0xb88) {
            int32_t old = r32(f->ops[i].raw + 0x68 + OFF[b]); w32(f->ops[i].raw + 0x68 + OFF[b], c); f->ops[i].raw[0x68 + 0xb3b] = 0;
            f->lso = realloc(f->lso, sizeof *f->lso * (size_t)(f->nlso + 1)); f->lso[f->nlso++] = (struct McLsOp){ a, b, old, c };
        }
        return 1;
    }
    if (sscanf(line, "LSBDRY %d", &a) == 1) { cur_bd = a; at = 0; lb_put(f, a, NULL, 0); return 1; }
    if (!strncmp(line, "LSH ", 4) && line[4] && line[5] == ' ') {
        char t = line[4]; uint8_t *dst = NULL; size_t max = 0; struct McGrpLathe *q = in_grp ? lc_group(f, cur_grp) : NULL;
        static char last; if (t != last) at = 0; last = t;
        if (t == 'c') { struct McMdRec *r = comp_md(f, cur_comp); if (r) { dst = r->body; max = r->n; } }
        else if (t == 'g' && q) { dst = q->ls; max = sizeof q->ls; }
        else if (t == 'p' && q) { dst = q->ls_gv; max = sizeof q->ls_gv; }
        struct McLbdry *bd = NULL;
        if (t == 'b') { for (int i = 0; i < f->nlbdry; i++) if (f->lbdry[i].idn == cur_bd) bd = &f->lbdry[i]; if (bd) { bd->rec = realloc(bd->rec, at + 400); dst = bd->rec; max = at + 400; } }
        for (const char *h = line + 6; dst && at < max && h[0] && h[1] && h[0] != '\n' && h[0] != '\r'; h += 2) { unsigned v; if (sscanf(h, "%2x", &v) != 1) break; dst[at++] = (uint8_t)v; }
        if (bd) bd->n = (uint32_t)at;
        if (t == 'g' && q) { for (int s = 0; s < 6; s++) q->comp[s] = r32(LC_G(q, 0x16ac + 8 * s)); q->g1709 = *LC_G(q, 0x1709); q->g1720 = rd(LC_G(q, 0x1720)); q->g1778 = rd(LC_G(q, 0x1778)); }
        return 1;
    }
    return 0;
}
