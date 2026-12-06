/* mp_kernel_test: the Model Prep kernel (sld_modelprep.cpp) on shapes with closed-form volumes (make -C viewer mp_kernel_test && viewer/mp_kernel_test) */
#include "sld_modelprep.h"
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepTools.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <sstream>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdlib>
static int fails;
static std::string br(const TopoDS_Shape &s) { std::ostringstream o; BRepTools::Write(s, o); return o.str(); }
static void chk(const char *what, double got, double want, double tol) { int ok = std::fabs(got - want) <= tol; if (!ok) fails++; printf("%s %s: %.6f (expected %.6f)\n", ok ? "ok  " : "FAIL", what, got, want); }
/* a planar face with outward normal n at n.p = d, or the first face of type t */
static int face_of(const TopoDS_Shape &s, GeomAbs_SurfaceType t, double nx, double ny, double nz, double d) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    for (int i = 1; i <= m.Extent(); i++) { TopoDS_Face f = TopoDS::Face(m(i)); BRepAdaptor_Surface a(f); if (a.GetType() != t) continue;
        if (t != GeomAbs_Plane) return i - 1;
        gp_Dir z = a.Plane().Axis().Direction(); if (f.Orientation() == TopAbs_REVERSED) z.Reverse();
        gp_Pnt o = a.Plane().Location(); if (z.Dot(gp_Dir(nx, ny, nz)) > 0.999 && std::fabs(o.X() * nx + o.Y() * ny + o.Z() * nz - d) < 1e-6) return i - 1; }
    return -1;
}
int main() {
    char err[200]; size_t n; int nf = 0, ne = 0;
    TopoDS_Shape box = BRepPrimAPI_MakeBox(100, 50, 10).Shape(); std::string b = br(box);
    const uint8_t *B = (const uint8_t *)b.data();
    int top = face_of(box, GeomAbs_Plane, 0, 0, 1, 10);
    double d = 5; uint8_t *r = mpk_offset_faces(B, b.size(), &top, &d, 1, &n, err, sizeof err);
    chk("push top +5", r ? mpk_volume(r, n) : -1, 75000, 1e-3); free(r);
    d = -3; r = mpk_offset_faces(B, b.size(), &top, &d, 1, &n, err, sizeof err);
    chk("pull top -3", r ? mpk_volume(r, n) : -1, 35000, 1e-3); free(r);
    double v[3] = { 0, 0, 2 }; r = mpk_move_faces(B, b.size(), &top, 1, v, &n, err, sizeof err);
    chk("move top dz 2", r ? mpk_volume(r, n) : -1, 60000, 1e-3); free(r);
    v[0] = 7; v[2] = 0; r = mpk_move_faces(B, b.size(), &top, 1, v, &n, err, sizeof err);   /* a slide in its own plane: nothing moves (refused) */
    chk("move top dx 7 (in-plane): refused", r ? 1 : 0, 0, 0); free(r);
    TopoDS_Shape hole = BRepAlgoAPI_Cut(box, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, -1), gp_Dir(0, 0, 1)), 5, 12).Shape()).Shape();
    std::string h = br(hole); const uint8_t *H = (const uint8_t *)h.data();
    int cyl = face_of(hole, GeomAbs_Cylinder, 0, 0, 0, 0);
    d = -1; r = mpk_offset_faces(H, h.size(), &cyl, &d, 1, &n, err, sizeof err);   /* the hole wall's outward normal points into the hole: -1 = r 5 -> 6 */
    if (!r) printf("  (%s)\n", err);
    chk("hole wall -1 (r 6)", r ? mpk_volume(r, n) : -1, 50000 - M_PI * 36 * 10, 1e-3); free(r);
    r = mpk_delete_faces_heal(H, h.size(), &cyl, 1, &n, err, sizeof err);
    chk("remove hole face (heal)", r ? mpk_volume(r, n) : -1, 50000, 1e-3); free(r);
    MpHole ho[8]; int nh = mpk_holes(H, h.size(), NULL, -1, ho, 8);
    chk("holes", nh, 1, 0);
    if (nh) { chk("hole r", ho[0].r, 5, 1e-9); chk("hole length", std::fabs(ho[0].b[2] - ho[0].a[2]), 10, 1e-6); chk("hole x", ho[0].a[0], 50, 1e-9); chk("hole split", ho[0].split, 0, 0); }
    TopoDS_Shape boss = BRepAlgoAPI_Fuse(box, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, 10), gp_Dir(0, 0, 1)), 5, 5).Shape()).Shape();
    std::string bo = br(boss); chk("boss: no hole", mpk_holes((const uint8_t *)bo.data(), bo.size(), NULL, -1, ho, 8), 0, 0);
    BRepFilletAPI_MakeFillet mf(box);
    TopTools_IndexedMapOfShape fm; TopExp::MapShapes(box, TopAbs_FACE, fm);
    for (TopExp_Explorer e(fm(top + 1), TopAbs_EDGE); e.More(); e.Next()) mf.Add(2, TopoDS::Edge(e.Current()));
    TopoDS_Shape fb = mf.Shape(); std::string f = br(fb); const uint8_t *Fb = (const uint8_t *)f.data();
    TopTools_IndexedMapOfShape fm2; TopExp::MapShapes(fb, TopAbs_FACE, fm2); int bl[16], nbl = 0;
    for (int i = 1; i <= fm2.Extent(); i++) if (BRepAdaptor_Surface(TopoDS::Face(fm2(i))).GetType() != GeomAbs_Plane && nbl < 16) bl[nbl++] = i - 1;
    r = mpk_delete_faces_heal(Fb, f.size(), bl, nbl, &n, err, sizeof err);
    chk("remove fillets", r ? mpk_volume(r, n) : -1, 50000, 1e-3);
    if (r) mpk_counts(r, n, &nf, &ne); chk("remove fillets: faces", nf, 6, 0); free(r);
    uint8_t *sh[8]; size_t shn[8]; int ns = mpk_delete_faces_sheet(B, b.size(), &top, 1, sh, shn, 8, err, sizeof err);
    chk("remove faces: sheets", ns, 1, 0);
    if (ns) { mpk_counts(sh[0], shn[0], &nf, &ne); chk("remove faces: faces", nf, 5, 0); chk("remove faces: is solid", mpk_is_solid(sh[0], shn[0]), 0, 0); }
    for (int i = 0; i < ns; i++) free(sh[i]);
    /* two boxes fused: the faces split by the fuse merge (PK_TOPOL_delete_redundant_2) */
    TopoDS_Shape two = BRepAlgoAPI_Fuse(box, BRepPrimAPI_MakeBox(gp_Pnt(100, 0, 0), 50, 50, 10).Shape()).Shape();
    std::string t = br(two); int ng, nr, nf0, ne0; mpk_counts((const uint8_t *)t.data(), t.size(), &nf0, &ne0);
    r = mpk_simplify((const uint8_t *)t.data(), t.size(), &ng, &nr, &n, err, sizeof err);
    chk("simplify volume", r ? mpk_volume(r, n) : -1, 75000, 1e-3); if (r) mpk_counts(r, n, &nf, &ne); chk("simplify faces", nf, 6, 0);
    chk("simplify redundant = before - after", nr, nf0 + ne0 - 6 - 12, 0); free(r);
    r = mpk_simplify(B, b.size(), &ng, &nr, &n, err, sizeof err); chk("simplify box: nothing", r ? 1 : 0, 0, 0);
    double p[3] = { 50, 25, 10 }; chk("face near", mpk_face_near(B, b.size(), p, 1e-6), top, 0);
    /* From Surfaces (mpk_stitch, formats/solid_from_surfaces.md 3): the six faces of a 40 x 20 x 15 box as bilinear NURBS patches (cp = w, x, y, z;
       u fastest) -> one closed solid; five of them -> one sheet; a patch moved 0.01 off with tolerance 0.005 -> not sewn to the rest */
    {
        static const double kn[4] = { 0, 0, 1, 1 };
        double X[2] = { 0, 40 }, Y[2] = { 0, 20 }, Z[2] = { 0, 15 }, cps[6][16];
        for (int f = 0; f < 6; f++) for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
            double *q = cps[f] + 4 * (j * 2 + i), a = i, c = j, x, y, z; int ax = f / 2, hi = f % 2;
            if (ax == 0) { x = X[hi]; y = Y[(int)a]; z = Z[(int)c]; } else if (ax == 1) { y = Y[hi]; x = X[(int)a]; z = Z[(int)c]; } else { z = Z[hi]; x = X[(int)a]; y = Y[(int)c]; }
            q[0] = 1; q[1] = x; q[2] = y; q[3] = z;
        }
        MpNurbs S[6]; for (int f = 0; f < 6; f++) S[f] = MpNurbs{ 2, 2, 1, 1, 4, 4, kn, kn, cps[f] };
        uint8_t *o[8]; size_t on[8]; int bad[8], nskip = 0;
        int k = mpk_stitch(S, 6, NULL, NULL, 0, 0.005, o, on, bad, 8, &nskip, err, sizeof err);
        chk("stitch box: bodies", k, 1, 0);
        if (k == 1) { chk("stitch box: solid", mpk_is_solid(o[0], on[0]), 1, 0); chk("stitch box: volume", mpk_volume(o[0], on[0]), 12000, 1e-6); chk("stitch box: valid", bad[0], 0, 0);
                      mpk_counts(o[0], on[0], &nf, &ne); chk("stitch box: faces", nf, 6, 0); chk("stitch box: edges", ne, 12, 0); }
        for (int i = 0; i < k; i++) free(o[i]);
        k = mpk_stitch(S, 5, NULL, NULL, 0, 0.005, o, on, bad, 8, &nskip, err, sizeof err);
        chk("stitch 5: bodies", k, 1, 0);
        if (k == 1) { chk("stitch 5: sheet", mpk_is_solid(o[0], on[0]), 0, 0); mpk_counts(o[0], on[0], &nf, &ne); chk("stitch 5: faces", nf, 5, 0); chk("stitch 5: edges", ne, 12, 0);
                      chk("stitch 5: area", mpk_area(o[0], on[0]), 2 * 20 * 15 + 2 * 40 * 15 + 40 * 20, 1e-6); }
        for (int i = 0; i < k; i++) free(o[i]);
        for (int j = 0; j < 4; j++) cps[5][4 * j + 3] += 0.01;
        k = mpk_stitch(S, 6, NULL, NULL, 0, 0.005, o, on, bad, 8, &nskip, err, sizeof err);
        chk("stitch gap 0.01 > tol: two bodies", k, 2, 0);
        for (int i = 0; i < k; i++) free(o[i]);
        k = mpk_stitch(S, 6, NULL, NULL, 0, 0.02, o, on, bad, 8, &nskip, err, sizeof err);
        chk("stitch gap 0.01 < tol 0.02: one body", k, 1, 0);
        if (k == 1) chk("stitch gap: solid", mpk_is_solid(o[0], on[0]), 1, 0);
        for (int i = 0; i < k; i++) free(o[i]);
        k = mpk_stitch(S, 0, NULL, NULL, 0, 0.005, o, on, bad, 8, &nskip, err, sizeof err);
        chk("stitch nothing", k, 0, 0);
    }
    printf("%s\n", fails ? "FAILED" : "all ok"); return fails != 0;
}
