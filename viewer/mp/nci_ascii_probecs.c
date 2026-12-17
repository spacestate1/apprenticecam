/* nci_ascii_probecs.c - the probing header's coordinate-system lines (with nci_ascii_probe.c; formats/probe_post1.md 1.6).
 * #included by nci_ascii.c after wo_planes (it uses Ctx / WoPlane / warnf). WriteProbingHeader (mcprobe @18001b110) calls
 * CProbeInterface::UpdateWcs(true) and then writes one 1056 per line of IprgCSManager::Save (+0x40). Decode:
 *
 * mcprobe (~/mastercam-re/work/probe/dump/mcprobe_all.c):
 *   UpdateWcs @18001a4b0 (l.17687-17975): base B = Matrix33::Convert(GetPlanePtrByID(1) +0x40) (TOP's rows); with an active machine
 *     and param true the rows are replaced by the machine's axis combination 0 linear axes 1 / 2 / 3 (la_linear_axis_rows, lathe_axis.c: the
 *     decode of AxisCombinationFromIndex / LinAxComp / GetAxisVec; a missing axis keeps TOP's row). Program tx(1); CSManager DeleteAll (+0x70); GetSize(2) > 0: per plane of MastercamPlanes::GetPlanes
 *     (mastercam.dll @1802b7530: the named planes, +0x120 clear, in map order = PlaneID order (class, id); wo_planes here):
 *     CreateNewCS(name +0x110) (+0x50), GetCSByIndex (+0x78), put_Origin(GetOriginInWorldCoordinates = Plane +0x140, mastercam.dll
 *     @1803daa40) (+0x20), put_WCSName("%d" @0x180036f18 of +0x330, 0 when negative) (+0x40), M = fixMatrix(+0x40 rows) @18001bd20,
 *     XfmMatrix(M, origin) (mastercam.dll @180427a20: rows, origin, Matrix33::OrthoNormalize(2) @18042a2e0) -> x_matrix (rows, origin;
 *     Convert @180428cc0), FUN_18001c120(B, x, out): out[3k + i] = B[i] . x_k (k = rows 0..2, origin), SetAxes(out0, out1, out2)
 *     (+0x70), SetTransformationMatrix([out3, out0, out1, out2]) (+0x80); a plane whose id == GetActivePlaneID(1) (the Tplane,
 *     @1802c7b70) gives the default index; DefaultCSIndex (+0x108); program EndTransaction.
 * PP_prgProgram (~/mastercam-re/work/probe/dump/PP_prgProgram_all.c):
 *   CprgCSManager::Save (l.159180-159340, prgCSManager.cpp 0x448): "%d|%d|%d" (3, CS count +0x90, the default CS index
 *     FUN_1800f8c20 l.155292), then per CS FUN_1800e05d0 (l.138381): "%s|%s|%d|%d|%s|%s|%s" = name (+0x18), WCS name (+0x20), byte
 *     +0x28 (UseActiveWCS), +0x2a != 0 (axis positions overridden), FUN_1801386d0(+0x30, 6), FUN_1801386d0(+0x38, 6) (the axis
 *     positions; mcprobe sets none of the four: 0 here), then origin (6 decimals), X axis and Z axis (8 decimals), each value + "|"
 *     (FUN_180007560 origin, FUN_180007060 the matrix columns).
 *   FUN_1801386d0 (l.186591): "%.*f", trailing '0's cut, then a trailing non-digit ('.').
 *   put_Origin (l.140760-140910): no change when every component FUN_1800408b0(cur, new, 2, inch) (equal at 4 / 5 decimals);
 *     else translation += new - cur (FUN_180006870, FUN_180006fa0).
 *   SetAxes (l.141110-141170): SetTransformationMatrix([get_Origin, X, Y, Z]).
 *   SetTransformationMatrix FUN_1800e52a0 (l.141290-141470): no change when the origin (kind 2) and the nine axis values (kind 3 =
 *     6 decimals) are all equal to GetTransformationMatrix's (FUN_1800e4fe0: origin, X, Y, Z columns); else translation += new -
 *     cur, then FUN_180007150 (l.4720): X / Y / Z normalised (FUN_1800069b0: * 1/len), rejected (prgCS.cpp 0x42e) when a length
 *     < 1e-6, a pairwise |dot| > 1e-6 or |X x Y - Z| > 1e-6; the columns set, the origin kept.
 *   FUN_1800408b0 (l.31696): p = 6 for kind 3, 4 + inch otherwise; d = |rnd(a, p) - rnd(b, p)| (FUN_1800405d0); equal = d <
 *     10^-p / 2 unless |d - 10^-p / 2| < 1e-11 (then not equal).
 * A new CS (CreateNewCS) starts with identity axes and origin 0 (measured: TOP's line and the four zero fields, Wine stage1). */

static double pcs_pow10(int p) { double r = 1.0, b = 10.0; unsigned u = (unsigned)p; for (;;) { if (u & 1) r *= b; u >>= 1; if (!u) break; b *= b; } return r; }
static double pcs_rnd(double x, int p) { double up = pcs_pow10(p), dn = 1.0 / pcs_pow10(p);   /* FUN_1800405d0 */
    return x < 0.0 ? ceil(up * x - 0.5) * dn : floor(up * x + 0.5) * dn; }
static int pcs_eq(double a, double b, int kind, int inch) {      /* FUN_1800408b0 */
    int p = kind == 1 ? 4 : kind == 3 ? 6 : 4 + (inch != 0);
    double d = fabs(pcs_rnd(a, p) - pcs_rnd(b, p)), h = (1.0 / pcs_pow10(p)) * 0.5;
    if (fabs(d - h) >= 1e-11) return d < h;
    return 0;
}
static void pcs_fmt(char *o, size_t n, double v, int prec) {    /* FUN_1801386d0 */
    snprintf(o, n, "%.*f", prec, v);
    int len = (int)strlen(o), i = len - 1; char c = o[i];
    while (c == '0') { c = o[i - 1]; len = i; i--; }
    if (!isdigit((unsigned char)o[len - 1])) len--;
    if (len > 0) o[len] = 0;
}
typedef struct { double t[3], ax[3][3]; } PcsCs;                 /* translation; X / Y / Z axis = the matrix columns */
static void pcs_put_origin(PcsCs *c, const double o[3], int inch) {
    if (pcs_eq(c->t[0], o[0], 2, inch) && pcs_eq(c->t[1], o[1], 2, inch) && pcs_eq(c->t[2], o[2], 2, inch)) return;
    for (int i = 0; i < 3; i++) c->t[i] += o[i] - c->t[i];
}
static int pcs_set_tm(PcsCs *c, const double tm[12], int inch) {   /* 0 = rejected (prgCS.cpp 0x42e) */
    int same = 1;
    for (int i = 0; i < 3; i++) same &= pcs_eq(c->t[i], tm[i], 2, inch);
    for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) same &= pcs_eq(c->ax[k][i], tm[3 + 3 * k + i], 3, inch);
    if (same) return 1;
    for (int i = 0; i < 3; i++) c->t[i] += tm[i] - c->t[i];
    double v[3][3];
    for (int k = 0; k < 3; k++) {
        double x = tm[3 + 3 * k], y = tm[4 + 3 * k], z = tm[5 + 3 * k], L = sqrt(x * x + y * y + z * z);
        if (0.0 < L) { L = 1.0 / L; x *= L; y *= L; z *= L; }
        v[k][0] = x; v[k][1] = y; v[k][2] = z;
    }
    for (int k = 0; k < 3; k++) if (sqrt(v[k][0] * v[k][0] + v[k][1] * v[k][1] + v[k][2] * v[k][2]) < 1e-6) return 0;
    for (int k = 0; k < 3; k++) { const double *a = v[k], *b = v[(k + 1) % 3];
        if (fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) > 1e-6) return 0; }
    double cr[3] = { v[0][1] * v[1][2] - v[0][2] * v[1][1] - v[2][0], v[0][2] * v[1][0] - v[0][0] * v[1][2] - v[2][1],
                     v[0][0] * v[1][1] - v[0][1] * v[1][0] - v[2][2] };
    if (sqrt(cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2]) > 1e-6) return 0;
    memcpy(c->ax, v, sizeof v);
    return 1;
}
static void pcs_norm(double *v) {                               /* P3D::v_norm_3D (mastercam.dll @180430d20): / len, 0 -> 0 */
    double L = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (L == 0.0) { v[0] = v[1] = v[2] = 0.0; return; }
    v[0] /= L; v[1] /= L; v[2] /= L;
}
static double pcs_dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
/* CProbeInterface::fixMatrix @18001bd20 (l.18681): row 0 kept; a = row 0 / |row 0|, b = row 1 / |row 1| (0 when the length is 0);
   n = a x b; row 1 = n x a, row 2 = n */
static void pcs_fixmatrix(double m[9]) {
    double a[3] = { m[0], m[1], m[2] }, b[3] = { m[3], m[4], m[5] }, L;
    L = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (L == 0.0) a[0] = a[1] = a[2] = 0.0; else { a[0] /= L; a[1] /= L; a[2] /= L; }
    L = sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (L == 0.0) b[0] = b[1] = b[2] = 0.0; else { b[0] /= L; b[1] /= L; b[2] /= L; }
    double n[3] = { b[2] * a[1] - b[1] * a[2], b[0] * a[2] - b[2] * a[0], b[1] * a[0] - b[0] * a[1] };
    m[3] = -(n[2] * a[1] - n[1] * a[2]); m[4] = -(n[0] * a[2] - n[2] * a[0]); m[5] = -(n[1] * a[0] - n[0] * a[1]);
    m[6] = n[0]; m[7] = n[1]; m[8] = n[2];
}
/* Matrix33::OrthoNormalize(2) (mastercam.dll @18042a2e0): r2 = norm(r2); r1 -= (r1.r2) r2, norm; r0 -= (r0.r1) r1, r0 -= (r0.r2) r2, norm */
static void pcs_orthonormalize2(double m[9]) {
    double *r0 = m, *r1 = m + 3, *r2 = m + 6, d;
    pcs_norm(r2);
    d = pcs_dot(r1, r2); for (int i = 0; i < 3; i++) r1[i] -= r2[i] * d;
    pcs_norm(r1);
    d = pcs_dot(r0, r1); for (int i = 0; i < 3; i++) r0[i] -= r1[i] * d;
    d = pcs_dot(r0, r2); for (int i = 0; i < 3; i++) r0[i] -= r2[i] * d;
    pcs_norm(r0);
}

/* the IprgCSManager::Save lines after UpdateWcs(true), one 1056 each; 0 = not written (reason warned) */
static int probe_cs_lines(Ctx *x) {
    MpNciConv *c = x->c; const McamFile *f = c->f;
    WoPlane *pl; int np = wo_planes(c, &pl);
    if (np < 0) { warnf(c, "probe header: IprgCSManager::Save lines left out: the part's planes archive (ASSOC 36) was not read"); return 0; }
    int inch = f->metric == 0;                                    /* the CS manager's UnitMode = the program's (1 metric, 2 inch) */
    const WoPlane *top = NULL;
    for (int i = 0; i < np; i++) if (pl[i].cls == 2 && pl[i].id == 1) top = &pl[i];
    if (!top) { warnf(c, "probe header: IprgCSManager::Save lines left out: no TOP plane (GetPlanePtrByID(1)) in the planes archive"); free(pl); return 0; }
    double B[9]; memcpy(B, top->m, sizeof B);
    /* UpdateWcs(true): the active machine's linear axes over TOP's rows. OMgetActiveMachine @180257bc0 -> COpMgrTree::GetActiveMachine
       @18035dc00 = the machine of GetMachineGroup() @180396fe0 (the insertion arrow's machine group, else the active group's): here the
       part's active machine group f->stock_grp, the only one whose ops are posted (the 1020 record refuses any other). No machine / no
       combination: TOP's rows stay, as Mastercam's NULL checks */
    if (f->stock_rec) {
        char why[220] = "";
        int got = la_linear_axis_rows(f, f->stock_grp, B, why, sizeof why);
        if (got != 7) warnf(c, "probe header: the machine gives %s of its three linear axes%s%s: TOP's rows for the others (as Mastercam)",
                            got ? "only some" : "none", why[0] ? ": " : "", why);
    } else warnf(c, "probe header: the part's active machine group was not read: UpdateWcs(true)'s base = TOP's rows");
    char **ln = calloc((size_t)np + 1, sizeof *ln); int n = 0, def = 0, bad = 0;
    for (int i = 0; i < np && !bad; i++) {
        const WoPlane *p = &pl[i];
        if (p->cls != 2) continue;                                /* GetPlanes: named planes only */
        if (p->name_wide) warnf(c, "probe header: plane %d's name has a non-ASCII character (the CString -> BSTR code page is NOT DECODED: '?')", p->id);
        PcsCs cs; memset(&cs, 0, sizeof cs); cs.ax[0][0] = cs.ax[1][1] = cs.ax[2][2] = 1.0;
        pcs_put_origin(&cs, p->o, inch);
        double m[9]; memcpy(m, p->m, sizeof m);
        pcs_fixmatrix(m); pcs_orthonormalize2(m);
        double xm[12]; memcpy(xm, m, sizeof m); memcpy(xm + 9, p->o, 3 * sizeof(double));
        double out[12];
        for (int r = 0; r < 3; r++) {                             /* FUN_18001c120 */
            const double *b = B + 3 * r;
            for (int k = 0; k < 4; k++) out[3 * k + r] = b[0] * xm[3 * k] + b[1] * xm[3 * k + 1] + b[2] * xm[3 * k + 2];
        }
        double tm1[12] = { cs.t[0], cs.t[1], cs.t[2], out[0], out[1], out[2], out[3], out[4], out[5], out[6], out[7], out[8] };
        double tm2[12] = { out[9], out[10], out[11], out[0], out[1], out[2], out[3], out[4], out[5], out[6], out[7], out[8] };
        if (!pcs_set_tm(&cs, tm1, inch) || !pcs_set_tm(&cs, tm2, inch)) { bad = p->id; break; }
        if (p->id == f->planes_act[1]) def = n;                   /* GetActivePlaneID(1) */
        char v[9][64], wcs[16]; snprintf(wcs, sizeof wcs, "%d", p->w < 0 ? 0 : p->w);
        for (int k = 0; k < 3; k++) pcs_fmt(v[k], sizeof v[k], cs.t[k], 6);
        for (int k = 0; k < 3; k++) pcs_fmt(v[3 + k], sizeof v[3 + k], cs.ax[0][k], 8);
        for (int k = 0; k < 3; k++) pcs_fmt(v[6 + k], sizeof v[6 + k], cs.ax[2][k], 8);
        size_t L = strlen(p->name) + 600; ln[n] = malloc(L);
        snprintf(ln[n], L, "%s|%s|%d|%d|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|", p->name, wcs, 0, 0, "0", "0",
                 v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
        n++;
    }
    if (bad) warnf(c, "probe header: IprgCSManager::Save lines left out: plane %d's axes rejected by SetTransformationMatrix (prgCS.cpp 0x42e; Mastercam throws)", bad);
    else {
        char h[64]; snprintf(h, sizeof h, "%d|%d|%d", 3, n, def);
        prb_str(x, h);
        for (int i = 0; i < n; i++) prb_str(x, ln[i]);
    }
    for (int i = 0; i < n; i++) free(ln[i]);
    free(ln); free(pl);
    return !bad;
}
