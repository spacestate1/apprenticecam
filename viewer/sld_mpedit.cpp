/* Solids > Model Prep commands added 2026-12-05 (sld_mpedit.h, formats/model_prep.md 8) on OpenCASCADE. The Parasolid calls Mastercam makes
   (mcgeomsld.dll, dumps ~/mastercam-re/work/modelprep/r_apps.c) are cited per function; what OCCT does in their place is said there. */
#include "sld_mpedit.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef HAVE_OCCT
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <BRepLib.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopTools_MapOfShape.hxx>
#include <gp_Torus.hxx>
#include <Geom_Curve.hxx>
#include <TopTools_MapIteratorOfMapOfShape.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_NormalProjection.hxx>
#include <BRepProj_Projection.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_Surface.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <ShapeFix_Shape.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <Standard_Failure.hxx>

static void seterr(char *err, size_t errn, const char *m) { if (err && errn) snprintf(err, errn, "%s", m); }
static bool rd(const uint8_t *br, size_t n, TopoDS_Shape &s) {
    try { std::istringstream is(std::string((const char *)br, n)); BRep_Builder B; BRepTools::Read(s, is, B); return !s.IsNull(); } catch (...) { return false; }
}
static uint8_t *wr(const TopoDS_Shape &s, size_t *outn) {
    std::ostringstream os; BRepTools::Write(s, os, Standard_False, Standard_False, TopTools_FormatVersion_CURRENT);
    std::string t = os.str(); uint8_t *m = (uint8_t *)malloc(t.size() + 1); if (!m) return nullptr;
    memcpy(m, t.data(), t.size()); m[t.size()] = 0; *outn = t.size(); return m;
}
static int count(const TopoDS_Shape &s, TopAbs_ShapeEnum t) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, t, m); return m.Extent(); }
static double vol(const TopoDS_Shape &s) { GProp_GProps g; BRepGProp::VolumeProperties(s, g); return g.Mass(); }

/* the split of the body's faces by edges lying on face fi (PK_FACE_split_at_param / PK_CURVE_project's imprint): OCCT's General Fuse
   splitter with the edges as tools (the result keeps the argument's parts only). The body must stay one valid solid of the same volume, with
   more faces than before - "the edges do not divide the face" otherwise */
static uint8_t *split_by_edges(const TopoDS_Shape &s, const TopTools_ListOfShape &tools, int *nfaces, size_t *outn, char *err, size_t errn) {
    BRepAlgoAPI_Splitter sp; TopTools_ListOfShape args; args.Append(s);
    sp.SetArguments(args); sp.SetTools(tools); sp.SetRunParallel(Standard_False); sp.Build();
    if (!sp.IsDone()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }   /* sld 201 (FUN_18004f490(1, err, 0xc9)) */
    TopoDS_Shape r = sp.Shape(); TopoDS_Shape so;
    for (TopExp_Explorer e(r, TopAbs_SOLID); e.More(); e.Next()) { if (!so.IsNull()) { seterr(err, errn, "Error Processing Solid"); return nullptr; } so = e.Current(); }
    if (so.IsNull()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
    if (!BRepCheck_Analyzer(so).IsValid()) { ShapeFix_Shape fx(so); fx.Perform(); so = fx.Shape(); }
    if (!BRepCheck_Analyzer(so).IsValid()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
    double v0 = vol(s), v1 = vol(so);
    if (std::fabs(v1 - v0) > 1e-6 * std::max(1.0, std::fabs(v0))) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
    *nfaces = count(so, TopAbs_FACE);
    if (*nfaces <= count(s, TopAbs_FACE)) { seterr(err, errn, "NOT PORTED: the curves / flowline do not divide the face (what Parasolid's imprint leaves then is not decoded)"); return nullptr; }
    return wr(so, outn);
}

extern "C" {

/* FUN_1801f4c40 (Flowlines): PK_FACE_split_at_param(face, param, dir token, ..) at app+0x2d0 (u, token 0x5636) when FlowlinesType
   (app+0x2e8) is 0 or 2, at app+0x2d8 (v, 0x5637) when 1; type 2 then splits the face and every new piece at v. (u, v) is set by
   FUN_1801f6340: the click's psHit on the face (or on an edge of it) -> FUN_1801f5610 PK_TOPOL_range_vector (the nearest point of the face /
   edge) -> PK_SURF_parameterise_vector. Here: the nearest point of the face (BRepExtrema), its (u, v) on the face's surface
   (ShapeAnalysis_Surface::ValueOfUV), the iso line(s) u = const / v = const as edges on the surface across the face's UV box, and the split.
   The (u, v) are OCCT's parameters of the surface: equal to Parasolid's for a plane / cylinder read from XT (same frame and parameterisation);
   a session-made body's plane frame is OCCT's own [MP-9]. Type 2 splits by both iso lines at once (the same faces as Mastercam's two passes) */
uint8_t *mpe_split_param(const uint8_t *br, size_t n, int face, const double p[3], int dir, double uv[2], int *nfaces, size_t *outn, char *err, size_t errn) {
    *outn = 0; *nfaces = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        if (face < 0 || face >= fm.Extent()) { seterr(err, errn, "a face is not on the body"); return nullptr; }
        TopoDS_Face F = TopoDS::Face(fm(face + 1));
        BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(gp_Pnt(p[0], p[1], p[2])), F);
        if (!d.IsDone() || d.NbSolution() < 1) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        gp_Pnt q = d.PointOnShape2(1);
        Handle(Geom_Surface) S = BRep_Tool::Surface(F);
        ShapeAnalysis_Surface sas(S); gp_Pnt2d w = sas.ValueOfUV(q, 1e-7);
        uv[0] = w.X(); uv[1] = w.Y();
        double u0, u1, v0, v1; BRepTools::UVBounds(F, u0, u1, v0, v1);
        /* the iso line runs past the face's UV box (the splitter cuts it at the boundary); along a periodic direction (a cylinder's u) it is
           the face's own interval, a closed curve when that is the full period */
        double du = S->IsUPeriodic() ? 0 : (u1 - u0) * 0.25 + 1e-3, dv = S->IsVPeriodic() ? 0 : (v1 - v0) * 0.25 + 1e-3;
        TopTools_ListOfShape tools;
        if (dir == 0 || dir == 2) {
            Handle(Geom2d_Line) l = new Geom2d_Line(gp_Pnt2d(w.X(), 0), gp_Dir2d(0, 1));
            BRepBuilderAPI_MakeEdge me(l, S, v0 - dv, v1 + dv); if (me.IsDone()) { TopoDS_Edge e = me.Edge(); BRepLib::BuildCurve3d(e); tools.Append(e); }
        }
        if (dir == 1 || dir == 2) {
            Handle(Geom2d_Line) l = new Geom2d_Line(gp_Pnt2d(0, w.Y()), gp_Dir2d(1, 0));
            BRepBuilderAPI_MakeEdge me(l, S, u0 - du, u1 + du); if (me.IsDone()) { TopoDS_Edge e = me.Edge(); BRepLib::BuildCurve3d(e); tools.Append(e); }
        }
        if (tools.IsEmpty()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        return split_by_edges(s, tools, nfaces, outn, err, errn);
    } catch (Standard_Failure &e) { if (getenv("MPK_DEBUG")) fprintf(stderr, "mpe_split_param: %s\n", e.GetMessageString()); seterr(err, errn, "Error Processing Solid"); return nullptr;
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
}

/* FUN_1801f4890 (Wireframe): each selected curve ps_curve_to_ps_curve, its interval (PK_CURVE_ask_interval), PK_CURVE_project(curves,
   intervals, 1 face, options) - options: tolerance 1e-6 (metres), direction = FUN_1801f5fa0's active-plane Z with the "bidirectional" flag when
   Project using construction plane (app+0x2e4) is on (tokens 0x623e / 0x6237, else 0x6240 / 0x6234), Extend to edge (app+0x2e5) token
   0x62fd (else 0x62fc) - and the projected curves imprinted on the face; no curve projected (local_2a30 < 1) = failure. Here: OCCT's
   BRepOffsetAPI_NormalProjection (normal) or BRepProj_Projection (along dir; a cylindrical projection through the face both ways), then the
   split. Extend to edge is the caller's refusal (NOT PORTED) */
uint8_t *mpe_split_curves(const uint8_t *br, size_t n, int face, const OcsSeg *segs, int ns, const double *dir, int *nfaces, size_t *outn, char *err, size_t errn) {
    *outn = 0; *nfaces = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        if (face < 0 || face >= fm.Extent()) { seterr(err, errn, "a face is not on the body"); return nullptr; }
        TopoDS_Face F = TopoDS::Face(fm(face + 1));
        TopTools_ListOfShape tools; int nproj = 0;
        for (int i = 0; i < ns; i++) {
            const OcsSeg &g = segs[i]; TopoDS_Edge e;
            if (g.type == 1) {
                gp_Pnt a(g.p0[0], g.p0[1], g.p0[2]), b(g.p1[0], g.p1[1], g.p1[2]); if (a.Distance(b) < 1e-9) continue;
                e = BRepBuilderAPI_MakeEdge(a, b).Edge();
            } else if (g.type == 2) {
                gp_Circ c(gp_Ax2(gp_Pnt(g.c[0], g.c[1], g.c[2]), gp_Dir(g.ax[0], g.ax[1], g.ax[2]), gp_Dir(g.xd[0], g.xd[1], g.xd[2])), g.r);
                e = BRepBuilderAPI_MakeEdge(c, g.t0, g.t1).Edge();
            } else continue;
            TopoDS_Shape pr;
            if (dir) {
                BRepProj_Projection pj(e, F, gp_Dir(dir[0], dir[1], dir[2]));
                if (!pj.IsDone()) continue;
                pr = pj.Shape();
            } else {
                BRepOffsetAPI_NormalProjection np(F); np.Add(e); np.Build();
                if (!np.IsDone()) continue;
                pr = np.Projection();
            }
            for (TopExp_Explorer x(pr, TopAbs_EDGE); x.More(); x.Next()) { tools.Append(x.Current()); nproj++; }
        }
        if (!nproj) { seterr(err, errn, "Error Processing Solid"); return nullptr; }   /* PK_CURVE_project: no curve (bVar2 false; nothing changes) */
        return split_by_edges(s, tools, nfaces, outn, err, errn);
    } catch (Standard_Failure &e) { if (getenv("MPK_DEBUG")) fprintf(stderr, "mpe_split_curves: %s\n", e.GetMessageString()); seterr(err, errn, "Error Processing Solid"); return nullptr;
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
}

double mpe_blend_radius(const uint8_t *br, size_t n, int face) {
    TopoDS_Shape s; if (!rd(br, n, s)) return 0;
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        if (face < 0 || face >= fm.Extent()) return 0;
        BRepAdaptor_Surface a(TopoDS::Face(fm(face + 1)), Standard_False);
        if (a.GetType() == GeomAbs_Cylinder) return a.Cylinder().Radius();
        if (a.GetType() == GeomAbs_Torus) return a.Torus().MinorRadius();
    } catch (...) {}
    return 0;
}

/* two faces meet tangentially along edge e (G1 or better: the support of a rolling-ball fillet) */
static bool tangent_at(const TopoDS_Edge &e, const TopoDS_Face &f, const TopoDS_Face &g) {
    if (BRep_Tool::Continuity(e, f, g) >= GeomAbs_G1) return true;
    try {                                                /* no continuity flag: the normals at the edge's middle */
        double a, b; Handle(Geom_Curve) c = BRep_Tool::Curve(e, a, b); if (c.IsNull()) return false;
        gp_Pnt p = c->Value(0.5 * (a + b)); gp_Dir n[2]; const TopoDS_Face *F[2] = { &f, &g };
        for (int k = 0; k < 2; k++) {
            Handle(Geom_Surface) S = BRep_Tool::Surface(*F[k]); ShapeAnalysis_Surface sa(S); gp_Pnt2d uv = sa.ValueOfUV(p, 1e-7);
            gp_Pnt q; gp_Vec du, dv; S->D1(uv.X(), uv.Y(), q, du, dv); gp_Vec nn = du.Crossed(dv); if (nn.Magnitude() < 1e-12) return false; n[k] = gp_Dir(nn);
        }
        return std::fabs(std::fabs(n[0].Dot(n[1])) - 1) < 1e-6;
    } catch (...) { return false; }
}

uint8_t *mpe_fillet_radius(const uint8_t *br, size_t n, const int *faces, int nf, double r, size_t *outn, char *err, size_t errn) {
    *outn = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        TopTools_MapOfShape fil; for (int i = 0; i < nf; i++) { if (faces[i] < 0 || faces[i] >= fm.Extent()) { seterr(err, errn, "a face is not on the body"); return nullptr; } fil.Add(fm(faces[i] + 1)); }
        /* each fillet face's supports: the other faces it meets tangentially */
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, ef);
        std::vector<std::pair<TopoDS_Shape, TopoDS_Shape>> pairs;
        for (int i = 0; i < nf; i++) {
            TopoDS_Face f = TopoDS::Face(fm(faces[i] + 1));
            BRepAdaptor_Surface a(f, Standard_False);
            if (a.GetType() != GeomAbs_Cylinder && a.GetType() != GeomAbs_Torus) { seterr(err, errn, "Error Processing Solid"); return nullptr; }   /* PK_FACE_change 0x5631 on a non-blend: a PK error (sld 201) */
            std::vector<TopoDS_Shape> sup;
            for (TopExp_Explorer x(f, TopAbs_EDGE); x.More(); x.Next()) {
                const TopoDS_Edge &e = TopoDS::Edge(x.Current()); if (!ef.Contains(e)) continue;
                for (TopTools_ListIteratorOfListOfShape it(ef.FindFromKey(e)); it.More(); it.Next()) {
                    const TopoDS_Shape &g = it.Value(); if (g.IsSame(f) || fil.Contains(g)) continue;
                    if (!tangent_at(e, f, TopoDS::Face(g))) continue;
                    bool dup = false; for (auto &q : sup) if (q.IsSame(g)) dup = true; if (!dup) sup.push_back(g);
                }
            }
            for (size_t a2 = 0; a2 < sup.size(); a2++) for (size_t b2 = a2 + 1; b2 < sup.size(); b2++) pairs.push_back({ sup[a2], sup[b2] });
        }
        if (pairs.empty()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        BRepAlgoAPI_Defeaturing df; df.SetShape(s); df.SetRunParallel(Standard_False);
        for (int i = 0; i < nf; i++) df.AddFaceToRemove(fm(faces[i] + 1));
        df.SetToFillHistory(Standard_True); df.Build();
        if (!df.IsDone()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        TopoDS_Shape R = df.Shape();
        auto images = [&](const TopoDS_Shape &g) { TopTools_MapOfShape m; const TopTools_ListOfShape &l = df.Modified(g);
                                                   if (l.IsEmpty()) { if (!df.IsDeleted(g)) m.Add(g); } else for (TopTools_ListIteratorOfListOfShape it(l); it.More(); it.Next()) m.Add(it.Value()); return m; };
        TopTools_IndexedDataMapOfShapeListOfShape ef2; TopExp::MapShapesAndAncestors(R, TopAbs_EDGE, TopAbs_FACE, ef2);
        TopTools_MapOfShape edges;
        for (auto &pq : pairs) {
            TopTools_MapOfShape A = images(pq.first), B = images(pq.second);
            for (int k = 1; k <= ef2.Extent(); k++) {
                const TopTools_ListOfShape &l = ef2(k); if (l.Extent() != 2) continue;
                const TopoDS_Shape &f1 = l.First(), &f2 = l.Last();
                if ((A.Contains(f1) && B.Contains(f2)) || (A.Contains(f2) && B.Contains(f1))) edges.Add(ef2.FindKey(k));
            }
        }
        if (edges.IsEmpty()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        BRepFilletAPI_MakeFillet mf(R);
        for (TopTools_MapIteratorOfMapOfShape it(edges); it.More(); it.Next()) mf.Add(r, TopoDS::Edge(it.Key()));
        mf.Build();
        if (!mf.IsDone()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        TopoDS_Shape out = mf.Shape();
        if (!BRepCheck_Analyzer(out).IsValid() || vol(out) <= 0) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        return wr(out, outn);
    } catch (Standard_Failure &e) { if (getenv("MPK_DEBUG")) fprintf(stderr, "mpe_fillet_radius: %s\n", e.GetMessageString()); seterr(err, errn, "Error Processing Solid"); return nullptr;
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
}

}   /* extern "C" */

#else   /* without OpenCASCADE */
static void nocc(char *err, size_t errn) { if (err && errn) snprintf(err, errn, "built without OpenCASCADE"); }
extern "C" {
uint8_t *mpe_split_param(const uint8_t *, size_t, int, const double *, int, double *, int *nfaces, size_t *outn, char *err, size_t errn) { *nfaces = 0; *outn = 0; nocc(err, errn); return nullptr; }
uint8_t *mpe_split_curves(const uint8_t *, size_t, int, const OcsSeg *, int, const double *, int *nfaces, size_t *outn, char *err, size_t errn) { *nfaces = 0; *outn = 0; nocc(err, errn); return nullptr; }
double mpe_blend_radius(const uint8_t *, size_t, int) { return 0; }
uint8_t *mpe_fillet_radius(const uint8_t *, size_t, const int *, int, double, size_t *outn, char *err, size_t errn) { *outn = 0; nocc(err, errn); return nullptr; }
}
#endif
