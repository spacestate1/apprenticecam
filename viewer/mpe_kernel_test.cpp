/* mpe_kernel_test: the Model Prep kernel added 2026-12-05 (sld_mpedit.cpp) on shapes with closed-form answers
   (make -C viewer mpe_kernel_test && viewer/mpe_kernel_test) */
#include "sld_mpedit.h"
#include "sld_modelprep.h"
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepTools.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <sstream>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <BRep_Builder.hxx>
#include <gp_Pln.hxx>
static int fails;
static std::string br(const TopoDS_Shape &s) { std::ostringstream o; BRepTools::Write(s, o); return o.str(); }
static void chk(const char *what, double got, double want, double tol) { int ok = std::fabs(got - want) <= tol; if (!ok) fails++; printf("%s %s: %.6f (expected %.6f)\n", ok ? "ok  " : "FAIL", what, got, want); }
static int face_of(const TopoDS_Shape &s, GeomAbs_SurfaceType t, double nx, double ny, double nz, double d) {
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m);
    for (int i = 1; i <= m.Extent(); i++) { TopoDS_Face f = TopoDS::Face(m(i)); BRepAdaptor_Surface a(f); if (a.GetType() != t) continue;
        if (t != GeomAbs_Plane) return i - 1;
        gp_Dir z = a.Plane().Axis().Direction(); if (f.Orientation() == TopAbs_REVERSED) z.Reverse();
        gp_Pnt o = a.Plane().Location(); if (z.Dot(gp_Dir(nx, ny, nz)) > 0.999 && std::fabs(o.X() * nx + o.Y() * ny + o.Z() * nz - d) < 1e-6) return i - 1; }
    return -1;
}
/* the areas of the faces of r lying in plane z = zc (the split top face's pieces), sorted */
static std::string top_areas(const uint8_t *r, size_t n, double zc) {
    TopoDS_Shape s; std::istringstream is(std::string((const char *)r, n)); BRep_Builder B; BRepTools::Read(s, is, B);
    TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, TopAbs_FACE, m); std::vector<double> a;
    for (int i = 1; i <= m.Extent(); i++) { BRepAdaptor_Surface ad(TopoDS::Face(m(i))); if (ad.GetType() != GeomAbs_Plane) continue;
        gp_Pln p = ad.Plane(); if (std::fabs(std::fabs(p.Axis().Direction().Z()) - 1) > 1e-9 || std::fabs(p.Location().Z() - zc) > 1e-9) continue;
        GProp_GProps g; BRepGProp::SurfaceProperties(m(i), g); a.push_back(g.Mass()); }
    std::sort(a.begin(), a.end()); std::string t; char b[40]; for (double x : a) { snprintf(b, sizeof b, "%s%.6f", t.empty() ? "" : " ", x); t += b; } return t;
}
static OcsSeg line(double x0, double y0, double z0, double x1, double y1, double z1) { OcsSeg s; memset(&s, 0, sizeof s); s.type = 1; s.p0[0] = x0; s.p0[1] = y0; s.p0[2] = z0; s.p1[0] = x1; s.p1[1] = y1; s.p1[2] = z1; return s; }
int main() {
    char err[300]; size_t n; int nf = 0;
    TopoDS_Shape box = BRepPrimAPI_MakeBox(100, 50, 10).Shape(); std::string b = br(box);
    const uint8_t *B = (const uint8_t *)b.data();
    int top = face_of(box, GeomAbs_Plane, 0, 0, 1, 10);
    double p[3] = { 30, 20, 10 }, uv[2];
    /* Flowlines: the top face's frame (OCCT box: X along +x) -> u = x 30, v = y 20 */
    uint8_t *r = mpe_split_param(B, b.size(), top, p, 0, uv, &nf, &n, err, sizeof err);
    if (!r) printf("  (%s)\n", err);
    chk("split U: faces", nf, 7, 0); chk("split U: volume", r ? mpk_volume(r, n) : -1, 50000, 1e-6);
    printf("     top pieces: %s\n", r ? top_areas(r, n, 10).c_str() : "-"); free(r);
    r = mpe_split_param(B, b.size(), top, p, 1, uv, &nf, &n, err, sizeof err);
    chk("split V: faces", nf, 7, 0); printf("     top pieces: %s\n", r ? top_areas(r, n, 10).c_str() : "-"); free(r);
    r = mpe_split_param(B, b.size(), top, p, 2, uv, &nf, &n, err, sizeof err);
    chk("split both: faces", nf, 9, 0); chk("split both: volume", r ? mpk_volume(r, n) : -1, 50000, 1e-6);
    printf("     top pieces: %s (expected 600 900 1400 2100: 30 x 20, 30 x 30, 70 x 20, 70 x 30)\n", r ? top_areas(r, n, 10).c_str() : "-"); free(r);
    double p2[3] = { 30, 20, 25 };                       /* a point off the face: taken to its nearest point (PK_TOPOL_range_vector) */
    r = mpe_split_param(B, b.size(), top, p2, 0, uv, &nf, &n, err, sizeof err);
    chk("split U, point off the face: faces", nf, 7, 0); chk("  u", uv[0] + uv[1], 50, 1e-9); free(r);
    TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 10, 20).Shape(); std::string c = br(cyl);
    int side = face_of(cyl, GeomAbs_Cylinder, 0, 0, 0, 0); double pc[3] = { 10, 0, 5 };
    r = mpe_split_param((const uint8_t *)c.data(), c.size(), side, pc, 1, uv, &nf, &n, err, sizeof err);
    if (!r) printf("  (%s)\n", err);
    chk("cylinder side split V (z 5): faces", nf, 4, 0); chk("  volume", r ? mpk_volume(r, n) : -1, M_PI * 100 * 20, 1e-6); free(r);
    /* Wireframe: a line above the face projected along Z (construction plane Z) / on the face projected normal */
    OcsSeg L = line(40, -10, 30, 40, 60, 30); double z[3] = { 0, 0, 1 };
    r = mpe_split_curves(B, b.size(), top, &L, 1, z, &nf, &n, err, sizeof err);
    if (!r) printf("  (%s)\n", err);
    chk("curve along Z: faces", nf, 7, 0); printf("     top pieces: %s (expected 2000 3000)\n", r ? top_areas(r, n, 10).c_str() : "-"); free(r);
    L = line(40, -10, 10, 40, 60, 10);
    r = mpe_split_curves(B, b.size(), top, &L, 1, NULL, &nf, &n, err, sizeof err);
    if (!r) printf("  (%s)\n", err);
    chk("curve normal: faces", nf, 7, 0); printf("     top pieces: %s (expected 2000 3000)\n", r ? top_areas(r, n, 10).c_str() : "-"); free(r);
    OcsSeg C; memset(&C, 0, sizeof C); C.type = 2; C.c[0] = 50; C.c[1] = 25; C.c[2] = 12; C.ax[2] = 1; C.xd[0] = 1; C.r = 5; C.t0 = 0; C.t1 = 2 * M_PI;
    r = mpe_split_curves(B, b.size(), top, &C, 1, z, &nf, &n, err, sizeof err);
    if (!r) printf("  (%s)\n", err);
    chk("circle along Z: faces", nf, 7, 0); printf("     top pieces: %s (expected %.6f %.6f)\n", r ? top_areas(r, n, 10).c_str() : "-", 25 * M_PI, 5000 - 25 * M_PI); free(r);
    L = line(50, 20, 10, 50, 30, 10);                    /* inside the face, not reaching its boundary: refused */
    r = mpe_split_curves(B, b.size(), top, &L, 1, z, &nf, &n, err, sizeof err);
    chk("curve not dividing the face: refused", r ? 1 : 0, 0, 0); printf("     (%s)\n", err); free(r);
    /* Modify Fillet: one top edge of the box (y 0, z 10, along x) filleted r 2, then to r 3 / r 1: volume 50000 - (r^2 - pi r^2 / 4) 100 */
    { BRepFilletAPI_MakeFillet mf(box); TopTools_IndexedMapOfShape em; TopExp::MapShapes(box, TopAbs_EDGE, em);
      for (int i = 1; i <= em.Extent(); i++) { Standard_Real a, b2; Handle(Geom_Curve) cv = BRep_Tool::Curve(TopoDS::Edge(em(i)), a, b2);
          gp_Pnt m = cv->Value(0.5 * (a + b2)); if (std::fabs(m.Y()) < 1e-9 && std::fabs(m.Z() - 10) < 1e-9) mf.Add(2, TopoDS::Edge(em(i))); }
      TopoDS_Shape fb = mf.Shape(); std::string f = br(fb); const uint8_t *Fb = (const uint8_t *)f.data();
      int fil = face_of(fb, GeomAbs_Cylinder, 0, 0, 0, 0);
      chk("fillet face radius", mpe_blend_radius(Fb, f.size(), fil), 2, 1e-12);
      chk("filleted box volume", mpk_volume(Fb, f.size()), 50000 - (4 - M_PI) * 100, 1e-6);
      r = mpe_fillet_radius(Fb, f.size(), &fil, 1, 3, &n, err, sizeof err); if (!r) printf("  (%s)\n", err);
      chk("modify fillet r 2 -> 3: volume", r ? mpk_volume(r, n) : -1, 50000 - (9 - 9 * M_PI / 4) * 100, 1e-6);
      if (r) { int f2 = 0, e2 = 0; mpk_counts(r, n, &f2, &e2); chk("  faces", f2, 7, 0); } free(r);
      r = mpe_fillet_radius(Fb, f.size(), &fil, 1, 1, &n, err, sizeof err); if (!r) printf("  (%s)\n", err);
      chk("modify fillet r 2 -> 1: volume", r ? mpk_volume(r, n) : -1, 50000 - (1 - M_PI / 4) * 100, 1e-6); free(r);
      int top2 = face_of(fb, GeomAbs_Plane, 0, 0, 1, 10);
      r = mpe_fillet_radius(Fb, f.size(), &top2, 1, 3, &n, err, sizeof err);
      chk("modify fillet of a plane: refused", r ? 1 : 0, 0, 0); free(r);
      /* two fillets on adjacent top edges meeting at a corner (both r 2) -> r 3 together: OCCT's corner = the box filleted at r 3 directly */
      BRepFilletAPI_MakeFillet m2(box), m3(box);
      for (int i = 1; i <= em.Extent(); i++) { Standard_Real a, b2; Handle(Geom_Curve) cv = BRep_Tool::Curve(TopoDS::Edge(em(i)), a, b2);
          gp_Pnt m = cv->Value(0.5 * (a + b2)); if (std::fabs(m.Z() - 10) < 1e-9 && (std::fabs(m.Y()) < 1e-9 || std::fabs(m.X()) < 1e-9)) { m2.Add(2, TopoDS::Edge(em(i))); m3.Add(3, TopoDS::Edge(em(i))); } }
      TopoDS_Shape c2 = m2.Shape(), c3 = m3.Shape(); std::string s2 = br(c2), s3 = br(c3);
      int ff[4], k = 0; { TopTools_IndexedMapOfShape fm2; TopExp::MapShapes(c2, TopAbs_FACE, fm2);
        for (int i = 1; i <= fm2.Extent() && k < 4; i++) { BRepAdaptor_Surface ad(TopoDS::Face(fm2(i))); if (ad.GetType() != GeomAbs_Plane) ff[k++] = i - 1; } }
      r = mpe_fillet_radius((const uint8_t *)s2.data(), s2.size(), ff, k, 3, &n, err, sizeof err); if (!r) printf("  (%s)\n", err);
      chk("modify corner fillets r 2 -> 3: volume = the box filleted at 3", r ? mpk_volume(r, n) : -1, mpk_volume((const uint8_t *)s3.data(), s3.size()), 1e-6); free(r);
    }
    /* Modify Feature, Create body / Remove and create body (mpe_feature_bodies, MP-12 b): a 100 x 50 x 10 box with (a) a through hole r 5,
       (b) a blind hole r 5 depth 4, (c) a boss r 5 height 5 on top; the healed original = the plain box (50000) and the feature body the
       hole's plug / the boss (closed forms pi r^2 h) */
    { TopoDS_Shape cyl1 = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, -1), gp_Dir(0, 0, 1)), 5, 12).Shape();
      TopoDS_Shape cyl2 = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, 6), gp_Dir(0, 0, 1)), 5, 5).Shape();
      TopoDS_Shape cyl3 = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, 10), gp_Dir(0, 0, 1)), 5, 5).Shape();
      TopoDS_Shape S[3] = { BRepAlgoAPI_Cut(box, cyl1).Shape(), BRepAlgoAPI_Cut(box, cyl2).Shape(), BRepAlgoAPI_Fuse(box, cyl3).Shape() };
      const char *nm[3] = { "through hole", "blind hole", "boss" }; double want[3] = { M_PI * 25 * 10, M_PI * 25 * 4, M_PI * 25 * 5 };
      for (int t = 0; t < 3; t++) {
          std::string s = br(S[t]); const uint8_t *Sb = (const uint8_t *)s.data();
          /* the feature's faces: the cylinder wall, plus (blind hole) its floor z 6, (boss) its top z 15 */
          int fz[4], k = 0; fz[k++] = face_of(S[t], GeomAbs_Cylinder, 0, 0, 0, 0);
          if (t == 1) fz[k++] = face_of(S[t], GeomAbs_Plane, 0, 0, 1, 6);
          if (t == 2) fz[k++] = face_of(S[t], GeomAbs_Plane, 0, 0, 1, 15);
          uint8_t *ob = nullptr, *nb[8]; size_t on = 0, nn[8]; char e[300] = "";
          int m = mpe_feature_bodies(Sb, s.size(), fz, k, &ob, &on, nb, nn, 8, nullptr, e, sizeof e);
          char w[200]; snprintf(w, sizeof w, "remove and create body, %s: new bodies", nm[t]); chk(w, m, 1, 0);
          if (m < 0) printf("  (%s)\n", e);
          snprintf(w, sizeof w, "  original volume"); chk(w, ob ? mpk_volume(ob, on) : -1, 50000, 1e-6);
          if (ob) { int f2, e2; mpk_counts(ob, on, &f2, &e2); chk("  original faces", f2, 6, 0); }
          snprintf(w, sizeof w, "  feature body volume (pi r^2 h)"); chk(w, m > 0 ? mpk_volume(nb[0], nn[0]) : -1, want[t], 1e-6);
          if (m > 0) { int f2, e2; mpk_counts(nb[0], nn[0], &f2, &e2); chk("  feature body faces", f2, 3, 0); chk("  feature body is a solid", mpk_is_solid(nb[0], nn[0]), 1, 0); }
          for (int i = 0; i < (m > 0 ? m : 0); i++) free(nb[i]); free(ob);
          m = mpe_feature_bodies(Sb, s.size(), fz, k, nullptr, nullptr, nb, nn, 8, nullptr, e, sizeof e);
          snprintf(w, sizeof w, "create body, %s: new bodies", nm[t]); chk(w, m, 1, 0);
          chk("  feature body volume", m > 0 ? mpk_volume(nb[0], nn[0]) : -1, want[t], 1e-6);
          for (int i = 0; i < (m > 0 ? m : 0); i++) free(nb[i]);
      }
    }
    /* a box's top face cannot be removed (OCCT: unable to remove the feature, the input unchanged) -> the call fails (-1), both options */
    { uint8_t *ob = nullptr, *nb[8]; size_t on = 0, nn[8]; char e[300] = "";
      int m = mpe_feature_bodies(B, b.size(), &top, 1, &ob, &on, nb, nn, 8, nullptr, e, sizeof e); chk("remove and create body, box top face: refused", m, -1, 0); printf("     (%s)\n", e);
      for (int i = 0; i < (m > 0 ? m : 0); i++) free(nb[i]); free(ob);
      m = mpe_feature_bodies(B, b.size(), &top, 1, nullptr, nullptr, nb, nn, 8, nullptr, e, sizeof e); chk("create body, box top face: refused", m, -1, 0);
      for (int i = 0; i < (m > 0 ? m : 0); i++) free(nb[i]); }
    /* MF-1 (list A): (a) a rib joining two blocks (fused boxes, the rib's top / bottom / side faces picked) - OCCT's Defeaturing cannot heal a
       removal that splits the body: refused (Remove too); (b) the list A path on a body already of two solids (box 0..40 with a hole r 5
       through it + box 60..100, one compound): the hole removed -> the first solid stays the original (MF-5), the other is a new solid
       made before the plug */
    { TopoDS_Shape A = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), gp_Pnt(40, 50, 10)).Shape(), Bx = BRepPrimAPI_MakeBox(gp_Pnt(60, 0, 0), gp_Pnt(100, 50, 10)).Shape();
      TopoDS_Shape R = BRepPrimAPI_MakeBox(gp_Pnt(40, 20, 0), gp_Pnt(60, 30, 10)).Shape();
      TopoDS_Shape S = BRepAlgoAPI_Fuse(BRepAlgoAPI_Fuse(A, Bx).Shape(), R).Shape(); std::string s = br(S);
      TopTools_IndexedMapOfShape m; TopExp::MapShapes(S, TopAbs_FACE, m); int f[16], k = 0;
      for (int i = 1; i <= m.Extent() && k < 16; i++) { GProp_GProps g; BRepGProp::SurfaceProperties(m(i), g); gp_Pnt c = g.CentreOfMass();
          if (c.X() > 40 + 1e-6 && c.X() < 60 - 1e-6) f[k++] = i - 1; }
      chk("rib faces found", k, 4, 0);
      uint8_t *ob = nullptr, *nb[8]; size_t on = 0, nn[8]; int na = 0; char e[300] = "";
      int r = mpe_feature_bodies((const uint8_t *)s.data(), s.size(), f, k, &ob, &on, nb, nn, 8, &na, e, sizeof e);
      chk("remove and create body, rib joining two blocks: refused by OCCT", r, -1, 0); printf("     (%s)\n", e);
      for (int i = 0; i < (r > 0 ? r : 0); i++) free(nb[i]); free(ob);
      size_t hn; uint8_t *h = mpk_delete_faces_heal((const uint8_t *)s.data(), s.size(), f, k, &hn, e, sizeof e);
      chk("remove, rib joining two blocks: refused by OCCT", h ? 1 : 0, 0, 0); free(h);
      TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 25, -1), gp_Dir(0, 0, 1)), 5, 12).Shape();
      TopoDS_Compound C; BRep_Builder bb; bb.MakeCompound(C); bb.Add(C, BRepAlgoAPI_Cut(A, cyl).Shape()); bb.Add(C, Bx);
      std::string c = br(C); int hole = face_of(C, GeomAbs_Cylinder, 0, 0, 0, 0);
      r = mpe_feature_bodies((const uint8_t *)c.data(), c.size(), &hole, 1, &ob, &on, nb, nn, 8, &na, e, sizeof e);
      if (r < 0) printf("  (%s)\n", e);
      chk("two-solid body, hole removed: new bodies", r, 2, 0); chk("  pieces of the original (list A)", na, 1, 0);
      chk("  original (first solid) volume", ob ? mpk_volume(ob, on) : -1, 20000, 1e-6);
      chk("  list A piece volume", r > 0 ? mpk_volume(nb[0], nn[0]) : -1, 20000, 1e-6);
      chk("  plug volume", r > 1 ? mpk_volume(nb[1], nn[1]) : -1, M_PI * 25 * 10, 1e-6);
      for (int i = 0; i < (r > 0 ? r : 0); i++) free(nb[i]); free(ob);
    }
    printf("%s\n", fails ? "MPE KERNEL TEST FAILED" : "MPE KERNEL TEST OK");
    return fails ? 1 : 0;
}
