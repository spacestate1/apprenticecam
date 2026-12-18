/* lathe_opcmp.c - see lathe_opcmp.h. Ported from mccore memcmp_op 0x1800c2060 (decomp/mccore_edit_operation_rule.c, param_3 = 1, param_4 = 0) and
 * mclathe FUN_1800c3bb0 (LatheOpCompare.cpp; decomp/mclathe_all.c) with its three parts FUN_1800c52c0 (tool), FUN_1800c4430 (feeds) and
 * FUN_1800c4d50 (speeds), in the order edit_lathe_operation 0x1801c7480 uses them after the sheet's OK:
 *   changed = memcmp_op(old, new, 1, 0) != 0, or the comments (op +6) differ, or the three values op +0xba5 / +0xbad / +0xbb5 do (asm 0x1801c83bc ..
 *   0x1801c8405); not changed -> no rewrite_ent_assoc. Changed -> the whole op is written; FUN_1800c3bb0's first flag -> op +0x94 = 1, +0x97 = 0
 *   (asm 0x1801c88e9 .. 0x1801c8918), its second -> FUN_1800ad6d0 (the op's NCI patched in place) and +0x97 = 0, its third -> +0x97 = 0 alone.
 * The second flag (only the tool number / offset / station, a feed or a speed differs in a way the NCI can be patched for) is LOC_DIRTY here: the lathe
 * NCI patch FUN_1800ad6d0 is NOT PORTED. So the two are not told apart below. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_opcmp.h"
#include "lathe_axis.h"
#include "mcam_saveops.h"

#define RO 0x68
#define OPN 0x28d0
static double gd(const uint8_t *p, int o) { double v; memcpy(&v, p + o, 8); return v; }
static int gi(const uint8_t *p, int o) { int32_t v; memcpy(&v, p + o, 4); return v; }
static int gs(const uint8_t *p, int o) { int16_t v; memcpy(&v, p + o, 2); return v; }
static int is_lathe_misc(int c) { return (c >= 0xd6 && c <= 0xdb) || c == 0xe2; }         /* op_is_lathe_misc 0x1800c6090 */
static int is_mt_misc(int c) { return c >= 0xe6 && c <= 0xec; }                           /* op_is_mt_misc 0x1800c6540 */
static void z2(uint8_t *a, uint8_t *b, int o, int n) { memset(a + o, 0, (size_t)n); memset(b + o, 0, (size_t)n); }
static void near_(uint8_t *a, const uint8_t *b, int o, double tol) { if (fabs(gd(a, o) - gd(b, o)) < tol) memcpy(a + o, b + o, 8); }
static void near2(uint8_t *a, const uint8_t *b, int o, double tol) {                      /* p2Equal */
    if (hypot(gd(a, o) - gd(b, o), gd(a, o + 8) - gd(b, o + 8)) < tol) memcpy(a + o, b + o, 16); }
static void cut0(uint8_t *s, int n) { uint8_t *e = memchr(s, 0, (size_t)n); if (e) memset(e, 0, (size_t)(s + n - e)); }
static void refpt(uint8_t *a) {
    uint32_t f; memcpy(&f, a + 0x2b0, 4);
    if (!a[0x150]) { memset(a + 0x158, 0, 24); f &= ~0xfu; }
    if (!a[0x292]) { memset(a + 0x298, 0, 24); f &= ~0xf0u; }
    memcpy(a + 0x2b0, &f, 4);
}
/* memcmp_op(A, B, 1, 0) != 0; A0 / B0 stay as they are */
static int op_differs(const McamFile *f, const uint8_t *a0, const uint8_t *b0, double tol) {
    uint8_t *a = malloc(2 * OPN), *b = a + OPN; memcpy(a, a0, OPN); memcpy(b, b0, OPN);
    int c = gs(a, 4);
    static const struct { short o, n; } IGN[] = { { 0x94, 4 }, { 0xd8, 1 }, { 0xe0, 1 }, { 0xe4, 4 }, { 0xe8, 1 }, { 0xf0, 2 }, { 0xf3, 1 }, { 0xf5, 1 },   /* (+0xf4, the page index: only for an op that is not a lathe one, asm 0x1800c2334) */
        { 0x6b2, 2 }, { 0x762, 2 }, { 0xba5, 24 }, { 0xb3a, 1 } };
    for (unsigned k = 0; k < sizeof IGN / sizeof *IGN; k++) memcpy(a + IGN[k].o, b + IGN[k].o, (size_t)IGN[k].n);
    refpt(a); refpt(b);
    if (hypot(hypot(gd(a, 0x5c0) - gd(b, 0x5c0), gd(a, 0x5c8) - gd(b, 0x5c8)), gd(a, 0x5d0) - gd(b, 0x5d0)) < tol) memcpy(a + 0x5c0, b + 0x5c0, 24);
    z2(a, b, 0x3ae, 0x104);
    z2(a, b, 6, 0x78);
    if (gi(a, 0x11bc) != gi(b, 0x11bc) && (!la_mdrec(f, 0x1a, gi(a, 0x11bc)) || !la_mdrec(f, 0x1a, gi(b, 0x11bc)))) memcpy(a + 0x11bc, b + 0x11bc, 4);   /* get_assoc_ent_ent_idn */
    for (int o = 0x4c0; o <= 0x4e0; o += 8) near_(a, b, o, tol);
    near2(a, b, 0x4e8, tol); near2(a, b, 0x508, tol); near2(a, b, 0x4f8, tol);
    if (c != 0x43) z2(a, b, 0xb80, 1);
    if ((c == 0x3e || c == 0xd0 || c == 0xd4) && gs(a, 0x11d8)) memcpy(a + 0x11f8, b + 0x11f8, 16);
    if (c == 0xc9) z2(a, b, 0x570, 0xb0);
    if (c == 0x42) near_(a, b, 0x13b8, tol);
    cut0(a + 0x336, 0x78); cut0(b + 0x336, 0x78);                                         /* the two names up to their NUL */
    int d = memcmp(a, b, OPN) != 0;
    free(a); return d;
}

static int dfeed(const uint8_t *a, const uint8_t *b, int o) { return fabs(gd(a, o) - gd(b, o)) > 1e-12; }
/* FUN_1800c42f0: the lead-in / lead-out blocks L1 / L2 - their own feeds do not matter with the lead feed off ('S' = the cut feed); 0 = dirty */
static int lead_feeds(uint8_t *a, uint8_t *b, int l1, int l2) {
    if (a[0x888] != b[0x888] || a[l1 + 0x38] != b[l1 + 0x38] || a[l1 + 0x39] != b[l1 + 0x39]) return 0;
    for (int k = 0; k < 2 && a[0x888]; k++) {
        int l = k ? l2 : l1;
        if (!a[l + 0x38] && !a[l + 0x39]) continue;
        if (a[l + 0x58] != b[l + 0x58]) return 0;
        if (a[l + 0x58] != 'S' && (gd(a, l + 0x50) != gd(b, l + 0x50) || dfeed(a, b, 0x310))) return 0;
    }
    z2(a, b, l1 + 0x50, 9); z2(a, b, l2 + 0x50, 9);
    return 1;
}
/* FUN_1800c3bb0(old, new): 1 = its first or second flag, 0 = neither */
static int op_dirty_change(const McamFile *f, const uint8_t *a0, const uint8_t *b0, double tol) {
    uint8_t *a = malloc(2 * OPN), *b = a + OPN; memcpy(a, a0, OPN); memcpy(b, b0, OPN);
    int c = gs(a, 4), d = 0;
    if (c != gs(b, 4)) { free(a); return 1; }
    /* FUN_1800c52c0: the tool - its slot, its numbers; Finish: the back offset (op +0x14e0 with +0x14e4) */
    if (gi(a, 0x544) != gi(b, 0x544) || gi(a, 0x2e0) != gi(b, 0x2e0) || gi(a, 0x53c) != gi(b, 0x53c) || gi(a, 0x30c) != gi(b, 0x30c)) d = 1;
    if (c == 0x3d && (a[0x14e4] != b[0x14e4] || (a[0x14e4] && gi(a, 0x14e0) != gi(b, 0x14e0)))) d = 1;
    int notool = is_lathe_misc(c) || is_mt_misc(c);                                       /* op_is_notool: the two functions below return at once */
    if (!d && !notool) {
        /* FUN_1800c4430: the feeds */
        if (c != 0x3d && c != 0xd8 && c != 0xdc && c != 0xe0 && c != 0xe1 && dfeed(a, b, 0x310)) d = 1;
        if (c == 0x3c || c == 0x42) d |= !lead_feeds(a, b, 0x1218, 0x12b8);
        if (c == 0x43) {
            d |= !lead_feeds(a, b, 0x1270, 0x1310);
            if (gd(a, 0x15b0) < 1e-12 && gd(b, 0x15b0) < 1e-12) { z2(a, b, 0x15b0, 0xa); z2(a, b, 0x15c0, 0xd); }   /* no second radius: its feed and speed do not matter */
            else if (a[0x15b8] && b[0x15b8] && !dfeed(a, b, 0x15b0) && !dfeed(a, b, 0x15c0)) { memcpy(a + 0x15b0, b + 0x15b0, 8); memcpy(a + 0x15c0, b + 0x15c0, 8); }
        }
        if ((c == 0x3e || c == 0x44 || c == 0xd0) && a[0x1430] && b[0x1430]) d |= !lead_feeds(a, b, 0x1468, 0x1508);
        if (c == 0x3c && !a[0x1378] && !dfeed(a, b, 0x318)) memcpy(a + 0x318, b + 0x318, 8);
        if (c == 0x42 && a[0x139a] && !dfeed(a, b, 0x13a0)) memcpy(a + 0x13a0, b + 0x13a0, 8);
        if (c == 0x3e || c == 0x44) {
            if (a[0x1430] && a[0x15d0] && !dfeed(a, b, 0x15d8)) memcpy(a + 0x15d8, b + 0x15d8, 8);
            if (a[0x1310] && a[0x13f0] && !dfeed(a, b, 0x13f8)) memcpy(a + 0x13f8, b + 0x13f8, 8);
        }
        if ((c == 0x3e || c == 0x44 || c == 0xd0) && !a[0x11c0] && !dfeed(a, b, 0x11c8)) memcpy(a + 0x11c8, b + 0x11c8, 8);
        /* FUN_1800c4d50: the speeds (what it does not look at is compared below) */
        if (c != 0xd8 && c != 0xdc && gi(a, 0x548) != gi(b, 0x548)) d = 1;
        if (c != 0xd8 && c != 0xdc && (gi(a, 0x328) != gi(b, 0x328) || a[0x32d] != b[0x32d])) d = 1;
    }
    if (!d) {
        if (c == 0x40) memcpy(a + 0x1208, b + 0x1208, 8);
        if (memcmp(a + 0x780, b + 0x780, 0x80) || gs(a, 0x330) != gs(b, 0x330) || memcmp(a + 0xae8, b + 0xae8, 0x2a) || memcmp(a + 0xba5, b + 0xba5, 24)) d = 1;   /* the second flag */
        z2(a, b, 0x170, 0x104); z2(a, b, 0x930, 0x28); z2(a, b, 0xae8, 0x2a);             /* (op +0x170 and the comment: the third flag alone) */
        a[0xf4] = b[0xf4];
        if (is_lathe_misc(c) || is_mt_misc(c)) z2(a, b, 0x570, 0xb0);
        if (c == 0xc9) { z2(a, b, 0x570, 0xb0); z2(a, b, 0x568, 6); }
        if (c == 0xca) z2(a, b, 0x1288, 16);
        d |= op_differs(f, a, b, tol);
    }
    free(a); return d;
}

int lathe_op_compare(const McamFile *f, const uint8_t *old, const uint8_t *nw) {
    double tol = mc_systol_units(mcam_is_metric(f))->tol;
    uint8_t *a = malloc(OPN); memcpy(a, old + RO, OPN); const uint8_t *b = nw + RO;
    near_(a, b, 0x310, tol); near_(a, b, 0x318, tol);                                     /* the old copy's feeds, taken equal within the tolerance */
    int r = LOC_SAME;
    if (op_differs(f, a, b, tol) || strncmp((const char *)a + 6, (const char *)b + 6, 0x78) || memcmp(a + 0xba5, b + 0xba5, 24))
        r = op_dirty_change(f, a, b, tol) ? LOC_DIRTY : LOC_RECORD;
    free(a); return r;
}
