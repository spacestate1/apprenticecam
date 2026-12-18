/* ctrl_read: Mastercam 2017 control definitions (.mcam-control files) and the control records a part stores
 * (formats/control_def.md). Both are the same entity database: a CNC_CONTROL_ID record (ASSOC 0x4000 sub 23) and its
 * pages (sub 24, 0xed0 bytes, page n's struct at ent +0x80), read by mccontrol.dll CCNCControl::ReadEntToControl
 * @18003ae00. A file holds one page set per (post, control type); a part holds the one set Mastercam chose, written by
 * CCNCControl::WriteControlToDB @18003d840 with post id 0.
 *
 * Self-contained (no McamFile): open a file or a buffer, pick a page set, read typed values. Unknown fields are not
 * interpreted (raw bytes only). */
#ifndef CTRL_READ_H
#define CTRL_READ_H
#include <stddef.h>
#include <stdint.h>

#define CTRL_NPAGES 12
#define CTRL_PAGE_DATA 0x80          /* a page's struct starts at ent +0x80 (ReadEntToControl) */

/* one ASSOC record of the control (ent = the record after its u32 length) */
typedef struct {
    const uint8_t *r; uint32_t n;
    int id;                          /* ent +0x34 */
    int page;                        /* sub 24: +0x68 page number (0..11) */
    int post;                        /* sub 24: +0x6c post id (the page-3 post record +0 of its set; 0 = the "NONE" set) */
    int prev, next;                  /* sub 24: +0x70 / +0x74 the previous / next ent id of the chain (the last page: itself) */
    int ctype;                       /* sub 24: +0x78 i16 control type (MachTypeToCtrlType: 0 mill, 1 router, 2 lathe, 3 wire, 4 lathe with rotary axes) */
} CtrlRec;

/* a part's CNC_MACHINE_ID record (sub 22, 5000 bytes; record = CCNCMachine - 0x70, formats/mcam.md "Machine / control
   definitions"): +0x68 Type, +0x8ac CtrlDefFile, +0x9b1 PostProcFile, +0xe94 Ctrl_ent_idn */
typedef struct { const uint8_t *r; int id, type, ctl_id; char ctrl_file[0x105], post[0x105]; } CtrlMach;

typedef struct CtrlDef {
    uint8_t *buf; size_t len;        /* the file / part bytes (owned) */
    CtrlMach *mach; int nmach;       /* the machine records (a part) */
    CtrlRec *ctl; int nctl;          /* the CNC_CONTROL_ID records (sub 23) */
    CtrlRec *pg; int npg;            /* the page records (sub 24), file order */
    int *pg_after;                   /* pg_after[i] = index in pg of the first page after control i (file order) */
} CtrlDef;

/* a chosen page set: page p's record (NULL = missing) */
typedef struct {
    const CtrlRec *ctl;              /* the control record (NULL: a file set chosen without one) */
    const CtrlRec *pg[CTRL_NPAGES];
    int post, ctype;                 /* the set's key */
    int by_link;                     /* 1 = the part's pages were found by the +0x70 / +0x74 chain, 0 = by the id rule */
} CtrlView;

/* a page-3 post record (file_postlist_ctrl, 0x21c bytes: GetInternalPostListFromFile @180037360, GetRecordFromPost @180038950) */
typedef struct { int id; int status; char path[0x105]; int ctype; } CtrlPost;

CtrlDef *ctrl_open(const char *path, char *err, size_t errn);           /* a .mcam-control file or a part */
CtrlDef *ctrl_open_mem(const uint8_t *buf, size_t len);                  /* a copy of BUF */
void ctrl_free(CtrlDef *d);

/* CCNCMachine::MachTypeToCtrlType @180076420: machine type 2 (lathe) -> 4 with rotary axes (NROT > 0) else 2;
   3 (router) -> 1; 5 (wire) -> 3; else 0 */
int ctrl_type_of_machine(int mach_type, int nrot);

/* the post list of control type CTYPE: the page-3 records of that type in file order (data +0 id, +4 status, +0x14 path) */
int ctrl_posts(const CtrlDef *d, int ctype, CtrlPost *out, int max);

/* the file rule (ReadControlTypePostFromFile @18003a690): the pages whose +0x6c = the post id and +0x78 = CTYPE. The post
   id: the post-list entry whose path matches POST (case-insensitive over strlen(POST), GetRecordFromPost; "NONE" paths are
   not in the list), else 0. POST NULL = "NONE". Returns the number of pages found. */
int ctrl_select_file(const CtrlDef *d, int ctype, const char *post, CtrlView *v);
/* a part's control CTL_ID (the machine record's +0xe94): its pages by the chain (control +0x70 = first page, page
   +0x74 = next, the last page's next = itself), else ent id = CTL_ID + 1 + page. Returns the number of pages found. */
int ctrl_select_db(const CtrlDef *d, int ctl_id, CtrlView *v);

/* page P's struct (ent +0x80) and its byte count, NULL when missing (inline: mcam_load.c uses it without ctrl_read.c) */
static inline const uint8_t *ctrl_page(const CtrlView *v, int p, uint32_t *n) {
    if (!v || p < 0 || p >= CTRL_NPAGES || !v->pg[p] || v->pg[p]->n <= CTRL_PAGE_DATA) { if (n) *n = 0; return (const uint8_t *)0; }
    if (n) *n = v->pg[p]->n - CTRL_PAGE_DATA;
    return v->pg[p]->r + CTRL_PAGE_DATA;
}
/* the control record's manufacturer (CCNCControl::SetMainPageManufacturer: control_type at ent +0x68, the name at +0x10 = ent +0x78) */
const char *ctrl_manufacturer(const CtrlView *v, char *out, size_t n);

/* ---- the decoded fields (formats/control_def.md 3): page, struct offset (from ent +0x80), type, name, source */
enum { CF_I8, CF_U8, CF_I16, CF_I32, CF_F64, CF_STR };
typedef struct { int page, off, type, len; const char *name, *src; } CtrlField;
const CtrlField *ctrl_fields(int *n);
/* the value of F in V: numbers in *num, strings in s; 0 = the page is missing / too short */
int ctrl_field(const CtrlView *v, const CtrlField *f, double *num, char *s, size_t sn);

/* the page structs (CCNCControl::Set* copy sizes, mccontrol.dll): page, struct offset, size, name, setter */
typedef struct { int page, off, size; const char *name, *src; } CtrlStruct;
const CtrlStruct *ctrl_structs(int *n);

/* ---- typed values the ops / post read (all from the chosen view; ok = 0 when the page is missing) */
typedef struct {
    int ok;                          /* page 9 read */
    /* nc_path_tool_ctrl (0x114 bytes): [0] GetTool = page 9 +0x10a (ent +0x18a, CtrlToolInfo(0)), [1] GetToolMT = +0x21e
       (ent +0x29e, CtrlToolInfo(1): InitOperation mccore_ops.c l.1667-1685 takes it for mill ops on a lathe machine,
       [0] otherwise); +0 register type (AddToToolRegister), +4 length offset add (LOfsAmt), +6 diameter
       offset add (DOfsAmt), +0xa home position source (InitOperation mccore_ops.c l.1687-1693: 2 = GetToolChgPos, 1 =
       op +0x868 = 2), +0xc use head number (UseHeadForTool) */
    struct { int addreg, lofs, dofs, home, head; } tool[2];
    /* nc_path_comp_ctrl (page 9 +0xabc = ent +0xb3c, CtrlToolComp): +8 / +9 the bytes InitOperation copies to a new op's
       +0x1309 (GetProdEnableBits & 0x10) / +0x56c "Optimize cutter comp in control" (mccore_ops.c l.1465-1476) */
    int comp8, comp9;
    int comp_ctrl, comp_wear, comp_revwear;   /* its +2 / +4 / +5: CCNCMachine::SupportsCtrlComp @18007b510 / SupportsWearComp @18007b730 / SupportsReverseWearComp @18007b6a0 */
    int linear0[2];                  /* nc_path_linear_ctrl +0 (page 9 +0x332 / +0x440 = ent +0x3b2 / +0x4c0: GetLinear / GetLinearMT) */
    int arcfeed;                     /* nc_path_feed_ctrl (mill, ent +0xa28) +0xd (AdjustArcFeedrates(1)) */
    int ncout_ok;                    /* page 8 read */
    double seq[3];                   /* nc_output_ctrl +0 / +8 / +0x10: StartSeqNum, SeqNumInc, max */
    int op_comment;                  /* nc_output_ctrl +0x129: CCNCMachine::OutputOpComment @180077910 */
} CtrlParams;
static inline void ctrl_params(const CtrlView *v, CtrlParams *p) {   /* inline: mcam_load.c resolve_machine */
    const uint8_t *q; uint32_t n;
    for (size_t i = 0; i < sizeof *p; i++) ((unsigned char *)p)[i] = 0;
    q = ctrl_page(v, 9, &n);
    if (q && n >= 0xbca) {
        p->ok = 1;
        for (int k = 0; k < 2; k++) {
            const uint8_t *t = q + (k ? 0x21e : 0x10a);
            p->tool[k].addreg = t[0] | t[1] << 8; p->tool[k].lofs = (int16_t)(t[4] | t[5] << 8); p->tool[k].dofs = (int16_t)(t[6] | t[7] << 8);
            p->tool[k].home = (int16_t)(t[0xa] | t[0xb] << 8); p->tool[k].head = t[0xc];
        }
        p->comp8 = q[0xabc + 8]; p->comp9 = q[0xabc + 9];
        p->comp_ctrl = q[0xabc + 2] != 0; p->comp_wear = q[0xabc + 4] != 0; p->comp_revwear = q[0xabc + 5] != 0;
        p->linear0[0] = (int16_t)(q[0x332] | q[0x333] << 8); p->linear0[1] = (int16_t)(q[0x440] | q[0x441] << 8);
        p->arcfeed = q[0x9b5];
    }
    q = ctrl_page(v, 8, &n);
    if (q && n >= 0x133) {
        p->ncout_ok = 1;
        for (int k = 0; k < 3; k++) { uint64_t u = 0; for (int b = 7; b >= 0; b--) u = u << 8 | q[8 * k + b]; union { uint64_t u; double d; } c; c.u = u; p->seq[k] = c.d; }
        p->op_comment = q[0x129];
    }
}

/* ---- the oracle: a file's set against a part's stored set (formats/control_def.md 5). For each page struct the bytes
   are compared; page 2's strings by their file names (the stored copy holds host paths: ControlTokensToPaths,
   SetFileCommon's existence checks and DetermineFilePathName's suffixes, see the doc), page 3 by the post's file name.
   CB gets each differing field (its name when decoded, else "page p +off"); returns the count of differing fields. */
typedef void (*CtrlDiffCb)(void *ud, int page, int off, const char *name, const char *a, const char *b);
int ctrl_compare(const CtrlView *file, const CtrlView *db, CtrlDiffCb cb, void *ud);

#endif
