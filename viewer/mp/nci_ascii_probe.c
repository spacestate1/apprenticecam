/* nci_ascii_probe.c - the probing (Renishaw Productivity+) stage-1 NCI writers: mcprobe.dll's CProbeInterface writers that
 * mccore's bnci_to_nci / bnci_convert_section call through the ProbeThunk vtable (vt @0x180cff928: +0x48 header, +0x50
 * footer, +0x58 op data, +0x60 op start). #included by nci_ascii.c (it uses Ctx / Sink / warnf). Decode and citations:
 * formats/probe_post1.md. TEST-ONLY: runs only with MpNciEnv.probe_stage1 = 1 (mp_cli --probe-stage1); the app's
 * posting path keeps refusing probe ops (formats/user_decisions.md PRB-8, answered 2026-12-05: TEST-ONLY until a Mastercam stage-1 NC exists).
 *
 * The probe text comes from the part's PROBE_DATA_ID record (class 0x4000 subtype 34, formats/probe.md 3.1) through
 * the minimal reader below (probe_arc_*), kept separate so that viewer/probe_data.h (branch probe-props) can replace it.
 *
 * mcprobe.dll (dump ~/mastercam-re/work/probe/dump/mcprobe_all.c):
 *   probe_nci_line @18001ca10      "%u\n" code, "%s\n" "(PRB_PST " text " PRB_PST)" (len <= 250), else chunks
 *                                  "(PRB_PSTC " .. " PRB_PSTC)" (first 251 chars, then 250), last chunk ends " PRB_PST)"
 *   probe_start @18001cc90         1042 / " " (DAT_180037094)        probe_end @18001c920   1043 / " "
 *   probe_header_line @18001c990   999 / "152 0 0"                   probe_trailer_line @18001cd00   999 / "151 0 0"
 *   WriteProbingHeader @18001b110, WriteProbingTrailer @18001b7c0, WriteProbeOperationData @18001ada0,
 *   WriteNCOperationStart @18001ad00 (= probe_start). */

/* ---- minimal PROBE_DATA_ID archive reader (CProbeInterface::Serialize @180017fe0, load = store layout):
   body = record +0x68: u32 count; count x {u32 op_id, u32 byte_len, UTF-16LE text}; u32 db_len; db_len bytes (the probe
   database file, 8-bit text). Returns 0 when the body does not parse. */
#include "../mcam_grp.h"     /* mcam_grp_block (the toolpath-group block length) */
typedef struct { const uint8_t *b; size_t n; } ProbeArc;
/* the record: the part file's [u32 length + entity] framing as part_index walks it, except that the toolpath-group block after the
   DB_ID sub 0xF record is measured with mcam_grp_block (its member entries included; part_index skips count * 0x1ae0 only and stops
   early in parts whose groups have members - formats/TODO.md 2026-12-02). The first class 0x4000 record with +0x2c == 34. */
static int probe_arc_find(const Ctx *x, ProbeArc *a) {
    const uint8_t *d = x->d; size_t len = x->len, off = 0;
    if (!d) return 0;
    while (off + 4 <= len) {
        uint32_t n; memcpy(&n, d + off, 4);
        if (n == 0 || off + 4 + n > len) break;
        const uint8_t *rec = d + off + 4;
        if (n > 0x6c && I32(rec, 0) == 0x4000 && I32(rec, 0x2c) == 34) { a->b = rec + 0x68; a->n = n - 0x68; return 1; }
        off += 4 + n;
        if (n >= 0x6a && I32(rec, 0) == 0x200) {
            uint16_t sub = U16(rec, 0x68);
            if (sub == 0xF) { size_t gl = mcam_grp_block(d + off, len - off, NULL, 0, NULL); if (!gl) break; off += gl; }
            else if (sub == 0xE) {
                while (off + 0x28 <= len) {
                    int32_t id; uint64_t sz; memcpy(&id, d + off, 4); memcpy(&sz, d + off + 0x10, 8); off += 0x28;
                    if (id == 0) break;
                    if (sz > len - off) { off = len; break; }
                    off += sz;
                }
            }
        } else if (n >= 0x16c && I32(rec, 0) == 0x20000) {
            uint8_t ver = rec[0x49]; uint32_t xs; memcpy(&xs, rec + 0x168, 4);
            if (xs > len - off) break;
            off += xs + 4 + (ver > 0x1b ? 0x100 : 0x40) + 1 + 1 + 4 + 4 + 8;
            if (off + 4 > len) break;
            uint32_t cnt; memcpy(&cnt, d + off, 4); off += 4;
            for (uint32_t i = 0; i < cnt && off + 8 <= len; i++) { uint32_t z; memcpy(&z, d + off + 4, 4); if (8 + (size_t)z > len - off) { off = len; break; } off += 8 + z; }
        }
    }
    return 0;
}
/* the op's stored text (UTF-16LE) and the database (8-bit); NULL when absent */
static const uint8_t *probe_arc_op(const ProbeArc *a, int op_id, uint32_t *len) {
    size_t o = 4; if (a->n < 4) return NULL;
    uint32_t cnt = (uint32_t)I32(a->b, 0);
    for (uint32_t i = 0; i < cnt; i++) {
        if (o + 8 > a->n) return NULL;
        uint32_t id = (uint32_t)I32(a->b, o), ln = (uint32_t)I32(a->b, o + 4); o += 8;
        if (ln > a->n - o) return NULL;
        if ((int)id == op_id) { *len = ln; return a->b + o; }
        o += ln;
    }
    return NULL;
}
static const uint8_t *probe_arc_db(const ProbeArc *a, uint32_t *len) {
    size_t o = 4; if (a->n < 4) return NULL;
    uint32_t cnt = (uint32_t)I32(a->b, 0);
    for (uint32_t i = 0; i < cnt; i++) {
        if (o + 8 > a->n) return NULL;
        uint32_t ln = (uint32_t)I32(a->b, o + 4); o += 8;
        if (ln > a->n - o) return NULL;
        o += ln;
    }
    if (o + 4 > a->n) return NULL;
    uint32_t ln = (uint32_t)I32(a->b, o); o += 4;
    if (ln > a->n - o) return NULL;
    *len = ln; return a->b + o;
}

static int probe_cs_lines(Ctx *x);   /* nci_ascii_probecs.c (#included after wo_planes) */

/* ---- the writers (SysFile::Printf "%u\n" / "%s\n") */
static void prb_pair(Ctx *x, unsigned code, const char *s) {
    sink_printf(&x->c->out, "%u\n", code); sink_printf(&x->c->out, "%s\n", s); x->c->st.lines++;
}
/* CProbeInterface::probe_nci_line @18001ca10 (code 0x420 = 1056) */
static void prb_line(Ctx *x, const char *t, size_t len) {
    char b[300];
    if ((short)len < 0xfb) { snprintf(b, sizeof b, "(PRB_PST %.*s PRB_PST)", (int)len, t); prb_pair(x, 0x420, b); return; }
    char ch[260]; int k = 0;
    for (short si = 0, di = 0; di < (short)len; di++, si++) {
        ch[k++] = t[di];
        if (di == (short)len - 1) { ch[k] = 0; snprintf(b, sizeof b, "(PRB_PSTC %s PRB_PST)", ch); prb_pair(x, 0x420, b); si = 0; k = 0; }
        else if (si == 0xfa) { ch[k] = 0; snprintf(b, sizeof b, "(PRB_PSTC %s PRB_PSTC)", ch); prb_pair(x, 0x420, b); si = 0; k = 0; }
    }
}
static void prb_str(Ctx *x, const char *s) { prb_line(x, s, strlen(s)); }
/* one 1056 per text line (IrenStream::ReadString +0x38 loop). The stream's line splitting is Renishaw's (NOT DECODED):
   ours = split at CR LF / LF, no line after a final line end (PRB-11: confirmed by the Wine stage1 oracle on Ex1 / Ex2, formats/probe_post1.md 2.4 / 5.3) */
static void prb_lines8(Ctx *x, const uint8_t *p, size_t n) {
    size_t a = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && p[i] != '\n') continue;
        if (i == n && a == n) break;
        size_t e = i; if (e > a && p[e - 1] == '\r') e--;
        prb_line(x, (const char *)p + a, e - a);
        a = i + 1;
    }
}
static void prb_lines16(Ctx *x, const uint8_t *p, size_t n) {   /* UTF-16LE -> 8-bit (the text is ASCII; others '?') */
    char *s = malloc(n / 2 + 1); size_t k = 0;
    for (size_t i = 0; i + 1 < n; i += 2) { unsigned u = (unsigned)(p[i] | p[i + 1] << 8); s[k++] = u < 0x80 ? (char)u : '?'; }
    prb_lines8(x, (const uint8_t *)s, k);
    free(s);
}

/* CProbeInterface::WriteProbingHeader @18001b110 (ProbeThunk +0x48; bnci_to_nci after each NC file open, call @18008907a) */
static void probe_write_header(Ctx *x) {
    MpNciConv *c = x->c; ProbeArc a;
    if (!probe_arc_find(x, &a)) { warnf(c, "probe header: the part has no PROBE_DATA_ID record (program this+0x38 NULL: nothing written)"); return; }
    prb_pair(x, 0x412, " ");                                       /* probe_start */
    prb_pair(x, 999, "152 0 0");                                   /* probe_header_line */
    prb_str(x, "PP_START_OF_PROG_HEADER_DATA");
    /* IprgProgram::UnitMode (+0x2f8), set by InitProgram @180015ac0 from IsMetric(): 1 -> mcproberes 208, 2 -> 207 */
    if (c->f->metric == 1) prb_str(x, "UnitMode=Metric");
    else if (c->f->metric == 0) prb_str(x, "UnitMode=Imperial");
    else warnf(c, "probe header: part units %d (UnitMode line left out)", c->f->metric);
    /* IprgCSManager::Save (+0x40) lines after UpdateWcs(true) (nci_ascii_probecs.c; formats/probe_post1.md 1.6) */
    probe_cs_lines(x);
    prb_str(x, "PP_END_OF_PROG_HEADER_DATA");
    prb_str(x, "PP_START_OF_PROBE_DB_DATA");
    uint32_t n = 0; const uint8_t *db = probe_arc_db(&a, &n);
    if (db) prb_lines8(x, db, n);                                  /* stored file = SaveToStream text (PRB-11, Wine oracle) */
    else warnf(c, "probe header: no probe database in PROBE_DATA_ID");
    prb_str(x, "PP_END_OF_PROBE_DB_DATA");
    prb_str(x, "PP_PROBING_HEADER_PLACEHOLDER");
    prb_str(x, "PP_START_OF_NC_OP");
    prb_pair(x, 0x413, " ");                                       /* probe_end */
}
/* CProbeInterface::WriteProbingTrailer @18001b7c0 (ProbeThunk +0x50; after the file's 1003, call @1800894ec) */
static void probe_write_footer(Ctx *x) {
    ProbeArc a;
    if (!probe_arc_find(x, &a)) return;
    prb_pair(x, 0x412, " ");
    prb_pair(x, 999, "151 0 0");                                   /* probe_trailer_line */
    prb_str(x, "PP_END_OF_NC_OP");
    prb_str(x, "PP_PROBING_FOOTER_PLACEHOLDER");
    prb_pair(x, 0x413, " ");
}
/* CProbeInterface::WriteNCOperationStart @18001ad00 (ProbeThunk +0x60) */
static void probe_write_op_start(Ctx *x) { prb_pair(x, 0x412, " "); }
/* CProbeInterface::WriteProbeOperationData @18001ada0 (ProbeThunk +0x58): IprgProgram::SaveOperation's text of the loaded op
   (PRB-9 answered 2026-12-05: write it). SaveOperation (PP_prgProgram FUN_1800b2430 -> FUN_1800b0100) writes the version line as
   "v26" (0x1a); the rest of a loaded op's text comes back unchanged (Wine oracle: all 11 stored ops of Ex1 / Ex2 raw-identical to the
   stored text but that field, formats/probe.md 15.7; an op edited here is stored as Renishaw's text already, PRB-13 / 15.7). So: the
   stored text with its first line's leading "vNN" written "v26" (as viewer/probe_data.c prb_record_body). */
static void probe_write_op(Ctx *x, int op_id) {
    MpNciConv *c = x->c; ProbeArc a;
    prb_str(x, "PP_END_OF_NC_OP");
    prb_str(x, "PP_START_OF_PROBING_OPERATION_DATA");
    uint32_t n = 0; const uint8_t *t = probe_arc_find(x, &a) ? probe_arc_op(&a, op_id, &n) : NULL;
    if (t) {
        uint8_t *v = malloc(n ? n : 1); memcpy(v, t, n);
        size_t e = 0; while (e + 1 < n && !(v[e] == ' ' && v[e + 1] == 0) && !(v[e] == '\r' && v[e + 1] == 0)) e += 2;   /* the first field */
        if (n >= 2 && v[0] == 'v' && v[1] == 0) {
            static const uint8_t v26[6] = { 'v', 0, '2', 0, '6', 0 };
            uint8_t *w = malloc(n - e + 6); memcpy(w, v26, 6); memcpy(w + 6, v + e, n - e);
            prb_lines16(x, w, n - e + 6); free(w);
        } else { prb_lines16(x, t, n); warnf(c, "probe op %d: the op text has no version line (written as stored)", op_id); }
        free(v);
    }
    else warnf(c, "probe op %d: no stored op text in PROBE_DATA_ID", op_id);
    prb_str(x, "PP_END_OF_PROBING_OPERATION_DATA");
    prb_str(x, "PP_START_OF_NC_OP");
    prb_pair(x, 0x413, " ");
}
