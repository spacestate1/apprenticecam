/* The Chaining Options' mask dialogs (formats/chaining.md "Entity / colour / level masks", 2026-11-30, branch chain-masks).
 *
 * Decompiles: decomp/chain_masks/range_64d_65c.c (mccore 0x18064d900-0x18065c800: CSelMaskColorDlg, the CBitmapListBox family, CSelMaskLevelDlg,
 * get_current_sel_mask / FUN_1806577c0), decomp/mccore_chain_feat_opts.c (CEntMaskDlg FUN_1801f8b80 .. FUN_1801f9650, the CChainOptions button
 * handlers FUN_1801f9290 / FUN_1801f9390 / FUN_1801f9540), decomp/chain_masks/handlers.asm (the one-line handlers objdump'ed), message maps
 * decomp/chain_masks/maps.txt / maps2.txt (CEntMaskDlg 0x180d2a430, CSelMaskColorDlg 0x180d8ee70, CSelMaskLevelDlg 0x180d94f00, CBitmapListBox
 * 0x180d94870: ON_CONTROL_REFLECT(LBN_SELCHANGE) = FUN_180659600 - the derived list maps hold nothing else). Templates: mccoreres dialogs 6466 /
 * 1066 / 6459 (exports/mccoreres_dialogs.tsv), the entity names mccoreres strings 4116-4139.
 *
 * The CChainOptions buttons 596 Entity / 25114 Color / 25261 Level (FUN_1801f9390 / FUN_1801f9290 / FUN_1801f9540): construct the dialog, give
 * it the options' mask (CChainOptions +0x4138: FUN_1801f99d0 / FUN_18064e200 / FUN_18065bdb0 = operator=), DoModal, and on IDOK take the
 * result back (FUN_1801f9120: the type word +0xc only; FUN_18064dde0: the 256 colour bytes; FUN_18065b9d0: +10 and the level list).
 */
#include "core_ui.h"
#include <stdlib.h>
#include <string.h>

ChainMaskDlg *cmask_dlg;
int cmask_pick_nomask;
/* CBitmapListBox's anchor for Shift clicks: DAT_181305304, .data -1 (decomp/chain_masks/maps2.txt), written by FUN_180659600 only - one
   for every list box, kept between dialogs */
static int cm_anchor = -1;

/* the Entity Mask list (FUN_180658690, l.7126-7188): the items in this order, each its mccoreres string; how CEntMaskDlg's DDX
   (FUN_180659de0, decomp/chain_masks/ddx_ent.c) maps it: a type bit of +0xc (read and written), or a sub-type byte (+0x10..+0x1f) whose
   check also ORs a group bit into +0xc (never clears it) */
static const struct { int sid; const char *txt; unsigned bit; int sub; unsigned grp; } CM_ENT[] = {
    { 4116, "Points", 1, -1, 0 }, { 4117, "Lines", 2, -1, 0 }, { 4118, "Arcs", 4, -1, 0 }, { 4119, "Solids", 0x10000, -1, 0 },
    { 4120, "Parametric Splines", 8, -1, 0 }, { 4121, "NURBS Curves", 0x80, -1, 0 },
    { 4122, "NURBS Surfaces", 0, 0x10, 0x100 }, { 4123, "Parametric Surfaces", 0, 0x11, 0x100 }, { 4124, "Ruled/Lofted Surfaces", 0, 0x12, 0x100 },
    { 4125, "Draft Surfaces", 0, 0x13, 0x100 }, { 4126, "Fillet Surfaces", 0, 0x14, 0x100 }, { 4127, "Revolved Surfaces", 0, 0x15, 0x100 },
    { 4128, "Offset Surfaces", 0, 0x16, 0x100 }, { 4130, "Base Surfaces", 0, 0x17, 0x100 }, { 4131, "Trimmed Surfaces", 0, 0x18, 0x100 },
    { 4133, "Notes", 0, 0x1c, 0x10 }, { 4134, "Labels", 0, 0x1b, 0x10 }, { 4135, "Witness Lines", 0, 0x19, 0x20 }, { 4136, "Leaders", 0, 0x1a, 0x20 },
    { 4137, "Dimensions", 0, 0x1d, 0x40 }, { 4138, "Hatches", 0, 0x1e, 0x1000 }, { 4139, "Copious", 0, 0x1f, 0x800 },
};
#define CM_NENT ((int)(sizeof CM_ENT / sizeof CM_ENT[0]))

static void cm_add(ChainMaskDlg *d, int v, int chk, int en) {   /* FUN_180658970 / FUN_180659030 / FUN_180658a90: append to +0xd8 / +0x100 (/ +0x178) */
    if (d->n == d->cap) { d->cap = d->cap ? d->cap * 2 : 32; d->val = realloc(d->val, d->cap * sizeof *d->val);
        d->chk = realloc(d->chk, d->cap); d->en = realloc(d->en, d->cap); }
    d->val[d->n] = v; d->chk[d->n] = (unsigned char)chk; d->en[d->n] = (unsigned char)en; d->n++;
}
static int cm_ent_i(int sid) { for (int k = 0; k < CM_NENT; k++) if (CM_ENT[k].sid == sid) return k; return -1; }

/* DDX between the list and the dialog's mask: rd = 0 mask -> checks, 1 checks -> mask */
static void cm_ddx(ChainMaskDlg *d, int rd) {
    CamSelMask *m = &d->m;
    int none = 1; for (int i = 0; i < d->n; i++) if (d->chk[i]) none = 0;
    if (d->kind == CMASK_ENT) {                  /* FUN_180659de0 (decomp/chain_masks/ddx_ent.c): the 'all unchecked' test is taken first */
        for (int i = 0; i < d->n; i++) {
            int k = cm_ent_i(d->val[i]); if (k < 0) continue;
            if (CM_ENT[k].bit) {
                if (!rd) d->chk[i] = (m->types & CM_ENT[k].bit) != 0;
                else if (d->chk[i]) m->types |= CM_ENT[k].bit; else m->types &= ~CM_ENT[k].bit;
            } else {
                if (!rd) d->chk[i] = m->sub[CM_ENT[k].sub - 0x10];
                else { m->sub[CM_ENT[k].sub - 0x10] = d->chk[i]; if (d->chk[i]) m->types |= CM_ENT[k].grp; }   /* never cleared */
            }
        }
        if (rd && m->on == 1 && none) m->on = 0;
    } else if (d->kind == CMASK_COL) {           /* FUN_180659ca0 (l.8037-8097): colour byte +0x20 + the item's colour */
        for (int i = 0; i < d->n; i++) { unsigned char c = (unsigned char)d->val[i]; if (!rd) d->chk[i] = m->col[c]; else m->col[c] = d->chk[i]; }
        if (rd) { none = 1; for (int i = 0; i < d->n; i++) if (d->chk[i]) none = 0; if (m->col_on == 1 && none) m->col_on = 0; }
    } else {                                     /* FUN_18065acf0 (l.8792-8890): the item's level in the LevelMask */
        if (!rd) for (int i = 0; i < d->n; i++) d->chk[i] = (unsigned char)cam_selmask_has_lev(m, d->val[i]);
        else { m->nlev = 0; for (int i = 0; i < d->n; i++) if (d->chk[i]) cam_selmask_add_lev(m, d->val[i]); }
        none = 1; for (int i = 0; i < d->n; i++) if (d->chk[i]) none = 0;
        if (rd && m->lev_on == 1 && none) m->lev_on = 0;
    }
}

void cmask_free(ChainMaskDlg *d) { free(d->val); free(d->chk); free(d->en); d->val = NULL; d->chk = d->en = NULL; d->n = d->cap = 0; if (cmask_dlg == d) cmask_dlg = NULL; }

/* the colours / levels the database holds (FUN_18064db60 l.100-218 / FUN_18065b780 l.9309-9417): get_ent(.., 1, 0x1f1fff, ..) over
   every entity, each value once, sorted ascending; here every entity of F.ents (not the deleted, not the solid-edge curves) and the part
   solids (their SOLID_ID records) */
static int cm_vals(int lev, int *out) {
    int n = 0;
#define CMV(V) do { int v_ = (V), s_ = 0; for (int j = 0; j < n; j++) if (out[j] == v_) { s_ = 1; break; } if (!s_ && n < 4096) out[n++] = v_; } while (0)
    for (int e = 0; e < F.nents; e++) { const Ent *en = &F.ents[e]; if (!en->type || en->gen) continue; CMV(lev ? en->level : en->color); }
    for (int s = 0; s < F.nsolids; s++) CMV(lev ? F.solids[s].level : F.solids[s].color);
#undef CMV
    for (int i = 0; i < n; i++) for (int j = i; j < n; j++) if (out[j] < out[i]) { int t = out[i]; out[i] = out[j]; out[j] = t; }
    return n;
}

void cmask_open(ChainMaskDlg *d, int kind, const ChainOpts *o) {
    memset(d, 0, sizeof *d); d->kind = kind;
    d->m = o->mask;                              /* FUN_1801f99d0 / FUN_18064e200 / FUN_18065bdb0: operator= from CChainOptions +0x4138 */
    if (kind == CMASK_ENT) {
        /* OnInitDialog FUN_1801f9500 -> FUN_1801f8e10 (decomp/chain_masks/dis1.txt): FUN_180658690(list, the mask, a cleared mask) - the
           second mask is the +0x100 array (drawn as present: black text and the green-mapped check images), so every item here is drawn
           in the grey look; then FUN_1801f9e00(.., 0) = the checks from the mask */
        for (int k = 0; k < CM_NENT; k++) cm_add(d, CM_ENT[k].sid, 0, 0);
    } else {
        /* OnInitDialog FUN_18064df00 / FUN_18065baa0: the database's colours (FUN_180659030(list, c, 0): +0x100 = 1) / levels
           (FUN_180658a90(list, l, 1, 1)), then the checks from the mask (FUN_18064e3c0 / FUN_18065be00(.., 0)) */
        int *v = malloc(4096 * sizeof *v), n = cm_vals(kind == CMASK_LEV, v);
        for (int i = 0; i < n; i++) cm_add(d, v[i], kind == CMASK_LEV, 1);
        free(v);
    }
    cm_ddx(d, 0);
    cmask_dlg = d;
}

/* CBitmapListBox LBN_SELCHANGE (FUN_180659600, l.7692-7889): a plain click flips the item and clears every other; Ctrl flips the item
   alone; Shift with an anchor (DAT_181305304 != -1) sets the range anchor .. item: all checked -> all cleared, else the anchor's state
   (all clear -> checked); the anchor becomes the item */
void cmask_click(ChainMaskDlg *d, int i, int ctrl, int shift) {
    if (i < 0 || i >= d->n) return;
    if (!shift || cm_anchor == -1) {
        d->chk[i] = !d->chk[i];
        if (!ctrl) for (int j = 0; j < d->n; j++) if (j != i) d->chk[j] = 0;
    } else {
        int a = cm_anchor < d->n ? cm_anchor : d->n - 1;   /* (Mastercam: an anchor past the list fails its bounds check - Ordinal_2300) */
        int lo = a < i ? a : i, hi = a < i ? i : a, all = 1, clr = 1;
        for (int j = lo; j <= hi; j++) { if (d->chk[j]) clr = 0; else all = 0; }
        unsigned char v = all ? 0 : clr ? 1 : d->chk[a];
        for (int j = lo; j <= hi; j++) d->chk[j] = v;
    }
    cm_anchor = i;
}
void cmask_all(ChainMaskDlg *d, int on) { for (int i = 0; i < d->n; i++) d->chk[i] = (unsigned char)(on != 0); }   /* FUN_180659a60 */
/* Same as ... (Color 739 FUN_18064dfb0 l.327-375 / Level 737 FUN_18065bb80 l.9493-9535): select_ent with an empty prompt, mask 0x1f1fff, the
   dialog suspended (the Color one clears in_chaining around the pick, the Level one does not); a pick: the list read into the mask, its colours
   cleared / its level list emptied, the checks redrawn from it, then the item of the entity's colour / level flipped (FUN_180659c20 /
   FUN_180659b90 -> FUN_180659ad0) */
void cmask_same(ChainMaskDlg *d, int e) {
    if (e < 0 || e >= F.nents || !F.ents[e].type || d->kind == CMASK_ENT) return;
    cm_ddx(d, 1);
    if (d->kind == CMASK_COL) memset(d->m.col, 0, sizeof d->m.col); else d->m.nlev = 0;
    cm_ddx(d, 0);
    int v = d->kind == CMASK_COL ? F.ents[e].color : F.ents[e].level;
    for (int i = d->n - 1; i >= 0; i--) if (d->kind == CMASK_COL ? (unsigned char)d->val[i] == (unsigned char)v : d->val[i] == v) d->chk[i] = !d->chk[i];
}
void cmask_invert(ChainMaskDlg *d) { if (d->kind == CMASK_LEV) d->m.inv = !d->m.inv; }   /* 742: +0x26ba (= mask +10) flipped, bitmap 5743 + it (FUN_18065bce0) */
void cmask_ok(ChainMaskDlg *d, ChainOpts *o) {
    cm_ddx(d, 1);                                /* FUN_1801f9650 / FUN_18064df80 / FUN_18065bb30 */
    if (d->kind == CMASK_ENT) o->mask.types = d->m.types;                          /* FUN_1801f9120: +0xc only */
    else if (d->kind == CMASK_COL) memcpy(o->mask.col, d->m.col, sizeof o->mask.col);   /* FUN_18064dde0: +0x20 .. +0x11f */
    else { o->mask.inv = d->m.inv; o->mask.nlev = d->m.nlev; memcpy(o->mask.lev, d->m.lev, d->m.nlev * sizeof(int)); }   /* FUN_18065b9d0 */
}
void cmask_text(const ChainMaskDlg *d, int i, char *buf, int n) {
    if (i < 0 || i >= d->n) { buf[0] = 0; return; }
    if (d->kind == CMASK_ENT) { int k = cm_ent_i(d->val[i]); snprintf(buf, n, "%s", k >= 0 ? CM_ENT[k].txt : ""); }
    else if (d->kind == CMASK_COL) snprintf(buf, n, "%d", d->val[i]);   /* FUN_180659030: "%d" (.rdata 0x180cff77c) */
    else {                                       /* FUN_180658a90: "%d\t%s" with get_levname (" " when the level has no name) */
        struct McLevel *l = mcam_level(&F, d->val[i]);
        snprintf(buf, n, "%d\t%s", d->val[i], l && l->name[0] ? l->name : " ");
    }
}
