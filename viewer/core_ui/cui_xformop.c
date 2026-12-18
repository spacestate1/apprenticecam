/* cui_xformop.c - Toolpaths > Transform / Toolpath Transform (mcmill xform_toolpath_dialog @1801a2640 -> mccore xform_assoc @18014efb0): the sheet
 * (mcmillres 606 "Type and Methods" + 608 Translate / 612 Rotate), OK = a new Transform operation (opcode 4) over the chosen source operations and
 * its toolpath (bnci_section -> BnciXform, cam_xformop.c). Spec: formats/transform_toolpath.md 10. The op is a "made" raw op (Op.made: F.ops entry with
 * an OP_ID record, TpRef kind 23 per source; a source made in this session is named by CamParams.xf_uid).
 * What the engine refuses is greyed with the note under the pages (NOT DECODED / NOT PORTED): Source Geometry / Create new operations, Disable posting,
 * Subprogram, Assign new work offsets, Mirror by line / its plane, To plane, 3D delta.
 * Script: xfop (open), xtset:ID[=VALUE] (a control on the shown page), xtpage:0|1, xtsrc:N,N (tree rows), xtok, xtcancel, xtdump. */
#include "platform.h"
#include "core_ui.h"
#include "../cam_xformop.h"
#include "../nci_write.h"
#include "../mcam_saveops.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REC 0x2938u
#define PRMO 0x1228                       /* prm_xform in the record (op +0x11c0) */
#define PRMN 0x2b8
const LmTpl XF_TPL[] = {
#include "cui_xform_tpl.inc"
    { 0, 0, 0, 0, 0, 0, 0, NULL }
};
int show_xfop, xfop_page;                 /* page 0: 606, 1: the type's page */
static uint8_t prm[PRMN]; static char xf_cmt[0x78]; static unsigned char xf_src[1024]; static int xf_edit = -1;   /* the op's id being edited, -1 new */

static int gi16(int o) { int16_t v; memcpy(&v, prm + o, 2); return v; }
static void si16(int o, int v) { int16_t x = (int16_t)v; memcpy(prm + o, &x, 2); }
static double gdb(int o) { double v; memcpy(&v, prm + o, 8); return v; }
static void sdb(int o, double v) { memcpy(prm + o, &v, 8); }
static int camop_at(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
static int op_by_id(int id) { for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id) return i; return -1; }

/* init_operation_xform(prm, type, 0) @18004cdb0 (decomp/xformop/bncixform.c l.16): the type's defaults; its plane block = the active plane and origin */
static void init_prm(int type) {
    memset(prm, 0, sizeof prm); si16(0, type);
    int blk;
    if (type == 8) {                                     /* [l.100-140]: Y axis, Mirror plane on, Reverse order on, 45 deg, Coordinate */
        si16(0x70, 10); prm[0x72] = 1; prm[0x110] = prm[0x111] = 1; sdb(0x130, 45); prm[0x68] = 1; blk = 0xa8;
    } else if (type == 0xd) { si16(0x70, 0xe); si16(0x74, 3); sdb(0x120, 90); sdb(0x90, 90); blk = 0x98; }
    else {
        si16(0x70, 0x11); si16(0x74, 2); si16(0x76, 2); sdb(0x78, 1); sdb(0x80, 1); sdb(0x228, 1); sdb(0x230, 1); sdb(0xb8, 1); sdb(0xc0, 45);
        sdb(0x118, 1); sdb(0x138, 1); sdb(0x158, 1); blk = 0x180;
    }
    sdb(blk, 1); sdb(blk + 0x20, 1); sdb(blk + 0x40, 1); si16(blk + 0x60, 1);   /* CombineActivePlaneAndOrigin: Top (the open refuses another) */
}

/* why tree row I cannot be a source (the engine's refusals known before the NCI is read), NULL = it can */
static const char *src_no(int i) {
    int oc = F.ops[i].opcode, k = camop_at(i);
    if (k < 0 && !F.ops[i].raw) return "no record";
    if (k < 0 && (oc == 4 || oc == 0x50 || oc == 0x6c || oc == 0x9a)) return "a transform of a transform is NOT PORTED";
    if (k < 0 && (oc == 0x11 || oc == 0x45 || oc == 0x4d)) return "a manual entry is NOT PORTED";
    if (k < 0 && oc == 0x8b) return "a stock model has no toolpath";
    if (k >= 0 && camops[k]->p.type == CAM_LFACE) return "a lathe operation is NOT PORTED";
    return NULL;
}
static int tpl_of(int page) { return page == 0 ? 606 : gi16(0) == 0xd ? 612 : gi16(0) == 8 ? 614 : 608; }
const char *xfop_type_name(void) { return gi16(0) == 0xd ? "Rotate" : gi16(0) == 8 ? "Mirror" : "Translate"; }
int xfop_tpl(void) { return tpl_of(xfop_page); }

/* a made op's parameters re-opened (INDEX its tree row), or a new one (-1) */
void xfop_open(int index) {
    if (!loaded) { cui_message("Toolpath Transform", "No part is open."); return; }
    if (index >= 0 && F.ops[index].opcode == 0x8b) { smop_open(index); return; }
    int n = 0; for (int i = 0; i < F.nops; i++) n += src_no(i) == NULL;
    if (!n) { cui_message("Toolpath Transform", "There are no operations to transform."); return; }   /* (ours; mccoreres 0xb62's condition: the op list is empty) */
    if (plane_active[1] > 1) { cui_message("Toolpath Transform", "The active Tplane is not Top: a Transform operation's own planes (InitOperationViewsToActivePlanes) are NOT DECODED here."); return; }
    memset(xf_src, 0, sizeof xf_src); xf_cmt[0] = 0; xf_edit = -1; xfop_page = 0;
    if (index >= 0) {
        const Op *o = &F.ops[index]; if (!o->made || !o->raw) return;
        memcpy(prm, o->raw + PRMO, PRMN); snprintf(xf_cmt, sizeof xf_cmt, "%s", o->comment); xf_edit = o->id;
        for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == o->id && F.tp[t].kind == 23) for (int i = 0; i < F.nops && i < 1024; i++) {
            int k = camop_at(i);
            if (F.tp[t].src_uid ? (k >= 0 && camops[k]->p.xf_uid == F.tp[t].src_uid) : k >= 0 ? camops[k]->p.file_op_id > 0 && camops[k]->p.file_op_id == F.tp[t].chain : F.ops[i].id == F.tp[t].chain) xf_src[i] = 1; }
    } else {
        const Op *prev = NULL; for (int i = 0; i < F.nops; i++) if (F.ops[i].opcode == 4 && F.ops[i].raw && F.ops[i].raw_n >= PRMO + PRMN && camop_at(i) < 0) prev = &F.ops[i];
        if (prev && (*(int16_t *)(void *)(prev->raw + PRMO) == 0x10 || *(int16_t *)(void *)(prev->raw + PRMO) == 8 || *(int16_t *)(void *)(prev->raw + PRMO) == 0xd)) memcpy(prm, prev->raw + PRMO, PRMN);   /* list_op_get_prev(4): the previous Transform op's values */
        else init_prm(0x10);
        for (int i = 0; i < F.nops && i < 1024; i++) xf_src[i] = op_selected(i) && !src_no(i);   /* BnciXformPreSelectedOperations */
    }
    show_xfop = 1; cam_msg[0] = 0;
}
void xfop_cancel(void) { show_xfop = 0; }

/* the source list (the tree 1985): rows = the ops */
int xfop_src_n(void) { return F.nops < 1024 ? F.nops : 1024; }
const char *xfop_src_text(int i, int *on, int *ok) {
    static char b[300]; const char *no = src_no(i); int k = camop_at(i);
    *on = xf_src[i]; *ok = !no && F.ops[i].id != xf_edit;
    snprintf(b, sizeof b, "%d - %s%s%s%s", i + 1, k >= 0 ? cam_op_type_label(&camops[k]->p) : F.ops[i].type, F.ops[i].comment[0] ? " - " : "", F.ops[i].comment, "");
    return b;
}
void xfop_src_set(int i, int on) { if (i >= 0 && i < xfop_src_n() && !src_no(i) && F.ops[i].id != xf_edit) xf_src[i] = on != 0; }

/* ---- the controls (DDX of the pages, formats/transform_toolpath.md 10): kinds - BR8 / BR16 radio (VAL), BC check (u8), BI i16 edit, BD double edit */
enum { BR8 = 1, BR16, BC, BI, BD, BCMT, BTYPE, BPL, BW };   /* BPL: a plane pick - the block OFF (matrix, origin +0x48, view +0x60); BW: a short edit
                                                              (DDX_ProcessEditShort) kept as an i32 */
typedef struct { int tpl; unsigned id; int kind, off, val; } XfB;
static const XfB B[] = {
    { 606, 25478, BTYPE, 0, 0x10 }, { 606, 25479, BTYPE, 0, 0xd }, { 606, 25480, BTYPE, 0, 8 }, { 606, 2089, BC, 0x63, 0 }, { 606, 1896, BR8, 0x68, 0 }, { 606, 1897, BR8, 0x68, 1 }, { 606, 2145, BC, 0x6a, 0 }, { 606, 2147, BC, 0x2b0, 0 },
    { 606, 3331, BR8, 0x51, 0 }, { 606, 2132, BR16, 0x54, 0 }, { 606, 2133, BR16, 0x54, 1 }, { 606, 3097, BR8, 0x64, 1 }, { 606, 3098, BR8, 0x64, 0 },
    { 606, 1113, BCMT, 0, 0 },
    /* page 606 DDX FUN_180260d30 / save FUN_180261b60 (formats/transform_toolpath.md 2): Disable posting 2129 (+0x62), Assign new 2134 (+0x54 = 2),
       Start 2137 / Increment 2138 (edit shorts 0x859 / 0x85a -> +0x58 / +0x5c), By instance 3370 (+0x17 = 1) / By toolplane 3371 (+0x17 = 0) */
    { 606, 2129, BC, 0x62, 0 }, { 606, 2134, BR16, 0x54, 2 }, { 606, 2137, BW, 0x58, 0 }, { 606, 2138, BW, 0x5c, 0 },
    { 606, 3370, BR8, 0x17, 1 }, { 606, 3371, BR8, 0x17, 0 },
    { 606, 2139, BC, 0x60, 0 },   /* Match existing offsets stored in planes: DDX 0x85b (mill_pages.c l.698) -> prm +0x60 (FUN_180261b60; transform_toolpath.md 2) */
    /* Create new operations and geometry 0x5ab (+0x67) / Keep this transform operation 0x85c (+0x52): DDX mill_pages.c l.697 / 705 */
    { 606, 1451, BC, 0x67, 0 }, { 606, 2140, BC, 0x52, 0 },
    { 608, 1903, BR16, 0x70, 0x11 }, { 608, 1904, BR16, 0x70, 0x13 }, { 608, 1905, BR16, 0x70, 0x12 }, { 608, 3425, BI, 0x74, 0 }, { 608, 3426, BI, 0x76, 0 },
    { 608, 3247, BR8, 0xc9, 0 }, { 608, 3248, BR8, 0xc9, 1 }, { 608, 3428, BD, 0x78, 0 }, { 608, 3430, BD, 0x80, 0 },
    { 608, 3419, BD, 0x228, 0 }, { 608, 3420, BD, 0x230, 0 }, { 608, 3421, BD, 0x238, 0 }, { 608, 1924, BD, 0x88, 0 }, { 608, 1925, BD, 0x90, 0 },
    { 608, 1926, BD, 0x98, 0 }, { 608, 1927, BD, 0xa0, 0 }, { 608, 1928, BD, 0xa8, 0 }, { 608, 1929, BD, 0xb0, 0 },
    { 612, 1943, BI, 0x74, 0 }, { 612, 3247, BR8, 0x101, 0 }, { 612, 3248, BR8, 0x101, 1 }, { 612, 1936, BR16, 0x70, 0xe }, { 612, 1937, BR16, 0x70, 0xf },
    { 612, 3419, BD, 0x78, 0 }, { 612, 3420, BD, 0x80, 0 }, { 612, 3421, BD, 0x88, 0 }, { 612, 1537, BD, 0x120, 0 }, { 612, 1366, BD, 0x90, 0 },
    { 608, 1441, BC, 0x111, 0 }, { 608, 1566, BPL, 0x118, 0 }, { 608, 2188, BPL, 0x118, 1 },
    /* CXformPg4, save FUN_180267a10 (radio Line 3269 also stores 0xc: greyed, its pick is not ported); the value edits = the point prm +0x118 */
    { 614, 1946, BR16, 0x70, 9 }, { 614, 1947, BR16, 0x70, 10 }, { 614, 1948, BR16, 0x70, 0x15 }, { 614, 3270, BR16, 0x70, 0xc },
    { 614, 3276, BD, 0x120, 0 }, { 614, 3277, BD, 0x118, 0 }, { 614, 3278, BD, 0x130, 0 }, { 614, 1924, BD, 0x78, 0 }, { 614, 1925, BD, 0x80, 0 },
    { 614, 1926, BD, 0x88, 0 }, { 614, 1927, BD, 0x90, 0 }, { 614, 1928, BD, 0x98, 0 }, { 614, 1929, BD, 0xa0, 0 }, { 614, 1585, BC, 0x111, 0 },
    { 612, 25350, BR8, 0x102, 0 }, { 0, 0, 0, 0, 0 } };
static const XfB *bind_of(int tpl, unsigned id) { for (const XfB *b = B; b->tpl; b++) if (b->tpl == tpl && b->id == id) return b; return NULL; }

int xfop_ctl_enabled(const LmTpl *t) {
    if (t->kind == 'S' || t->kind == 'L') return 1;
    if (t->kind == 'G') return !( t->id == 1915 || t->id == 1442);
    const XfB *b = bind_of((int)t->tpl, t->id); if (!b) return 0;               /* not decoded / not ported: greyed */
    int m = gi16(0x70);
    if (t->tpl == 606 && t->id == 1896 && gi16(0) == 8) return 0;               /* Mirror by Tool plane: NOT PORTED */
    if (t->tpl == 608 && (t->id == 1566 || t->id == 2188)) return prm[0x111] && t->id == 1566;
    if (t->tpl == 614) {                                                         /* FUN_1802669e0 */
        if (t->id == 3276) return m == 9;
        if (t->id == 3277) return m == 10;
        if (t->id == 3278) return m == 0x15;
        if (t->id >= 1924 && t->id <= 1929) return m == 0xc;
        if (t->id == 1585) return prm[0x51] != 0;                                /* Reverse order: Source Geometry only */
    }
    if (t->tpl == 606 && (t->id == 2145 || t->id == 2147)) return !prm[0x68];   /* tool plane options */
    /* FUN_1802615b0 enables (decomp/xformop/mill_pages.c l.896-1015): Disable posting 0x851 = Copy source's check (l.1009-1012); Start / Increment /
       By instance with Assign new (+0xb3a0 == 2, l.912-922); By toolplane also needs Method Tool plane (+0xa860 != 1, l.923-926, l.896-905) */
    if (t->tpl == 606 && t->id == 2129) return prm[0x63] != 0;
    /* FUN_1802615b0 (mill_pages.c l.925-990) with 0x5ab checked (bVar12): Keep 0x85c enabled (l.1017-1018), Save planes 0x862 checked and greyed,
       the Source radios 0xd03 / 0xd04 / 0xd05 greyed */
    if (t->tpl == 606 && t->id == 2140) return prm[0x67] != 0;
    if (t->tpl == 606 && (t->id == 3331 || t->id == 3332 || t->id == 2146)) return !prm[0x67];
    if (t->tpl == 606 && (t->id == 2137 || t->id == 2138 || t->id == 3370 || t->id == 2139)) return gi16(0x54) == 2;   /* 0x85b with them (l.948-949) */
    if (t->tpl == 606 && t->id == 3371) return gi16(0x54) == 2 && !prm[0x68];
    if (t->tpl == 608) {                                                         /* FUN_1802641a0 / FUN_180285e10 */
        int rect = m == 0x11;
        if (t->id == 3426 || t->id == 3428 || t->id == 3430) return rect;
        if (t->id >= 3419 && t->id <= 3421) return m == 0x12;
        if ((t->id == 3247 || t->id == 3248) && !rect) return gi16(0x74) > 1;
    }
    if (t->tpl == 612) {                                                         /* FUN_180265400 */
        if (t->id >= 3419 && t->id <= 3421) return m == 0xf;
        if (t->id == 3247 || t->id == 3248 || t->id == 1366) return gi16(0x74) > 1;
    }
    return 1;
}
int xfop_ctl_checked(const LmTpl *t) {
    if (t->tpl == 606 && t->id == 2146) return prm[0x66] != 0;
    const XfB *b = bind_of((int)t->tpl, t->id); if (!b) return 0;
    if (b->kind == BTYPE) return gi16(0) == b->val;
    if (b->kind == BR8) return (prm[b->off] != 0) == b->val;
    if (b->kind == BR16) return gi16(b->off) == b->val;
    return b->kind == BC && prm[b->off] != 0;
}
void xfop_ctl_text(const LmTpl *t, char *out, size_t n) {
    out[0] = 0; const XfB *b = bind_of((int)t->tpl, t->id); if (!b) return;
    if (b->kind == BPL && b->val && prm[0x111]) snprintf(out, n, "%s", plane_name(gi16(b->off + 0x60)));
    if (b->kind == BCMT) snprintf(out, n, "%s", xf_cmt);
    else if (b->kind == BI) snprintf(out, n, "%d", gi16(b->off));
    else if (b->kind == BW) { int32_t v; memcpy(&v, prm + b->off, 4); snprintf(out, n, "%d", v); }
    else if (b->kind == BD) snprintf(out, n, "%.6g", gdb(b->off));
}
/* the pages' picture buttons: MCButton::init(button, bitmap, 0) in the pages' OnInitDialog, the buttons bound by the pages' DDX_Control
   (decomp/mcmill_all.c): Translate 608 l.442030-442037 + l.441948-441949 (DDX FUN l.441204-441233), Rotate 612 l.437894 / l.437938 (DDX
   FUN_18027fb30 l.437674-437688), Mirror 614 l.420867, l.420905-420924 (DDX FUN_1802666d0 l.420459-420489). Bitmaps through the mill resource
   handle (mcmillres); MCButton's own drawing (transparency) NOT DECODED: drawn as they are */
const char *xfop_bitmap(const LmTpl *t) {
    if (t->kind != 'B') return 0;
    static const struct { int tpl; unsigned id; const char *bmp; } B[] = {
        { 608, 3422, "mcmillres_BMP_31006" }, { 608, 3423, "mcmillres_BMP_31009" }, { 608, 3424, "mcmillres_BMP_31007" }, { 608, 1920, "mcmillres_BMP_2436" },
        { 608, 1919, "mcmillres_BMP_2436" }, { 608, 25503, "mcmillres_BMP_253" }, { 608, 1140, "mcmillres_BMP_31002" }, { 608, 25504, "mcmillres_BMP_251" },
        { 608, 1566, "mcmillres_BMP_31011" }, { 608, 1567, "mcmillres_BMP_31011" },
        { 612, 1140, "mcmillres_BMP_31015" }, { 612, 1575, "mcmillres_BMP_31011" },
        { 614, 3271, "mcmillres_BMP_31012" }, { 614, 3272, "mcmillres_BMP_31013" }, { 614, 3273, "mcmillres_BMP_31001" }, { 614, 3274, "mcmillres_BMP_31009" },
        { 614, 3275, "mcmillres_BMP_31010" }, { 614, 1575, "mcmillres_BMP_31011" }, { 614, 1580, "mcmillres_BMP_2436" }, { 614, 1143, "mcmillres_BMP_2436" },
        { 614, 25503, "mcmillres_BMP_253" }, { 614, 1140, "mcmillres_BMP_31002" }, { 614, 25504, "mcmillres_BMP_251" } };
    for (size_t i = 0; i < sizeof B / sizeof *B; i++) if (B[i].tpl == (int)t->tpl && B[i].id == t->id) return B[i].bmp;
    return 0;
}
const char *xfop_label(const LmTpl *t) {                                       /* Between points / Delta: the X count's label is "#" (FUN_180285e10) */
    return t->tpl == 608 && t->id == 3414 && gi16(0x70) != 0x11 ? "#" : t->text;
}
int xfop_set(unsigned id, const char *value) {
    if (!show_xfop) { snprintf(cam_msg, sizeof cam_msg, "the Transform sheet is not open"); return 0; }
    int tpl = xfop_tpl(); const LmTpl *t = NULL; for (const LmTpl *k = XF_TPL; k->text; k++) if ((int)k->tpl == tpl && k->id == id && id) t = k;
    const XfB *b = bind_of(tpl, id);
    if (!t) { snprintf(cam_msg, sizeof cam_msg, "Transform: control %u is not on the page", id); return 0; }
    if (!b || !xfop_ctl_enabled(t)) { snprintf(cam_msg, sizeof cam_msg, "Transform: \"%s\" is greyed%s", t->text, b ? "" : " (NOT DECODED / NOT PORTED here)"); return 0; }
    switch (b->kind) {
    case BPL: {                                          /* Plane::Convert: the plane's block as the op's WCS view (record +0x740, the same layout) */
        char *e = NULL; int v = (int)strtol(value ? value : "", &e, 10); if (!value || e == value || *e || !plane_exists(v)) { snprintf(cam_msg, sizeof cam_msg, "Transform: no such plane"); return 0; }
        static uint8_t r[REC]; memset(r, 0, sizeof r); CamParams pl; memset(&pl, 0, sizeof pl); pl.tplane = pl.cplane = 1; pl.wwofs = -1;
        pl.wcs = v == 1 ? 0 : v; memcpy(pl.worg, plane_origin(v), sizeof pl.worg); cam_planes_to_record(r, &pl);
        if (v == 1) { double id[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; memcpy(r + 0x740, id, sizeof id); memcpy(r + 0x788, plane_origin(1), 24); }
        memcpy(prm + b->off, r + 0x740, 0x60); si16(b->off + 0x60, v); break; }
    case BTYPE: if (gi16(0) != b->val) init_prm(b->val); break;                  /* FUN_180283450 */
    case BR8: prm[b->off] = (uint8_t)b->val;
        if (b->off == 0x68 && b->val == 1) prm[0x17] = 1;                         /* Method Coordinate: By instance (l.896-905: +0xb488 = 0 = 3370) */
        break;
    case BW: { char *e = NULL; long v = strtol(value ? value : "", &e, 10); if (!value || e == value || *e || v < -32768 || v > 32767) { snprintf(cam_msg, sizeof cam_msg, "Transform: \"%s\" is not a whole number", value ? value : ""); return 0; }
        int32_t x = (int32_t)v; memcpy(prm + b->off, &x, 4); break; }
    case BR16: si16(b->off, b->val); if (b->off == 0x70 && tpl == 608) { if (gi16(0x74) < 2) si16(0x74, 2); if (gi16(0x76) < 2) si16(0x76, 2); } break;   /* FUN_180264ce0 */
    case BC: prm[b->off] = !prm[b->off];
        if (id == 2089 && !prm[0x63]) prm[0x62] = 0;
        if (id == 1451 && prm[0x67]) {                                           /* l.962-990: Save planes checked; Source -> Geometry (+0xb2b0 = 1) with
                                                                                    message_box_ok_str(mcmillres 335, title 2581) when it changes */
            prm[0x66] = 1;
            if (prm[0x51] != 1) { prm[0x51] = 1; cui_message("Transform Operation Parameters", "Changing your transform source from 'NCI' to 'Geometry'"); }
        }                             /* Copy source off: Disable posting unchecked (l.1013-1015) */
        if (id == 1441 && prm[0x111] && !gi16(0x178)) { sdb(0x118, 1); sdb(0x138, 1); sdb(0x158, 1); si16(0x178, 1); }   /* Top until another is picked */
        break;
    case BI: { int v = atoi(value ? value : ""); if (v < 1 || v > 30000) { snprintf(cam_msg, sizeof cam_msg, "Transform: %d is outside 1..30000", v); return 0; } si16(b->off, v); break; }
    case BD: { char *e = NULL; double v = strtod(value ? value : "", &e); if (e == value || !isfinite(v)) { snprintf(cam_msg, sizeof cam_msg, "Transform: \"%s\" is not a number", value ? value : ""); return 0; } sdb(b->off, v); break; }
    case BCMT: snprintf(xf_cmt, sizeof xf_cmt, "%s", value ? value : ""); break;
    }
    return 1;
}

/* 1 = posting op I through the LinuxCNC post would put the copies in the wrong place: a Rotate by Tool plane writes each copy in its own rotated
   plane's coordinates (as Mastercam does), and nc_post.c writes a plane's coordinates as they are - every copy on top of the source.
   Not with work offsets Assign new (prm +0x54 = 2): user decision XF-ROT (formats/user_decisions.md 2026-12-12) - posted as Mastercam does, each
   copy's plane-local (unturned) program at its own G5x (mp.dll + Generic Fanuc 3X writes a tool plane turned about Z as the Top program:
   tools/tests/post_tplane3x_oracle.sh, transform_toolpath.md 19); nc_post.c post_collect_events still refuses a tilted copy and two copies in
   different planes under one work offset (section_tplanes_about_z / section_wo_planes_distinct) */
int xfop_post_unsafe(int i) {
    const Op *o = &F.ops[i]; if (o->opcode != 4 || !o->raw || o->raw_n < PRMO + PRMN || camop_at(i) >= 0) return 0;
    int16_t ty, wo; memcpy(&ty, o->raw + PRMO, 2); memcpy(&wo, o->raw + PRMO + 0x54, 2);
    return ty == 0xd && !o->raw[PRMO + 0x68] && wo != 2;
}

/* ---- the operation */
/* the Transform ops made here whose source is this op (CamOp K, or the stored op of id ID when K < 0) become dirty (mark_op_dependents @1802e9..,
   decomp/xformop/xform_assoc.c l.13789: the ops that depend on a changed op get +0x94) */
void xfop_mark_dependents(int k, int id) {
    for (int t = 0; t < F.ntp; t++) {
        const TpRef *r = &F.tp[t]; if (r->kind != 23) continue;
        int hit = k >= 0 ? (r->src_uid ? camops[k]->p.xf_uid == r->src_uid : camops[k]->p.file_op_id > 0 && camops[k]->p.file_op_id == r->chain) : !r->src_uid && r->chain == id;
        if (hit) for (int i = 0; i < F.nops; i++) if (F.ops[i].id == r->op_id && F.ops[i].raw && camop_at(i) < 0 && (F.ops[i].opcode == 4 || F.ops[i].opcode == 0x8b)) F.ops[i].regen = 1;
    }
}
/* 1 when a Transform in the list takes the stored op of id ID as a source: BnciUpdate::DontAllow (mccore 0x180a5c530, decomp/dirty/core_bnciupd.c:
   CDependentOperations::Detect > 0) refuses to patch such an op's NCI - the op and its dependents are marked dirty instead */
int xfop_has_dependents(int id) {
    for (int t = 0; t < F.ntp; t++) {
        const TpRef *r = &F.tp[t]; if (r->kind != 23 || r->src_uid || r->chain != id) continue;
        for (int i = 0; i < F.nops; i++) if (F.ops[i].id == r->op_id && F.ops[i].raw && camop_at(i) < 0 && (F.ops[i].opcode == 4 || F.ops[i].opcode == 0x8b)) return 1;
    }
    return 0;
}
/* a made op's sources: CAM[] the session ops among them; 0 + ERR when one is gone or dirty */
/* the tree row of a made op's kind 23 reference, -1 */
int xfop_src_row(const TpRef *r) {
    for (int q = 0; q < F.nops; q++) { int k = camop_at(q);
        if (r->src_uid ? k >= 0 && camops[k]->p.xf_uid == r->src_uid : k >= 0 ? camops[k]->p.file_op_id > 0 && camops[k]->p.file_op_id == r->chain : F.ops[q].id == r->chain) return q; }
    return -1;
}
int xfop_sources(int i, CamOp **cam, int *ncam, const char *nm, char *err, size_t errn) {
    int n = 0; *ncam = 0;
    for (int t = 0; t < F.ntp; t++) {
        const TpRef *r = &F.tp[t]; if (r->op_id != F.ops[i].id || r->kind != 23) continue;
        int hit = -1;
        for (int q = 0; q < F.nops && hit < 0; q++) { int k = camop_at(q);
            if (r->src_uid ? k >= 0 && camops[k]->p.xf_uid == r->src_uid : k >= 0 ? camops[k]->p.file_op_id > 0 && camops[k]->p.file_op_id == r->chain : F.ops[q].id == r->chain) hit = q; }
        if (hit < 0) { snprintf(err, errn, "%s: one of its source operations is no longer in the list", nm); return 0; }
        if (op_dirty(hit)) { snprintf(err, errn, "%s: its source operation %d is dirty (regenerate it first)", nm, hit + 1); return 0; }
        int k = camop_at(hit); if (k >= 0 && *ncam < MAX_CAMOPS) cam[(*ncam)++] = camops[k];
        n++;
    }
    if (!n) { snprintf(err, errn, "%s: it has no source operations", nm); return 0; }
    return 1;
}
/* after the list changed: a made op whose source is gone is dirty (its toolpath must not be posted as if it were current) */
void xfop_check_sources(void) {
    for (int i = 0; i < F.nops; i++) if (F.ops[i].made) {
        for (int t = 0; t < F.ntp; t++) { const TpRef *r = &F.tp[t]; if (r->op_id != F.ops[i].id || r->kind != 23) continue;
            int hit = 0;
            for (int q = 0; q < F.nops && !hit; q++) { int k = camop_at(q);
                hit = r->src_uid ? k >= 0 && camops[k]->p.xf_uid == r->src_uid : k >= 0 ? camops[k]->p.file_op_id > 0 && camops[k]->p.file_op_id == r->chain : F.ops[q].id == r->chain; }
            if (!hit) F.ops[i].regen = 1; }
    }
}
/* ---- Create new operations and geometry (prm +0x67): FUN_1801464b0 [decomp/xformop/f_alt.k.c = FA] -> CBnciTransform::TransformOperation
   FUN_18011dcf0 [decomp/xformop/f_create.c = FC, callees f_create2.c = FC2] per run; formats/transform_toolpath.md 17. Ported for sources made
   here (CamOp: chains on file geometry) by Method Coordinate, and by Method Tool plane when every transformed plane is a system plane at
   the world origin (SearchPlanePtr finds it, no MastercamPlanes::Add); each new op regenerated by this program's engines as
   xform_assoc / RegenSelected do (bnci_regenerate(id, 2, ..) per new op, decomp/xformop/xform_assoc.c l.237-255). */
static int plane_eq(const double *a, const double *b) { for (int k = 0; k < 9; k++) if (fabs(a[k] - b[k]) >= 2e-7) return 0; return 1; }   /* Matrix33 operator== (IsEqual 2e-7) */
typedef struct { double m[9], o[3]; int w; } NoPl;                     /* the planes list ctx +0x57e0 (0xb0-byte op_views: +8 matrix, +0x50 origin, +0x92) */
/* TransformPlanesInOperation FUN_180120160 [FC2 l.2393-2750; arguments from the disassembly decomp/xformop/fc_dis.txt 18011f218-18011f24a: param_3
   = Include origin (block +0x88), param_4 = Include WCS (+0x89)] for one op_view: Plane::Transform(the op's plane, M, true); the new plane = that
   matrix with the transformed origin (Include origin) or the plane's own (local_878); SearchPlanePtr(matrix, origin) - ours: the system planes
   1..7 (the lowest plane ids, first in the plane map) at the world origin; anything else would be MastercamPlanes::Add: refused (-2). Its work
   offset (l.2493-2617) by GetNumberingMode WM: -1 / 0 -> -1, 1 the op_view's own, 2 FUN_18011ad00 By instance (>= 0: taken, not listed) else
   the planes list (equal matrix and origin, entries >= 0) else start + increment x the list's size (FUN_18011be20: below 0 -> -1 + warning 0x71,
   the new op is not made: -1) and the op_view appended (FUN_18011c8f0, R8 = the op_view at 1801208f4). Returns the plane id (1..7). */
static int np_plane(const XfRun *ru, int id, const double org[3], int own_w, int wm, int byinst, int iter, int start, int inc, int incl_org,
                    NoPl *lst, int *nlst, int *w_out) {
    const double *m0 = cam_plane_matrix(id < 1 ? 1 : id); if (!m0) return -2;
    double m[9], o[3], o0[3]; memcpy(m, m0, sizeof m); memcpy(o, org, sizeof o); memcpy(o0, org, sizeof o0);
    xfop_plane_transform(ru->m, ru->t, m, o, 1);
    const double *q = incl_org ? o : o0;
    int found = 0; for (int k = 1; k <= 7 && !found; k++) if (plane_eq(m, cam_plane_matrix(k)) && fabs(q[0]) < 2e-7 && fabs(q[1]) < 2e-7 && fabs(q[2]) < 2e-7) found = k;
    if (!found) return -2;
    int n = -1;
    if (wm == 1) n = own_w;
    else if (wm == 2) {
        if (byinst) { n = (int16_t)(inc * iter + start); if (n < 0) return -1; }
        else {
            int hit = -1; for (int k = 0; k < *nlst && hit < 0; k++) if (lst[k].w >= 0 && plane_eq(lst[k].m, m) && fabs(lst[k].o[0] - q[0]) < 2e-7 && fabs(lst[k].o[1] - q[1]) < 2e-7 && fabs(lst[k].o[2] - q[2]) < 2e-7) hit = k;
            if (hit >= 0) n = lst[hit].w;
            else {
                n = (int16_t)(inc * *nlst + start); if (n < 0) return -1;
                if (*nlst < 256) { memcpy(lst[*nlst].m, m, sizeof m); memcpy(lst[*nlst].o, q, sizeof lst[*nlst].o); lst[*nlst].w = n; (*nlst)++; }
            }
        }
    }
    *w_out = n;
    return found;
}
static int xfop_new_ops(int i, char *err, size_t errn) {
    Op *X = &F.ops[i]; XfPrm p; xfop_prm(X->raw + 0x68, X->raw_n - 0x68, &p);
    /* FA 17: GetProdEnableBits() & 6 must be 0 (the license bits are 0 here) */
    if (p.type == 8) { snprintf(err, errn, "Create new operations with Mirror: the parameter swaps FUN_18011be60 and the chain reversal (FUN_18011c0b0 .. FUN_18011b060) are NOT PORTED"); return 0; }
    int wm = p.wo_mode; if (wm == 2 && p.match_wo) wm = 3; else if (wm == 3 && !p.match_wo) wm = 2;   /* GetNumberingMode (wo3.c) */
    if (wm < 0 || wm > 3) wm = 0;
    if (wm == 3) { snprintf(err, errn, "Create new operations with \"Match existing offsets stored in planes\": TransformPlanesInOperation's mode 3 (its local_c8) is NOT DECODED"); return 0; }
    int byinst = !p.by_toolplane && wm >= 2;                            /* ctx +0x56a0 (FA 112-120): not nesting, prm +0x17, mode >= 2 */
    static CamOp *cam[MAX_CAMOPS]; int nc = 0;
    if (!xfop_sources(i, cam, &nc, "Transform", err, errn)) return 0;
    for (int t = 0; t < F.ntp; t++) { const TpRef *r = &F.tp[t]; if (r->op_id != X->id || r->kind != 23) continue;
        int q = xfop_src_row(r); if (q < 0 || camop_at(q) < 0) { snprintf(err, errn, "Create new operations: a stored operation as source - its library copy (CInterrogateMastercamFile::Load) and its toolpath entities' remap (FUN_180120d90) are NOT PORTED"); return 0; } }
    for (int k = 0; k < nc; k++) {
        const CamOp *c = cam[k]; const char *nm = cam_op_label(c);
        /* FC 420-472: a manual entry gets the active planes (InitOperationViewsToActivePlanes) - not ported; FC2 FUN_18011ff30 / FUN_180116a70:
           3D / multiaxis / 0x84 parameters; FUN_180118750: solids */
        if (c->p.type == CAM_MANUAL) { snprintf(err, errn, "Create new operations: %s - a manual entry's planes (InitOperationViewsToActivePlanes) are NOT PORTED", nm); return 0; }
        if (c->nref || c->nrface || !(c->p.type <= CAM_PEEL || c->p.type == CAM_ENGRAVE || c->p.type == CAM_BLENDMILL)) { snprintf(err, errn, "Create new operations: %s - surfaces / solids (CreateSolidToolpathEntities FUN_180118750, 3D parameters FUN_18011ff30) are NOT PORTED", nm); return 0; }
        if (c->nholes) { snprintf(err, errn, "Create new operations: %s - its points are not kept with their geometry here (the copy of their entities, FUN_18011d930): NOT PORTED", nm); return 0; }
        if (!c->nchains) { snprintf(err, errn, "Create new operations: %s has no chains", nm); return 0; }
        for (int h = 0; h < c->nchains; h++) if (c->chains[h].solid_idn > 0 || c->chains[h].sld || c->chains[h].src_solid) { snprintf(err, errn, "Create new operations: %s - a solid chain (CreateSolidToolpathEntities FUN_180118750): NOT PORTED", nm); return 0; }
        if (c->p.part_plane || c->p.tplane > 7 || c->p.cplane > 7 || c->p.wcs > 7) { snprintf(err, errn, "Create new operations: %s - a plane of the part's own: NOT PORTED", nm); return 0; }
    }
    nciw_xform_fn = xfop_from_view;
    int *rg = calloc((size_t)F.nops + 1, sizeof *rg); for (int q = 0; q < F.nops; q++) { rg[q] = F.ops[q].regen; if (F.ops[q].made) F.ops[q].regen = 1; }
    NciwView v; char e[400] = ""; XfRun *runs = NULL; int nr = 0;
    int ok = nciw_view(&F, cam, nc, mcam_is_metric(&F), &v, e, sizeof e);
    for (int q = 0; q < F.nops; q++) F.ops[q].regen = rg[q];
    free(rg);
    if (!ok) { snprintf(err, errn, "Transform: %s", e); return 0; }
    int *gid = calloc((size_t)nc + 1, sizeof *gid);                    /* each source's id in G (nci_write.c: G.ops[op_index]) */
    for (int k = 0; k < nc; k++) gid[k] = cam[k]->op_index >= 0 && cam[k]->op_index < v.G.nops ? v.G.ops[cam[k]->op_index].id : -1;
    ok = xfop_runs_from_view(&v.G, i, &runs, &nr, e, sizeof e);
    nciw_view_free(&v);
    if (!ok) { free(gid); snprintf(err, errn, "Transform: %s", e); return 0; }
    int ty = p.type == 0xd ? 1 : 3;                                     /* ctx +0x5664 (f_reset.c): Rotate 1, Translate 3 (1 with +0x72 / 0x14) */
    if (p.type == 0x10 && (p.plane_flag || p.method_sub == 0x14)) ty = 1;
    /* every run's planes first (Tool plane): what is NOT PORTED refuses the whole Transform before anything is made */
    if (!p.coord_method) for (int r = 0; r < nr; r++) {
        const XfRun *ru = &runs[r]; if (!ru->copy && ru->number == 1) continue;
        int k = 0; while (k < nc && gid[k] != ru->src_id) k++; if (k >= nc) continue;
        NoPl tmp[1]; int nt = 0, w;
        const CamParams *cp = &cam[k]->p;
        int ids[3] = { cp->wcs, cp->tplane, cp->cplane }; const double *og[3] = { cp->worg, cp->torg, cp->corg };
        for (int pl = p.include_wcs ? 0 : 1; pl < 3; pl++) if (np_plane(ru, ids[pl], og[pl], -1, 0, 0, 0, 0, 0, p.include_origin, tmp, &nt, &w) == -2) {
            free(runs); free(gid);
            snprintf(err, errn, "Create new operations by Tool plane: copy %d of %s is in a plane of its own (TransformPlanesInOperation's MastercamPlanes::Add): NOT PORTED", ru->number, cam_op_label(cam[k])); return 0; }
    }
    /* FA 29-37: the Transform op's own section (1005 + eos); Keep this transform operation (prm +0x52 = rec 0x127a, local_174e): op +0x94 = 0,
       op +0xe8 = 1 (POSTING OFF), SetOperation */
    uint8_t *sec = NULL; size_t secn = 0;
    xfop_newops_section(X->raw + 0x68, X->raw_n - 0x68, "Transform", &sec, &secn);   /* op_make_description(op, 0, .., 0x4f): opcode 4 -> 4329 "Transform" (formats/opcodes.tsv) */
    mcam_op_set_nci(&F, i, sec, secn);
    X = &F.ops[i]; X->regen = 0; X->stale = 0; X->nci_regen = 1;
    if (X->raw[PRMO + 0x52]) { X->raw[0xfc] = 0; X->raw[0x150] = 1; doc_dirty = 1; }
    int xid = X->id, grp; memcpy(&grp, X->raw + 0x2f4, 4);
    NoPl lst[256]; int nlst = 0, made = 0, failed = 0; char why[300] = "";
    int at = i + 1;                                                     /* MoveOperation after the previous new op (FC 1104-1107; the first: the Transform op) */
    for (int r = 0; r < nr; r++) {
        const XfRun *ru = &runs[r];
        /* FA 56-74 (opcode 4): run +0x1e4 (Copy source) -> taken; else number 1 (the identity) skipped and every later run's iteration - 1 */
        if (!ru->copy && ru->number == 1) continue;
        int iter = ru->iteration - (ru->copy ? 0 : 1);
        int k = 0; while (k < nc && gid[k] != ru->src_id) k++; if (k >= nc) continue;
        const CamOp *src = cam[k];
        CamOp *c = camop_clone(src);
        /* FC 762-803: op +0x80 / +0x84 = -1 (no NCI), op +0xe8 = 0 (posting on), op +0xc9 = !(block +0x8c) = 0, op +0xe0 = 0, op +0x28c = the
           Transform op's (rec 0x2f4), the LIVE source record copied (ours: its parameters; a source copied from a stored op keeps that record
           as its base, CamParams.src_op_id) */
        free(c->m); c->m = NULL; c->nm = 0; cam_op_free(c->edit); c->edit = NULL; c->dirty = 0;
        if (c->p.file_op_id > 0) c->p.src_op_id = c->p.file_op_id;
        c->p.file_op_id = 0; c->p.xf_uid = 0; c->p.ct_uid = 0; c->p.post_off = 0;
        c->p.mg_tp = grp > 0 && mcam_mgroup_parent(&F, grp) > 0 ? grp : 0;
        /* TransformGeometry FUN_18011d930: each library geometry entity once, old -> new pairs (FUN_18011c7c0), any failure: the op is not made */
        int *map = NULL, nmap = 0, bad = 0; int nent0 = F.nents;
        for (int h = 0; h < c->nchains && !bad; h++) for (int u = 0; u < c->chains[h].n && !bad; u++) {
            int e0 = c->chains[h].ent[u], hit = -1;
            for (int z = 0; z < nmap; z++) if (map[2 * z] == e0) hit = map[2 * z + 1];
            if (hit < 0) { hit = xf_copy_ent(e0, ru->m, ru->t, ty); if (hit < 0) { bad = 1; break; }
                map = realloc(map, sizeof *map * (size_t)(2 * nmap + 2)); map[2 * nmap] = e0; map[2 * nmap + 1] = hit; nmap++; }
            c->chains[h].ent[u] = hit;                                  /* UpdateToolpathEntities FUN_180120d90: the first matching pair */
        }
        free(map);
        if (bad) { for (int z = nent0; z < F.nents; z++) ent_off(z); cam_op_free(c); failed++; snprintf(why, sizeof why, "copy %d of %s: an entity could not be transform-copied (TransformGeometry)", ru->number, cam_op_label(src)); continue; }
        int fail_wo = 0;
        if (p.coord_method) {
            /* FC 1205-1220: Coordinate, By instance: FUN_18011ad00 into op +0x602 (Tplane +0x92) and +0x6b2 (Cplane +0x92); below 0 -> -1 */
            if (byinst) { int n = (int16_t)(p.wo_inc * iter + p.wo_start); if (n < 0) fail_wo = 1; else { c->p.wofs = n; c->p.wofs_manual = 1; c->p.cwofs = n; } }
        } else {
            CamParams *cp = &c->p;
            int *ids[3] = { &cp->wcs, &cp->tplane, &cp->cplane }; double *og[3] = { cp->worg, cp->torg, cp->corg };
            int own[3] = { cp->wwofs, cp->wofs_manual && cp->wofs >= 0 ? cp->wofs : -1, cp->cwofs }, w[3] = { cp->wwofs, -1, cp->cwofs };
            for (int pl = p.include_wcs ? 0 : 1; pl < 3 && !fail_wo; pl++) {
                int id = np_plane(ru, *ids[pl], og[pl], own[pl], wm, byinst, iter, p.wo_start, p.wo_inc, p.include_origin, lst, &nlst, &w[pl]);
                if (id == -1) fail_wo = 1;
                else if (id > 0) { *ids[pl] = id == 1 && *ids[pl] == 0 ? 0 : id; og[pl][0] = og[pl][1] = og[pl][2] = 0; }
            }
            if (!fail_wo) { cp->wwofs = w[0]; cp->wofs = w[1]; cp->wofs_manual = w[1] >= 0; cp->cwofs = w[2]; }
        }
        if (fail_wo) {                                                  /* FUN_18011be20 -> post_op_warning 0x71; TransformOperation -1 (FA 133-135) */
            for (int z = nent0; z < F.nents; z++) ent_off(z);
            cam_op_free(c); failed++; snprintf(why, sizeof why, "copy %d of %s: its work offset would be below 0 (warning 0x71) - not made", ru->number, cam_op_label(src)); continue; }
        /* FUN_180116f90 [FC2 l.2303-2390] (|run angle| >= tol): FUN_18011c9b0's angle fields; opcode 3 (Pocket): op +0x11e8 (rough angle, radians)
           += the angle, unless the Rotate page's plane (prm +0x98) and the op's Tplane are not parallel (views_parallel) */
        if (fabs(ru->angle) >= 1e-4 && c->p.type == CAM_POCKET) {
            const double *tm = cam_plane_matrix(c->p.tplane < 1 ? 1 : c->p.tplane);
            double d = tm ? p.plane_m[6] * tm[6] + p.plane_m[7] * tm[7] + p.plane_m[8] * tm[8] : 0;
            if (fabs(fabs(d) - 1) < 1e-9) c->p.pocket_angle += ru->angle;
        }
        /* FUN_180120ad0: the reference points op +0x158 / +0x298 (an op made here has none); FUN_1801174a0 / FUN_180116a70: other opcodes */
        op_seq_assign(c);
        camop_put_at(c, at); at = c->op_index + 1;
        if (!camop_regen(c)) { c->dirty = CAM_DIRTY_PARAMS; snprintf(why, sizeof why, "%s", cam_msg); }   /* bnci_regenerate(id, 2, ..) */
        made++;
    }
    free(runs); free(gid);
    i = op_by_id(xid);
    if (i >= 0) xfop_post_off_sources(i);
    /* Keep this transform operation off: the Transform op is deleted. CBnciSection's run FUN_180105130 case 3 [decomp/xformop/xform_assoc.c
       l.5636-5672]: after BnciXform, unless it returned failed ops (its IDArray: FA returned 0 - not when single copies fail, f_alt.c l.194-199 only
       logs them), with op +0x1227 (Create new operations) on and op +0x1212 (Keep, prm +0x52) off: section +0x2980 = the op id; bnci_section's
       ~BNCISection FUN_1801028c0 -> FUN_1801031c0 (l.24206-24227): +0x2980 > 0 -> TpPartOpList::DeleteListAndDB(id, true, false). bnci_section
       returns before xform_assoc regenerates the new ops (l.241-255), so they stay. Was "it stays" here until 2026-12-12 (wrong). */
    int deleted = 0;
    if (i >= 0 && !F.ops[i].raw[PRMO + 0x52]) { op_delete_db(i); deleted = 1; }
    snprintf(cam_msg, sizeof cam_msg, "Transform: %d new operation%s%s%s%s", made, made == 1 ? "" : "s", deleted ? ", the Transform operation deleted (Keep off)" : "",
             failed || why[0] ? " - " : "", why);
    doc_dirty = 1; scene_reupload();
    return 1;
}
/* 1 when stored Transform I has a source regenerated / edited here (a CamOp in the stored op's place): its section is in no file, so the Transform is
   computed as one made here (xfop_regen_made; before 2026-12-17 xfop_regen_index refused: "has no source operations") */
int xfop_stored_cam_src(int i) {
    if (i < 0 || i >= F.nops || F.ops[i].made || F.ops[i].opcode != 4 || !F.ops[i].raw || F.ops[i].raw_n < PRMO + PRMN || F.ops[i].raw[PRMO + 0x67]) return 0;
    for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == F.ops[i].id && F.tp[t].kind == 23) { int q = xfop_src_row(&F.tp[t]); if (q >= 0 && camop_at(q) >= 0) return 1; }
    return 0;
}
int xfop_regen_made(int i, char *err, size_t errn) {
    if (i < 0 || i >= F.nops || !(F.ops[i].made || F.ops[i].opcode == 0x8b || xfop_stored_cam_src(i))) { snprintf(err, errn, "not a Transform operation made here"); return 0; }
    nciw_xform_fn = xfop_from_view;
    static CamOp *cam[MAX_CAMOPS]; int nc = 0;
    if (F.ops[i].opcode == 0x8b) return smop_regen_made(i, err, errn);
    if (F.ops[i].raw_n >= PRMO + PRMN && F.ops[i].raw[PRMO + 0x67]) return xfop_new_ops(i, err, errn);
    if (!xfop_sources(i, cam, &nc, "Transform", err, errn)) return 0;
    int *rg = calloc((size_t)F.nops + 1, sizeof *rg); for (int q = 0; q < F.nops; q++) { rg[q] = F.ops[q].regen; if (F.ops[q].made) F.ops[q].regen = 1; }   /* the view makes no other Transform op's section */
    NciwView v; char e[400] = ""; uint8_t *s = NULL; size_t n = 0;
    int ok = nciw_view(&F, cam, nc, mcam_is_metric(&F), &v, e, sizeof e);
    for (int q = 0; q < F.nops; q++) F.ops[q].regen = rg[q];
    free(rg);
    if (!ok) { snprintf(err, errn, "Transform: %s", e); return 0; }
    ok = xfop_from_view(&v.G, &F, i, &s, &n, e, sizeof e);
    nciw_view_free(&v);
    if (!ok) { snprintf(err, errn, "Transform: %s", e); return 0; }
    mcam_op_set_nci(&F, i, s, n);
    F.ops[i].regen = 0; F.ops[i].stale = 0; F.ops[i].nci_regen = 1;
    xfop_post_off_sources(i);
    return 1;
}
/* CreateBnci (decomp/xformop/f_gen.k2.c l.296-300, ctx 0x5671 = prm +0x63 && +0x62, f_reset.c l.170-176): with Copy source and Disable posting
   every source op whose op +0xe8 is 0 gets 1 ("POSTING OFF", the post leaves it out: bnci_to_nci l.281) and is saved (SetOperation). Nothing
   turns it on again but the Toolpaths manager's posting toggle (cui_dirty.c op_toggle_posting) */
void xfop_post_off_sources(int i) {
    const uint8_t *r = F.ops[i].raw; if (!r || F.ops[i].raw_n < PRMO + PRMN || !r[PRMO + 0x63] || !r[PRMO + 0x62]) return;
    for (int t = 0; t < F.ntp; t++) {
        const TpRef *rf = &F.tp[t]; if (rf->op_id != F.ops[i].id || rf->kind != 23) continue;
        int q = xfop_src_row(rf); if (q < 0) continue;
        int k = camop_at(q);
        if (k >= 0) { if (!camops[k]->p.post_off) { camops[k]->p.post_off = 1; doc_dirty = 1; } }
        else if (F.ops[q].raw && F.ops[q].raw_n > 0x150 && !F.ops[q].raw[0x150]) { F.ops[q].raw[0x150] = 1; F.ops[q].post_off_set = 1; doc_dirty = 1; }
    }
}
void xfop_drop_tp(int id) { int w = 0; for (int t = 0; t < F.ntp; t++) if (!(F.tp[t].op_id == id && (F.tp[t].kind == 23 || F.tp[t].kind == 4))) F.tp[w++] = F.tp[t]; F.ntp = w; }
void xfop_add_tp(int id, int uid, int chain) {
    F.tp = realloc(F.tp, sizeof *F.tp * (size_t)(F.ntp + 1)); TpRef *r = &F.tp[F.ntp++]; memset(r, 0, sizeof *r);
    r->op_id = id; r->kind = 23; r->chain = chain; r->src_uid = uid;
}
static int new_uid(void) {
    static int last; for (int j = 0; j < ncamops; j++) if (camops[j]->p.xf_uid > last) last = camops[j]->p.xf_uid;
    for (int t = 0; t < F.ntp; t++) if (F.tp[t].src_uid > last) last = F.tp[t].src_uid;
    return ++last;
}
int xfop_new_uid(void) { return new_uid(); }
/* a new Transform / Stock Model op's groups: InitOperation -> SetDefaultOperationGroup, the insert arrow's toolpath group, as any other new op
   (mg_new_op_tp; before 2026-12-16 only the save set them and the op had no row in a tree with several groups) */
void xfop_rec_new_group(uint8_t *raw) {
    int32_t tp = mg_new_op_tp(), mg = tp > 0 ? mcam_mgroup_parent(&F, tp) : 0;
    if (mg > 0) { memcpy(raw + 0x2f4, &tp, 4); memcpy(raw + 0x5bc, &mg, 4); }
}
/* an op with record RAW (taken) appended to the list */
int xfop_append_made(int id, uint8_t *raw) {
    F.ops = realloc(F.ops, sizeof(Op) * (size_t)(F.nops + 1)); Op *o = &F.ops[F.nops]; memset(o, 0, sizeof *o);
    int16_t oc; memcpy(&oc, raw + 0x6c, 2); o->id = id; o->opcode = oc; o->made = 1; o->raw = raw; o->raw_n = REC; o->slot = -1; o->regen = 1; o->first_poly = F.npolys;
    for (int i = 0; i < F.nops; i++) if (F.ops[i].seq < (1 << 29) && F.ops[i].seq >= o->seq) o->seq = F.ops[i].seq + 1;
    snprintf(o->type, sizeof o->type, oc == 4 ? "Transform" : oc == 0x88 ? "FBM Drill" : oc == 150 ? "Probe" : "Stock model");   /* 0x88: an FBM Drill parent made here (cui_ops.c fbm_new_op) */ memcpy(o->comment, raw + 0x6e, 0x77);
    return F.nops++;
}
int xfop_new_id(void) {
    int id = 0; for (int q = 0; q < F.nops; q++) if (F.ops[q].id > id) id = F.ops[q].id;
    for (int q = 0; q < nop_gone; q++) if (op_gone_ids[q] > id) id = op_gone_ids[q];
    return id + 1;
}
/* the source list's checks as made op ID's kind 23 references */
void xfop_srcs_store(int id) {
    for (int q = 0; q < F.nops && q < 1024; q++) if (xf_src[q] && !src_no(q) && F.ops[q].id != id) {
        int k = camop_at(q);
        if (k >= 0) { if (!camops[k]->p.xf_uid) camops[k]->p.xf_uid = new_uid(); xfop_add_tp(id, camops[k]->p.xf_uid, 0); }
        else xfop_add_tp(id, 0, F.ops[q].id);
    }
}
/* the list's checks: of the made op INDEX, or (-1) the selected operations */
void xfop_srcs_load(int index) {
    memset(xf_src, 0, sizeof xf_src); xf_edit = index >= 0 ? F.ops[index].id : -1;
    for (int i = 0; index < 0 && i < F.nops && i < 1024; i++) xf_src[i] = op_selected(i) && !src_no(i);
    if (index >= 0) for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == F.ops[index].id && F.tp[t].kind == 23) { int q = xfop_src_row(&F.tp[t]); if (q >= 0 && q < 1024) xf_src[q] = 1; }
}
int xfop_srcs_count(void) { int n = 0; for (int i = 0; i < xfop_src_n(); i++) n += xf_src[i] && !src_no(i); return n; }
int xfop_ok(void) {
    if (!show_xfop) return 0;
    int ns = 0; for (int i = 0; i < xfop_src_n(); i++) ns += xf_src[i] && !src_no(i);
    if (!ns) { cui_message("Toolpath Transform", "No source operations are selected."); return 0; }   /* (ours) */
    if (prm[0x69]) { cui_message("Toolpath Transform", "Subprogram (from the previous Transform operation): NOT PORTED here - not made."); return 0; }
    if (gi16(0) == 8 && gi16(0x70) != 0xc && sqrt(gdb(0x118) * gdb(0x118) + gdb(0x120) * gdb(0x120)) <= 5e-5) {
        const double *ao = plane_active_origin(3);          /* Init: no point -> MastercamPlanes::GetActiveOrigin(3) */
        if (ao && (fabs(ao[0]) > 1e-9 || fabs(ao[1]) > 1e-9 || fabs(ao[2]) > 1e-9)) { cui_message("Toolpath Transform", "The active plane has its own origin: a Mirror about it is NOT PORTED - not made."); return 0; }
    }
    int made_new = xf_edit < 0, i; uint8_t old[REC]; char oldc[0x78] = ""; TpRef otp[256]; int notp = 0, oldregen = 0;
    if (made_new) {
        uint8_t *raw = malloc(REC);
        if (!mcam_default_op_rec(mcam_is_metric(&F), 4, raw)) { free(raw); cui_message("Toolpath Transform", "The operation defaults file has no Transform operation (or was not found)."); return 0; }
        int id = xfop_new_id(); memcpy(raw + 0x68, &id, 4);
        memset(raw + 0x6e, 0, 0x78); raw[0xfc] = 1;
        for (int q = F.nops - 1; q >= 0; q--) if (F.ops[q].raw && F.ops[q].raw_n >= 0x1d8 + 0x104 && F.ops[q].raw[0x1d8]) { memcpy(raw + 0x1d8, F.ops[q].raw + 0x1d8, 0x104); break; }   /* InitOperation: the NC name of the op before */
        xfop_rec_new_group(raw); i = xfop_append_made(id, raw);
    } else {
        i = op_by_id(xf_edit); if (i < 0) { show_xfop = 0; return 0; }
        memcpy(old, F.ops[i].raw, REC); snprintf(oldc, sizeof oldc, "%s", F.ops[i].comment); oldregen = F.ops[i].regen;
        for (int t = 0; t < F.ntp && notp < 256; t++) if (F.tp[t].op_id == xf_edit && F.tp[t].kind == 23) otp[notp++] = F.tp[t];
        xfop_drop_tp(xf_edit);
    }
    Op *o = &F.ops[i];
    memcpy(o->raw + PRMO, prm, PRMN); memset(o->raw + 0x6e, 0, 0x78); memcpy(o->raw + 0x6e, xf_cmt, strlen(xf_cmt)); snprintf(o->comment, sizeof o->comment, "%s", xf_cmt);
    xfop_srcs_store(o->id);
    for (int q = 0; q < F.nops && q < 1024; q++) if (xf_src[q] && !src_no(q) && q != i && !o->tool) o->tool = F.ops[q].tool;
    char err[500] = ""; int oid = o->id;
    if (!xfop_regen_made(i, err, sizeof err)) {          /* refused: nothing is made / changed, the sheet stays (ours: Mastercam keeps the op, dirty) */
        int id = F.ops[i].id; xfop_drop_tp(id);
        if (made_new) mcam_remove_op(&F, i);
        else { memcpy(F.ops[i].raw, old, REC); snprintf(F.ops[i].comment, sizeof F.ops[i].comment, "%s", oldc); F.ops[i].regen = oldregen;
               for (int t = 0; t < notp; t++) xfop_add_tp(otp[t].op_id, otp[t].src_uid, otp[t].chain); }
        snprintf(cam_msg, sizeof cam_msg, "%s", err);
        cui_message("Toolpath Transform", "apprenticeCAM: the operation was not made - %s", err); return 0;
    }
    if (made_new && ops_tree_order()) i = op_by_id(oid);
    show_xfop = 0; doc_dirty = 1; if (!prm[0x67]) cam_msg[0] = 0;     /* (Create new operations: its count / warnings stay in cam_msg) */
    if (made_new && i >= 0 && i < F.nops && F.ops[i].id == oid) { sel = i; msel_owner = -9; }   /* (not when Keep off deleted it: xfop_new_ops) */
    sim = -1; scene_reupload();
    return 1;
}

/* ---- the project file (ours): XFOP id dirty <record hex>, XFSRC id uid source-id - read before the TREE line; the toolpath is made again */
void xfop_project_write(FILE *f) {
    for (int i = 0; i < F.nops; i++) if (F.ops[i].made && F.ops[i].raw) {
        probe_made_sync(i);
        fprintf(f, "XFOP %d %d ", F.ops[i].id, F.ops[i].regen != 0); for (uint32_t b = 0; b < REC; b++) fprintf(f, "%02x", F.ops[i].raw[b]); fputc('\n', f);
        for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == F.ops[i].id && F.tp[t].kind == 23) fprintf(f, "XFSRC %d %d %d\n", F.ops[i].id, F.tp[t].src_uid, F.tp[t].src_uid ? 0 : F.tp[t].chain);
        if (F.ops[i].opcode == 0x8b) fprintf(f, "SMREF %d %d %s\n", F.ops[i].id, smop_solid_of(F.ops[i].id), smop_stl(F.ops[i].id));
    }
}
static int rd_dirty[256], rd_id[256], nrd;
int xfop_project_read(const char *ln) {
    int id, d, pos = 0, u, c;
    if (sscanf(ln, "XFOP %d %d %n", &id, &d, &pos) == 2 && pos) {
        uint8_t *raw = malloc(REC); const char *h = ln + pos;
        for (uint32_t b = 0; b < REC; b++, h += 2) if (!hex_byte(h, &raw[b])) { free(raw); return 1; }
        int at = op_by_id(id);          /* a stored op of the base part edited here (Stock Model): its record replaced in place */
        if (at >= 0 && F.ops[at].opcode == 0x8b && F.ops[at].raw && camop_at(at) < 0) { free(F.ops[at].raw); F.ops[at].raw = raw; F.ops[at].raw_n = REC; F.ops[at].made = F.ops[at].regen = 1; memcpy(F.ops[at].comment, raw + 0x6e, 0x77); xfop_drop_tp(id); }
        else { camops_detach(); xfop_append_made(id, raw); camops_attach(); }   /* the session ops' numbers again above every stored one */
        if (nrd < 256) { rd_id[nrd] = id; rd_dirty[nrd++] = d; }
        return 1;
    }
    if (sscanf(ln, "XFSRC %d %d %d", &id, &u, &c) == 3) { xfop_add_tp(id, u, c); return 1; }
    if (sscanf(ln, "SMREF %d %d %n", &id, &u, &pos) == 2 && pos) { smop_project_ref(id, u, ln + pos); return 1; }
    return 0;
}
void xfop_project_done(void) {                           /* after the list's order is restored: the ones saved clean are regenerated */
    for (int q = 0; q < nrd; q++) if (!rd_dirty[q]) { int i = op_by_id(rd_id[q]); if (i >= 0 && F.ops[i].opcode == 0x88) continue;   /* an FBM Drill parent: no toolpath of its own (its state: fbm_project_done, cui_ops.c) */ char e[500] = "";
        if (i >= 0 && F.ops[i].opcode == 150) { if (!probe_regen_index(i, e, sizeof e)) printf("project: operation %d stays dirty: %s\n", i + 1, e); continue; }
        if (i >= 0 && F.ops[i].raw[PRMO + 0x67]) {                /* Create new operations: its new ops are in the project already - only its own section */
            uint8_t *s = NULL; size_t n = 0; xfop_newops_section(F.ops[i].raw + 0x68, F.ops[i].raw_n - 0x68, "Transform", &s, &n);
            mcam_op_set_nci(&F, i, s, n); F.ops[i].regen = 0; F.ops[i].stale = 0; F.ops[i].nci_regen = 1; continue; }
        if (i >= 0 && !xfop_regen_made(i, e, sizeof e)) printf("project: operation %d stays dirty: %s\n", i + 1, e); }
    nrd = 0;
}

static void dump(void) {
    printf("    xfop sheet %d page %d (template %d)\n", show_xfop, xfop_page, xfop_tpl());
    for (const LmTpl *t = XF_TPL; t->text; t++) {
        if ((int)t->tpl != xfop_tpl() || !(strchr("RCBE", t->kind) || t->id == 1441)) continue;
        char v[0x80]; xfop_ctl_text(t, v, sizeof v);
        printf("      ctl %u %s%s", t->id, xfop_ctl_enabled(t) ? "" : "(grey) ", t->text);
        if (t->kind == 'E') printf(" = %s", v); else if (t->kind != 'B') printf(" [%d]", xfop_ctl_checked(t));
        printf("\n");
    }
    for (int i = 0; i < xfop_src_n(); i++) { int on, ok; const char *x = xfop_src_text(i, &on, &ok); printf("      source [%d]%s %s\n", on, ok ? "" : " (grey)", x); }
}
int cui_xfop_script(const char *st, const char *arg) {
    if (!strcmp(st, "xfop")) { xfop_open(-1); printf("    xfop open %d\n", show_xfop); return 1; }
    if (!strcmp(st, "xtset") && arg) { char b[200]; snprintf(b, sizeof b, "%s", arg); char *eq = strchr(b, '='); if (eq) *eq = 0;
        if (!xfop_set((unsigned)strtoul(b, NULL, 10), eq ? eq + 1 : NULL)) printf("    (xfset %s refused: %s)\n", arg, cam_msg); return 1; }
    if (!strcmp(st, "xtpage") && arg) { xfop_page = atoi(arg) != 0; return 1; }
    if (!strcmp(st, "xtsrc")) { memset(xf_src, 0, sizeof xf_src); for (const char *p = arg; p && *p; ) { xfop_src_set(atoi(p) - 1, 1); p = strchr(p, ','); if (p) p++; } return 1; }
    if (!strcmp(st, "xtok")) { int r = xfop_ok(); printf("    xfop ok %d %s\n", r, r ? "" : cam_msg); return 1; }
    if (!strcmp(st, "xtcancel")) { xfop_cancel(); return 1; }
    if (!strcmp(st, "xtdump")) { dump(); return 1; }
    if (!strcmp(st, "xtwo")) {   /* ours (tests): the 1016 +0x42 work offsets of the last Transform's section (u16 size + record, as stored) */
        int i = -1; for (int k = 0; k < F.nops; k++) if (F.ops[k].opcode == 4 && F.ops[k].nci) i = k;
        printf("    xtwo:"); if (i >= 0) for (size_t o = 0; o + 2 <= F.ops[i].nci_n; ) {
            const uint8_t *d = F.ops[i].nci + o; uint16_t sz = (uint16_t)(d[0] | d[1] << 8); if (!sz || o + 2 + sz > F.ops[i].nci_n) break;
            if (sz > 0x44 && (int16_t)(d[2] | d[3] << 8) == 1016) printf(" %d", (int16_t)(d[2 + 0x42] | d[2 + 0x43] << 8));
            o += 2 + (size_t)sz; }
        printf("\n"); return 1; }
    return 0;
}
