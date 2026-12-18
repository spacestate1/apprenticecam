/* face_ints.h - a face's area, centroid and volume share by its boundary, and the face fingerprint of both sides of a replay <-> stored XT match
   (occt_solid.cpp ocs_face_props, occt_mesh.cpp occt_xt_face_props). Ours; OpenCASCADE only */
#pragma once
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Geom2dAdaptor_Curve.hxx>
#include <Geom2d_Curve.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <algorithm>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>
#include <gp_Vec2d.hxx>
#include <vector>

/* area, area x centroid and volume (about O) of a face by its boundary (Green's theorem on the parameter plane): along every pcurve, split at its own knots and where
   it crosses the surface's, the inner integral in the direction with fewer knots. Ours: BRepGProp splits at neither - measured on TUTORIAL #1 TURNING: 0.06% off on a swept
   spline, 0.3% on a plane bounded by one, 6% on a cone bounded by intersection curves; its adaptive forms 1.6% off or 30 s for one B-spline face */
inline bool face_ints(const TopoDS_Face &F0, const gp_Pnt &o, double q[5]) {
    static const double X[5] = { 0.1488743389816312, 0.4333953941292472, 0.6794095682990244, 0.8650633666889845, 0.9739065285171717 },
                        W[5] = { 0.2955242247147529, 0.2692667193099963, 0.2190863625159820, 0.1494513491505806, 0.0666713443086881 };
    for (int k = 0; k < 5; k++) q[k] = 0;
    TopoDS_Face F = TopoDS::Face(F0.Oriented(TopAbs_FORWARD)); BRepAdaptor_Surface su(F, Standard_True);
    int nu = su.NbUIntervals(GeomAbs_CN), nv = su.NbVIntervals(GeomAbs_CN); bool inu = nu < nv;      /* INU: the inner integral runs in u */
    TColStd_Array1OfReal IU(1, nu + 1), IV(1, nv + 1); su.UIntervals(IU, GeomAbs_CN); su.VIntervals(IV, GeomAbs_CN);
    TColStd_Array1OfReal &IN = inu ? IU : IV, &OU = inu ? IV : IU; double w0 = IN(1);
    auto f = [&](double u, double v, double r[5]) { gp_Pnt P; gp_Vec a, b; su.D1(u, v, P, a, b); gp_Vec n = a.Crossed(b); double m = n.Magnitude();
        r[0] = m; r[1] = m * P.X(); r[2] = m * P.Y(); r[3] = m * P.Z(); r[4] = gp_Vec(o, P).Dot(n) / 3; };
    auto inner = [&](double c, double w, double r[5]) {               /* from w0 to w at the outer parameter c */
        for (int k = 0; k < 5; k++) r[k] = 0;
        for (int i = IN.Lower(); i < IN.Upper(); i++) {
            double a = IN(i), b = IN(i + 1); if (i == IN.Lower()) a = w0; if (w <= a && i > IN.Lower()) break;
            if (i + 1 == IN.Upper() || w < b) b = w;
            int m = su.GetType() == GeomAbs_Plane || ((su.GetType() == GeomAbs_Cylinder || su.GetType() == GeomAbs_Cone) && !inu) ? 1 : 3;
            for (int j = 0; j < m; j++) { double x0 = a + (b - a) * j / m, h = (b - a) / m / 2, x = x0 + h;
                for (int g = 0; g < 5; g++) for (int sg = -1; sg <= 1; sg += 2) { double t = x + sg * X[g] * h, e[5]; inu ? f(t, c, e) : f(c, t, e); for (int k = 0; k < 5; k++) r[k] += W[g] * h * e[k]; } }
        }
    };
    /* every boundary must be closed in the parameter plane (not so: a pcurve a period apart, a seam missing; then no such integral) */
    { double tu = 1e-5 * (su.LastUParameter() - su.FirstUParameter()), tv = 1e-5 * (su.LastVParameter() - su.FirstVParameter());
      for (TopExp_Explorer w(F, TopAbs_WIRE); w.More(); w.Next()) { std::vector<gp_Pnt2d> st, en;
        for (TopExp_Explorer x(w.Current(), TopAbs_EDGE); x.More(); x.Next()) { TopoDS_Edge E = TopoDS::Edge(x.Current()); if (E.Orientation() != TopAbs_FORWARD && E.Orientation() != TopAbs_REVERSED) continue;
            double t0, t1; Handle(Geom2d_Curve) C = BRep_Tool::CurveOnSurface(E, F, t0, t1); if (C.IsNull()) return false;
            bool r = E.Orientation() == TopAbs_REVERSED; st.push_back(C->Value(r ? t1 : t0)); en.push_back(C->Value(r ? t0 : t1)); }
        for (auto &e : en) { size_t at = st.size(); for (size_t i = 0; i < st.size() && at == st.size(); i++) if (std::abs(st[i].X() - e.X()) <= tu && std::abs(st[i].Y() - e.Y()) <= tv) at = i;
            if (at == st.size()) return false; st.erase(st.begin() + (long)at); } } }
    for (TopExp_Explorer x(F, TopAbs_EDGE); x.More(); x.Next()) {
        TopoDS_Edge E = TopoDS::Edge(x.Current()); if (E.Orientation() != TopAbs_FORWARD && E.Orientation() != TopAbs_REVERSED) continue;
        double t0, t1; Handle(Geom2d_Curve) C = BRep_Tool::CurveOnSurface(E, F, t0, t1); if (C.IsNull()) return false;
        Geom2dAdaptor_Curve A(C, t0, t1); int n = A.NbIntervals(GeomAbs_CN); TColStd_Array1OfReal I(1, n + 1); A.Intervals(I, GeomAbs_CN);
        double dir = E.Orientation() == TopAbs_REVERSED ? -1 : 1; if (!inu) dir = -dir;       /* integral of f = closed integral of (int f du) dv = - closed integral of (int f dv) du */
        auto oc = [&](double t) { gp_Pnt2d p = A.Value(t); return inu ? p.Y() : p.X(); };
        for (int i = 1; i <= n; i++) {
            std::vector<double> cut { I(i) }; for (int j = 1; j < 4; j++) cut.push_back(I(i) + (I(i + 1) - I(i)) * j / 4); cut.push_back(I(i + 1));
            size_t nc = cut.size();
            for (size_t j = 0; j + 1 < nc; j++) { double ca = oc(cut[j]), cb = oc(cut[j + 1]);      /* (one direction between two cuts: close enough for a split) */
                for (int g = OU.Lower() + 1; g < OU.Upper(); g++) { double kn = OU(g); if ((kn - ca) * (kn - cb) >= 0) continue;
                    double a = cut[j], b = cut[j + 1]; for (int r = 0; r < 60; r++) { double m = (a + b) / 2; ((oc(m) - kn) * (ca - kn) > 0 ? a : b) = m; } cut.push_back((a + b) / 2); } }
            std::sort(cut.begin(), cut.end());
            for (size_t j = 0; j + 1 < cut.size(); j++) { double h = (cut[j + 1] - cut[j]) / 2, m = cut[j] + h; if (h < 1e-15) continue;
                for (int g = 0; g < 5; g++) for (int sg = -1; sg <= 1; sg += 2) { gp_Pnt2d p; gp_Vec2d d; A.D1(m + sg * X[g] * h, p, d); double dc = inu ? d.Y() : d.X(), r[5]; if (dc == 0) continue;
                    inu ? inner(p.Y(), p.X(), r) : inner(p.X(), p.Y(), r); for (int k = 0; k < 5; k++) q[k] += dir * W[g] * h * dc * r[k]; } }
        }
    }
    if (F0.Orientation() == TopAbs_REVERSED) q[4] = -q[4];
    return true;
}
/* a face with a free-form surface or edge (face_ints; the others as before) */
inline bool face_free(const TopoDS_Face &F) {
    if (BRepAdaptor_Surface(F, Standard_False).GetType() >= GeomAbs_BezierSurface) return true;
    for (TopExp_Explorer x(F, TopAbs_EDGE); x.More(); x.Next()) if (!BRep_Tool::Degenerated(TopoDS::Edge(x.Current())) && BRepAdaptor_Curve(TopoDS::Edge(x.Current())).GetType() >= GeomAbs_BezierCurve) return true;
    return false;
}
/* p[0] the surface type (GeomAbs_SurfaceType; a swept curve = B-spline surface, as the stored XT has it), p[1] area, p[2..4] centroid */
inline bool face_props(const TopoDS_Face &F, double p[5]) {
    BRepAdaptor_Surface su(F, Standard_False); double q[5]; p[0] = (double)(su.GetType() == GeomAbs_SurfaceOfExtrusion ? GeomAbs_BSplineSurface : su.GetType());
    if (face_free(F) && face_ints(F, gp_Pnt(0, 0, 0), q) && q[0] > 0) { p[1] = q[0]; for (int k = 0; k < 3; k++) p[2 + k] = q[1 + k] / q[0]; return true; }
    GProp_GProps g; BRepGProp::SurfaceProperties(F, g); gp_Pnt c = g.CentreOfMass(); p[1] = g.Mass(); p[2] = c.X(); p[3] = c.Y(); p[4] = c.Z(); return true;
}
