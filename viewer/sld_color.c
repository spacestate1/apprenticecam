/* sld_color.c - solid face / feature colours in the part's data (sld_color.h; formats/model_prep.md 11). */
#include "sld_color.h"
#include "xt_mesh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int sld_xt_colors(const uint8_t *xt, size_t n, int **col) {
    *col = NULL; if (!xt || !n) return -1;
    XtSchema *s = xt_schema_for(xt, n); if (!s) return -1;
    char e[128]; return xt_face_colors(s, xt, n, col, e);
}
uint8_t *sld_xt_set_colors(const uint8_t *xt, size_t n, const int *want, int nwant, size_t *outn, char *err, size_t en) {
    *outn = 0; XtSchema *s = xt ? xt_schema_for(xt, n) : NULL;
    if (!s) { snprintf(err, en, "Parasolid schema file not found"); return NULL; }
    uint8_t *o = NULL; char e[128] = "";
    if (!xt_set_face_colors(s, xt, n, want, nwant, &o, outn, e)) { snprintf(err, en, "%s", e); return NULL; }
    return o;
}

/* the base's +0x40 / +0x41: its last two bytes (FUN_180266560 writes them last when ver > 0xf; hist_ok = ver >= 0x18) */
int sld_op_color(const Solid *S, int k, int *c) {
    if (!S->hist_ok || k < 0 || k >= S->nops || S->ops[k].base_n < 2) return 0;
    const uint8_t *q = S->ops_raw + S->ops[k].off + S->ops[k].base_n - 2;
    if (c) *c = q[1];
    return q[0] != 0;
}
void sld_op_color_set(Solid *S, int k, int on, int c) {
    if (!S->hist_ok || k < 0 || k >= S->nops || S->ops[k].base_n < 2) return;
    uint8_t *q = S->ops_raw + S->ops[k].off + S->ops[k].base_n - 2;
    if (on) { q[0] = 1; q[1] = (uint8_t)c; } else q[0] = 0;          /* FUN_180262fd0 clears the flag only (+0x41 kept) */
}
static uint32_t r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
/* the n1 / n2 records of op k: calls fn on each (38 bytes: id u64, kind u32, op u32, ref1, ref2 u64, x28 u32, b2c, b2d) */
static uint8_t *rec_walk(Solid *S, int k, uint64_t id, int clear) {
    const SolidOp *o = &S->ops[k]; uint8_t *p = S->ops_raw + o->off, *end = S->ops_raw + o->off + o->base_n;
    for (int l = 0; l < 2; l++) {
        if (p + 4 > end) return NULL;
        uint32_t n = r32(p); p += 4;
        if ((size_t)n * 38 > (size_t)(end - p)) return NULL;
        for (uint32_t i = 0; i < n; i++, p += 38) {
            if (clear) { p[36] = 0; p[37] = 0; continue; }
            uint64_t v; memcpy(&v, p, 8); if (v == id) return p;
        }
    }
    return NULL;
}
uint8_t *sld_rec_find(Solid *S, uint64_t id, int *op) {
    if (!S->hist_ok || !S->ops_raw) return NULL;
    for (int k = S->nops - 1; k >= 0; k--) { uint8_t *r = rec_walk(S, k, id, 0); if (r) { if (op) *op = k; return r; } }   /* the last op first (FUN_18026a240) */
    return NULL;
}
void sld_rec_clear_colors(Solid *S) { for (int k = 0; S->hist_ok && S->ops_raw && k < S->nops; k++) rec_walk(S, k, 0, 1); }

int sld_brick_colors(uint8_t **xt, size_t *xn, uint8_t **bxt, size_t *bn, SldOp *op, int ne, const int *fcol, int nf, char *err, size_t en) {
    int any = 0; for (int i = 0; i < nf; i++) any |= fcol[i] >= 0;
    if (!any) return 1;
    /* the writer (occt/occt_xt.cpp "faces, surfaces, loops, fins") adds the FACE nodes in TopExp order of the body: node ordinal j = TopExp face j;
       the records follow the op copy's face LIST (xt_body_order; FUN_1802656b0 over PK_BODY_ask_faces, formats/surface_selection.md 7.10) */
    int *Fo = NULL;
    for (int pass = 0; pass < 2; pass++) {
        uint8_t **b = pass ? bxt : xt; size_t *n = pass ? bn : xn;
        if (!*b) continue;
        XtSchema *s = xt_schema_for(*b, *n); if (!s) { free(Fo); snprintf(err, en, "Parasolid schema file not found"); return 0; }
        char e[128] = "";
        if (pass == 1 || !*bxt) {
            int *E = NULL, ke = 0, kf = 0; free(Fo); Fo = NULL;
            if (!xt_body_order(s, *b, *n, &E, &ke, &Fo, &kf, e) || kf != nf) { free(E); free(Fo); snprintf(err, en, "%s", e[0] ? e : "face count"); return 0; }
            free(E);
        }
        int *w = malloc(sizeof(int) * (size_t)nf);
        for (int i = 0; i < nf; i++) w[i] = fcol[i] >= 0 ? fcol[i] : -2;
        uint8_t *o = NULL; size_t on = 0;
        int ok = xt_set_face_colors(s, *b, *n, w, nf, &o, &on, e);
        free(w);
        if (!ok) { free(Fo); snprintf(err, en, "%s", e); return 0; }
        free(*b); *b = o; *n = on;
    }
    for (int p = 0; Fo && p < nf && ne + p < op->n1; p++) { int c = Fo[p] >= 0 && Fo[p] < nf ? fcol[Fo[p]] : -1; if (c >= 0) { op->e1[ne + p].b2c = 1; op->e1[ne + p].b2d = (uint8_t)c; } }
    free(Fo);
    return 1;
}
