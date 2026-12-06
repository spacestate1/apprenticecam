/* probe_data.c - reader / writer of the Probe op's stored Renishaw Productivity+ program (probe_data.h; formats/probe.md 3.1 - 3.1.2, 14).
 *
 * Port of tools/probe_data.py (the decode, checked there on the two Mastercam sample parts) to C. Every format rule cites the
 * PP_prgProgram / PP_prpPropCollection function (Renishaw Productivity+ 2.1.0.26, Ghidra dumps ~/mastercam-re/work/probe/dump/,
 * type libraries work/probe/tlbdump/) or mcprobe.dll (dump/mcprobe_all.c). */
#include "probe_data.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

/* ---------------------------------------------------------------- small helpers */
static void *xm(size_t n) { void *p = malloc(n ? n : 1); if (!p) abort(); return p; }
static void *xr(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) abort(); return p; }
static char *xstrndup(const char *s, size_t n) { char *d = xm(n + 1); memcpy(d, s, n); d[n] = 0; return d; }
static char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void seterr(char *err, size_t n, const char *fmt, ...) {
    if (!err || !n) return;
    va_list ap; va_start(ap, fmt); vsnprintf(err, n, fmt, ap); va_end(ap);
}

typedef struct { char *s; size_t n, cap; } Sb;
static void sb_put(Sb *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2 + 64; b->s = xr(b->s, b->cap); }
    memcpy(b->s + b->n, s, n); b->n += n; b->s[b->n] = 0;
}
static void sb_cat(Sb *b, const char *s) { sb_put(b, s, strlen(s)); }
static void sb_printf(Sb *b, const char *fmt, ...) {
    char tmp[512]; va_list ap; va_start(ap, fmt); int k = vsnprintf(tmp, sizeof tmp, fmt, ap); va_end(ap);
    if (k < 0) return;
    if ((size_t)k < sizeof tmp) { sb_put(b, tmp, (size_t)k); return; }
    char *big = xm((size_t)k + 1); va_start(ap, fmt); vsnprintf(big, (size_t)k + 1, fmt, ap); va_end(ap);
    sb_put(b, big, (size_t)k); free(big);
}
static char *sb_take(Sb *b) { if (!b->s) return xstrdup(""); return b->s; }

/* UTF-16LE <-> UTF-8 (lossless for well-formed UTF-16; a lone surrogate fails) */
static char *u16_to_u8(const uint8_t *p, size_t nbytes) {
    if (nbytes & 1) return NULL;
    Sb b = { 0 };
    for (size_t i = 0; i + 1 < nbytes; i += 2) {
        uint32_t c = p[i] | (uint32_t)p[i + 1] << 8;
        if (c >= 0xd800 && c < 0xdc00) {
            if (i + 3 >= nbytes) { free(b.s); return NULL; }
            uint32_t d = p[i + 2] | (uint32_t)p[i + 3] << 8;
            if (d < 0xdc00 || d >= 0xe000) { free(b.s); return NULL; }
            c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00); i += 2;
        } else if (c >= 0xdc00 && c < 0xe000) { free(b.s); return NULL; }
        char o[4]; size_t k;
        if (c < 0x80) { o[0] = (char)c; k = 1; }
        else if (c < 0x800) { o[0] = (char)(0xc0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); k = 2; }
        else if (c < 0x10000) { o[0] = (char)(0xe0 | c >> 12); o[1] = (char)(0x80 | ((c >> 6) & 63)); o[2] = (char)(0x80 | (c & 63)); k = 3; }
        else { o[0] = (char)(0xf0 | c >> 18); o[1] = (char)(0x80 | ((c >> 12) & 63)); o[2] = (char)(0x80 | ((c >> 6) & 63)); o[3] = (char)(0x80 | (c & 63)); k = 4; }
        sb_put(&b, o, k);
    }
    return sb_take(&b);
}
static uint8_t *u8_to_u16(const char *s, size_t *nbytes) {
    size_t n = strlen(s), o = 0; uint8_t *out = xm(n * 4 + 2);
    const unsigned char *p = (const unsigned char *)s;
    for (size_t i = 0; i < n;) {
        uint32_t c = p[i];
        if (c < 0x80) i++;
        else if ((c & 0xe0) == 0xc0 && i + 1 < n) { c = (c & 31) << 6 | (p[i + 1] & 63); i += 2; }
        else if ((c & 0xf0) == 0xe0 && i + 2 < n) { c = (c & 15) << 12 | (p[i + 1] & 63) << 6 | (p[i + 2] & 63); i += 3; }
        else if (i + 3 < n) { c = (c & 7) << 18 | (p[i + 1] & 63) << 12 | (p[i + 2] & 63) << 6 | (p[i + 3] & 63); i += 4; }
        else { c = 0xfffd; i++; }
        if (c >= 0x10000) {
            uint32_t h = 0xd800 + ((c - 0x10000) >> 10), l = 0xdc00 + ((c - 0x10000) & 0x3ff);
            out[o++] = (uint8_t)h; out[o++] = (uint8_t)(h >> 8); out[o++] = (uint8_t)l; out[o++] = (uint8_t)(l >> 8);
        } else { out[o++] = (uint8_t)c; out[o++] = (uint8_t)(c >> 8); }
    }
    *nbytes = o; return out;
}

/* split at CRLF: n parts (a trailing CRLF gives a last empty part) */
static char **split_crlf(const char *s, int *n) {
    int cap = 16, k = 0; char **v = xm(sizeof *v * (size_t)cap);
    const char *a = s;
    for (;;) {
        const char *e = strstr(a, "\r\n");
        if (k + 1 >= cap) { cap *= 2; v = xr(v, sizeof *v * (size_t)cap); }
        if (!e) { v[k++] = xstrdup(a); break; }
        v[k++] = xstrndup(a, (size_t)(e - a)); a = e + 2;
    }
    *n = k; return v;
}
static void free_strv(char **v, int n) { for (int i = 0; i < n; i++) free(v[i]); free(v); }

/* ---------------------------------------------------------------- RENCDS (PP_prgProgram CppuCompressor) */
/* symbols: PTR_s_ABCDEFGHIJKLMNOPQRSTUVWXYZ012345_180428d60 */
static const char RENCDS_ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345";
#define RENCDS_HDR "RENCDS;1;"

/* FUN_180214470 (FiveBitUnEncode): "RENCDS;1;<n>;" + symbols, MSB first; refused unless floor(symbols * 5 / 8) == n */
static uint8_t *rencds_unencode(const char *line, size_t *n) {
    size_t hl = strlen(RENCDS_HDR);
    if (strncmp(line, RENCDS_HDR, hl)) return NULL;
    const char *sc = strchr(line + hl, ';');
    if (!sc || sc - (line + hl) > 10 || sc == line + hl) return NULL;
    for (const char *q = line + hl; q < sc; q++) if (!isdigit((unsigned char)*q)) return NULL;
    size_t want = (size_t)strtoul(line + hl, NULL, 10);
    const char *sym = sc + 1; size_t ns = strlen(sym);
    if (ns * 5 / 8 != want) return NULL;
    uint8_t *out = xm(want); size_t o = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < ns && o < want; i++) {
        const char *f = strchr(RENCDS_ALPHABET, sym[i]);
        if (!f || !sym[i]) { free(out); return NULL; }
        acc = (acc << 5) | (uint32_t)(f - RENCDS_ALPHABET); bits += 5;
        if (bits >= 8) { out[o++] = (uint8_t)(acc >> (bits - 8)); bits -= 8; acc &= (1u << bits) - 1; }
    }
    *n = o; return out;
}

/* FUN_1802141d0 (FiveBitEncode), state machine 0..4 with a 32-bit accumulator; 0 shifted in past the end
   (tools/probe_data.py rencds_encode_bytes, same steps) */
static char *rencds_encode_raw(const uint8_t *b, size_t n) {
    Sb s = { 0 };
    sb_printf(&s, RENCDS_HDR "%zu;", n);
    int st = 0; uint32_t acc = 0; size_t i = 0;
    for (;;) {
        acc <<= 8;
        if (i < n) acc |= b[i];
        i++;
        char c;
        if (st == 0) { st = 3; c = RENCDS_ALPHABET[(acc >> 3) & 31]; }
        else if (st == 1) { st = 4; c = RENCDS_ALPHABET[(acc >> 4) & 31]; }
        else {
            int sh0 = st == 2 ? 5 : st == 3 ? 6 : 7, nst = st - 2, sh2 = st - 2;
            char c0 = RENCDS_ALPHABET[(acc >> sh0) & 31];
            sb_put(&s, &c0, 1);
            if (n < i) break;
            st = nst; c = RENCDS_ALPHABET[(acc >> sh2) & 31];
        }
        sb_put(&s, &c, 1);
        if ((i == n && st == 0) || n < i) break;
    }
    return sb_take(&s);
}

uint8_t *prb_rencds_decode(const char *line, size_t *n) {
    size_t cn; uint8_t *c = rencds_unencode(line, &cn);
    if (!c) return NULL;
    /* FUN_180214780 -> FUN_180234090: zlib inflate, window bits 15, zlib header */
    z_stream z; memset(&z, 0, sizeof z);
    if (inflateInit2(&z, 15) != Z_OK) { free(c); return NULL; }
    size_t cap = cn * 8 + 256, o = 0; uint8_t *out = xm(cap);
    z.next_in = c; z.avail_in = (uInt)cn;
    int r;
    do {
        if (o == cap) { cap *= 2; out = xr(out, cap); }
        z.next_out = out + o; z.avail_out = (uInt)(cap - o);
        r = inflate(&z, Z_NO_FLUSH);
        o = cap - z.avail_out;
    } while (r == Z_OK);
    inflateEnd(&z); free(c);
    if (r != Z_STREAM_END) { free(out); return NULL; }
    *n = o; return out;
}

char *prb_rencds_encode(const uint8_t *bytes, size_t n) {
    /* FUN_180234490: deflateInit2(level -1 (= 6), Z_DEFLATED, 15, memLevel 8, strategy 0) */
    z_stream z; memset(&z, 0, sizeof z);
    if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15, 8, Z_DEFAULT_STRATEGY) != Z_OK) return NULL;
    size_t cap = deflateBound(&z, (uLong)n) + 64; uint8_t *c = xm(cap);
    z.next_in = (Bytef *)bytes; z.avail_in = (uInt)n; z.next_out = c; z.avail_out = (uInt)cap;
    int r = deflate(&z, Z_FINISH);
    size_t cn = cap - z.avail_out; deflateEnd(&z);
    if (r != Z_STREAM_END) { free(c); return NULL; }
    char *s = rencds_encode_raw(c, cn); free(c); return s;
}

/* ---------------------------------------------------------------- numbers */
void prb_number(char *buf, size_t n, double v, int prec) {
    /* FUN_18001ad20 (PP_prpPropCollection): "%.*f", then trailing '0's and a trailing '.' removed */
    snprintf(buf, n, "%.*f", prec, v);
    if (prec > 0) {
        size_t k = strlen(buf);
        while (k && buf[k - 1] == '0') buf[--k] = 0;
        if (k && !isdigit((unsigned char)buf[k - 1])) buf[--k] = 0;
    }
}
/* "%g" as msvcr100 formats it (the Renishaw DLLs link the VC2010 runtime, probe.md 1): a 3-digit exponent */
static void msvc_g(char *buf, size_t n, double v) {
    char t[64]; snprintf(t, sizeof t, "%g", v);
    char *e = strchr(t, 'e');
    if (e && (e[1] == '+' || e[1] == '-')) {
        size_t digs = strlen(e + 2);
        if (digs < 3) { char sign = e[1]; int ex = atoi(e + 2); *e = 0; snprintf(buf, n, "%.40se%c%03d", t, sign, ex); return; }
    }
    snprintf(buf, n, "%s", t);
}

/* ---------------------------------------------------------------- TOLERANCE (PP_prpPropCollection, prpTolerance.h) */
#define NOT_SIGN "\xc2\xac"     /* U+00AC, the element field separator */

static char **split_on(const char *s, const char *sep, int *n) {
    int cap = 8, k = 0; char **v = xm(sizeof *v * (size_t)cap); size_t sl = strlen(sep);
    const char *a = s;
    for (;;) {
        const char *e = strstr(a, sep);
        if (k + 1 >= cap) { cap *= 2; v = xr(v, sizeof *v * (size_t)cap); }
        if (!e) { v[k++] = xstrdup(a); break; }
        v[k++] = xstrndup(a, (size_t)(e - a)); a = e + sl;
    }
    *n = k; return v;
}

static int hexval(const char *s, uint32_t *v) {
    if (!*s) return -1;
    char *e; unsigned long x = strtoul(s, &e, 16);
    if (*e) return -1;
    *v = (uint32_t)x; return 0;
}

int prb_tolerance_parse(const char *value, PrbTolerance *t) {
    /* reader FUN_18003f6d0: tokens on '#'; header "%X" = kind | 0x100 (bMarkAsDefault) | 0x200 (bMarkAsNone); kind =
       EprpToleranceType: 0 none, 1 linear / 2 angular (one SprpLinearTolInfo), 3 rectangular (three: X / Y / Z), 4 GD&T linear (one
       SprpGDTInfo), 5 GD&T rectangular (three) */
    memset(t, 0, sizeof *t);
    int np; char **p = split_on(value, "#", &np);
    if (hexval(p[0], &t->hdr)) { free_strv(p, np); return -1; }
    t->kind = (int)(t->hdr & 0xff);
    static const int nel[6] = { 0, 1, 1, 3, 1, 3 };
    if (t->kind > 5) { free_strv(p, np); return -1; }
    int ne = nel[t->kind], gdt = t->kind >= 4;
    if (np - 1 < ne) { free_strv(p, np); return -1; }
    t->nelem = ne;
    for (int i = 0; i < ne; i++) {
        PrbTolElem *e = &t->elem[i]; e->gdt = gdt; e->raw = xstrdup(p[1 + i]);
        int nf; char **f = split_on(p[1 + i], NOT_SIGN, &nf);
        uint32_t w;
        if (!gdt) {
            /* FUN_18003e280: "%X¬%X¬%lg¬%lg¬%lg" = flags (1 bActive +4, 2 bAbsoluteBounds +0x30), nEditFlags +0x34, dbNominalValue +8,
               dbUpperBound +0x10, dbLowerBound +0x18 (SprpLinearTolInfo field order, typelib) */
            if (nf != 5 || hexval(f[0], &w) || hexval(f[1], &e->edit)) { free_strv(f, nf); free_strv(p, np); prb_tolerance_free(t); return -1; }
            e->active = (w & 1) != 0; e->absolute_bounds = (w & 2) != 0;
            e->nominal = strtod(f[2], NULL); e->upper = strtod(f[3], NULL); e->lower = strtod(f[4], NULL);
            if (w & ~3u) { free_strv(f, nf); free_strv(p, np); prb_tolerance_free(t); return -1; }
        } else {
            /* FUN_18003de70: "%X¬%g" = (+0xc eMaterialModifier) << 24 | (+0x44 nEditFlags) << 16 | (+8 eType) << 8 | flags, then
               dbToleranceValue (+0x10); flags 1 bActive, 2 bRadial (+0x40), 4 / 8 / 0x10 bDatum1..3Active (+0x41..+0x43), 0x20 / 0x40 /
               0x80 = datum plane string 1..3 (+0x28 / +0x30 / +0x38) not empty -> appended "¬" + string in that order */
            if (nf < 2 || hexval(f[0], &w)) { free_strv(f, nf); free_strv(p, np); prb_tolerance_free(t); return -1; }
            e->gflags = w & 0xff; e->active = (int)(w & 1); e->gdt_type = (int)((w >> 8) & 0xff); e->edit = (w >> 16) & 0xff; e->mat_mod = (int)(w >> 24);
            e->value = strtod(f[1], NULL);
            int k = 2;
            for (int d = 0; d < 3; d++)
                if (e->gflags & (0x20u << d)) { if (k >= nf) { free_strv(f, nf); free_strv(p, np); prb_tolerance_free(t); return -1; } e->datum[d] = xstrdup(f[k++]); }
            if (k != nf) { free_strv(f, nf); free_strv(p, np); prb_tolerance_free(t); return -1; }
        }
        free_strv(f, nf);
    }
    if (np > 1 + ne) {
        Sb r = { 0 };
        for (int i = 1 + ne; i < np; i++) { if (i > 1 + ne) sb_cat(&r, "#"); sb_cat(&r, p[i]); }
        t->rest = sb_take(&r);
    }
    free_strv(p, np);
    return 0;
}

char *prb_tolerance_build(const PrbTolerance *t) {
    Sb b = { 0 };
    sb_printf(&b, "%X", t->hdr);
    for (int i = 0; i < t->nelem; i++) {
        const PrbTolElem *e = &t->elem[i];
        char a[64], c[64], d[64];
        if (!e->gdt) {
            msvc_g(a, sizeof a, e->nominal); msvc_g(c, sizeof c, e->upper); msvc_g(d, sizeof d, e->lower);
            sb_printf(&b, "#%X" NOT_SIGN "%X" NOT_SIGN "%s" NOT_SIGN "%s" NOT_SIGN "%s", (unsigned)(e->active | e->absolute_bounds << 1),
                      e->edit, a, c, d);
        } else {
            msvc_g(a, sizeof a, e->value);
            sb_printf(&b, "#%X" NOT_SIGN "%s", (unsigned)((uint32_t)e->mat_mod << 24 | (e->edit & 0xff) << 16 | (uint32_t)e->gdt_type << 8 | e->gflags), a);
            for (int k = 0; k < 3; k++) if (e->gflags & (0x20u << k)) { sb_cat(&b, NOT_SIGN); sb_cat(&b, e->datum[k] ? e->datum[k] : ""); }
        }
    }
    if (t->rest) { sb_cat(&b, "#"); sb_cat(&b, t->rest); }
    return sb_take(&b);
}

void prb_tolerance_free(PrbTolerance *t) {
    for (int i = 0; i < 3; i++) { free(t->elem[i].raw); for (int d = 0; d < 3; d++) free(t->elem[i].datum[d]); }
    free(t->rest); memset(t, 0, sizeof *t);
}

/* ---------------------------------------------------------------- property lines (PP_prpPropCollection FUN_18004e810) */
static char *unescape(const char *v, int multi) {
    /* FUN_18004e810: '~' -> "\$", '|' -> "\&"; MULTI_STRING also '#' -> "#1", CRLF -> "#2" */
    Sb b = { 0 };
    for (const char *p = v; *p; p++) {
        if (p[0] == '\\' && p[1] == '$') { sb_cat(&b, "~"); p++; }
        else if (p[0] == '\\' && p[1] == '&') { sb_cat(&b, "|"); p++; }
        else if (multi && p[0] == '#' && p[1] == '1') { sb_cat(&b, "#"); p++; }
        else if (multi && p[0] == '#' && p[1] == '2') { sb_cat(&b, "\r\n"); p++; }
        else sb_put(&b, p, 1);
    }
    return sb_take(&b);
}

static void prop_decode(PrbProp *p) {
    const char *v = p->raw;
    switch (p->type) {
    case PRB_DT_ANGLE: case PRB_DT_LINEAR: case PRB_DT_DOUBLE: case PRB_DT_FORM: case PRB_DT_FULL_PRECISION:
        p->num = strtod(v, NULL); break;
    case PRB_DT_POSITION: case PRB_DT_VECTOR: {
        /* FUN_180040700: "%s;%s;%s" */
        const char *a = v; for (int k = 0; k < 3; k++) { char *e; p->v[k] = strtod(a, &e); a = *e == ';' ? e + 1 : e; }
        break; }
    case PRB_DT_ENUM: p->ival = (int64_t)strtoll(v, NULL, 16); break;          /* "%x" */
    case PRB_DT_LONG: p->ival = (int64_t)strtoll(v, NULL, 10); break;          /* GetPropertyString of a long */
    case PRB_DT_TOLERANCE:
        p->tol = xm(sizeof *p->tol);
        if (prb_tolerance_parse(v, p->tol)) { free(p->tol); p->tol = NULL; }
        break;
    case PRB_DT_MULTI_STRING_UNICODE: p->str = unescape(v, 1); break;
    default: p->str = unescape(v, 0); break;
    }
}

typedef struct { uint32_t type, id, parent; int32_t name; int dtype; } PrbRegRow;
typedef struct { uint32_t type; const char *cls; unsigned long long init; int first, n; } PrbRegClass;
typedef struct { uint32_t type, id; int32_t value, name; } PrbEnumRow;
#include "probe_props_tab.inc"

int prb_prop_reg(uint32_t stype, uint32_t pid, uint32_t *parent, int32_t *name_id, int *dtype) {
    for (size_t c = 0; c < sizeof prb_reg_classes / sizeof *prb_reg_classes; c++) {
        if (prb_reg_classes[c].type != stype) continue;
        for (int i = 0; i < prb_reg_classes[c].n; i++) {
            const PrbRegRow *r = &prb_reg_rows[prb_reg_classes[c].first + i];
            if (r->id == pid) { if (parent) *parent = r->parent; if (name_id) *name_id = r->name; if (dtype) *dtype = r->dtype; return 1; }
        }
        return 0;
    }
    return 0;
}

int prb_enum_count(uint32_t stype, uint32_t pid) {
    int n = 0;
    for (size_t i = 0; i < sizeof prb_enum_rows / sizeof *prb_enum_rows; i++) n += prb_enum_rows[i].type == stype && prb_enum_rows[i].id == pid;
    return n;
}
int prb_enum_item(uint32_t stype, uint32_t pid, int k, int32_t *value, int32_t *name_id) {
    for (size_t i = 0; i < sizeof prb_enum_rows / sizeof *prb_enum_rows; i++)
        if (prb_enum_rows[i].type == stype && prb_enum_rows[i].id == pid && k-- == 0) {
            if (value) *value = prb_enum_rows[i].value;
            if (name_id) *name_id = prb_enum_rows[i].name;
            return 1;
        }
    return 0;
}
int32_t prb_enum_name_id(uint32_t stype, uint32_t pid, int32_t value) {
    for (size_t i = 0; i < sizeof prb_enum_rows / sizeof *prb_enum_rows; i++)
        if (prb_enum_rows[i].type == stype && prb_enum_rows[i].id == pid && prb_enum_rows[i].value == value) return prb_enum_rows[i].name;
    return -1;
}

const char *prb_type_class(uint32_t type) {
    for (size_t c = 0; c < sizeof prb_reg_classes / sizeof *prb_reg_classes; c++) if (prb_reg_classes[c].type == type) return prb_reg_classes[c].cls;
    return NULL;
}

int prb_props_parse(const char *line, PrbProp **props, int *nprops, char *err, size_t errn) {
    *props = NULL; *nprops = 0;
    if (!*line) return 0;
    if (line[0] != '~') { seterr(err, errn, "property line does not start with ~"); return -1; }
    int n = 0, cap = 0; PrbProp *v = NULL;
    const char *a = line + 1;
    for (;;) {
        const char *e = strchr(a, '~'); if (!e) e = a + strlen(a);
        if (n == cap) { cap = cap ? 2 * cap : 16; v = xr(v, sizeof *v * (size_t)cap); }
        PrbProp *p = &v[n]; memset(p, 0, sizeof *p); p->name_id = -1; p->reg_type = -1;
        const char *q = a;
        while (q < e && ((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'f'))) q++;     /* "%x" id */
        if (q == a || q >= e || *q < 'g' || *q > 'n') { seterr(err, errn, "bad property token at %d", (int)(a - line)); prb_props_free(v, n); return -1; }
        p->id = (uint32_t)strtoul(a, NULL, 16);
        p->bits = *q++ - 'g';
        if (p->bits & 4) {
            const char *bar = memchr(q, '|', (size_t)(e - q));
            if (!bar) { seterr(err, errn, "edit flags without |"); prb_props_free(v, n); return -1; }
            char t[16]; size_t l = (size_t)(bar - q); if (l == 0 || l > 8) { prb_props_free(v, n); return -1; }
            memcpy(t, q, l); t[l] = 0; p->edit = (uint32_t)strtoul(t, NULL, 16); q = bar + 1;
        }
        if (q >= e) { seterr(err, errn, "no type char"); prb_props_free(v, n); return -1; }
        /* type char: '0' + t below 10, else 'a' + t */
        p->type = isdigit((unsigned char)*q) ? *q - '0' : *q - 'a';
        q++;
        p->raw = xstrndup(q, (size_t)(e - q));
        prop_decode(p);
        n++;
        if (!*e) break;
        a = e + 1;
    }
    *props = v; *nprops = n; return 0;
}

char *prb_props_build(const PrbProp *props, int nprops) {
    Sb b = { 0 };
    for (int i = 0; i < nprops; i++) {
        const PrbProp *p = &props[i];
        char tc = (char)(p->type < 10 ? '0' + p->type : 'a' + p->type);
        sb_printf(&b, "~%x%c", p->id, 'g' + p->bits);
        if (p->bits & 4) sb_printf(&b, "%X|", p->edit);
        sb_put(&b, &tc, 1); sb_cat(&b, p->raw);
    }
    return sb_take(&b);
}

void prb_props_free(PrbProp *props, int nprops) {
    for (int i = 0; i < nprops; i++) {
        free(props[i].raw); free(props[i].str);
        if (props[i].tol) { prb_tolerance_free(props[i].tol); free(props[i].tol); }
    }
    free(props);
}

/* ---------------------------------------------------------------- statements (PP_prgProgram prgBaseStatement.cpp) */
static int name_only_number(uint32_t type) {
    /* FUN_18004b890 empties the name, FUN_180052f50 reads "%d" only: 0x13xxxxxx except Label 0x13080000, 0x120c0000, 0x120d0000 */
    return ((type & 0x1f000000) == 0x13000000 && type != 0x13080000) || type == 0x120c0000 || type == 0x120d0000;
}

typedef struct { char **v; int n, i; char *err; size_t errn; } LineCur;

static int parse_one(LineCur *c, PrbStatement *s);

static int parse_header(const char *h, PrbStatement *s, int *nkids, char *err, size_t errn) {
    /* FUN_180052f50: "%X|%01X" first; digit F -> "%X|%01X%03X%05X%X %l[^|]|%l[^|]", else "%X|%03X%X %l[^|]|%l[^|]" */
    const char *bar = strchr(h, '|');
    if (!bar) { seterr(err, errn, "statement header without |: %.40s", h); return -1; }
    char tmp[32]; size_t l = (size_t)(bar - h); if (!l || l > 8) return -1;
    memcpy(tmp, h, l); tmp[l] = 0;
    if (hexval(tmp, &s->unit_mode)) { seterr(err, errn, "bad header: %.40s", h); return -1; }
    const char *code = bar + 1, *sp = strchr(code, ' ');
    if (!sp) { seterr(err, errn, "header without name field: %.40s", h); return -1; }
    size_t cl = (size_t)(sp - code);
    if (cl < 4 || cl > 24) { seterr(err, errn, "bad header code: %.40s", h); return -1; }
    char cd[32]; memcpy(cd, code, cl); cd[cl] = 0;
    uint32_t t3, id;
    if ((cd[0] == 'F' || cd[0] == 'f') && cl > 9) {
        char a[4] = { cd[1], cd[2], cd[3], 0 }, b[6]; memcpy(b, cd + 4, 5); b[5] = 0;
        if (hexval(a, &t3) || hexval(b, &s->x48) || hexval(cd + 9, &id)) return -1;
        s->has_x48 = 1;
    } else {
        char a[4] = { cd[0], cd[1], cd[2], 0 };
        if (hexval(a, &t3) || hexval(cd + 3, &id)) return -1;
    }
    s->type = (t3 + 0x1000) << 16; s->id = id;
    const char *f = sp + 1, *fe = strchr(f, '|');
    if (!fe) { seterr(err, errn, "name field without |: %.40s", h); return -1; }
    char *field = xstrndup(f, (size_t)(fe - f));
    /* the count: header " %d%s|" written when the child list +0xf8 is not empty (FUN_1800d0480 = its count) */
    int cnt = 0;
    if (name_only_number(s->type)) {
        cnt = atoi(field); s->name = xstrdup("");
        if (*field && strspn(field, "0123456789") != strlen(field)) { free(field); seterr(err, errn, "unexpected name field: %.40s", h); return -1; }
    } else {
        /* swscanf "%d%s": 2 conversions -> count + name (the name stops at white space); else the whole field is the name */
        size_t j = strspn(field, "0123456789");
        if (j && field[j] && !isspace((unsigned char)field[j])) {
            cnt = atoi(field); s->name = xstrdup(field + j);
            if (s->type == 0x12050000) cnt = 0;           /* GCodeBlock: the reader zeroes the count */
        } else {
            s->name = xstrdup(field);
            if (j) cnt = atoi(field);
        }
    }
    free(field);
    /* " %X" per +0x70 entry */
    const char *x = fe + 1;
    while (*x) {
        while (*x == ' ') x++;
        if (!*x) break;
        char *e; unsigned long v = strtoul(x, &e, 16);
        if (e == x) { seterr(err, errn, "bad extra field: %.40s", h); return -1; }
        s->extra = xr(s->extra, sizeof *s->extra * (size_t)(s->nextra + 1)); s->extra[s->nextra++] = (uint32_t)v; x = e;
    }
    *nkids = cnt;
    return 0;
}

static void reg_fill(PrbStatement *s) {
    for (int i = 0; i < s->nprops; i++) {
        PrbProp *p = &s->props[i];
        p->registered = prb_prop_reg(s->type, p->id, &p->parent, &p->name_id, &p->reg_type);
    }
}

static int parse_one(LineCur *c, PrbStatement *s) {
    memset(s, 0, sizeof *s);
    if (c->i >= c->n) { seterr(c->err, c->errn, "statement text ends early"); return -1; }
    int nk;
    if (parse_header(c->v[c->i], s, &nk, c->err, c->errn)) return -1;
    c->i++;
    /* CprgGCodeBlock's writer (vtable +0xa0 = FUN_1801deaa0, prgGCodeBlock.cpp): header "%X|%03X%X" + " %s|" (no count) + the " %X"
       extras + CRLF only - no property line, no children; its G-code text goes to the program's list (FUN_18007d3d0) and is written
       outside RENCDS as RENGCODE_START<id> ... RENGCODE_END */
    if (s->type == 0x12050000) { s->props_line = xstrdup(""); s->gcode = 1; return 0; }
    /* FUN_18004b890: after the header the property collection's SaveToStream (slot 14) writes the property line */
    s->props_line = xstrdup(c->i < c->n ? c->v[c->i] : "");
    if (c->i < c->n) c->i++;
    if (prb_props_parse(s->props_line, &s->props, &s->nprops, c->err, c->errn)) return -1;
    reg_fill(s);
    /* then each child (vtable +0xa0 = the same writer), depth first */
    if (nk < 0 || nk > 100000) return -1;
    s->kids = nk ? xm(sizeof *s->kids * (size_t)nk) : NULL;
    for (int k = 0; k < nk; k++) {
        if (parse_one(c, &s->kids[k])) { s->nkids = k + 1; return -1; }
        s->nkids = k + 1;
    }
    return 0;
}

static int parse_text(const char *text, PrbStatement **top, int *ntop, char **tail, char *err, size_t errn) {
    LineCur c = { 0 }; c.err = err; c.errn = errn;
    c.v = split_crlf(text, &c.n);
    int n = 0, cap = 0; PrbStatement *v = NULL; int rc = 0;
    while (c.i < c.n && c.v[c.i][0]) {
        if (n == cap) { cap = cap ? 2 * cap : 8; v = xr(v, sizeof *v * (size_t)cap); }
        if (parse_one(&c, &v[n])) { n++; rc = -1; break; }
        n++;
    }
    if (tail) {
        Sb t = { 0 };
        for (int i = c.i; i < c.n; i++) { if (i > c.i) sb_cat(&t, "\r\n"); sb_cat(&t, c.v[i]); }
        *tail = sb_take(&t);
    }
    free_strv(c.v, c.n);
    *top = v; *ntop = n;
    if (rc) { prb_statements_free(v, n); *top = NULL; *ntop = 0; if (tail) { free(*tail); *tail = NULL; } }
    return rc;
}

int prb_statements_parse(const char *text, PrbStatement **top, int *ntop, char *err, size_t errn) {
    return parse_text(text, top, ntop, NULL, err, errn);
}

static void build_one(Sb *b, const PrbStatement *s) {
    /* FUN_18004b890 */
    uint32_t t3 = ((s->type >> 16) - 0x1000) & 0xfff;     /* (int)type >> 16, the writer's & 0xfff */
    if (!s->has_x48) sb_printf(b, "%X|%03X%X", s->unit_mode, t3, s->id);
    else sb_printf(b, "%X|%1X%03X%05X%X", s->unit_mode, 0xf, t3, s->x48, s->id);
    const char *name = name_only_number(s->type) ? "" : (s->name ? s->name : "");
    if (s->nkids == 0 || s->gcode) sb_printf(b, " %s|", name);
    else sb_printf(b, " %d%s|", s->nkids, name);
    for (int i = 0; i < s->nextra; i++) sb_printf(b, " %X", s->extra[i]);
    sb_cat(b, "\r\n");
    if (s->gcode) return;                                 /* FUN_1801deaa0: no property line, no children */
    char *pl = prb_props_build(s->props, s->nprops);
    sb_cat(b, pl); free(pl);
    sb_cat(b, "\r\n");
    for (int k = 0; k < s->nkids; k++) build_one(b, &s->kids[k]);
}

char *prb_statements_build(const PrbStatement *top, int ntop) {
    Sb b = { 0 };
    for (int i = 0; i < ntop; i++) build_one(&b, &top[i]);
    return sb_take(&b);
}

static void free_one(PrbStatement *s) {
    free(s->name); free(s->extra); free(s->props_line); prb_props_free(s->props, s->nprops);
    for (int k = 0; k < s->nkids; k++) free_one(&s->kids[k]);
    free(s->kids);
}
void prb_statements_free(PrbStatement *top, int ntop) { for (int i = 0; i < ntop; i++) free_one(&top[i]); free(top); }

int prb_statement_count(const PrbStatement *top, int ntop) {
    int n = 0;
    for (int i = 0; i < ntop; i++) n += 1 + prb_statement_count(top[i].kids, top[i].nkids);
    return n;
}

/* ---------------------------------------------------------------- op text + archive (mcprobe CProbeInterface::Serialize) */
static int parse_op_text(PrbOp *op, char *err, size_t errn) {
    char *u8 = u16_to_u8(op->bytes, op->nbytes);
    if (!u8) { seterr(err, errn, "op %d: text is not UTF-16LE", op->op_id); return -1; }
    int n; char **v = split_crlf(u8, &n); free(u8);
    op->lines = xm(sizeof *op->lines * (size_t)n); op->nlines = n;
    memset(op->lines, 0, sizeof *op->lines * (size_t)n);
    /* line 1: "v%d %X %X %X %X" (FUN_1800b0100); the reader FUN_1800b6490 reads the 4th %X only for versions > 0xd */
    unsigned a[4] = { 0 };
    op->nvfield = n ? sscanf(v[0], "v%d %X %X %X %X", &op->version, &a[0], &a[1], &a[2], &a[3]) - 1 : -1;
    if (op->nvfield < 0) op->nvfield = 0;
    for (int k = 0; k < 4; k++) op->vfield[k] = a[k];
    int rc = 0;
    for (int i = 0; i < n; i++) {
        PrbLine *l = &op->lines[i];
        l->text = v[i];
        if (strncmp(v[i], RENCDS_HDR, strlen(RENCDS_HDR))) continue;
        l->rencds = 1;
        size_t bn; uint8_t *bytes = prb_rencds_decode(v[i], &bn);
        if (!bytes) { seterr(err, errn, "op %d line %d: RENCDS refused", op->op_id, i + 1); rc = -1; continue; }
        l->plain = u16_to_u8(bytes, bn); free(bytes);
        if (!l->plain) { seterr(err, errn, "op %d line %d: statement text not UTF-16LE", op->op_id, i + 1); rc = -1; continue; }
        if (parse_text(l->plain, &l->top, &l->ntop, &l->tail, err, errn)) rc = -1;
    }
    free(v);   /* the strings now belong to the lines */
    return rc;
}

int prb_archive_parse(const uint8_t *body, size_t n, PrbArchive *out, char *err, size_t errn) {
    memset(out, 0, sizeof *out);
    size_t o = 0;
    if (n < 4) { seterr(err, errn, "record body too short"); return -1; }
    uint32_t cnt = rd32(body); o = 4;
    if (cnt > 100000) { seterr(err, errn, "op count %u", cnt); return -1; }
    out->ops = xm(sizeof *out->ops * (cnt ? cnt : 1)); memset(out->ops, 0, sizeof *out->ops * (cnt ? cnt : 1));
    int rc = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        /* SProbeOpHeader {i32 op_id, i32 byte_len} + byte_len bytes (SaveOpToArchive 0x180017bc0) */
        if (o + 8 > n) { seterr(err, errn, "op %u header past the end", i); prb_archive_free(out); return -1; }
        PrbOp *op = &out->ops[i]; out->nops = (int)i + 1;
        op->op_id = (int32_t)rd32(body + o); uint32_t ln = rd32(body + o + 4); o += 8;
        if (ln > n - o) { seterr(err, errn, "op %d text past the end", op->op_id); prb_archive_free(out); return -1; }
        op->bytes = xm(ln); memcpy(op->bytes, body + o, ln); op->nbytes = ln; o += ln;
        if (parse_op_text(op, err, errn)) rc = -1;
    }
    /* then the probe database (IpdbProbeDatabase saved to a temp file, embedded as is) */
    if (o + 4 <= n) {
        uint32_t dl = rd32(body + o); o += 4;
        if (dl > n - o) { seterr(err, errn, "probe database past the end"); prb_archive_free(out); return -1; }
        out->db = xm(dl); memcpy(out->db, body + o, dl); out->ndb = dl; o += dl;
    }
    out->nrest = (uint32_t)(n - o); out->rest = xm(out->nrest); memcpy(out->rest, body + o, out->nrest);
    return rc;
}

static uint8_t *build_op_text(const PrbOp *op, uint32_t *nb) {
    Sb b = { 0 };
    for (int i = 0; i < op->nlines; i++) {
        const PrbLine *l = &op->lines[i];
        if (i) sb_cat(&b, "\r\n");
        if (l->rencds && l->plain) {
            char *st = prb_statements_build(l->top, l->ntop);
            Sb t = { 0 }; sb_cat(&t, st); sb_cat(&t, l->tail ? l->tail : ""); free(st);
            char *txt = sb_take(&t);
            size_t un; uint8_t *u = u8_to_u16(txt, &un); free(txt);
            char *enc = prb_rencds_encode(u, un); free(u);
            sb_cat(&b, enc ? enc : l->text); free(enc);
        } else sb_cat(&b, l->text);
    }
    char *s = sb_take(&b);
    size_t un; uint8_t *u = u8_to_u16(s, &un); free(s);
    *nb = (uint32_t)un; return u;
}

static void put32(Sb *b, uint32_t v) { char c[4] = { (char)v, (char)(v >> 8), (char)(v >> 16), (char)(v >> 24) }; sb_put(b, c, 4); }

uint8_t *prb_archive_build(const PrbArchive *a, size_t *n) {
    Sb b = { 0 };
    put32(&b, (uint32_t)a->nops);
    for (int i = 0; i < a->nops; i++) {
        uint32_t tn; uint8_t *t = build_op_text(&a->ops[i], &tn);
        put32(&b, (uint32_t)a->ops[i].op_id); put32(&b, tn); sb_put(&b, (const char *)t, tn); free(t);
    }
    put32(&b, a->ndb); if (a->ndb) sb_put(&b, (const char *)a->db, a->ndb);
    if (a->nrest) sb_put(&b, (const char *)a->rest, a->nrest);
    *n = b.n; return (uint8_t *)(b.s ? b.s : xm(1));
}

void prb_archive_free(PrbArchive *a) {
    for (int i = 0; i < a->nops; i++) {
        PrbOp *op = &a->ops[i];
        for (int k = 0; k < op->nlines; k++) {
            PrbLine *l = &op->lines[k];
            free(l->text); free(l->plain); free(l->tail); prb_statements_free(l->top, l->ntop);
        }
        free(op->lines); free(op->bytes);
    }
    free(a->ops); free(a->db); free(a->rest); memset(a, 0, sizeof *a);
}

const PrbOp *prb_archive_op(const PrbArchive *a, int32_t op_id) {
    for (int i = 0; i < a->nops; i++) if (a->ops[i].op_id == op_id) return &a->ops[i];
    return NULL;
}

/* ---------------------------------------------------------------- names */
static const char *DT_NAMES[20] = { "NONE", "ANGLE", "LINEAR", "LONG", "DOUBLE", "STRING_ANSI", "MULTI_STRING_UNICODE", "TOLERANCE",
    "POSITION", "VECTOR", "ENUM", "DATE", "FORM", "STATEMENT", "FULL_PRECISION", "STRING_UNICODE", "DWORD", "SCAN_PATH_LIST", "CATEGORY",
    "POINTS_LIST" };
const char *prb_dtype_name(int dt) { return dt >= 0 && dt < 20 ? DT_NAMES[dt] : "?"; }

/* type -> base name: PP_prgProgram FUN_1800bf210 (prgResourceMap.cpp) loads one PP_resResources_EN string per type (FUN_1800bf180,
   "[ANSI]" stripped); the same table as tools/probe_data.py STATEMENT_TYPES. 0x12000000 / 0x120E0000 / 0x12120000: NOT DECODED. */
static const struct { uint32_t t; const char *n; } TYPE_KEYS[] = {
    { 0x10010000, "Point" }, { 0x10020000, "Line" }, { 0x10030000, "Circle" }, { 0x10040000, "Plane" }, { 0x10050000, "Corner" },
    { 0x10060000, "Corner" }, { 0x10070000, "WebPocket" }, { 0x10080000, "PCD" }, { 0x10090000, "Side" }, { 0x100A0000, "End" },
    { 0x100B0000, "Sphere" }, { 0x11010000, "Point" }, { 0x11020000, "Line" }, { 0x11030000, "Circle" }, { 0x11040000, "Plane" },
    { 0x11050000, "Corner" }, { 0x11060000, "Corner" }, { 0x11070000, "Angle" }, { 0x11080000, "Distance" }, { 0x12010000, "Cycle" },
    { 0x12020000, "Subprogram" }, { 0x12030000, "Update" }, { 0x12040000, "NCBlock" }, { 0x12050000, "GCodeBlock" },
    { 0x12060000, "Report" }, { 0x12070000, "Reference" }, { 0x12080000, "Print" }, { 0x12090000, "Save" },
    { 0x120A0000, "CustomMacro" }, { 0x120B0000, "Toolsetting" }, { 0x120C0000, "Position Reference" },
    { 0x120F0000, "CustomProfile" }, { 0x12100000, "SurfaceDefinition" }, { 0x12110000, "Update" }, { 0x13000000, "If" },
    { 0x13010000, "Then" }, { 0x13020000, "Else" }, { 0x13030000, "ElseIf" }, { 0x13040000, "For" }, { 0x13070000, "Goto" },
    { 0x13080000, "Label" }, { 0x14000000, "Calib" }, { 0x14010000, "ArtefactFind" }, { 0x14020000, "Offsets" },
    { 0x14030000, "Radius" }, { 0x14040000, "Length" }, { 0x14050000, "ZeroPoint" }, { 0x14060000, "Scanning" },
    { 0x16000000, "Profile" }, { 0x16010000, "Line" }, { 0x16020000, "Arc" }, { 0x16030000, "Circle" }, { 0x16040000, "Plane" },
    { 0x16050000, "ScannedSurface" } };
const char *prb_type_key(uint32_t type) {
    for (size_t i = 0; i < sizeof TYPE_KEYS / sizeof *TYPE_KEYS; i++) if (TYPE_KEYS[i].t == type) return TYPE_KEYS[i].n;
    return NULL;
}

/* properties a class marks NoUnitConvert (IrenProperty slot 47 through FUN_180043820(statement, id, TRUE); call sites in the class
   init functions, constant tracking as tools/probe_props.py): Plane 0x10 / 0xd @1801305ec / 1801305fa, constructed Plane 0x5 / 0x2
   @18014ca50 / 18014ca5e, constructed Point 0xe 0xf 0x13 0x14 0x15 0x16 0x17 @180155c50..180155ca4, profile Plane 0x1 / 0x17
   @18018bd30 / 18018bd3e */
static const struct { uint32_t t, id; } NO_UNIT_CONVERT[] = {
    { 0x10040000, 0x10 }, { 0x10040000, 0xd }, { 0x11040000, 0x5 }, { 0x11040000, 0x2 }, { 0x11010000, 0xe }, { 0x11010000, 0xf },
    { 0x11010000, 0x13 }, { 0x11010000, 0x14 }, { 0x11010000, 0x15 }, { 0x11010000, 0x16 }, { 0x11010000, 0x17 },
    { 0x16040000, 0x1 }, { 0x16040000, 0x17 } };

static uint32_t unit_ctx_type;   /* set by prb_dump for prb_prop_unit's NoUnitConvert lookup */
static int prop_unit_of(uint32_t stype, const PrbProp *p) {
    /* PP_prpPropCollection FUN_18004be20 (a property's ConvertUnit): skipped when NoUnitConvert (+0x3c); LINEAR, POSITION, VECTOR,
       FULL_PRECISION, SCAN_PATH_LIST scaled by 25.4 / (1 / 25.4); TOLERANCE through FUN_180040490: kinds 1 / 3 (FUN_18003e450) and
       4 / 5 (FUN_18003e240) scaled, kind 2 (angular) not. ANGLE / DOUBLE / LONG ... never. */
    for (size_t i = 0; i < sizeof NO_UNIT_CONVERT / sizeof *NO_UNIT_CONVERT; i++)
        if (NO_UNIT_CONVERT[i].t == stype && NO_UNIT_CONVERT[i].id == p->id) return PRB_UNIT_NONE;
    switch (p->type) {
    case PRB_DT_LINEAR: case PRB_DT_POSITION: case PRB_DT_VECTOR: case PRB_DT_FULL_PRECISION: case PRB_DT_SCAN_PATH_LIST:
        return PRB_UNIT_LENGTH;
    case PRB_DT_ANGLE: return PRB_UNIT_ANGLE_DEG;
    case PRB_DT_TOLERANCE:
        if (!p->tol) return PRB_UNIT_NOT_DECODED;
        return p->tol->kind == PRB_TOL_ANGULAR ? PRB_UNIT_ANGLE_DEG : p->tol->kind == PRB_TOL_NONE ? PRB_UNIT_NONE : PRB_UNIT_LENGTH;
    default: return PRB_UNIT_NONE;
    }
}
int prb_prop_unit(const PrbProp *p) { return prop_unit_of(unit_ctx_type, p); }

static char **res_str; static int32_t *res_id; static int nres = -1;
int prb_names_load(const char *path) {
    char def[1024];
    if (!path) path = getenv("PROBE_STRINGS");
    if (!path) { const char *h = getenv("HOME"); snprintf(def, sizeof def, "%s/mastercam-re/work/probe/res/ppres_en_strings.tsv", h ? h : "."); path = def; }
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (nres > 0) { for (int i = 0; i < nres; i++) free(res_str[i]); free(res_str); free(res_id); }
    res_str = NULL; res_id = NULL; nres = 0;
    char line[4096];
    while (fgets(line, sizeof line, f)) {
        size_t l = strlen(line); while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        char *tab = strchr(line, '\t'); if (!tab || !isdigit((unsigned char)line[0])) continue;
        *tab = 0;
        res_str = xr(res_str, sizeof *res_str * (size_t)(nres + 1)); res_id = xr(res_id, sizeof *res_id * (size_t)(nres + 1));
        res_id[nres] = (int32_t)atol(line); res_str[nres] = xstrdup(strrchr(tab + 1, '\t') ? strrchr(tab + 1, '\t') + 1 : tab + 1); nres++;
    }
    fclose(f);
    return nres;
}
const char *prb_res_string(int32_t id) {
    for (int i = 0; i < nres; i++) if (res_id[i] == id) return res_str[i];
    return NULL;
}
const char *prb_prop_name(uint32_t stype, uint32_t pid) {
    int32_t nm;
    if (!prb_prop_reg(stype, pid, NULL, &nm, NULL) || nm <= 0) return NULL;
    return prb_res_string(nm);
}

/* ---------------------------------------------------------------- dump */
static void dump_value(FILE *f, const PrbProp *p) {
    char a[64], b[64], c[64];
    switch (p->type) {
    case PRB_DT_ANGLE: case PRB_DT_LINEAR: case PRB_DT_DOUBLE: case PRB_DT_FORM: case PRB_DT_FULL_PRECISION:
        prb_number(a, sizeof a, p->num, 4); fprintf(f, "%s", a); break;
    case PRB_DT_POSITION: case PRB_DT_VECTOR:
        prb_number(a, sizeof a, p->v[0], 4); prb_number(b, sizeof b, p->v[1], 4); prb_number(c, sizeof c, p->v[2], 4);
        fprintf(f, "(%s, %s, %s)", a, b, c); break;
    case PRB_DT_LONG: fprintf(f, "%lld", (long long)p->ival); break;
    case PRB_DT_ENUM: {
        int32_t nm = prb_enum_name_id(unit_ctx_type, p->id, (int32_t)p->ival); const char *s = nm > 0 ? prb_res_string(nm) : NULL;
        fprintf(f, "%lld", (long long)p->ival);
        if (s) fprintf(f, " (%s)", s); else if (nm > 0) fprintf(f, " (item #%d)", nm); else fprintf(f, " (item NOT DECODED)");
        break; }
    case PRB_DT_TOLERANCE:
        if (!p->tol) { fprintf(f, "%s (NOT PARSED)", p->raw); break; }
        { static const char *K[6] = { "none", "linear", "angular", "rectangular", "GD&T linear", "GD&T rectangular" };
          fprintf(f, "%s%s%s", K[p->tol->kind], p->tol->hdr & 0x100 ? " default" : "", p->tol->hdr & 0x200 ? " none" : ""); }
        for (int i = 0; i < p->tol->nelem; i++) {
            const PrbTolElem *e = &p->tol->elem[i];
            if (!e->gdt) {
                prb_number(a, sizeof a, e->nominal, 6); prb_number(b, sizeof b, e->upper, 6); prb_number(c, sizeof c, e->lower, 6);
                fprintf(f, " [%snom %s +%s %s edit %X%s]", e->active ? "" : "inactive ", a, b, c, e->edit, e->absolute_bounds ? " abs" : "");
            } else {
                prb_number(a, sizeof a, e->value, 6);
                fprintf(f, " [%sgdt %d tol %s matmod %d edit %X%s", e->active ? "" : "inactive ", e->gdt_type, a, e->mat_mod, e->edit,
                        e->gflags & 2 ? " radial" : "");
                for (int d = 0; d < 3; d++) if (e->datum[d]) fprintf(f, " datum%d %s", d + 1, e->datum[d]);
                fprintf(f, "]");
            }
        }
        break;
    default: fprintf(f, "\"%s\"", p->str ? p->str : p->raw); break;
    }
}

static void dump_st(FILE *f, const PrbStatement *s, int depth, int with_props) {
    const char *key = prb_type_key(s->type), *cls = prb_type_class(s->type);
    fprintf(f, "%*s%s \"%s\" (type %08X%s%s, id %u, unit mode %u%s, %d props, %d children)\n", 2 * depth + 4, "", key ? key : "?",
            s->name ? s->name : "", s->type, cls ? " " : "", cls ? cls : "", s->id, s->unit_mode,
            s->unit_mode == 1 ? " metric" : s->unit_mode == 2 ? " imperial" : "", s->nprops, s->nkids);
    if (with_props) {
        unit_ctx_type = s->type;
        for (int i = 0; i < s->nprops; i++) {
            const PrbProp *p = &s->props[i];
            const char *nm = p->registered && p->name_id > 0 ? prb_res_string(p->name_id) : NULL;
            int u = prop_unit_of(s->type, p);
            fprintf(f, "%*s%4x %-14s ", 2 * depth + 8, "", p->id, prb_dtype_name(p->type));
            if (!p->registered) fprintf(f, "(not registered by the class) ");
            else if (p->name_id == 0) fprintf(f, "(no name) ");
            else if (nm) fprintf(f, "%s ", nm);
            else fprintf(f, "(name #%d) ", p->name_id);
            fprintf(f, "= ");
            dump_value(f, p);
            const char *us = u == PRB_UNIT_LENGTH ? (s->unit_mode == 1 ? " mm" : s->unit_mode == 2 ? " in" : " (length)") :
                             u == PRB_UNIT_ANGLE_DEG ? " deg" : u == PRB_UNIT_NOT_DECODED ? " (unit NOT DECODED)" : "";
            fprintf(f, "%s%s%s\n", us, p->bits & 1 ? "" : " [hidden]", p->bits & 2 ? " [read-only]" : "");
        }
    }
    for (int k = 0; k < s->nkids; k++) dump_st(f, &s->kids[k], depth + 1, with_props);
}

void prb_dump_op(FILE *f, const PrbOp *op, int with_props) {
    int nst = 0;
    for (int i = 0; i < op->nlines; i++) nst += prb_statement_count(op->lines[i].top, op->lines[i].ntop);
    fprintf(f, "  probe op %d: v%d", op->op_id, op->version);
    for (int k = 0; k < op->nvfield; k++) fprintf(f, " %X", op->vfield[k]);
    fprintf(f, ", %d statements\n", nst);
    for (int i = 0; i < op->nlines; i++) {
        const PrbLine *l = &op->lines[i];
        if (l->rencds) { for (int k = 0; k < l->ntop; k++) dump_st(f, &l->top[k], 0, with_props); }
        else if (i >= 3 && l->text[0]) fprintf(f, "    | %s\n", l->text);
    }
}

/* ---- editing a property value (the Probing dialog, core_ui cui_probe.c; formats/probe.md 15) ---- */
int prb_prop_editable(const PrbProp *p) {
    if (!p || !(p->bits & 1) || (p->bits & 2)) return 0;          /* hidden / saved read-only */
    switch (p->type) {   /* value formats decoded (probe.md 3.1.1): the rest read-only here (PRB-12) */
    case PRB_DT_LINEAR: case PRB_DT_DOUBLE: case PRB_DT_ANGLE: case PRB_DT_LONG: case PRB_DT_ENUM: case PRB_DT_POSITION: return 1;
    /* CprpPropString (PP_prpPropCollection row factory FUN_180002490: STRING_ANSI 5, STATEMENT 13, STRING_UNICODE 15): the edit box
       FUN_18005be80 is made when the row is not read-only and the property's edit flags have bit 1 (formats/probe.md 16.1). Edit
       flags not saved in the token: NOT DECODED here (read-only) */
    case PRB_DT_STRING_ANSI: case PRB_DT_STATEMENT: case PRB_DT_STRING_UNICODE: return (p->bits & 4) && (p->edit & 1);
    /* CprpPropTolerance (FUN_1800619b0): the linear / GD&T viewers edit a tolerance that is not marked Default / None (the row then
       shows "<< %s >>" / "<< None >>", FUN_180060340; how it leaves that state: NOT DECODED, read-only here) */
    case PRB_DT_TOLERANCE: return p->tol && !(p->tol->hdr & 0x300) && p->tol->kind >= 1 && p->tol->kind <= 5 && p->tol->nelem > 0;
    default: return 0;
    }
}

/* ---- the string editor (formats/probe.md 16.1). CprpPropString's edit box (FUN_18005be80: id 0x1fb, EM_LIMITTEXT 500); the keys go
   through FUN_18002d2e0: in ANSI mode (STRING_ANSI) a character >= 0x80 is rejected; a character of the property's invalid list
   (IrenProperty GetInvalidCharacters +0x1e0, set by FUN_180047450) is rejected with a beep. Commit FUN_18005c320: when the text
   changed, SetPropertyString (+0xa0) - stored as typed; '~' / '|' are escaped by the token writer (FUN_18004e810). Typed text here
   = the characters typed one by one: a rejected one is dropped (how a paste is filtered: NOT DECODED). */
static const uint32_t prb_invalid_chars[] = { '!', 0xa3, '$', '%', '^', '&', '*', '(', ')', '+', '=', '\\', '"', '/', '|', '<', '>', '`',
    0xac, '?', ';', ':', '\'', '@', '#', '~', '[', '{', '}', ']' };   /* L"!\u00a3$%^&*()+=\\\"/|<>`\u00ac?;:'@#~[{}]" (PP_prgProgram l.303324) */
static int prb_has_invalid_list(uint32_t stype, uint32_t pid) {
    return (stype == 0x12030000 && pid == 0x15)     /* Update init FUN_1801ef190: FUN_180047450(stmt, 0x15, list) (l.303324) */
        || (stype == 0x120B0000 && pid == 0xb);     /* Toolsetting FUN_1800d9bf0 (l.133629) */
}
static int utf8_next(const char *s, uint32_t *cp) {   /* bytes of one UTF-8 character (invalid byte: 1, cp = the byte) */
    const unsigned char *u = (const unsigned char *)s;
    if (u[0] < 0x80) { *cp = u[0]; return 1; }
    if ((u[0] & 0xe0) == 0xc0 && (u[1] & 0xc0) == 0x80) { *cp = (uint32_t)(u[0] & 0x1f) << 6 | (u[1] & 0x3f); return 2; }
    if ((u[0] & 0xf0) == 0xe0 && (u[1] & 0xc0) == 0x80 && (u[2] & 0xc0) == 0x80) {
        *cp = (uint32_t)(u[0] & 0x0f) << 12 | (uint32_t)(u[1] & 0x3f) << 6 | (u[2] & 0x3f); return 3; }
    if ((u[0] & 0xf8) == 0xf0 && (u[1] & 0xc0) == 0x80 && (u[2] & 0xc0) == 0x80 && (u[3] & 0xc0) == 0x80) {
        *cp = (uint32_t)(u[0] & 0x07) << 18 | (uint32_t)(u[1] & 0x3f) << 12 | (uint32_t)(u[2] & 0x3f) << 6 | (u[3] & 0x3f); return 4; }
    *cp = u[0]; return 1;
}
static void pd_escape(Sb *b, const char *s);
static int prb_string_set(PrbProp *p, uint32_t stype, const char *text) {   /* 1 = changed */
    Sb t = { 0 }; int nch = 0, inv = prb_has_invalid_list(stype, p->id);
    for (const char *c = text; *c && nch < 500; ) {
        uint32_t cp; int k = utf8_next(c, &cp), drop = 0;
        if (p->type == PRB_DT_STRING_ANSI && cp >= 0x80) drop = 1;
        if (inv) for (size_t i = 0; i < sizeof prb_invalid_chars / sizeof *prb_invalid_chars; i++) drop |= prb_invalid_chars[i] == cp;
        if (!drop) { sb_put(&t, c, (size_t)k); nch++; }
        c += k;
    }
    char *v = t.s ? t.s : xm(1); if (!t.s) v[0] = 0; else { sb_put(&t, "", 1); v = t.s; }
    if (p->str && !strcmp(p->str, v)) { free(v); return 0; }     /* FUN_18005c320: unchanged text -> no SetPropertyString */
    Sb r = { 0 }; pd_escape(&r, v); sb_put(&r, "", 1);
    free(p->str); p->str = v; free(p->raw); p->raw = r.s ? r.s : xm(1); if (!r.s) p->raw[0] = 0;
    return 1;
}

/* ---- the tolerance editor (formats/probe.md 16.1): CprpPropTolerance's prpLinearTolViewer (ShowNominal off: the upper / lower edit
   boxes 0x322 / 0x323) and prpGDTViewer (value). TEXT = "E:upper=V" / "E:lower=V" (linear element E = 1, or X / Y / Z = 1 / 2 / 3 of
   a kind 3) or "E:value=V" (GD&T element). Box commit FUN_18002ea30: swscanf "%lg", a failed parse keeps the old value; the
   change FUN_18005df90 (code 2 / 4 = upper / lower): upper := new when |new - old| >= 1e-4 (DAT_180147f70 = 1 / 10^4, the static
   initialiser at 0x1800df080 / 0x1800df0c0; a 1e-11 slack), the same for lower; then lower - upper >= 1e-4 swaps them. GD&T value
   FUN_180061530 case 4: kept when FUN_180035bb0(new, old, 1e-4) (|d| < 1e-4, not within 1e-11 of it). Store FUN_1800600c0 ->
   FUN_18005e170 (the record with the new element values, kind / Default / None carried) -> SetPropertyTolerance (+0xb0); the token
   text from the tolerance writer (prb_tolerance_build). An element whose nEditFlags lack the field's bit (EprpLTVEditOptions 2 upper,
   4 lower; GD&T: change code 4 = value) is read-only here (whether the viewer greys it: NOT DECODED). 1 = changed, 0 = unchanged,
   -1 = refused (err) */
static int tol_eq(double a, double b) {                             /* FUN_180035bb0(a, b, 1e-4) */
    double d = fabs(a - b);
    if (fabs(d - 1e-4) < 1e-11) return 0;
    return d < 1e-4;
}
static int tol_ge(double d) { return fabs(d - 1e-4) < 1e-11 || 1e-4 <= d; }   /* FUN_18005df90's test */
static int prb_tol_set(PrbProp *p, const char *text, char *err, size_t errn) {
    PrbTolerance *t = p->tol; char *e; long el = strtol(text, &e, 10);
    if (!t || e == text || *e != ':' || el < 1 || el > t->nelem) { snprintf(err, errn, "'%s': not \"ELEM:upper|lower|value=V\" of tolerance 0x%x (%d element(s))", text, p->id, t ? t->nelem : 0); return -1; }
    const char *f = e + 1, *eq = strchr(f, '=');
    if (!eq) { snprintf(err, errn, "'%s': no '='", text); return -1; }
    int which = !strncmp(f, "upper=", 6) ? 2 : !strncmp(f, "lower=", 6) ? 4 : !strncmp(f, "value=", 6) ? 8 : 0;
    PrbTolElem *x = &t->elem[el - 1];
    if (!which || (which == 8) != (x->gdt != 0)) { snprintf(err, errn, "'%s': element %ld of tolerance 0x%x has no such field", text, el, p->id); return -1; }
    uint32_t need = which == 8 ? 4 : (uint32_t)which;
    if (!(x->edit & need)) { snprintf(err, errn, "tolerance 0x%x element %ld: field not editable (nEditFlags %X)", p->id, el, x->edit); return -1; }
    double v;
    if (sscanf(eq + 1, "%lg", &v) != 1) return 0;                   /* swscanf failed: the old value kept */
    int ch = 0;
    if (which == 8) { if (tol_eq(v, x->value)) return 0; x->value = v; ch = 1; }
    else {
        double up = which == 2 ? v : x->upper, lo = which == 4 ? v : x->lower;   /* the viewer's two boxes (+0x180 / +0x188) */
        if (tol_ge(fabs(up - x->upper))) { x->upper = up; ch = 1; }
        if (tol_ge(fabs(lo - x->lower))) { x->lower = lo; ch = 1; }
        else if (!ch) return 0;
        double u = x->upper, d = x->lower - u;
        if (1e-4 - d < 1e-11 || 1e-4 <= d) { x->upper = x->lower; x->lower = u; }
    }
    free(x->raw); x->raw = NULL;
    char *r = prb_tolerance_build(t);
    free(p->raw); p->raw = r;
    return ch;
}

/* the new value TEXT (a number; an enum's value in decimal; a position "x;y;z" or "x,y,z"; a string as typed; a tolerance field
   "E:upper|lower|value=V") written into the token as PP_prpPropCollection writes it: numbers FUN_18001ad20 precision 4, ENUM "%x",
   LONG "%d", POSITION "%s;%s;%s" (FUN_180040700); strings prb_string_set, tolerances prb_tol_set (above) */
int prb_prop_set(PrbProp *p, uint32_t stype, const char *text, char *err, size_t errn) {
    char buf[256]; char *e;
    if (!prb_prop_editable(p)) { snprintf(err, errn, "property 0x%x is read-only here", p ? p->id : 0); return -1; }
    switch (p->type) {
    case PRB_DT_LINEAR: case PRB_DT_DOUBLE: case PRB_DT_ANGLE: {
        double v = strtod(text, &e); if (e == text) goto bad;
        prb_number(buf, sizeof buf, v, 4); p->num = strtod(buf, NULL); break; }
    case PRB_DT_LONG: {
        long long v = strtoll(text, &e, 10); if (e == text) goto bad;
        snprintf(buf, sizeof buf, "%lld", v); p->ival = v; break; }
    case PRB_DT_ENUM: {
        long v = strtol(text, &e, 10); if (e == text) goto bad;
        if (prb_enum_count(stype, p->id) > 0 && prb_enum_name_id(stype, p->id, (int32_t)v) < 0) {
            snprintf(err, errn, "%ld is not an item of property 0x%x", v, p->id); return -1; }
        snprintf(buf, sizeof buf, "%lx", v); p->ival = v; break; }
    case PRB_DT_STRING_ANSI: case PRB_DT_STATEMENT: case PRB_DT_STRING_UNICODE:
        prb_string_set(p, stype, text); return 0;
    case PRB_DT_TOLERANCE: return prb_tol_set(p, text, err, errn) < 0 ? -1 : 0;
    case PRB_DT_POSITION: {
        double v[3]; const char *a = text; char c[3][64];
        for (int q = 0; q < 3; q++) { v[q] = strtod(a, &e); if (e == a) goto bad; a = e; while (*a == ',' || *a == ';' || *a == ' ') a++; }
        for (int q = 0; q < 3; q++) { prb_number(c[q], sizeof c[q], v[q], 4); p->v[q] = strtod(c[q], NULL); }
        snprintf(buf, sizeof buf, "%s;%s;%s", c[0], c[1], c[2]); break; }
    default: goto bad;
    }
    free(p->raw); p->raw = xm(strlen(buf) + 1); memcpy(p->raw, buf, strlen(buf) + 1);
    return 0;
bad:
    snprintf(err, errn, "'%s' is not a value of property 0x%x", text, p->id); return -1;
}
/* statement NAME of op OP_ID (first in program order) */
static PrbStatement *find_stmt(PrbStatement *s, int n, const char *name) {
    for (int i = 0; i < n; i++) {
        if (s[i].name && !strcmp(s[i].name, name)) return &s[i];
        PrbStatement *k = find_stmt(s[i].kids, s[i].nkids, name); if (k) return k;
    }
    return NULL;
}
PrbStatement *prb_find_statement(PrbArchive *a, int32_t op_id, const char *name) {
    for (int k = 0; k < a->nops; k++) {
        if (a->ops[k].op_id != op_id) continue;
        for (int l = 0; l < a->ops[k].nlines; l++) if (a->ops[k].lines[l].rencds) {
            PrbStatement *s = find_stmt(a->ops[k].lines[l].top, a->ops[k].lines[l].ntop, name); if (s) return s; }
    }
    return NULL;
}

/* ---------------------------------------------------------------------------------------------------------------------------------
   Renishaw's load step (formats/probe.md 15.6): what PP_prgProgram does to a statement's properties when it reads the op text, so
   the text written for an edited op is the text Renishaw's SaveOperation writes after reading it (the PRB-13 saved-text oracle).
   1. The reader FUN_180052f50 calls each statement's property-update handler (vtable slot 55, +0x1b8) as (0x80, load = 1, 0).
   2. CprpPropertyCollection::EndTransaction (PP_prpPropCollection FUN_180051bc0) re-applies every property's visibility rule
      (CprpVisibilityInfo::IsVisible FUN_180063210; the rules: tools/probe_visrules.py -> probe_visrules.inc).
   DAT_180433ea0 (the handlers' "show tolerance properties" flag) = 0 as measured (the oracle outputs hide them). */
#include "probe_visrules.inc"

static PrbProp *pl_prop(PrbStatement *s, uint32_t id) {
    for (int i = 0; i < s->nprops; i++) if (s->props[i].id == id) return &s->props[i];
    return NULL;
}
static int pl_long(PrbStatement *s, uint32_t id, int64_t *v) {    /* GetLong (+0x138) of a stored LONG / ENUM property */
    PrbProp *p = pl_prop(s, id);
    if (!p || (p->type != PRB_DT_LONG && p->type != PRB_DT_ENUM)) return 0;
    *v = p->ival; return 1;
}
static int64_t pl_lv(PrbStatement *s, uint32_t id) { int64_t v = 0; pl_long(s, id, &v); return v; }
static void pl_setlong(PrbStatement *s, uint32_t id, int64_t v) { /* SetLong (+0x108): LONG written decimal, ENUM hex */
    PrbProp *p = pl_prop(s, id); char buf[32];
    if (!p || (p->type != PRB_DT_LONG && p->type != PRB_DT_ENUM) || p->ival == v) return;
    snprintf(buf, sizeof buf, p->type == PRB_DT_LONG ? "%lld" : "%llx", (long long)v);
    p->ival = v; free(p->raw); p->raw = xm(strlen(buf) + 1); memcpy(p->raw, buf, strlen(buf) + 1);
}
static void pl_vis(PrbStatement *s, uint32_t id, int on) {        /* FUN_180043570 SetVisible */
    PrbProp *p = pl_prop(s, id); if (p) p->bits = on ? p->bits | 1 : p->bits & ~1;
}
static int pl_isvis(PrbStatement *s, uint32_t id) { PrbProp *p = pl_prop(s, id); return p && (p->bits & 1); }

static void pl_walk(PrbStatement *s, int n, PrbStatement **all, int *na, int max) {
    for (int i = 0; i < n; i++) { if (*na < max) all[(*na)++] = &s[i]; pl_walk(s[i].kids, s[i].nkids, all, na, max); }
}
static PrbStatement *pl_named(PrbStatement **all, int na, const char *name) {  /* FUN_18008b9b0 by name */
    for (int i = 0; i < na; i++) if (all[i]->name && name && !strcmp(all[i]->name, name)) return all[i];
    return NULL;
}
static double pl_pow10(int p) { double r = 1.0, b = 10.0; unsigned u = (unsigned)p; for (;;) { if (u & 1) r *= b; u >>= 1; if (!u) break; b *= b; } return r; }
static double pl_rnd(double x, int p) { double up = pl_pow10(p), dn = 1.0 / pl_pow10(p);   /* FUN_1800405d0 */
    return x < 0.0 ? ceil(up * x - 0.5) * dn : floor(up * x + 0.5) * dn; }
static int pl_gt0(double a, int p) { return (1.0 / pl_pow10(p)) * 0.5 < pl_rnd(a, p) - pl_rnd(0.0, p); }   /* FUN_1800406b0(a, 0, p) */

/* vtable slot 75 (+0x258) of the statement an Update names: the axis flags (x, y, z, 0x19, 0x1a, 0x1b), -1 = on. 0 = not decoded */
static int pl_axes(PrbStatement *t, int f[6]) {
    for (int i = 0; i < 6; i++) f[i] = 0;
    int p = 4 + (t->unit_mode == PRB_UNITMODE_IMPERIAL);         /* (FUN_180049540 != 0) + 4 */
    PrbProp *a, *b;
    switch (t->type) {
    case 0x10010000: {   /* Point FUN_180132ac0: |[0x13..0x15]| > 0, the probing vector -(P2 - P1) / |P2 - P1| (probe_moves.c gen_point) */
        a = pl_prop(t, 7); b = pl_prop(t, 8);
        if (!a || !b || a->type != PRB_DT_POSITION || b->type != PRB_DT_POSITION) return 0;
        double e[3], L = 0; for (int i = 0; i < 3; i++) { e[i] = b->v[i] - a->v[i]; L += e[i] * e[i]; }
        L = sqrt(L); if (L == 0) return 0;
        for (int i = 0; i < 3; i++) f[i] = pl_gt0(fabs(e[i] / L), p) ? -1 : 0;
        return 1; }
    case 0x10070000: {   /* Web / Pocket FUN_18013bb00: 0x1b on; x / y = |v.x| / |v.y| > 0, both when +0x36c (prop 0x12) == 2;
                            v = [0x13..0x15] = unit(P1 -> P2) x (0, 0, -1) (probe_moves.c wp_derive; the stock shift keeps the direction) */
        a = pl_prop(t, 0x21); b = pl_prop(t, 0x22);
        if (!a || !b || a->type != PRB_DT_POSITION || b->type != PRB_DT_POSITION) return 0;
        double e[3], L = 0; for (int i = 0; i < 3; i++) { e[i] = b->v[i] - a->v[i]; L += e[i] * e[i]; }
        L = sqrt(L); if (L == 0) return 0;
        double v0 = -e[1] / L, v1 = e[0] / L; int ends2 = pl_lv(t, 0x12) == 2;
        f[5] = -1;
        if (pl_gt0(fabs(v0), p)) { f[0] = -1; if (ends2) f[1] = -1; }
        if (pl_gt0(fabs(v1), p)) { f[1] = -1; if (ends2) f[0] = -1; }
        return 1; }
    case 0x10030000: f[0] = f[1] = -1; return 1;                 /* Arc FUN_1801244e0 */
    case 0x12010000: case 0x12030000: case 0x10090000: case 0x100A0000: return 1;   /* FUN_180054800: all 0 */
    default: return 0;   /* Plane FUN_18012c650 (its +0x428 normal): NOT DECODED here */
    }
}

/* Update FUN_1801e62a0(prop, flag): show / hide an axis property; hiding keeps its value (+0x2b0[i], 2 from the init FUN_1801ef190)
   and sets 1, showing restores it */
static void pl_upd_axis(PrbStatement *s, uint32_t id, int flag, int64_t saved[3]) {
    PrbProp *p = pl_prop(s, id); if (!p) return;
    int vis = (p->bits & 1) != 0, on = flag != 0;
    if (vis == on) return;
    pl_vis(s, id, on);
    int i = id == 0x10 ? 0 : id == 0x11 ? 1 : id == 0x12 ? 2 : -1;
    if (i < 0) return;
    if (!vis) pl_setlong(s, id, saved[i]);
    else { saved[i] = p->ival; pl_setlong(s, id, 1); }
}

static void pl_ro(PrbStatement *s, uint32_t id, int on) {        /* IrenProperty +0x108 / FUN_180043710 SetReadOnly (token bit 2) */
    PrbProp *p = pl_prop(s, id); if (p) p->bits = on ? p->bits | 2 : p->bits & ~2;
}
static const char *pl_str(PrbStatement *s, uint32_t id) { PrbProp *p = pl_prop(s, id); return p ? (p->str ? p->str : p->raw) : NULL; }

/* FUN_1801ebe90's Cycle copy (l.~300470 / ~300650): P = the statement whose id is F +0x44 (F = the statement prop 5 names; what +0x44
   holds: NOT DECODED); when P is a Cycle and the original 0xd is 2 or 3, SetString(0x1f, Cycle 0x28) and 0x20 = FUN_18003cd40(0x1f)
   (the CS manager's WCS text of that name, FUN_1800f91d0: NOT DECODED here); 0xb == 5 and original 0xd == 2 also 0x1d / 0x1e. Ported
   only where it changes nothing: every Cycle of the op names (0x28) what 0x1f (and 0x1d) already hold - then whichever statement P
   is, the copy rewrites the same text (the load's own 0x1e / 0x20 refresh from 0x1d / 0x1f, LAB_1801eccf4, keeps the stored WCS text
   as the oracle cases show). Otherwise 0 = refused. When no Cycle is in the op, P is not a Cycle and FUN_1801ebe90 looks the name up
   in the probe database (type 0x120e0000, +0x298): NOT DECODED, refused */
static int pl_cycle_copy_noop(PrbStatement *s, PrbStatement **all, int na, int64_t b, int64_t d0) {
    if (d0 != 2 && d0 != 3) return 1;
    const char *f1 = pl_str(s, 0x1f), *f2 = pl_str(s, 0x1d); int nc = 0;
    for (int i = 0; i < na; i++) {
        if (all[i]->type != 0x12010000) continue;
        const char *c = pl_str(all[i], 0x28); nc++;
        if (!c || !f1 || strcmp(c, f1)) return 0;
        if (b == 5 && d0 == 2 && (!f2 || strcmp(c, f2))) return 0;
    }
    return nc > 0;
}

/* the Update handler FUN_1801ebe90 on (0x80, load): FUN_1801e6440 (prop 0xd from 0xb), FUN_1801e9bc0 (axis properties). 0 = refused */
static int pl_update(PrbStatement *s, PrbStatement **all, int na) {
    int64_t b = pl_lv(s, 0xb), d = pl_lv(s, 0xd), d0 = d;
    if (b == 1) { if (d == 0 || d == 1) pl_setlong(s, 0xd, 3); }              /* +0x2a8 0 / load: 1 -> 3 */
    else if (b == 4) { if (d == 0 || d == 3 || d == 4) pl_setlong(s, 0xd, 2); }  /* +0x2ac 0 */
    else if (b == 2 || b == 3 || b == 5) pl_setlong(s, 0xd, 2);
    else return 0;
    if ((b == 1 || b == 5) && !pl_cycle_copy_noop(s, all, na, b, d0)) return 0;
    if (b == 1) { pl_ro(s, 0x20, d0 == 3); pl_ro(s, 0x1e, 0); }      /* FUN_1801ebe90 0xb == 1: 0x20 +0x108(orig 0xd == 3), 0x1e +0x108(0) */
    if (b == 5) {
        /* FUN_1801e9bc0 0xb == 5 (l.299931-300050): T = the statement prop 5 names (FUN_18008b9b0); its slot 75 gives a / b / c for
           0x19 / 0x1a / 0x1b (all 0 when not found); SetReadOnly(0x19..0x1b, 0); a or b on: the CS prop 0x1d names, its
           GetRotationAngle > DAT_18044af68 turns both on (the CS manager: NOT DECODED here - refused; no Point / Arc / Web-Pocket
           sets a or b, pl_axes); exactly one on: that property SetLong 2 (+0x80) + SetReadOnly(1); 0x10..0x12 flags 0. Then
           FUN_1801ebe90 0xb == 5: 0x1e +0x108(-1) */
        int f[6] = { 0 };
        PrbProp *n = pl_prop(s, 5);
        PrbStatement *t = n ? pl_named(all, na, n->str ? n->str : n->raw) : NULL;
        if (t && !pl_axes(t, f)) return 0;                          /* Plane FUN_18012c650 (regenerates the Plane): NOT DECODED */
        f[0] = f[1] = f[2] = 0;
        pl_ro(s, 0x19, 0); pl_ro(s, 0x1a, 0); pl_ro(s, 0x1b, 0);
        if (f[3] || f[4]) return 0;
        if ((f[3] != 0) + (f[4] != 0) + (f[5] != 0) == 1) {
            uint32_t id = f[3] ? 0x19 : f[4] ? 0x1a : 0x1b;
            pl_setlong(s, id, 2); pl_ro(s, id, 1);
        }
        pl_ro(s, 0x1e, 1);
        static const uint32_t ids5[6] = { 0x10, 0x11, 0x12, 0x19, 0x1a, 0x1b };
        int64_t sv[3] = { 2, 2, 2 };
        for (int i = 0; i < 6; i++) pl_upd_axis(s, ids5[i], f[i], sv);
        return 1;
    }
    d = pl_lv(s, 0xd);
    int f[6] = { 0 };
    if (d == 4) f[0] = f[1] = f[2] = -1;
    else {
        PrbProp *n = pl_prop(s, 5);
        PrbStatement *t = n ? pl_named(all, na, n->str ? n->str : n->raw) : NULL;
        if (!t) f[0] = f[1] = f[2] = -1;
        else if (!pl_axes(t, f) && b == 1) return 0;                /* 0xb 2 / 3 / 4 clear them below */
        f[3] = f[4] = f[5] = 0;                                     /* local_64 / 60 / 5c: set only for 0xb == 5 */
    }
    if (b == 2 || b == 3 || b == 4) f[0] = f[1] = f[2] = 0;
    int64_t saved[3] = { 2, 2, 2 };
    static const uint32_t ids[6] = { 0x10, 0x11, 0x12, 0x19, 0x1a, 0x1b };
    for (int i = 0; i < 6; i++) pl_upd_axis(s, ids[i], f[i], saved);
    return 1;
}

int prb_op_renishaw_load(PrbOp *op, char *err, size_t errn) {
    PrbStatement *all[512]; int na = 0;
    for (int l = 0; l < op->nlines; l++) if (op->lines[l].rencds) pl_walk(op->lines[l].top, op->lines[l].ntop, all, &na, 512);
    for (int i = 0; i < na; i++) {
        PrbStatement *s = all[i];
        int measured = (s->type >> 24) == 0x10;
        if (measured) {                                             /* FUN_1801359c0 on 0x80: premove / retract hidden */
            pl_vis(s, 0x82, 0); pl_vis(s, 0x83, 0);
            if (pl_lv(s, 0x84) == 1) pl_setlong(s, 0x85, 2);        /* Point / Arc / Plane / Web-Pocket handlers */
        }
        switch (s->type) {
        case 0x12010000: {                                          /* Cycle FUN_1801e0820 */
            static const uint32_t h[6] = { 0x1c, 0x1e, 0x1d, 0x1f, 0x2a, 0x2b };
            for (int k = 0; k < 6; k++) pl_vis(s, h[k], 0);
            PrbProp *a = pl_prop(s, 1), *b = pl_prop(s, 2);         /* version >= 5: SetDouble(2, GetDouble(1)) */
            if (a && b && a->type == b->type && strcmp(a->raw, b->raw)) {
                free(b->raw); b->raw = xm(strlen(a->raw) + 1); memcpy(b->raw, a->raw, strlen(a->raw) + 1); b->num = a->num; }
            break; }
        case 0x10010000: pl_vis(s, 0xb, 0); break;                  /* Point FUN_180131610 */
        case 0x10030000: {                                          /* Arc FUN_180114c00 */
            pl_vis(s, 0x10, 0); pl_setlong(s, 0x10, 1); pl_vis(s, 0x1b, 0);
            if (pl_lv(s, 0xf) == 1 && pl_isvis(s, 0xc) && pl_lv(s, 0xc) == 2 && pl_lv(s, 5) == 1) pl_setlong(s, 5, 2);
            break; }
        case 0x10040000: {                                          /* Plane FUN_18012aba0 */
            pl_vis(s, 0xb, 0); pl_setlong(s, 0xb, 1);
            if (pl_lv(s, 5) == 3) { if (pl_lv(s, 0xf) == 3) pl_setlong(s, 0xf, 2); }
            else if (pl_lv(s, 6) == 3) pl_setlong(s, 6, 2);
            pl_vis(s, 0x12, 0);
            break; }
        case 0x10070000: {                                          /* Web / Pocket FUN_180138830 */
            pl_vis(s, 0x1a, 0); pl_vis(s, 0xb, 0); pl_setlong(s, 0xb, 1); pl_vis(s, 0x2e, 0); pl_vis(s, 0x2f, 0);
            int e2 = pl_lv(s, 0x12) == 2;                           /* FUN_180138510: the last two children (Ends) 0x87 = ends == 2 */
            for (int k = s->nkids - 2; k >= 0 && k < s->nkids; k++) pl_setlong(&s->kids[k], 0x87, e2);
            break; }
        case 0x10090000: pl_vis(s, 6, 0); break;                    /* Side FUN_1801334b0 */
        case 0x12030000:
            if (!pl_update(s, all, na)) { snprintf(err, errn, "Update %s: load step NOT DECODED (prop 0xb %lld)", s->name ? s->name : "",
                                                   (long long)pl_lv(s, 0xb)); return -1; }
            break;
        }
    }
    for (int i = 0; i < na; i++)                                     /* EndTransaction: the visibility rules */
        for (size_t r = 0; r < sizeof prb_vis_rules / sizeof prb_vis_rules[0]; r++) {
            const PrbVisRule *v = &prb_vis_rules[r];
            if (v->type != all[i]->type || !pl_prop(all[i], v->prop)) continue;
            int64_t c[5]; int ok = 1;
            for (int k = 0; k < v->nctrl; k++) ok &= pl_long(all[i], (uint32_t)v->ctrl[k], &c[k]);
            if (!ok) { snprintf(err, errn, "statement %s: a control property of 0x%x's rule is not stored (NOT DECODED)",
                                all[i]->name ? all[i]->name : "", v->prop); return -1; }
            int vis = 0;
            for (int row = 0; row < v->nrows && !vis; row++) {
                int m = 1; for (int k = 0; k < v->nctrl; k++) m &= v->vals[row][k] == -1 || v->vals[row][k] == c[k];
                vis = m;
            }
            pl_vis(all[i], v->prop, vis);
        }
    return 0;
}

/* The PROBE_DATA record body as Mastercam 2017 writes it (formats/probe.md 15.7): CProbeInterface::Serialize, store branch (mcprobe
   @180017fe0, l.16300-16400): u32 = the number of the main op list's opcode-0x96 ops, in that list's order (TpOpMgr::GetMainOpList,
   GetAt, *(short *)(op + 4) == 0x96); per op SaveOpToArchive (@180017bc0): SProbeOpHeader { op id, SysStringByteLen of the text }
   then the text = IprgProgram::SaveOperation (+0x100) of the loaded program; then u32 + the probe database file (SaveAsDatabase
   +0x30 to a temp file, read back). SaveOperation's text of a loaded op = the stored text with the first line's "v25" written "v26"
   (Wine oracle, probe.md 15.7) - so each op's version line is written 26 here. OPS / NOPS = the op ids in the main list's order; an
   id without a program here -> NULL (err). The database bytes: as read (oracle: SaveAsDatabase writes them back unchanged). */
uint8_t *prb_record_body(const PrbArchive *a, const int32_t *ops, int nops, size_t *n, char *err, size_t errn) {
    Sb b = { 0 };
    put32(&b, (uint32_t)nops);
    for (int i = 0; i < nops; i++) {
        const PrbOp *op = prb_archive_op(a, ops[i]);
        if (!op || op->nlines < 1 || strncmp(op->lines[0].text, "v2", 2)) {
            snprintf(err, errn, "Probe op %d: no program in the PROBE_DATA record", ops[i]); free(b.s); return NULL; }
        PrbOp c = *op; PrbLine *l = xm(sizeof *l * (size_t)op->nlines); memcpy(l, op->lines, sizeof *l * (size_t)op->nlines);
        char v[64]; snprintf(v, sizeof v, "v26%s", op->lines[0].text + strcspn(op->lines[0].text, " "));
        l[0].text = v; c.lines = l;
        uint32_t tn; uint8_t *t = build_op_text(&c, &tn); free(l);
        put32(&b, (uint32_t)ops[i]); put32(&b, tn); sb_put(&b, (const char *)t, tn); free(t);
    }
    put32(&b, a->ndb); if (a->ndb) sb_put(&b, (const char *)a->db, a->ndb);
    if (a->nrest) sb_put(&b, (const char *)a->rest, a->nrest);
    *n = b.n; return (uint8_t *)(b.s ? b.s : xm(1));
}

/* ---------------------------------------------------------------------------------------------------------------------------------
   A new statement as Renishaw creates it (formats/probe.md 15.8): the class's slot-16 init (AddProperty helpers' arguments, the
   visibility rules, the move generation's read-only marks - tools/probe_defaults.py -> probe_defaults.inc, checked against the Wine
   `newop` texts) in the property collection's write order (CMap of 17 buckets, key * 16807 mod 2^31-1). */
#include "probe_defaults.inc"

static int pd_known(uint32_t type) {
    static const uint32_t k[] = { 0x10010000, 0x10030000, 0x10040000, 0x10070000, 0x12010000, 0x10090000, 0x100A0000 };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (k[i] == type) return 1;
    return 0;
}

static void pd_escape(Sb *b, const char *s) {       /* FUN_18004e810: '~' -> "\$", '|' -> "\&" */
    for (; *s; s++) { if (*s == '~') sb_cat(b, "\\$"); else if (*s == '|') sb_cat(b, "\\&"); else sb_put(b, s, 1); }
}

char *prb_default_props_line(uint32_t type, int unit_mode, const char *probe, const char *plane) {
    if (!pd_known(type) || (unit_mode != PRB_UNITMODE_METRIC && unit_mode != PRB_UNITMODE_IMPERIAL)) return NULL;
    Sb b = { 0 };
    for (size_t i = 0; i < sizeof prb_default_props / sizeof prb_default_props[0]; i++) {
        const PrbDefaultProp *d = &prb_default_props[i];
        if (d->type != type) continue;
        sb_cat(&b, d->prefix);
        if (d->src == 1) pd_escape(&b, probe ? probe : "");
        else if (d->src == 2) pd_escape(&b, plane ? plane : "");
        else sb_cat(&b, unit_mode == PRB_UNITMODE_IMPERIAL ? d->inch : d->metric);
    }
    return sb_take(&b);
}

char *prb_new_name(const PrbArchive *a, uint32_t type) {
    const char *base = prb_type_key(type);
    if (!base) return NULL;
    char low[64]; size_t bl = strlen(base);
    if (bl >= sizeof low) return NULL;
    for (size_t i = 0; i <= bl; i++) low[i] = (char)tolower((unsigned char)base[i]);
    int mx = 0;
    for (int o = 0; a && o < a->nops; o++)
        for (int l = 0; l < a->ops[o].nlines; l++) {
            if (!a->ops[o].lines[l].rencds) continue;
            PrbStatement *all[1024]; int na = 0;
            pl_walk(a->ops[o].lines[l].top, a->ops[o].lines[l].ntop, all, &na, 1024);
            for (int i = 0; i < na; i++) {
                const char *nm = all[i]->name; if (!nm || strlen(nm) <= bl) continue;
                int same = 1; for (size_t k = 0; k < bl && same; k++) same = tolower((unsigned char)nm[k]) == low[k];
                if (!same) continue;
                int v; char c;                          /* swscanf(name, base "%d%c") == 1: the rest is a number only */
                if (sscanf(nm + bl, "%d%c", &v, &c) == 1 && v > mx) mx = v;
            }
        }
    char buf[96]; snprintf(buf, sizeof buf, "%s%d", base, mx + 1);
    return xstrdup(buf);
}

int prb_new_statement(PrbStatement *s, uint32_t type, uint32_t id, const char *name, int unit_mode, const char *probe,
                      const char *plane, char *err, size_t errn) {
    memset(s, 0, sizeof *s);
    char *line = prb_default_props_line(type, unit_mode, probe, plane);
    if (!line) { snprintf(err, errn, "statement type %08X: new-statement defaults NOT DECODED", type); return -1; }
    s->unit_mode = (uint32_t)unit_mode; s->type = type; s->id = id; s->name = xstrdup(name ? name : "");
    s->props_line = line;
    if (prb_props_parse(line, &s->props, &s->nprops, err, errn)) return -1;
    reg_fill(s);
    return 0;
}

/* the id of a new statement: FUN_18008a410 with id -1 asks FUN_1800d3ba0 on the program's statement container (+0x188, ordered by
   id): 1 when empty, else the last (= largest) id + 1. The container holds every loaded op's statements */
uint32_t prb_new_id(const PrbArchive *a) {
    uint32_t mx = 0;
    for (int o = 0; a && o < a->nops; o++)
        for (int l = 0; l < a->ops[o].nlines; l++) {
            if (!a->ops[o].lines[l].rencds) continue;
            PrbStatement *all[1024]; int na = 0;
            pl_walk(a->ops[o].lines[l].top, a->ops[o].lines[l].ntop, all, &na, 1024);
            for (int i = 0; i < na; i++) if (all[i]->id > mx) mx = all[i]->id;
        }
    return mx + 1;
}

/* Web-Pocket's children (FUN_1801382d0, vtable slot 69, after the creation): CreateStatement(Side, parent, E_INSERT_CHILD_LAST) twice,
   then End twice; FUN_18013a7d0 names the children "%s%s%d" = parent name + base name + child index from 1. Ids FIRST_ID.. in that
   order. S = the new Web-Pocket (kids replaced). 0 ok */
int prb_new_webpocket_children(PrbStatement *s, uint32_t first_id, int unit_mode, char *err, size_t errn) {
    static const uint32_t kt[4] = { 0x10090000, 0x10090000, 0x100A0000, 0x100A0000 };
    if (s->type != 0x10070000) { snprintf(err, errn, "not a Web-Pocket"); return -1; }
    s->kids = calloc(4, sizeof *s->kids); if (!s->kids) abort();
    s->nkids = 0;
    for (int k = 0; k < 4; k++) {
        char nm[160]; snprintf(nm, sizeof nm, "%s%s%d", s->name ? s->name : "", prb_type_key(kt[k]), k + 1);
        if (prb_new_statement(&s->kids[k], kt[k], first_id + (uint32_t)k, nm, unit_mode, NULL, NULL, err, errn)) return -1;
        s->nkids++;
    }
    return 0;
}

/* The op text of a new op (IprgProgram::SaveOperation = FUN_1800b2430 -> FUN_1800b0100, PP_prgProgram): line 1
   swprintf "v%d %X %X %X %X" (0x1a, the op's top-level statement count, 0, program +0x22c = 1 from the constructor FUN_1800b1430,
   2); line 2 FUN_1800ae040: "%X" = the count of the program's 0x120E0000 / 0x12120000 entries (none in a new op: "0"); line 3
   FUN_180077cc0: the program's CString +0x430 (empty from the constructor); then the statements (each +0xa0 into the memory
   stream) encoded as one RENCDS line (FUN_180214730); every line ends with CRLF (the stream's WriteLine +0x30). UTF-8, malloc'd */
char *prb_new_op_text(const PrbStatement *top, int ntop) {
    char *st = prb_statements_build(top, ntop);
    size_t un; uint8_t *u = u8_to_u16(st, &un); free(st);
    char *enc = prb_rencds_encode(u, un); free(u);
    if (!enc) return NULL;
    Sb b = { 0 }; char h[64];
    snprintf(h, sizeof h, "v%d %X %X %X %X\r\n%X\r\n\r\n", 0x1a, (unsigned)ntop, 0u, 1u, 2u, 0u);
    sb_cat(&b, h); sb_cat(&b, enc); sb_cat(&b, "\r\n"); free(enc);
    return sb_take(&b);
}
