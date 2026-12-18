// planes_write - see planes_write.h. The archive is read token by token (class tags, object tags, plain bytes: the grammar of formats/planes_archive.md 3,
// as mcam_load.c planes_archive) and written again with MFC's own index table, so entries can be left out or added.
#include "planes_write.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PW_MAX 2048
typedef struct { const uint8_t *b; size_t n, p; int bad, k; char cls[PW_MAX][24]; int sch[PW_MAX]; } Rd;
typedef struct { uint8_t *b; size_t n, cap; int k, nc, mute; struct { char n[24]; int idx; } c[16]; } Wr;

static void w_raw(Wr *w, const void *d, size_t n) {
    if (w->mute) return;
    if (w->n + n > w->cap) { w->cap = (w->n + n) * 2 + 1024; uint8_t *q = realloc(w->b, w->cap); if (!q) abort(); w->b = q; }
    memcpy(w->b + w->n, d, n); w->n += n;
}
static void w_u8(Wr *w, unsigned v) { uint8_t b = (uint8_t)v; w_raw(w, &b, 1); }
static void w_u16(Wr *w, unsigned v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; w_raw(w, b, 2); }
static void w_u32(Wr *w, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; w_raw(w, b, 4); }
static void w_f64(Wr *w, double v) { w_raw(w, &v, 8); }
static void w_str(Wr *w, const char *s) { size_t n = strlen(s); if (n >= 0xff) { w_u8(w, 0xff); w_u16(w, (unsigned)n); } else w_u8(w, (unsigned)n); w_raw(w, s, n); }
/* a class tag: known -> 0x8000 | index, else 0xffff schema length name (the class takes an index); OBJ: the object takes the next index */
static void w_tag(Wr *w, const char *name, int schema, int obj) {
    if (w->mute) return;
    int i = 0; while (i < w->nc && strcmp(w->c[i].n, name)) i++;
    if (i < w->nc) w_u16(w, 0x8000u | (unsigned)w->c[i].idx);
    else {
        w_u16(w, 0xffff); w_u16(w, (unsigned)schema); w_u16(w, (unsigned)strlen(name)); w_raw(w, name, strlen(name));
        if (w->nc < 16) { snprintf(w->c[w->nc].n, sizeof w->c[0].n, "%s", name); w->c[w->nc++].idx = ++w->k; }
    }
    if (obj) w->k++;
}
static unsigned r_u16(Rd *r) { if (r->p + 2 > r->n) { r->bad = 1; return 0; } unsigned v = r->b[r->p] | r->b[r->p + 1] << 8; r->p += 2; return v; }
static uint32_t r_u32(Rd *r) { uint32_t a = r_u16(r); return a | (uint32_t)r_u16(r) << 16; }
static void c_raw(Rd *r, Wr *w, size_t n) { if (r->bad || r->p + n > r->n) { r->bad = 1; return; } w_raw(w, r->b + r->p, n); r->p += n; }
static void c_str(Rd *r, Wr *w) {                                            /* AfxReadStringLength + the bytes, copied as they are */
    size_t at = r->p; int wide = 0; uint32_t k = 0;
    for (;;) {
        if (r->p >= r->n) { r->bad = 1; return; }
        k = r->b[r->p++];
        if (k == 0xff) { k = r_u16(r); if (k == 0xfffe) { wide = 1; continue; } if (k == 0xffff) k = r_u32(r); }
        break;
    }
    size_t body = (size_t)k * (wide ? 2 : 1), hd = r->p - at;
    if (r->bad || r->p + body > r->n) { r->bad = 1; return; }
    w_raw(w, r->b + at, hd + body); r->p += body;
}
static const char *c_tag(Rd *r, Wr *w, int obj) {                            /* the class name; "" = null object */
    unsigned t = r_u16(r); int idx;
    if (r->bad) return "";
    if (t == 0xffff) {
        unsigned sch = r_u16(r), ln = r_u16(r);
        if (r->bad || ln >= 24 || r->p + ln > r->n || r->k + 1 >= PW_MAX) { r->bad = 1; return ""; }
        idx = ++r->k; memcpy(r->cls[idx], r->b + r->p, ln); r->cls[idx][ln] = 0; r->sch[idx] = (int)sch; r->p += ln;
    } else if (t & 0x8000 && t != 0xffff) idx = t & 0x7fff;
    else { if (t || !obj) r->bad = 1; else w_u16(w, 0); return ""; }          /* a back reference or a big tag: not met in a planes archive */
    if (idx < 1 || idx >= PW_MAX || !r->cls[idx][0]) { r->bad = 1; return ""; }
    if (obj) r->k++;
    w_tag(w, r->cls[idx], r->sch[idx], obj);
    return r->cls[idx];
}
static void c_level(Rd *r, Wr *w, const char *want) { if (strcmp(c_tag(r, w, 0), want)) r->bad = 1; }
static void c_p3d(Rd *r, Wr *w) { c_level(r, w, "P3D"); c_raw(r, w, 32); }
static void c_m33(Rd *r, Wr *w) { c_level(r, w, "Matrix33"); for (int i = 0; i < 3 && !r->bad; i++) c_p3d(r, w); }
static void c_base(Rd *r, Wr *w) { c_level(r, w, "PlaneBase"); c_level(r, w, "PlaneID"); c_raw(r, w, 24); c_m33(r, w); c_str(r, w); c_raw(r, w, 2); }
static void c_plane(Rd *r, Wr *w) {
    c_level(r, w, "Plane"); c_base(r, w); c_raw(r, w, 4);
    for (int i = 0; i < 4 && !r->bad; i++) { c_level(r, w, "PlanePoint"); c_p3d(r, w); c_raw(r, w, 50); }
    c_raw(r, w, 4 + 4 + 1 + 4 * 4 + 1 + 4 + 1); c_str(r, w); c_raw(r, w, 1 + 4 + 4 + 1 + 4 + 4);   /* +0x330 .. +0x374 */
}
static void w_p3d(Wr *w, const double *v) { w_tag(w, "P3D", 2, 0); for (int i = 0; i < 3; i++) w_f64(w, v[i]); w_f64(w, 2e-7); }   /* P3D::P3D 0x18042f700: the tolerance */
/* a plane made by Plane(Matrix33, PlaneType) 0x1803d66e0 (Plane::Init 0x1803daf20's values, +0x374 = 2) + SetName + SetWorkOffset(-1) + the origin;
   PlanePoint::Init's bytes: as on every plane of the sample parts */
static void w_plane(Wr *w, const McamPlaneInfo *a, int color) {
    static const uint8_t ppt[50] = { [10] = 0x56, [11] = 1 }; const double z[3] = { 0, 0, 0 };
    char key[80]; snprintf(key, sizeof key, "{00000000-0000-0000-0000-000000000000}~2~%d", a->id);    /* FUN_1802a3660's key; PlaneID(2): a zero GUID */
    w_str(w, key); w_tag(w, "Plane", 4, 1); w_tag(w, "Plane", 4, 0); w_tag(w, "PlaneBase", 4, 0); w_tag(w, "PlaneID", 1, 0);
    for (int i = 0; i < 4; i++) w_u32(w, 0);
    w_u32(w, 2); w_u32(w, (uint32_t)a->id);
    w_tag(w, "Matrix33", 2, 0); for (int i = 0; i < 3; i++) w_p3d(w, a->m + 3 * i);
    w_str(w, a->name); w_u8(w, 0); w_u8(w, 0); w_u32(w, 0);                       /* +0x118, +0x119, +0x128 */
    for (int i = 0; i < 4; i++) { w_tag(w, "PlanePoint", 2, 0); w_p3d(w, i ? z : a->org); w_raw(w, ppt, sizeof ppt); }
    w_u32(w, (uint32_t)a->wofs); w_u32(w, 1); w_u8(w, 0); w_u32(w, 2); w_u32(w, 0xffffffffu); w_u32(w, (uint32_t)color); w_u32(w, (uint32_t)a->coord);   /* +0x330 .. +0x348 */
    w_u8(w, 1); w_u32(w, 0); w_u8(w, 0); w_str(w, ""); w_u8(w, 1); w_u32(w, 0); w_u32(w, (uint32_t)a->ptype); w_u8(w, 0); w_u32(w, 0); w_u32(w, 2);       /* +0x34c .. +0x374 */
}
int planes_write_add(const uint8_t *b, size_t n, const McamPlaneInfo *add, int nadd, int color, int strip, uint8_t **o, size_t *on, char *err, size_t errn) {
    enum { MAXP = 1024 };
    McamPlaneInfo *pl = calloc(MAXP, sizeof *pl); Rd *r = calloc(1, sizeof *r); Wr w; memset(&w, 0, sizeof w);
    int np = pl ? mcam_planes_list(b, n, pl, MAXP) : -1, ok = 0;
    if (!r || np < 0 || np >= MAXP) { snprintf(err, errn, "the part's planes archive was not read to its end"); goto done; }
#define DROP(q) (strip && (q)->cls == 2 && (q)->id > 7 && !(q)->b118)
    int kept = 0, nskip = 0; uint8_t skip[64] = { 0 }; if (nadd > 64) { snprintf(err, errn, "too many planes"); goto done; }
    for (int i = 0; i < np; i++) if (!DROP(&pl[i])) {
        kept++;
        for (int k = 0; k < nadd; k++) if (pl[i].cls == 2 && pl[i].id == add[k].id) {
            if (!memcmp(pl[i].m, add[k].m, sizeof add[k].m) && !strcmp(pl[i].name, add[k].name)) { skip[k] = 1; nskip++; continue; }   /* written by an earlier save */
            snprintf(err, errn, "plane id %d is in use in the part", add[k].id); goto done;
        }
    }
    r->b = b; r->n = n;
    c_level(r, &w, "MastercamPlanes");
    /* SystemPlanes::Serialize: the schema decides the two old fields */
    c_level(r, &w, "SystemPlanes"); { int sv = 0; for (int i = 1; i <= r->k; i++) if (!strcmp(r->cls[i], "SystemPlanes")) sv = r->sch[i];
        if (sv < 4) c_raw(r, &w, 6);
        c_m33(r, &w); c_p3d(r, &w); if (sv < 3) c_raw(r, &w, 4); }
    c_raw(r, &w, 32); for (int i = 0; i < 4 && !r->bad; i++) c_m33(r, &w);
    for (int i = 0; i < 4 && !r->bad; i++) c_p3d(r, &w);
    c_raw(r, &w, 16);
    unsigned cnt = r_u16(r); if (cnt == 0xffff || (int)cnt != np) r->bad = 1;    /* every value a plane (no null ones) */
    w_u16(&w, (unsigned)(kept + nadd - nskip));
    for (int i = 0; i < np && !r->bad; i++) {
        w.mute = DROP(&pl[i]);
        c_str(r, &w); const char *cn = c_tag(r, &w, 1);
        if (!strcmp(cn, "Plane")) c_plane(r, &w); else if (!strcmp(cn, "PlaneBase")) c_base(r, &w); else r->bad = 1;
        w.mute = 0;
    }
    if (r->bad || r->p != r->n) { snprintf(err, errn, "the part's planes archive was not read to its end"); goto done; }
    for (int k = 0; k < nadd; k++) if (!skip[k]) w_plane(&w, &add[k], color);
    *o = w.b; *on = w.n; w.b = NULL; ok = 1;
done:
    free(w.b); free(pl); free(r);
    return ok;
}
