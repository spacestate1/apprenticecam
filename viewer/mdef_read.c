/* Mastercam machine definition files and the machine records of a machine group made from one (formats/machine_def.md).
   Addresses are mcmachinedef.dll (2017) unless named otherwise; decompile: ~/mastercam-re/work/lathe/mdef/mdef_all.c. */
#include "mdef_read.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

static uint32_t r32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int32_t i32(const uint8_t *p) { return (int32_t)r32(p); }
static uint16_t r16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void w32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* ---------------------------------------------------------------- the file */
#define GRP_REC 0x1ae0   /* op_group (formats/mcam.md: the group block after the cls 0x200 type 0xf record) */
static int walk(mdef_file *f, const char *path, char *err, size_t errn, int part);
static int load(mdef_file *f, const char *path, char *err, size_t errn, int part) {
    memset(f, 0, sizeof *f);
    snprintf(f->path, sizeof f->path, "%s", path);
    FILE *fp = fopen(path, "rb");
    if (!fp) { snprintf(err, errn, "cannot open %s", path); return 0; }
    fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
    if (n <= 0) { fclose(fp); snprintf(err, errn, "%s: empty", path); return 0; }
    f->data = malloc((size_t)n); f->size = (size_t)n;
    if (fread(f->data, 1, (size_t)n, fp) != (size_t)n) { fclose(fp); snprintf(err, errn, "%s: read error", path); mdef_file_free(f); return 0; }
    fclose(fp);
    return walk(f, path, err, errn, part);
}
static int walk(mdef_file *f, const char *path, char *err, size_t errn, int part) {
    int cap = 256; f->rec = malloc(sizeof *f->rec * (size_t)cap);
    size_t off = 0; const uint8_t *d = f->data;
    while (off + 4 <= f->size) {
        uint32_t len = r32(d + off);
        if (!len || off + 4 + len > f->size) break;
        const uint8_t *e = d + off + 4;
        if (f->nrec == cap) { cap *= 2; f->rec = realloc(f->rec, sizeof *f->rec * (size_t)cap); }
        mdef_rec *r = &f->rec[f->nrec++];
        r->ent = e; r->len = len; r->off = (uint32_t)off; r->cls = len >= 4 ? r32(e) : 0; r->sub = -1; r->idn = 0;
        off += 4 + len;
        if (r->cls == 0x200 && len >= 0x6a) {
            int t = r16(e + 0x68);
            if (t == 8 && !f->major && len >= 0x70) { f->major = e[0x6a]; f->minor = e[0x6b]; f->metric = e[0x6f]; }
            if (t == 0xf && off + 4 <= f->size) {          /* the op_group block: u32 count, then the groups and their member lists */
                uint32_t cnt = r32(d + off); size_t o = off + 4;
                for (uint32_t k = 0; k < cnt && o + GRP_REC <= f->size; k++) { int32_t nm = i32(d + o + 0x110); o += GRP_REC + (nm > 0 ? (size_t)nm * 0x17 : 0); }
                off = o;
            } else if (t == 0xe) {                           /* NCI blocks */
                while (off + 0x28 <= f->size) { int32_t mid = i32(d + off); uint64_t sz = r32(d + off + 0x10) | (uint64_t)r32(d + off + 0x14) << 32; off += 0x28; if (!mid) break; off += (size_t)sz; }
            }
            continue;
        }
        if (r->cls == 0x20000) {   /* solids (a part; none in a definition file, machine_def.md 2) */
            f->nrec--; f->solids = 1;
            /* a 2018-or-older part: the solid's frame as mcam_load.c walks it (XT bytes at +0x168, id + name, 18 header bytes, the
               history entries); a newer part's frame is not walked here: the walk stops */
            if (f->major >= 0x1c || len < 0x16c) { off = f->size; break; }
            uint32_t xs = r32(e + 0x168); size_t nl = e[0x49] > 0x1b ? 0x100 : 0x40;
            if (xs > f->size - off || off + xs + 4 + nl + 18 + 4 > f->size) { off = f->size; break; }
            off += xs + 4 + nl + 18;
            uint32_t cnt = r32(d + off); off += 4;
            for (uint32_t k = 0; k < cnt; k++) { if (off + 8 > f->size) { off = f->size; break; } size_t sk = 8 + (size_t)r32(d + off + 4); if (sk > f->size - off) { off = f->size; break; } off += sk; }
            if (off >= f->size) break;
            continue;
        }
        if (r->cls == 0x4000 && len >= 0x38) { r->sub = i32(e + 0x2c); r->idn = i32(e + 0x34); }
    }
    if (off != f->size && !part) { snprintf(err, errn, "%s: records end at 0x%zx of 0x%zx", path, off, f->size); mdef_file_free(f); return 0; }
    f->walked = off;
    return 1;
}
int mdef_file_load(mdef_file *f, const char *path, char *err, size_t errn) { return load(f, path, err, errn, 0); }
int mdef_part_load(mdef_file *f, const char *path, char *err, size_t errn) { return load(f, path, err, errn, 1); }
int mdef_mem_load(mdef_file *f, const uint8_t *data, size_t size, char *err, size_t errn) {
    memset(f, 0, sizeof *f);
    if (!size || !(f->data = malloc(size))) { snprintf(err, errn, "empty"); return 0; }
    memcpy(f->data, data, size); f->size = size;
    return walk(f, "(memory)", err, errn, 1);
}
void mdef_file_free(mdef_file *f) { free(f->data); free(f->rec); memset(f, 0, sizeof *f); }
const mdef_rec *mdef_find(const mdef_file *f, int sub, int32_t idn) {
    for (int i = 0; i < f->nrec; i++) if (f->rec[i].cls == 0x4000 && f->rec[i].sub == sub && (f->rec[i].idn == idn || (!idn && sub == 22))) return &f->rec[i];
    return NULL;
}

/* ---------------------------------------------------------------- ClassEnt (ASSOC 38) archive walk
   MdComponent::Serialize (@180186b70, store branch): the class tags of CMachineComponent and MdComponent (CArchive::SerializeClass:
   u16 0xffff, u16 schema, u16 length, name), CString @this+0xa50, CString name (params +0), u32 +0x78, u32 +0x7c (type), u8 +0x80,
   3 doubles +0x88, 3 +0xa0, 3 +0xb8, the 3x3 doubles +0xd0, u8 +0x181, u16 +0x182 (view), u8, then MdComponentId [24] (params +0x218:
   uid[16], group id, pad), FUN_1801862e0: the ent idns own, prev, next, child (params +0x230 [0], [2], [1], [3]), u32 +0x240 (machine) */
static int cstr_skip(const uint8_t *e, uint32_t len, uint32_t *o) {   /* MFC CString archive length: u8, 0xff -> u16, 0xffff -> u32 */
    if (*o >= len) return 0;
    uint32_t n = e[*o]; *o += 1;
    if (n == 0xff) { if (*o + 2 > len) return 0; n = r16(e + *o); *o += 2; if (n == 0xffff) { if (*o + 4 > len) return 0; n = r32(e + *o); *o += 4; } }
    if (n == 0xfffe) return 0;   /* unicode marker: not met in the disc's files */
    *o += n; return *o <= len;
}
static int tag_skip(const uint8_t *e, uint32_t len, uint32_t *o, const char *name) {
    if (*o + 6 > len || r16(e + *o) != 0xffff) return 0;
    uint32_t n = r16(e + *o + 4);
    if (*o + 6 + n > len || n != strlen(name) || memcmp(e + *o + 6, name, n)) return 0;
    *o += 6 + n; return 1;
}
/* the MdComponent class tag's schema: 0 in every Mastercam 2017 archive on the disc, 2 in the Mastercam 2018 part's (tien.mcam ASSOC 38 / 42);
   -1 not an archive this walk reads */
int mdef_a38_schema(const uint8_t *e, uint32_t len) {
    uint32_t o = 0x68;
    if (len < 0x70 || !tag_skip(e, len, &o, "CMachineComponent") || o + 6 > len || r16(e + o) != 0xffff) return -1;
    int s = r16(e + o + 2);
    return tag_skip(e, len, &o, "MdComponent") ? s : -1;
}
int mdef_a38_uid_off(const uint8_t *e, uint32_t len) {
    if (len < 0x70) return -1;
    uint32_t o = 0x68;
    int sch = mdef_a38_schema(e, len);
    /* the archive is the record's body (ClassEnt: ent +0x56 set) */
    if (!tag_skip(e, len, &o, "CMachineComponent") || !tag_skip(e, len, &o, "MdComponent")) return -1;
    if (sch != 0 && sch != 2) return -1;
    if (!cstr_skip(e, len, &o) || !cstr_skip(e, len, &o)) return -1;
    /* schema 2 (Mastercam 2018 records; from 2018 records, no decompile - user decision POST-2018): the u8 after the u16 view (2017's
       +0x184) is not there; the MdComponentId follows the view (tien.mcam ASSOC 38 / 42: the own ent idn then lands on the record's) */
    o += 4 + 4 + 1 + 18 * 8 + 1 + 2 + (sch == 0);
    if (o + 0x2c > len) return -1;
    if (i32(e + o + 0x18) != i32(e + 0x34)) return -1;   /* the own ent idn = the record's */
    return (int)o;
}

static int a42_params(const uint8_t *e, uint32_t len, uint8_t *p);
int mdef_a38_params(const uint8_t *e, uint32_t len, uint8_t *p) {
    memset(p, 0, MDEF_PARAMS_SIZE);
    if (len < 0x70) return 0;
    int sch = mdef_a38_schema(e, len);
    if (sch == 2) return a42_params(e, len, p);
    if (sch != 0) return 0;
    uint32_t o = 0x68;
    if (!tag_skip(e, len, &o, "CMachineComponent") || !tag_skip(e, len, &o, "MdComponent")) return 0;
    if (!cstr_skip(e, len, &o)) return 0;                                 /* CString this +0xa50 */
    uint32_t s = o; if (!cstr_skip(e, len, &o)) return 0;                 /* the name -> Params +0 (strcpy_s 0x78) */
    { uint32_t q = s, k = e[q++]; if (k == 0xff) { k = r16(e + q); q += 2; } if (k > 0x77) k = 0x77; memcpy(p, e + q, k); }
    static const struct { uint16_t off, n; } F[] = {
        { 0x78, 4 }, { 0x7c, 4 }, { 0x80, 1 }, { 0x88, 24 }, { 0xa0, 24 }, { 0xb8, 24 }, { 0xd0, 72 }, { 0x181, 1 }, { 0x182, 2 },
        { 0x184, 1 }, { 0x218, 0x18 }, { 0x230, 16 }, { 0x240, 4 }, { 0x244, 1 }, { 0x245, 1 }, { 0x248, 4 } };
    for (size_t i = 0; i < sizeof F / sizeof F[0]; i++) {
        if (o + F[i].n > len) return 0;
        memcpy(p + F[i].off, e + o, F[i].n); o += F[i].n;
    }
    if (i32(p + 0x230) != i32(e + 0x34)) return 0;                        /* the own ent idn = the record's (as mdef_a38_uid_off) */
    /* a turret: CTurretComponent::Serialize 0x1800cedb0 goes on after MdComponent's part; its first eleven members into UParams = Params +0x4a0 (0x1800cfc20).
       The stream functions: FUN_1800cb110 a double, FUN_1800cb030 an int, FUN_1800caf50 a short */
    if (tag_skip(e, len, &o, "CTurretComponent")) {
        static const struct { uint16_t off, n; } T[] = { { 0xb0, 8 }, { 0x18, 8 }, { 0x30, 8 }, { 0x28, 2 }, { 0x20, 8 }, { 0x04, 4 }, { 0x08, 8 }, { 0x14, 4 }, { 0x88, 2 }, { 0x10, 2 }, { 0x00, 4 } };
        for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
            if (o + T[i].n > len) return 1;
            memcpy(p + 0x4a0 + T[i].off, e + o, T[i].n); o += T[i].n;
        }
    }
    return 1;
}
/* ---- the Mastercam 2018 archive (MdComponent schema 2; tien.mcam's ASSOC 38 turrets and ASSOC 42 linear axes). From 2018 records, no
   decompile (user decision POST-2018; formats/machine_def.md 2.4): each field put at its 2017 Params / UParams offset where the 2017
   layout has one (mcmachinedef CLinearAxisComponent accessors, mdef_all.c l.132860-134729); fields not mapped are left 0.
     CMachineComponent / MdComponent tags; CString (2017's this+0xa50: empty in the 2018 records); CString name -> +0; u32 +0x78; u32 +0x7c
     type; u8 +0x80; 18 doubles +0x88 .. +0x118; u8 +0x181; u16 +0x182; (2017's u8 +0x184: not there); MdComponentId +0x218 (24);
     the ent idns own, prev, next, child +0x230 [0], [2], [1], [3]; u32 +0x240 machine; 5 bytes (2017 writes 6 here: u8 +0x244, u8 +0x245,
     u32 +0x248 - which one is missing does not show in the records: not mapped); u32 count + bytes (2017's +0x250 blob: not read, as
     2017); f64 (2018 only, 0.1 in every record: not mapped); then the derived class:
     "CLinearAxisComponent" (UParams = Params +0x4a0): CString -> +0x120, CString -> +0x15c (AxisLabel(0 / 1); the records hold the
     same letter twice), then per Common(k) (UParams + 0x90 k, k = 0, 1): i32 -> +0 (WCSAxis / AxisDir: Z 1, X 2, Y 3 - the 2017
     records' values), 33 bytes (0: not mapped), i32 (2 in every record: not mapped), 4 f64 -> +0x18 .. +0x30 (TravelLimits: inch min,
     max, metric min, max); 2 bytes (0: not mapped); i32 -> +0x198 (MachineAxis: Z 3, X 1, Y 2 - as 2017); f64 -> +0x1a0 / +0x1a8
     (MaxFeedrate inch / metric: 1000 / 25000 = tien's stored rapid feed 25000). The archive must end there.
   Other derived classes (CTurretComponent): the MdComponent part only. Returns 2 when the UParams were read, 1 for the MdComponent
   part only, 0 not read */
static int a42_params(const uint8_t *e, uint32_t len, uint8_t *p) {
    uint32_t o = 0x68;
    if (!tag_skip(e, len, &o, "CMachineComponent") || !tag_skip(e, len, &o, "MdComponent")) return 0;
    if (!cstr_skip(e, len, &o)) return 0;
    uint32_t s = o; if (!cstr_skip(e, len, &o)) return 0;
    { uint32_t q = s, k = e[q++]; if (k == 0xff) { k = r16(e + q); q += 2; } if (k > 0x77) k = 0x77; memcpy(p, e + q, k); }
    static const struct { uint16_t off, n; } F[] = {
        { 0x78, 4 }, { 0x7c, 4 }, { 0x80, 1 }, { 0x88, 24 }, { 0xa0, 24 }, { 0xb8, 24 }, { 0xd0, 72 }, { 0x181, 1 }, { 0x182, 2 },
        { 0x218, 0x18 }, { 0x230, 16 }, { 0x240, 4 } };
    for (size_t i = 0; i < sizeof F / sizeof F[0]; i++) {
        if (o + F[i].n > len) return 0;
        memcpy(p + F[i].off, e + o, F[i].n); o += F[i].n;
    }
    if (i32(p + 0x230) != i32(e + 0x34)) return 0;
    o += 5;
    if (o + 4 > len) return 1;
    uint32_t nb = r32(e + o); o += 4;
    if (nb > len - o) return 1;
    o += nb + 8;
    if (!tag_skip(e, len, &o, "CLinearAxisComponent")) return 1;
    uint8_t u[0x1b0]; memset(u, 0, sizeof u);
    for (int k = 0; k < 2; k++) {
        uint32_t q = o; if (!cstr_skip(e, len, &o)) return 1;
        uint32_t n = e[q++]; if (n == 0xff) { n = r16(e + q); q += 2; } if (n > 0x3b) n = 0x3b;
        memcpy(u + 0x120 + 0x3c * k, e + q, n);
    }
    for (int k = 0; k < 2; k++) {
        if (o + 4 + 33 + 4 + 32 > len) return 1;
        memcpy(u + 0x90 * k, e + o, 4); o += 4 + 33 + 4;
        memcpy(u + 0x90 * k + 0x18, e + o, 32); o += 32;
    }
    if (o + 2 + 4 + 16 != len) return 1;
    o += 2; memcpy(u + 0x198, e + o, 4); o += 4; memcpy(u + 0x1a0, e + o, 16);
    memcpy(p + 0x4a0, u, sizeof u);
    return 2;
}
int mdef_comp_params(const mdef_comp *c, uint8_t *p) {
    if (MDEF_CLASSENT_SUB(c->r->sub)) return mdef_a38_params(c->r->ent, c->r->len, p);
    memset(p, 0, MDEF_PARAMS_SIZE);
    if (c->r->len <= 0x68) return 0;
    uint32_t n = c->r->len - 0x68; if (n > MDEF_PARAMS_SIZE) n = MDEF_PARAMS_SIZE;
    memcpy(p, c->r->ent + 0x68, n); return 1;
}

/* ---------------------------------------------------------------- the machine graph */
const char *mdef_comp_name(const mdef_comp *c) {
    static char b[0x80];
    if (c->r->sub == 12) { snprintf(b, sizeof b, "%.*s", 0x77, (const char *)c->r->ent + 0x68); return b; }
    /* the second CString of the archive */
    uint32_t o = 0x68; const uint8_t *e = c->r->ent;
    if (!tag_skip(e, c->r->len, &o, "CMachineComponent") || !tag_skip(e, c->r->len, &o, "MdComponent") || !cstr_skip(e, c->r->len, &o)) return "?";
    uint32_t n = e[o++]; if (n == 0xff) { n = r16(e + o); o += 2; }
    snprintf(b, sizeof b, "%.*s", (int)(n < 0x7f ? n : 0x7f), (const char *)e + o);
    return b;
}
/* component ent idn links: ASSOC 12 ent_idn_type at +0x298 (params +0x230): own, next, prev, child, machine (store_ent_assoc case 0xc
   sets +0x298; InitComponentsFromFile @180056b70 follows the child +0xc and the next sibling +4 of the object's ent_idns) */
static int comp_links(const mdef_rec *r, int uo, int32_t *next, int32_t *child) {
    if (r->sub == 12) { if (r->len < 0x2ac) return 0; *next = i32(r->ent + 0x29c); *child = i32(r->ent + 0x2a4); return 1; }
    if (uo < 0) return 0;
    *next = i32(r->ent + uo + 0x20); *child = i32(r->ent + uo + 0x24); return 1;
}
static int read_comps(mdef_machine *m, int32_t id, int depth, int parent) {
    while (id) {
        const mdef_rec *r = mdef_find(m->f, 12, id);
        if (!r) r = mdef_find(m->f, 38, id);
        for (int s2 = 0x25; !r && s2 <= 0x2a; s2 = MDEF_CLASSENT_NEXT(s2)) r = mdef_find(m->f, s2, id);   /* MDEF_CLASSENT_SUB: 38 first as before, then the others */
        if (!r) { snprintf(m->err, sizeof m->err, "component %d not in the file", id); return 0; }
        if (m->ncomp >= 256) { snprintf(m->err, sizeof m->err, "more than 256 components"); return 0; }
        int uo = MDEF_CLASSENT_SUB(r->sub) ? mdef_a38_uid_off(r->ent, r->len) : -1;
        if (MDEF_CLASSENT_SUB(r->sub) && (uo < 0 || !r->ent[0x56])) { snprintf(m->err, sizeof m->err, "component %d: ClassEnt archive not read", id); return 0; }
        if (MDEF_CLASSENT_SUB(r->sub) && r->ent[0x49] < 0x25) { snprintf(m->err, sizeof m->err, "component %d: ClassEnt older than 0x25 (the +0x2ad fix on an archive): NOT PORTED", id); return 0; }
        int k = m->ncomp++;
        m->comp[k].r = r; m->comp[k].depth = depth; m->comp[k].parent = parent; m->comp[k].a38_uid = uo;
        int32_t next, child;
        if (!comp_links(r, uo, &next, &child)) { snprintf(m->err, sizeof m->err, "component %d: short record", id); return 0; }
        if (child && !read_comps(m, child, depth + 1, k)) return 0;
        id = next;
    }
    return 1;
}
static int machine_read(mdef_machine *m, const mdef_file *f, int32_t idn, int ro);
int mdef_machine_read(mdef_machine *m, const mdef_file *f, int32_t idn) { return machine_read(m, f, idn, 0); }
int mdef_machine_read_ro(mdef_machine *m, const mdef_file *f, int32_t idn) { return machine_read(m, f, idn, 1); }
static int machine_read(mdef_machine *m, const mdef_file *f, int32_t idn, int ro) {
    memset(m, 0, sizeof *m); m->f = f;
    m->mach = mdef_find(f, 22, idn);
    if (!m->mach) { snprintf(m->err, sizeof m->err, "no machine record (ASSOC 22%s)", idn ? " with that id" : ""); return 0; }
    const uint8_t *a = m->mach->ent;
    if (m->mach->len < 0x1388) { snprintf(m->err, sizeof m->err, "machine record 0x%x bytes (0x1388 known)", m->mach->len); return 0; }
    m->type = i32(a + 0x68);
    /* InitComponentsFromFile from Machine base +0xe98 (obj +0xf08) */
    if (!read_comps(m, i32(a + 0xe98), 0, -1)) return 0;
    /* InitGroupsFromFile @180058970: from +0xe9c, next group +0xf0; each group's parameter list from +0xe4, next +0x74
       (CComponentGroup::InitParamListFromFile @1800a04c0) */
    for (int32_t g = i32(a + 0xe9c); g; ) {
        const mdef_rec *r = mdef_find(f, 13, g);
        if (!r || r->len < 0x130) { snprintf(m->err, sizeof m->err, "component group %d not in the file", g); return 0; }
        if (m->ngrp >= 64) { snprintf(m->err, sizeof m->err, "more than 64 component groups"); return 0; }
        mdef_group *G = &m->grp[m->ngrp++]; G->grp = r;
        for (int32_t p = i32(r->ent + 0xe4); p; ) {
            const mdef_rec *q = mdef_find(f, 21, p);
            if (!q || G->nparams >= 32) { snprintf(m->err, sizeof m->err, "group %d: parameter list %d not read", g, p); return 0; }
            G->params[G->nparams++] = q; p = i32(q->ent + 0x74);
        }
        g = i32(r->ent + 0xf0);
    }
    /* InitAxisCombinationsFromFile @180062c30: the ASSOC 15 at +0xea4 lists the combinations; each (CAxisCombination::GetFromFile
       @180013ec0) has its component lists at +0x1e48 / +0x1e4c (wire, Type 5: + +0x1e54; CompList_ent_idn @180012960) */
    if (i32(a + 0xea4)) {
        m->combo_list = mdef_find(f, 15, i32(a + 0xea4));
        if (!m->combo_list) { snprintf(m->err, sizeof m->err, "axis combination list %d not in the file", i32(a + 0xea4)); return 0; }
        int n = i32(m->combo_list->ent + 0x68);
        if (n < 0 || n > 64 || 0x70 + 4u * (uint32_t)n > m->combo_list->len) { snprintf(m->err, sizeof m->err, "axis combination list: %d entries", n); return 0; }
        for (int k = 0; k < n; k++) {
            const mdef_rec *c = mdef_find(f, 26, i32(m->combo_list->ent + 0x70 + 4 * k));
            if (!c || c->len < 0x1ee0) { snprintf(m->err, sizeof m->err, "axis combination %d not read", i32(m->combo_list->ent + 0x70 + 4 * k)); return 0; }
            mdef_combo *C = &m->combo[m->ncombo++]; C->combo = c;
            int nl = m->type == 5 ? 3 : 2;
            static const int lo[3] = { 0x1e48, 0x1e4c, 0x1e54 };
            for (int l = 0; l < nl; l++) {
                int32_t id = i32(c->ent + lo[l]);
                C->lists[l] = id ? mdef_find(f, 15, id) : NULL;
                if (id && !C->lists[l]) { snprintf(m->err, sizeof m->err, "axis combination %d: component list %d not in the file", c->idn, id); return 0; }
            }
            C->nlists = nl;
        }
    }
    /* InitReferencePositionsFromFile (+0xea0) / InitMachiningModesFromFile (+0xea8): no definition file on the disc has them */
    if (!ro && (i32(a + 0xea0) || i32(a + 0xea8))) { snprintf(m->err, sizeof m->err, "reference positions / machining modes: NOT PORTED (no file on the disc has them)"); return 0; }
    return 1;
}

/* ---------------------------------------------------------------- save */
void mdef_saved_free(mdef_saved *s) { for (int i = 0; i < s->n; i++) free(s->rec[i].ent); free(s->rec); memset(s, 0, sizeof *s); }
int32_t mdef_saved_add(mdef_saved *s, int sub, const uint8_t *ent, uint32_t len, int32_t idn) {
    if (s->n == s->cap) { s->cap = s->cap ? 2 * s->cap : 64; s->rec = realloc(s->rec, sizeof *s->rec * (size_t)s->cap); }
    mdef_out *o = &s->rec[s->n++];
    o->sub = sub; o->len = len; o->idn = idn; o->role = 0; o->ref = -1;
    o->ent = malloc(len); memcpy(o->ent, ent, len);
    w32(o->ent + 0x34, (uint32_t)idn);
    return idn;
}
static uint8_t *add(mdef_saved *s, const mdef_rec *r, int32_t idn, const mdef_save_opts *o) {
    mdef_saved_add(s, r->sub, r->ent, r->len, idn);
    uint8_t *e = s->rec[s->n - 1].ent;
    /* store_ent_assoc (mccore @180034c80): +4 = 0 then sel_bit_turn_on(ent, 1) and (ent, 0x100): 01 01; +0x20 (file position) = 0
       (the database writes it); colour / level are the session's (store_ent) */
    e[4] = 1; e[5] = 1; memset(e + 0x20, 0, 8);
    /* the version stamp (machine_def.md 4). store_ent (mccore FUN_1802c4010 @1802c4010) and the file writer (FUN_1802c72c0
       @1802c72c0, every record of a saved part) copy the session globals FUN_1808c4ce0 (@1808c4ce0) sets once: +0x48 / +0x49 = 0x13 /
       0x45, +0x4b / +0x4c = 01 / 05, +0x4d = IsMetric(), +0x4e = 0. +0x4a: store_ent writes product_number() (@1808c4d20, the
       licence's product bits: lathe 1, wire 2, 0x04 -> 3, 0x02 -> 4, router 5, 0x100 -> 6, else 0) only while CEntityIdNumbering's
       state is on (DAT_1812d8368); otherwise the zeroed buffer's 0. The caller gives the session's values (o->product / o->metric) */
    e[0x48] = 0x13; e[0x49] = 0x45; e[0x4b] = 1; e[0x4c] = 5; e[0x4e] = 0;
    if (o->product >= 0) e[0x4a] = (uint8_t)o->product;
    if (o->metric >= 0) e[0x4d] = (uint8_t)o->metric;
    if (o->color >= 0) e[6] = (uint8_t)o->color;
    if (o->level >= 0) w32(e + 8, (uint32_t)o->level);
    return e;
}

/* ---- the paths (machine_def.md 5). Windows path helpers as shlwapi does them */
static void remove_file_spec(char *p) {   /* PathRemoveFileSpecA: drop the last component (keep "X:\") */
    char *s = strrchr(p, '\\');
    if (!s) { p[0] = 0; return; }
    if (s == p + 2 && p[1] == ':') s[1] = 0; else *s = 0;
}
static void add_backslash(char *p, size_t n) { size_t l = strlen(p); if (l && p[l - 1] != '\\' && l + 1 < n) { p[l] = '\\'; p[l + 1] = 0; } }
static const char *find_file_name(const char *p) { const char *b = p; for (const char *q = p; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1; return b; }
/* in place: TokenToPath(buf, 0, 0, 3) (mastercam.dll @180161300): "%MCAMDIR%" at the start -> AppDir(3); the copy back writes the
   new string and its NUL over the buffer, the bytes after stay */
static void token_to_path(char *buf, const mdef_env *env) {
    if (strncmp(buf, "%MCAMDIR%", 9)) return;
    char t[0x400]; snprintf(t, sizeof t, "%s%s", env->mcamdir, buf + 9);
    memcpy(buf, t, strlen(t) + 1);
}
/* TokensToPaths' second pass (@18007b880): "%PROJDIR%" (prjToken) -> the project folder with a backslash */
static void projtoken_to_path(char *buf, const mdef_env *env) {
    if (!env->projdir || !env->projdir[0] || strncmp(buf, "%PROJDIR%", 9)) return;
    char t[0x400]; size_t l = strlen(env->projdir);
    snprintf(t, sizeof t, "%s%s%s", env->projdir, env->projdir[l - 1] != '\\' ? "\\" : "", buf + 9);
    memcpy(buf, t, strlen(t) + 1);
}
/* PathToToken(buf, DIR, TOK, 3) (@18015d220 / @18015d0e0): upper-cased, DIR at the start -> TOK + the rest */
static void path_to_token(char *buf, const char *dir, const char *tok) {
    size_t dl = strlen(dir), bl = strlen(buf);
    if (!dl || bl < dl || strncasecmp(buf, dir, dl)) return;
    char t[0x400]; snprintf(t, sizeof t, "%s%s", tok, buf + dl);
    memcpy(buf, t, strlen(t) + 1);
}
/* CFindMCFile::FileFound (@1801575b0): dir (length > 2) + PathFindFileName(file) exists */
static int file_found(const mdef_env *env, const char *dir, const char *file, char *out, size_t n) {
    if (!file[0] || strlen(dir) <= 2) return 0;
    char d[0x200]; snprintf(d, sizeof d, "%s", dir); add_backslash(d, sizeof d);
    snprintf(out, n, "%s%s", d, find_file_name(file));
    return env->exists(out, env->ctx);
}
/* FindFileInSearchPaths / FindPostFileInSearchPaths: the index of the first folder (a NULL folder is not in the list) */
static int find_in(const mdef_env *env, const char *dirs[], int nd, const char *file, char *out, size_t n) {
    for (int i = 0, k = 0; i < nd; i++) { if (!dirs[i]) continue; if (file_found(env, dirs[i], file, out, n)) return k; k++; }
    return -1;
}
static void bounded_copy(char *dst, const char *src) { size_t l = strlen(src); if (l > 0x103) l = 0x103; memcpy(dst, src, l); dst[l] = 0; }   /* strcpy_s(.., 0x104, ..) */
/* MakeLibSearchPaths (@1800767a0): the file's folder, the default's folder, GetDbFileFolder, AppDir(1) */
static void fix_lib(char *f, const char *dflt_full, const mdef_env *env, int *unknown) {
    char fd[0x400], dd[0x400], found[0x400];
    snprintf(fd, sizeof fd, "%s", f); remove_file_spec(fd); add_backslash(fd, sizeof fd);
    if (dflt_full) { snprintf(dd, sizeof dd, "%s", dflt_full); remove_file_spec(dd); add_backslash(dd, sizeof dd); }
    const char *dirs[4] = { fd, dflt_full ? dd : NULL, env->dbfolder, env->appdir };
    if (find_in(env, dirs, 4, f, found, sizeof found) >= 0) bounded_copy(f, found);
    else if (dflt_full) bounded_copy(f, dflt_full);
    else (*unknown)++;   /* not found and the default not given */
}
/* reduce_filename (mccore): folder, name, extension */
static void split_name(const char *p, char *dir, char *name, char *ext) {
    const char *fn = find_file_name(p); snprintf(dir, 0x200, "%.*s", (int)(fn - p), p);
    const char *dot = strrchr(fn, '.');
    if (dot) { snprintf(name, 0x200, "%.*s", (int)(dot - fn), fn); snprintf(ext, 0x40, "%s", dot); } else { snprintf(name, 0x200, "%s", fn); ext[0] = 0; }
}
/* the control search of FixPathsAndFiles (see mdef_ctrl_search): the folder index found, -1 not found */
static int ctrl_find(const char *ctrl, const mdef_env *env, char *found, size_t n) {
    char d[0x200], nm[0x200], ext[0x40], alt[0x600], fd[0x600];
    split_name(ctrl, d, nm, ext);
    int other = strcasecmp(ext, ".mcam-control") != 0;
    if (other) snprintf(alt, sizeof alt, "%s%s%s", d, nm, ".mcam-control"); else snprintf(alt, sizeof alt, "%s", ctrl);
    snprintf(fd, sizeof fd, "%s", alt); remove_file_spec(fd); add_backslash(fd, sizeof fd);
    const char *dirs[5] = { env->dbfolder, fd, env->machdef_dir, env->dflt_ctrl_dir, env->appdir };
    int i = find_in(env, dirs, 5, alt, found, n);
    if (i < 0 && other) { snprintf(fd, sizeof fd, "%s", ctrl); remove_file_spec(fd); add_backslash(fd, sizeof fd); dirs[1] = fd; i = find_in(env, dirs, 5, ctrl, found, n); }
    return i;
}
int mdef_ctrl_search(const char *ctrl, const mdef_env *env, char *out, size_t n) {
    char c[0x400]; snprintf(c, sizeof c, "%s", ctrl);
    if (env->mcamdir) token_to_path(c, env);
    out[0] = 0;
    char found[0x400];
    if (ctrl_find(c, env, found, sizeof found) < 0) return 0;
    snprintf(out, n, "%s", found); return 1;
}

static int fix_paths(uint8_t *e, const mdef_env *env, char *notes, size_t nn) {
    static const int lib[6] = { 0xab6, 0xbbb, 0xeac, 0xfb1, 0x10b6, 0x11bb };   /* tool lib, insert catalog, holder catalog [inch, mm] */
    char *ctrl = (char *)e + 0x8ac, *post = (char *)e + 0x9b1, *matl = (char *)e + 0xcc0;
    int unknown = 0;
    /* TokensToPaths (@18007b880) */
    token_to_path(ctrl, env); token_to_path(post, env); token_to_path(matl, env);
    for (int k = 0; k < 6; k++) token_to_path((char *)e + lib[k], env);
    projtoken_to_path(matl, env);
    for (int k = 0; k < 6; k++) projtoken_to_path((char *)e + lib[k], env);
    /* FixPathsAndFiles (@180075520), FromMCExtensions (+0x158) clear */
    for (int i = 0; i < 2; i++) {
        fix_lib((char *)e + lib[i], env->dflt_toollib[i], env, &unknown);
        fix_lib((char *)e + lib[2 + i], env->dflt_insert[i], env, &unknown);
        fix_lib((char *)e + lib[4 + i], env->dflt_holder[i], env, &unknown);
    }
    fix_lib(matl, env->dflt_matl, env, &unknown);
    if (!env->machdef_dir || !env->dflt_ctrl_dir || !env->post_dir || !env->dflt_post_dir) unknown++;
    else {
        /* the control: the name with MCCDFileExtension(0x13) ".mcam-control", MakeCDPostSearchPaths (@1800764b0): GetDbFileFolder,
           the file's folder, GetPath(machDefFile), the default control folder, AppDir(1); then the name as written; not found: kept */
        char d[0x200], nm[0x200], ext[0x40], found[0x400], fd[0x600];
        int i = ctrl_find(ctrl, env, found, sizeof found);
        if (i >= 0) { size_t l = strlen(found); if (l > 0x103) l = 0x103; memset(ctrl, 0, 0x104); memcpy(ctrl, found, l); }   /* strcpy0(.., 0x104):
                                                                           the rest of the buffer zeroed (measured: mc-test01.mcam machine 79) */
        /* the post: FindPostFileInSearchPaths (@180074ec0) over MakeCDPostSearchPaths(post, GetPath(postProc)); not found, or found
           after the first two folders with m_ReplacePostOpt 1 (its value after every call): GetPath(dfltPostProc) + the name */
        snprintf(fd, sizeof fd, "%s", post); remove_file_spec(fd); add_backslash(fd, sizeof fd);
        const char *pd[5] = { env->dbfolder, fd, env->machdef_dir, env->post_dir, env->appdir };
        i = find_in(env, pd, 5, post, found, sizeof found);
        if (i >= 0 && i < 2) bounded_copy(post, found);
        else { split_name(post, d, nm, ext); char t[0x400]; snprintf(t, sizeof t, "%s%s%s", env->dflt_post_dir, nm, ext); bounded_copy(post, t); }
    }
    /* SaveParamsToDb: PathsToTokens (@1800779c0) - AppDir(3) -> "%MCAMDIR%"; then the project folder (geo_filename's folder, or
       geo_prefix when the part has no name; PathAddBackslash) -> prjToken (mastercam.dll @1808720b0, static "%PROJDIR%") on the material
       library, the tool libraries and the insert / holder catalogs (not the control / post) */
    path_to_token(ctrl, env->mcamdir, "%MCAMDIR%"); path_to_token(post, env->mcamdir, "%MCAMDIR%"); path_to_token(matl, env->mcamdir, "%MCAMDIR%");
    for (int k = 0; k < 6; k++) path_to_token((char *)e + lib[k], env->mcamdir, "%MCAMDIR%");
    if (env->projdir && env->projdir[0]) {
        char pd[0x200]; snprintf(pd, sizeof pd, "%s", env->projdir); add_backslash(pd, sizeof pd);
        path_to_token(matl, pd, "%PROJDIR%");
        for (int k = 0; k < 6; k++) path_to_token((char *)e + lib[k], pd, "%PROJDIR%");
    }
    if (unknown && notes) { size_t l = strlen(notes); snprintf(notes + l, nn - l, "paths: %d defaults / folders not given; ", unknown); }
    return unknown == 0;
}

/* ---- ConvertUnits (machine_def.md 3.1). InitFromFile (@1800581d0) runs SetUnitConversionType (@18005c1a0): the definition file's
   header (cls 0x200 type 8, +0x6a > 8, +0x6f < 2) against IsMetric(): different -> m_UnitConversionType 3, then CCNCMachine::ConvertUnits
   (@1800531c0) on the machine and, from CMachineComponent::InitFromFile (@18008ce10, vtable +0x120), each component's ConvertUnits.
   Convert (@1800f57d0), type 3: IsMetric() -> * 25.4, else * 0.03937007874015748. The fields as ent offsets (object X = params X - 0x20
   = ent X + 0x48; UParams / GeoParams = params + 0x4a0 .. = ent + 0x508 ..). Every class's slot +0x120 was read from its vftable. */
static void conv_d(uint8_t *e, uint32_t len, uint32_t off, int n, double f) {
    for (int k = 0; k < n; k++) {
        if (off + 8 * (uint32_t)k + 8 > len) return;
        double v; memcpy(&v, e + off + 8 * k, 8); v *= f; memcpy(e + off + 8 * k, &v, 8);
    }
}
/* 1: converted; 0: the class's ConvertUnits is not ported (a ClassEnt archive) */
static int convert_component(uint8_t *e, uint32_t len, int sub, double f) {
    if (sub != 12) return 0;   /* MdToolLocator @180189fd0 / MdMTTailstock @1801a79c0 / MTTurretComponent @1801a8420: archive fields NOT PORTED */
    /* CMachineComponent::ConvertUnits @1800884b0 (object +0xae8 is 1 from the constructor @180086d00): RefPt +0xa8, AnchorPt +0xc0,
       InitPt +0xd8, CurPos +0x180 (p_3d), +0x198 */
    conv_d(e, len, 0xf0, 3, f); conv_d(e, len, 0x108, 3, f); conv_d(e, len, 0x120, 3, f); conv_d(e, len, 0x1c8, 3, f); conv_d(e, len, 0x1e0, 1, f);
    static const struct { int type; uint16_t off[16]; uint8_t n[16]; } T[] = {
        { 4,     { 0x550, 0x5e0 }, { 1, 1 } },                                                   /* CLinearAxisComponent @1800a7b50: PhysicalDir / ProgrammedDir +0x48 */
        { 0x130, { 0x510, 0x528, 0x550, 0x560, 0x578, 0x568 }, { 3, 3, 1, 1, 1, 1 } },          /* CAggregateComponent @180083a40 */
        { 0x131, { 0x510, 0x528 }, { 3, 3 } },                                                   /* CDrillBlockComponent @18009a5f0 */
        { 0xcb,  { 0x510 }, { 3 } },                                                             /* CMultiHeadComponent @1800abab0 */
        { 0xcc,  { 0x510 }, { 3 } },                                                             /* CMultiHeadPiggyComponent @1800ac7a0 */
        { 100,   { 0x590, 0x580, 0x5a0, 0x598, 0x570, 0x588, 0x520, 0x510, 0x508, 0x528, 0x518 }, { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } },   /* CRectTableComponent @1800ad500 */
        { 0xc9,  { 0x578 }, { 1 } },                                                             /* CToolComponent @1800c0ca0: ToolLoc +0x68 */
        { 0x192, { 0x510, 0x520, 0x508 }, { 1, 1, 1 } },                                         /* CLatheCenterComponent @1800a4f80 */
        { 0x191, { 0x548, 0x560, 0x550, 0x558, 0x530, 0x540, 0x538, 0x508, 0x510 }, { 1, 1, 1, 1, 1, 1, 1, 1, 1 } },   /* CTailstockComponent @1800bcf80 */
        { 0x6a,  { 0x518, 0x540, 0x538, 0x528, 0x520, 0x530, 0x550, 0x558, 0x560 }, { 1, 1, 1, 1, 1, 1, 1, 1, 1 } },   /* CChuckComponent @180091100 */
        { 0x6b,  { 0x580, 0x588, 0x5a8, 0x5a0, 0x5c8, 0x5b0, 0x5b8 }, { 1, 2, 1, 1, 1, 1, 1 } },   /* CChuckJawsComponent @1800941f0 */
        { 0x12f, { 0x5b8, 0x5a0, 0x5a8, 0x520, 0x538, 0x528 }, { 1, 1, 1, 1, 1, 1 } },          /* CTurretComponent @1800cd5b0 */
        { 0xce,  { 0x520, 0x508, 0x510 }, { 1, 1, 1 } },                                         /* CLowerGuideComponent @1800a9f60 */
        { 0xcd,  { 0x530, 0x518, 0x520 }, { 1, 1, 1 } },                                         /* CUpperGuideComponent @1800d0460 */
    };   /* the other types (stock, misc, base, rotary axis, guide bushing, wire table, fixture, ATC, steady rest, tool spindle, gang
            tool): the base class's fields only (their slot +0x120 is @1800884b0, or a copy of it: @1800c8ef0, @18009d150) */
    int type = len >= 0xe8 ? i32(e + 0xe4) : 0;
    for (unsigned t = 0; t < sizeof T / sizeof *T; t++) if (T[t].type == type)
        for (int k = 0; k < 16 && T[t].off[k]; k++) conv_d(e, len, T[t].off[k], T[t].n[k], f);
    return 1;
}

/* CCNCMachine::SaveToDb(1) @18005b2c0 */
int mdef_save(const mdef_machine *m, const mdef_save_opts *o, mdef_saved *out, char *notes, size_t nn) {
    memset(out, 0, sizeof *out);
    if (notes && nn) notes[0] = 0;
    int32_t id = o->first_idn, gid = o->group_id;
    const uint8_t *ma = m->mach->ent;
    /* the units conversion factor (0: none; ConvertUnits above) */
    double conv = 0;
    if (o->units >= 0 && m->f->major > 8 && m->f->metric < 2 && m->f->metric != o->units) conv = o->units ? 25.4 : 0.03937007874015748;
    /* 1. CDataStreams::SaveToDb: the machine's data streams. InitFromFile sets DataStreams_ent_idn 0 unless FromMCExtensions and the
       CDataStreams object is the constructed one: NOT DECODED - the definition file's ASSOC 29 at +0x135c is written */
    int32_t ds = 0;
    {
        /* CDataStreams::SaveToEnt (@1800d4c30): a zeroed ent, 0x4000, type 0x1d, the stream names at +0x68 + 0x50 k (strcpy_s 0x4f, at
           most 8). Not loaded from the file (FromMCExtensions clear), the names are CDataStreams::Init's (@1800d4870): Format(string, k)
           for k = 1..8, the string "Stream %d (not used)" (MCMachineDefRes.dll string table 0x8c3; Init loads id 0x964 - the id mapping
           NOT DECODED, the text as every definition file and part on the disc has it). The record length 0x2e8 as measured */
        uint8_t ent[0x2e8]; memset(ent, 0, sizeof ent); w32(ent, 0x4000); w32(ent + 0x2c, 0x1d);
        for (int k = 0; k < 8; k++) snprintf((char *)ent + 0x68 + 0x50 * k, 0x4f, "Stream %d (not used)", k + 1);
        mdef_rec r = { ent, sizeof ent, 0, 0x4000, 29, 0 };
        ds = id++; add(out, &r, ds, o);
    }
    /* 2. SaveComponentsToDb: pre-order (self, children, next sibling) = the read order; ids handed out in that order */
    int32_t cid[256];
    for (int k = 0; k < m->ncomp; k++) cid[k] = id++;
    for (int k = 0; k < m->ncomp; k++) {
        const mdef_comp *c = &m->comp[k];
        int32_t next = 0, prev = 0, child = 0;
        for (int j = k + 1; j < m->ncomp && m->comp[j].depth >= c->depth; j++) if (m->comp[j].depth == c->depth && m->comp[j].parent == c->parent) { next = cid[j]; break; }
        for (int j = k - 1; j >= 0 && m->comp[j].depth >= c->depth; j--) if (m->comp[j].depth == c->depth && m->comp[j].parent == c->parent) { prev = cid[j]; break; }
        if (k + 1 < m->ncomp && m->comp[k + 1].parent == k) child = cid[k + 1];
        uint8_t *e = add(out, c->r, cid[k], o); out->rec[out->n - 1].role = 1; out->rec[out->n - 1].ref = (int)(c->r - m->f->rec);
        if (conv != 0 && !convert_component(e, c->r->len, c->r->sub, conv) && notes) {
            size_t l = strlen(notes); snprintf(notes + l, nn - l, "ConvertUnits of ClassEnt component %d NOT PORTED; ", c->r->idn);
        }
        /* CAggregateComponent / CDrillBlockComponent::InitFromFile (@180084730): ImportAggregateEntities (@1800840d0) stores the
           component's ASSOC 16 list (UParams +0 = ent +0x508), its ASSOC 17 stations and their ASSOC 3 tools (through the tool system)
           before the machine records: NOT PORTED - ent +0x508 keeps the definition's id */
        if (c->r->sub == 12 && c->r->len >= 0x50c && (i32(e + 0xe4) == 0x130 || i32(e + 0xe4) == 0x131) && i32(e + 0x508) > 0 && notes) {
            size_t l = strlen(notes); snprintf(notes + l, nn - l, "component %d: aggregate entities (ASSOC 16 %d) NOT PORTED; ", c->r->idn, i32(e + 0x508));
        }
        if (c->r->sub == 12) {
            /* InitComponentsFromFile: a record older than 0x25 (+0x49) gets +0x2ad ^= 8 (none on the disc: 0x41 / 0x45) */
            if (c->r->ent[0x49] < 0x25 && c->r->len > 0x2ad) e[0x2ad] ^= 8;
            /* ResolveRelationPtrsToEntIdsAndSaveToDb (@18008df10): ent_idn_type own / next / prev / child; machine: 0 (the machine's id
               is zeroed by InitializeAllEntIdnsUsedByMachine and written last) */
            w32(e + 0x298, (uint32_t)cid[k]); w32(e + 0x29c, (uint32_t)next); w32(e + 0x2a0, (uint32_t)prev); w32(e + 0x2a4, (uint32_t)child); w32(e + 0x2a8, 0);
            w32(e + 0x290, (uint32_t)gid);                                         /* MdComponentId (params +0x218) group id */
            if (i32(e + 0xe4) == 0x12d && c->r->len >= 0x524) w32(e + 0x520, (uint32_t)gid);   /* CToolSpindleComponent: MdComponentId at UParams +8 */
        } else {
            int u = c->a38_uid;
            w32(e + u + 0x10, (uint32_t)gid);
            w32(e + u + 0x18, (uint32_t)cid[k]); w32(e + u + 0x1c, (uint32_t)prev); w32(e + u + 0x20, (uint32_t)next); w32(e + u + 0x24, (uint32_t)child); w32(e + u + 0x28, 0);
        }
    }
    /* 3. SaveGroupsToDb: per group its parameter list (ASSOC 21, own +0x70, next +0x74) then the group (CComponentGroup::SaveToDb
       @1800a1cb0: +0xe4 list, +0xe8 first component, +0xec own, +0xf0 next, +0xf4 previous; MdComponentId group id +0x10d) */
    int32_t gidn[64];
    {
        int32_t nid = id;
        for (int g = 0; g < m->ngrp; g++) { nid += m->grp[g].nparams; gidn[g] = nid++; }
    }
    for (int g = 0; g < m->ngrp; g++) {
        const mdef_group *G = &m->grp[g];
        int32_t first = G->nparams ? id : 0;
        for (int p = 0; p < G->nparams; p++) {
            uint8_t *e = add(out, G->params[p], id, o); out->rec[out->n - 1].role = 2;
            /* CComponentGroupParams::SaveToDb (@1800a3760): own +0x70, next +0x74 (set by the next one's save), prev +0x78 = the previous'
               in-memory prev (Params(prev) + 0x10 = its +0x18): 0, except the last's record, rewritten with the previous' own; +0xec = own
               in the record only (local_2870), so a list's earlier entries keep their file value when the next one rewrites them */
            int last = p + 1 == G->nparams;
            w32(e + 0x70, (uint32_t)id); w32(e + 0x74, (uint32_t)(last ? 0 : id + 1));
            w32(e + 0x78, (uint32_t)(last && p ? id - 1 : 0));
            if (last) w32(e + 0xec, (uint32_t)id);
            id++;
        }
        uint8_t *e = add(out, G->grp, gidn[g], o); out->rec[out->n - 1].role = 3; id = gidn[g] + 1;
        int32_t fc = 0, fcf = i32(G->grp->ent + 0xe8);
        for (int k = 0; k < m->ncomp; k++) if (m->comp[k].r->idn == fcf) fc = cid[k];
        w32(e + 0xe4, (uint32_t)first); w32(e + 0xe8, (uint32_t)fc); w32(e + 0xec, (uint32_t)gidn[g]);
        /* next: set when the next group saves (it rewrites this one); prev: Params(prev) + 0x8c = the previous group's in-memory prev
           (0), corrected in the database only for the group being saved - so only the last group keeps the previous one's id */
        w32(e + 0xf0, (uint32_t)(g + 1 < m->ngrp ? gidn[g + 1] : 0)); w32(e + 0xf4, (uint32_t)(g && g + 1 == m->ngrp ? gidn[g - 1] : 0));
        w32(e + 0x10d, (uint32_t)gid);
    }
    /* 4. SaveAxisCombinationsToDb @180064060: per combination its component lists (SaveCompEntlistToDb, ASSOC 15: count +0x68, ids
       +0x70) then the combination (CAxisCombination::SaveToDb @180017dc0: groups +0x1e40 / +0x1e44 (+0x1e50 wire), lists +0x1e48 /
       +0x1e4c (+0x1e54 wire); MdComponentIds' group ids +0x1e68 / +0x1e80 / +0x1e98 / +0x1eb4 / +0x1ed0); then the list of combinations */
    int32_t cmb[64];
    for (int c = 0; c < m->ncombo; c++) {
        const mdef_combo *C = &m->combo[c];
        static const int lo[3] = { 0x1e48, 0x1e4c, 0x1e54 }, go[3] = { 0x1e40, 0x1e44, 0x1e50 };
        int32_t lid[3] = { 0, 0, 0 };
        for (int l = 0; l < C->nlists; l++) {
            if (!C->lists[l]) continue;
            lid[l] = id; uint8_t *e = add(out, C->lists[l], id++, o); out->rec[out->n - 1].role = 4;
            int n = i32(e + 0x68);
            for (int q = 0; q < n && 0x70 + 4u * (uint32_t)q + 4 <= C->lists[l]->len; q++) {
                int32_t v = i32(e + 0x70 + 4 * q), nv = 0;
                for (int k = 0; k < m->ncomp; k++) if (m->comp[k].r->idn == v) nv = cid[k];
                w32(e + 0x70 + 4 * q, (uint32_t)nv);
            }
        }
        cmb[c] = id; uint8_t *e = add(out, C->combo, id++, o); out->rec[out->n - 1].role = 5;
        for (int l = 0; l < C->nlists; l++) {
            w32(e + lo[l], (uint32_t)lid[l]);
            int32_t gf = i32(C->combo->ent + go[l]), ng = 0;
            for (int g = 0; g < m->ngrp; g++) if (m->grp[g].grp->idn == gf) ng = gidn[g];
            w32(e + go[l], (uint32_t)ng);
        }
        static const int mg[5] = { 0x1e68, 0x1e80, 0x1e98, 0x1eb4, 0x1ed0 };
        for (int q = 0; q < 5; q++) w32(e + mg[q], (uint32_t)gid);
    }
    int32_t clist = 0;
    if (m->combo_list) {
        clist = id; uint8_t *e = add(out, m->combo_list, id++, o); out->rec[out->n - 1].role = 6;
        for (int c = 0; c < m->ncombo; c++) w32(e + 0x70 + 4 * c, (uint32_t)cmb[c]);
    } else if (notes) { size_t l = strlen(notes); snprintf(notes + l, nn - l, "no axis combinations: MakeDefaultAxisCombination NOT PORTED; "); }
    /* 5. reference positions / machining modes: none (mdef_machine_read refuses them) */
    /* 6. SaveControlToDb @18005ae70: the control's records (branch mdef-control) */
    int32_t ctl = 0;
    /* the control and post paths as the in-memory machine has them: FixPathsAndFiles ran in InitFromFile (section 5; the copy here is
       tokenised again, the callback expands "%MCAMDIR%"); the post at +0x9b1 = the path + 0x105 */
    if (o->save_control) {
        uint8_t *fx = malloc(m->mach->len); memcpy(fx, ma, m->mach->len);
        if (o->env && m->mach->len >= 0xab6) fix_paths(fx, o->env, NULL, 0);
        ctl = o->save_control(o->control_ctx, m, (const char *)fx + 0x8ac, &id, out);
        free(fx);
    }
    /* 7. SaveParamsToDb @18005b130: the machine record */
    uint8_t *e = add(out, m->mach, id, o); out->rec[out->n - 1].role = 7;
    /* CCNCMachine::ConvertUnits @1800531c0: Dynamics() (object +0x138) +0x38 = ent +0x100 */
    if (conv != 0) conv_d(e, m->mach->len, 0x100, 1, conv);
    w32(e + 0xe90, (uint32_t)id); w32(e + 0xe94, (uint32_t)ctl);
    w32(e + 0xe98, (uint32_t)(m->ncomp ? cid[0] : 0));
    w32(e + 0xe9c, (uint32_t)(m->ngrp ? gidn[0] : 0));
    w32(e + 0xea0, 0); w32(e + 0xea4, (uint32_t)clist); w32(e + 0xea8, 0);
    w32(e + 0x1340, (uint32_t)gid);          /* the machine's MdComponentId (obj +0x13a0) group id */
    w32(e + 0x135c, (uint32_t)ds);           /* DataStreams_ent_idn (obj +0x13cc), set by CDataStreams::SaveToDb */
    e[0x1358] = 0;                           /* InitFromFile: this[0x13c8] = 0 */
    e[0x1360] = 0;                           /* DisplayMappedParams (obj +0x13d0) = 0 */
    /* the file writer (mccore FUN_1802c72c0 @1802c72c0) sets an ASSOC 22's +0x1350 to the double 19.0 in every saved part */
    if (m->mach->len >= 0x1358) { static const uint8_t v19[8] = { 0, 0, 0, 0, 0, 0, 0x33, 0x40 }; memcpy(e + 0x1350, v19, 8); }
    if (o->env) fix_paths(e, o->env, notes, nn);
    else if (notes) { size_t l = strlen(notes); snprintf(notes + l, nn - l, "paths not modelled; "); }
    id++;
    return 1;
}

/* ---------------------------------------------------------------- rewrite (Machine Group Properties' OK) */
/* CGroupPg0::OnOK (mastercam FUN_1801e0a40 @1801e0a40) writes the machine of an existing group back in place:
     SaveControlToDb (@18005ae70)          - the control (WriteControlToDB with the stored Ctrl_ent_idn): NOT PORTED, records kept
     SaveParamsToDb (@18005b130)           - the record exists: GetParams over ent +0x68, rewrite_ent_assoc(ent, 1)
     SaveGroupsToDb(1) (@18005b0d0)        - CComponentGroup::RewriteToDb (@1800a1900): object +8 (0x130 bytes) over ent +0x68,
                                             rewrite_ent_assoc(ent, 1); the parameter lists (ASSOC 21) are not rewritten
     SaveComponentsToDb(base, 1) (@18005ad90) - pre-order, vftable +0x138: CMachineComponent::RewriteToDb (@18008e380) /
                                             MdComponent::RewriteToDb (@180186930, the ClassEnt archive)
     DeleteUnusedEnts (@180055850)         - deletes the machine's ent idns no longer used: none when nothing was removed
     SaveEntInds (@18005b000)              - in memory only
   rewrite_ent_assoc (mccore @1800347e0) with its second argument set stamps ent +0x30 with _time32() and calls rewrite_ent(ent, 2)
   (@1802c5800 -> write_ent). The axis combinations, data streams and reference positions are not rewritten. */
static void rw_time(uint8_t *e, const mdef_rewrite_opts *o, const mdef_rec *r) { if (!o->keep_time) w32(e + 0x30, o->now); else memcpy(e + 0x30, r->ent + 0x30, 4); }
static uint8_t *rw_add(mdef_saved *out, const mdef_machine *m, const mdef_rec *r, int role) {
    mdef_saved_add(out, r->sub, r->ent, r->len, r->idn);
    out->rec[out->n - 1].ref = (int)(r - m->f->rec); out->rec[out->n - 1].role = role;
    return out->rec[out->n - 1].ent;
}
int mdef_rewrite(const mdef_machine *m, const mdef_rewrite_opts *o, mdef_saved *out, char *notes, size_t nn) {
    memset(out, 0, sizeof *out);
    if (notes && nn) notes[0] = 0;
    if (!m->mach) return 0;
    if (notes && i32(m->mach->ent + 0xe94)) { size_t l = strlen(notes); snprintf(notes + l, nn - l, "control %d: WriteControlToDB NOT PORTED (records kept); ", i32(m->mach->ent + 0xe94)); }
    /* SaveParamsToDb: PathsToTokens, GetParams, rewrite, TokensToPaths. The caller's edit is the dialog's copy written over the
       machine's parameters (CGroupPg0::OnOK's pages); an unchanged machine gives its own bytes back */
    uint8_t *e = rw_add(out, m, m->mach, 7);
    if (o->edit_machine) o->edit_machine(o->edit_ctx, e, m->mach->len);
    rw_time(e, o, m->mach);
    int32_t mach_idn = i32(m->mach->ent + 0xe90);   /* Machine_ent_idn = params +0xe28 */
    for (int g = 0; g < m->ngrp; g++) { e = rw_add(out, m, m->grp[g].grp, 3); rw_time(e, o, m->grp[g].grp); }
    /* CMachineComponent::RewriteToDb: the object's ent_idn_type (params +0x230 = ent +0x298: own, next, prev, child, machine) gets
       child = 0 when the tree has no child (+0xaa0), prev = 0 with no previous sibling (+0xa90), next = 0 with no next sibling
       (+0xa98); machine = the machine's Machine_ent_idn. The others keep the stored values (the loaded tree is not renumbered).
       Then the parameters (0xa10 bytes) over ent +0x68 unless the record holds a ClassEnt (+0x56): MdComponent::RewriteToDb has the
       archive written from the object (vftable +0x78), its MdComponentId carrying the same ent idns */
    for (int k = 0; k < m->ncomp; k++) {
        const mdef_comp *c = &m->comp[k];
        int has_next = 0, has_prev = 0, has_child = k + 1 < m->ncomp && m->comp[k + 1].parent == k;
        for (int j = k + 1; j < m->ncomp && m->comp[j].depth >= c->depth; j++) if (m->comp[j].depth == c->depth && m->comp[j].parent == c->parent) { has_next = 1; break; }
        for (int j = k - 1; j >= 0 && m->comp[j].depth >= c->depth; j--) if (m->comp[j].depth == c->depth && m->comp[j].parent == c->parent) { has_prev = 1; break; }
        e = rw_add(out, m, c->r, 1);
        int a12 = c->r->sub == 12, u = c->a38_uid;
        int on = a12 ? 0x29c : u + 0x20, op = a12 ? 0x2a0 : u + 0x1c, oc = a12 ? 0x2a4 : u + 0x24, om = a12 ? 0x2a8 : u + 0x28;
        if (!has_next) w32(e + on, 0);
        if (!has_prev) w32(e + op, 0);
        if (!has_child) w32(e + oc, 0);
        w32(e + om, (uint32_t)mach_idn);
        rw_time(e, o, c->r);
    }
    return 1;
}
/* the file with the rewritten records over the stored ones (same lengths: an in-place rewrite); 1 ok */
int mdef_file_patch(const mdef_file *f, const mdef_saved *s, uint8_t **data, size_t *size) {
    *data = malloc(f->size); if (!*data) return 0;
    memcpy(*data, f->data, f->size); *size = f->size;
    for (int i = 0; i < s->n; i++) {
        const mdef_out *q = &s->rec[i];
        if (q->ref < 0 || q->ref >= f->nrec || f->rec[q->ref].len != q->len) { free(*data); *data = NULL; return 0; }
        memcpy(*data + f->rec[q->ref].off + 4, q->ent, q->len);
    }
    return 1;
}
