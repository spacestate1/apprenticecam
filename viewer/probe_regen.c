/* probe_regen.c - see probe_regen.h. The inputs probe_moves.c needs, taken from the part as mcprobe / Renishaw take them:
 *   - the op's statements: PROBE_DATA archive (probe_data.c prb_archive_parse), the op's RENCDS lines' statement trees in order
 *     (the top-level statements make_path walks, mcprobe 0x18001c400 l.18974);
 *   - the tip radii: the probe database text's tip lines "%X;%g;..." (PP_pdbProbeDatabase FUN_180065260: field 1 tip id, field 2 the
 *     tip's +0x120 = IpdbTip::NominalRadius; formats/probe_moves.md 2), records separated by '%';
 *   - the home point of the no-path rapid: op +0x870 = OP_ID record +0x8d8 (mcprobe l.19080-19087; formats/probe_moves.md 1);
 *   - the unit mode: the first statement's header unit mode (EprpUnitMode, probe_data.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "probe_data.h"
#include "probe_regen.h"

static void conv(const PrbStatement *s, PmvStmt *d)
{
    memset(d, 0, sizeof *d);
    d->type = s->type; d->id = s->id;
    d->props = calloc((size_t)(s->nprops ? s->nprops : 1), sizeof *d->props);
    for (int i = 0; i < s->nprops; i++) {
        const PrbProp *p = &s->props[i]; PmvProp *q = &d->props[d->nprops++];
        q->id = p->id; q->dtype = p->type; q->num = p->num;
        memcpy(q->v, p->v, sizeof q->v); q->ival = (long long)p->ival; q->hidden = !(p->bits & 1);
    }
    d->kids = calloc((size_t)(s->nkids ? s->nkids : 1), sizeof *d->kids);
    for (int i = 0; i < s->nkids; i++) conv(&s->kids[i], &d->kids[d->nkids++]);
}

static void unconv(PmvStmt *d)
{
    for (int i = 0; i < d->nkids; i++) unconv(&d->kids[i]);
    free(d->kids); free(d->props);
}

int prb_plane_geo(const PrbStatement *s, double n[3], double c[3], char *err, size_t errn)   /* probe_data.h */
{
    PmvStmt t; conv(s, &t);
    int rc = pmv_plane_geo(&t, s->unit_mode == PRB_UNITMODE_IMPERIAL, n, c, err, errn);
    unconv(&t);
    return rc;
}

/* the database's probe lines (a line starting with '~' = the probe's property line, IrenPropertyCollection format, prb_props_parse):
   property 2 = ProbeType (pdb CpdbProbe::get_ProbeType FUN_18002d230 -> FUN_180024830). One probe -> its type; none -> 0; several ->
   -(count) (picking the Cycle's probe by its name, prop 9, is not done here) */
static int db_probe_type(const uint8_t *db, uint32_t n)
{
    int np = 0, type = 0; uint32_t a = 0;
    while (a < n) {
        uint32_t b = a; while (b < n && db[b] != '\r' && db[b] != '\n') b++;
        if (b > a && db[a] == '~') {
            char *line = malloc(b - a + 1); memcpy(line, db + a, b - a); line[b - a] = 0;
            PrbProp *pp = NULL; int npp = 0; char e[64];
            if (!prb_props_parse(line, &pp, &npp, e, sizeof e)) {
                np++;
                for (int i = 0; i < npp; i++) if (pp[i].id == 2) type = (int)pp[i].ival;
                prb_props_free(pp, npp);
            }
            free(line);
        }
        a = b; while (a < n && (db[a] == '\r' || db[a] == '\n')) a++;
    }
    return np > 1 ? -np : type;
}

/* the database is metric; an inch program gets its tips / 25.4 (pdb CpdbProbe::GetProbeProfile FUN_18002d7a0: unit mode 2 -> FUN_180054e30).
   The database's tip lines: a line ending in '%' holding ';' = '%'-separated "%X;%g;..." records (tools/probe_moves_input.py tips) */
static int db_tips(const uint8_t *db, uint32_t n, int inch, PmvTip **tips)
{
    int nt = 0, cap = 0; *tips = NULL;
    uint32_t a = 0;
    while (a < n) {
        uint32_t b = a; while (b < n && db[b] != '\r' && db[b] != '\n') b++;
        if (b > a && db[b - 1] == '%' && memchr(db + a, ';', b - a)) {
            uint32_t r = a;
            while (r < b) {
                uint32_t e = r; while (e < b && db[e] != '%') e++;
                if (e > r) {
                    char buf[256]; size_t k = e - r < sizeof buf - 1 ? e - r : sizeof buf - 1;
                    memcpy(buf, db + r, k); buf[k] = 0;
                    char *s1 = strchr(buf, ';');
                    if (s1) {
                        if (nt == cap) { cap = cap ? cap * 2 : 8; *tips = realloc(*tips, sizeof **tips * (size_t)cap); }
                        (*tips)[nt].id = (int)strtol(buf, NULL, 16);
                        (*tips)[nt].radius = strtod(s1 + 1, NULL) / (inch ? 25.4 : 1.0);
                        nt++;
                    }
                }
                r = e + 1;
            }
        }
        a = b; while (a < n && (db[a] == '\r' || db[a] == '\n')) a++;
    }
    return nt;
}

int prb_statement_validate(const PrbArchive *a, const PrbStatement *s, const PrbStatement *up, const PrbStatement *cycle, const PmvSink *sink,
                           char *err, size_t errn)
{
    PmvStmt t, u, c; PmvTip *tips = NULL; int nt = a && a->db ? db_tips(a->db, a->ndb, s->unit_mode == PRB_UNITMODE_IMPERIAL, &tips) : 0;
    PmvConfig cfg = { tips, nt, s->unit_mode == PRB_UNITMODE_IMPERIAL, a && a->db ? db_probe_type(a->db, a->ndb) : 0, sink };
    conv(s, &t); if (up) conv(up, &u); if (cycle) conv(cycle, &c);
    int rc = pmv_validate(&t, up ? &u : NULL, cycle ? &c : NULL, &cfg, err, errn);
    unconv(&t); if (up) unconv(&u);
    if (cycle) unconv(&c);
    free(tips);
    return rc;
}
int prb_cycle_has_tip(const PrbArchive *a, const PrbStatement *cycle)
{
    PmvTip *tips = NULL; int nt = a && a->db ? db_tips(a->db, a->ndb, 0, &tips) : 0, ok = 0;
    for (int i = 0; i < cycle->nprops; i++) if (cycle->props[i].id == 0xa) for (int k = 0; k < nt; k++) ok |= tips[k].id == cycle->props[i].ival;
    free(tips);
    return ok;
}

int probe_regen_archive(const uint8_t *body, size_t n, int32_t op_id, const double home[3], PmvMove **mv, int *nmv, char *err,
                        size_t errn)
{
    return probe_regen_archive2(body, n, op_id, home, mv, nmv, NULL, err, errn);
}

int probe_regen_archive2(const uint8_t *body, size_t n, int32_t op_id, const double home[3], PmvMove **mv, int *nmv, int *nopath,
                         char *err, size_t errn)
{
    *mv = NULL; *nmv = 0;
    PrbArchive A; char e2[256];
    if (prb_archive_parse(body, n, &A, e2, sizeof e2)) { snprintf(err, errn, "PROBE_DATA: %s", e2); return -1; }
    const PrbOp *po = prb_archive_op(&A, op_id);
    if (!po) { snprintf(err, errn, "op %d: no Renishaw program in PROBE_DATA", op_id); prb_archive_free(&A); return -1; }
    int ntop = 0, unit = 1, have_unit = 0;
    for (int l = 0; l < po->nlines; l++) if (po->lines[l].rencds) ntop += po->lines[l].ntop;
    PmvStmt *top = calloc((size_t)(ntop ? ntop : 1), sizeof *top); int k = 0;
    for (int l = 0; l < po->nlines; l++) {
        const PrbLine *L = &po->lines[l];
        if (!L->rencds) continue;
        for (int i = 0; i < L->ntop; i++) {
            if (!have_unit) { unit = (int)L->top[i].unit_mode; have_unit = 1; }
            conv(&L->top[i], &top[k++]);
        }
    }
    PmvTip *tips = NULL; int ntips = db_tips(A.db, A.ndb, unit == PRB_UNITMODE_IMPERIAL, &tips);
    PmvConfig cfg = { tips, ntips, unit == PRB_UNITMODE_IMPERIAL, db_probe_type(A.db, A.ndb), NULL };
    int rc = pmv_op_moves2(top, ntop, &cfg, home, mv, nmv, nopath, err, errn);
    for (int i = 0; i < ntop; i++) unconv(&top[i]);
    free(top); free(tips); prb_archive_free(&A);
    return rc;
}

int probe_regen_op(const McamFile *F, int op_index, PmvMove **mv, int *nmv, char *err, size_t errn)
{
    *mv = NULL; *nmv = 0;
    if (op_index < 0 || op_index >= F->nops) { snprintf(err, errn, "no op %d", op_index); return -1; }
    const Op *o = &F->ops[op_index];
    if (!F->probe_body) { snprintf(err, errn, "op %d: the part has no PROBE_DATA record", o->id); return -1; }
    if (!o->raw || o->raw_n < 0x8d8 + 24) { snprintf(err, errn, "op %d: no OP_ID record", o->id); return -1; }
    double home[3]; memcpy(home, o->raw + 0x8d8, sizeof home);
    return probe_regen_archive(F->probe_body, F->probe_n, o->id, home, mv, nmv, err, errn);
}

