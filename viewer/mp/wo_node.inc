/* WorkOffsetUtil (mastercam.dll) core shared by viewer/mp/nci_ascii.c (RenumberWorkOffsets) and viewer/cam_xformop.c (Transform
   "Match existing offsets"): moved verbatim from nci_ascii.c (2026-12-11); the class layout and sources are cited there. */
typedef struct { double m[9], mtol[3]; int mbad; double o[3], otol; int w, mg, kind, how, conflict, opid; } WoNode;
#define P3D_TOL 2e-7                /* 0x3e8ad7f29abcaf48 */

/* P3D::IsEqual(other, 0.) @180430170: every |difference| < this's tol */
static int wo_p_eq(const double *a, double tol, const double *b) { for (int k = 0; k < 3; k++) if (!(fabs(a[k] - b[k]) < tol)) return 0; return 1; }
/* Matrix33::IsEqual(other, 0.) @1804296d0 (operator!= @180428020): tol = GetTol(this) @1804295a0 = the smallest row
   tol; the three rows by P3D::IsEqual, then the +0xc8 bytes */
static int wo_m_eq(const WoNode *a, const double *bm, int bbad) {
    double t = a->mtol[0]; if (a->mtol[1] < t) t = a->mtol[1]; if (a->mtol[2] < t) t = a->mtol[2];
    for (int r = 0; r < 3; r++) if (!wo_p_eq(a->m + 3 * r, t, bm + 3 * r)) return 0;
    return a->mbad == bbad;
}
/* Matrix33::IsValid(.., force) @180429a70 checks: IsLeftHand @180429890 ((row 0 x row 1) . row 2 <= 0: the disassembly passes
   RCX = this + 8 (row 0), R8 = this + 0x38 (row 1) to P3D::v_cross_3D @180430a60 = this x param (decomp/xformop/plane_valid.txt)), _fpclass SNaN / QNaN of rows' elements,
   and with all three rows non-zero (an element |v| > 2e-7) CheckDotProduct @180428b30: |row_i . row_j| > 2e-7 -> error.
   Returns the +0xc8 byte (1 = invalid). */
static int wo_m_bad(const double *m) {
    double cx = m[1] * m[5] - m[2] * m[4], cy = m[2] * m[3] - m[0] * m[5], cz = m[0] * m[4] - m[1] * m[3];
    if (cx * m[6] + cy * m[7] + cz * m[8] <= 0.) return 1;
    int rows = 0, nan = 0;
    for (int r = 0; r < 3; r++) {
        int nz = 0;
        for (int k = 0; k < 3; k++) { if (fabs(m[3 * r + k]) > 2e-7) nz = 1; if (isnan(m[3 * r + k])) nan = 1; }
        rows += nz;
    }
    if (nan) return 1;
    if (rows == 3) {
        double d01 = m[0] * m[3] + m[1] * m[4] + m[2] * m[5], d02 = m[0] * m[6] + m[1] * m[7] + m[2] * m[8],
               d12 = m[3] * m[6] + m[4] * m[7] + m[5] * m[8];
        if (fabs(d01) > 2e-7 || fabs(d02) > 2e-7 || fabs(d12) > 2e-7) return 1;
    }
    return 0;
}
static int wo_key_cmp(int w1, int g1, int w2, int g2) { return w1 < w2 ? -1 : w1 > w2 ? 1 : g1 < g2 ? -1 : g1 > g2; }
