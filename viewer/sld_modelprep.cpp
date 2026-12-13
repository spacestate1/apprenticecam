/* Solids > Model Prep kernel on OpenCASCADE (sld_modelprep.h, formats/model_prep.md). The Parasolid calls Mastercam makes are cited
   per function; what OCCT does in their place is said there. */
#include "sld_modelprep.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef HAVE_OCCT
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepLib.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <BOPAlgo_Alerts.hxx>
#include <ShapeAnalysis_CanonicalRecognition.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Solid.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <Geom_Surface.hxx>
#include <gp_Ax3.hxx>
#include <gp_Trsf.hxx>
#include <Geom_BSplineSurface.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColStd_Array2OfReal.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Cone.hxx>
#include <gp_Sphere.hxx>
#include <gp_Pln.hxx>
#include <Precision.hxx>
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
static double vol(const TopoDS_Shape &s) { GProp_GProps g; BRepGProp::VolumeProperties(s, g); return g.Mass(); }
static int count(const TopoDS_Shape &s, TopAbs_ShapeEnum t) { TopTools_IndexedMapOfShape m; TopExp::MapShapes(s, t, m); return m.Extent(); }
static bool solid_of(const TopoDS_Shape &s) { TopExp_Explorer e(s, TopAbs_SOLID); return e.More(); }
/* the result must be one valid solid (PK_FACE_change / PK_FACE_delete_blends fail -> Mastercam's message, FUN_18004f490) */
static bool ok_solid(const TopoDS_Shape &s) {
    if (s.IsNull() || !solid_of(s)) return false;
    if (!BRepCheck_Analyzer(s).IsValid()) return false;
    return vol(s) > 0;
}
/* ours: BRepOffset_MakeOffset can answer a closed shell without its SOLID (a hole's wall offset): the closed shells made a solid */
static TopoDS_Shape as_solid(const TopoDS_Shape &s) {
    if (s.IsNull() || solid_of(s)) return s;
    BRepBuilderAPI_MakeSolid ms; int n = 0;
    for (TopExp_Explorer e(s, TopAbs_SHELL); e.More(); e.Next()) if (BRep_Tool::IsClosed(e.Current())) { ms.Add(TopoDS::Shell(e.Current())); n++; }
    if (!n || !ms.IsDone()) return s;
    ShapeFix_Solid fx(ms.Solid()); fx.Perform(); return fx.Solid();
}
/* the outward normal of a planar face (orientation applied) */
static bool plane_normal(const TopoDS_Face &f, gp_Dir &n) {
    BRepAdaptor_Surface a(f, Standard_False); if (a.GetType() != GeomAbs_Plane) return false;
    n = a.Plane().Axis().Direction(); if (f.Orientation() == TopAbs_REVERSED) n.Reverse(); return true;
}

extern "C" {

/* sldPushPullOffset's apply FUN_1801e4f40: PK_FACE_change(nfaces, faces, changes) with one change per face, type 0x562d (offset) and
   the distance / 1000 (metric) or / 39.37007874015748 (inch) - Parasolid's metres; tolerance 1e-8. The step / grow tokens (0x5726..9,
   0x5e39..c) are Parasolid's own repair of the neighbours: OCCT's BRepOffset_MakeOffset (skin mode, intersection join, each picked face
   with its own offset, the others 0) extends / trims the neighbours instead */
uint8_t *mpk_offset_faces(const uint8_t *br, size_t n, const int *faces, const double *dist, int nf, size_t *outn, char *err, size_t errn) {
    *outn = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        BRepOffset_MakeOffset mo;
        mo.Initialize(s, 0.0, 1e-7, BRepOffset_Skin, Standard_True, Standard_False, GeomAbs_Intersection, Standard_False, Standard_True);
        int any = 0;
        for (int i = 0; i < nf; i++) {
            if (faces[i] < 0 || faces[i] >= fm.Extent()) { seterr(err, errn, "a face is not on the body"); return nullptr; }
            if (std::fabs(dist[i]) < 1e-12) continue;
            mo.SetOffsetOnFace(TopoDS::Face(fm(faces[i] + 1)), dist[i]); any = 1;
        }
        if (!any) { seterr(err, errn, "nothing to move (distance 0)"); return nullptr; }
        mo.MakeOffsetShape();
        if (getenv("MPK_DEBUG")) fprintf(stderr, "mpk_offset_faces: done %d error %d solid %d valid %d volume %g\n", (int)mo.IsDone(), (int)mo.Error(),
                                         mo.IsDone() ? (int)solid_of(mo.Shape()) : -1, mo.IsDone() ? (int)BRepCheck_Analyzer(mo.Shape()).IsValid() : -1, mo.IsDone() ? vol(mo.Shape()) : 0.0);
        if (!mo.IsDone()) { seterr(err, errn, "Error Processing Solid"); return nullptr; }   /* sld 201 */
        TopoDS_Shape r = as_solid(mo.Shape());
        if (!ok_solid(r)) { ShapeFix_Shape fx(r); fx.Perform(); r = fx.Shape(); }   /* ours: the offset's tolerances fixed (ShapeFix) before the check */
        if (!ok_solid(r)) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        return wr(r, outn);
    } catch (Standard_Failure &e) { if (getenv("MPK_DEBUG")) fprintf(stderr, "mpk_offset_faces: %s %s\n", e.DynamicType()->Name(), e.GetMessageString()); seterr(err, errn, "Error Processing Solid"); return nullptr;
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
}

/* sldPushPullMove's apply FUN_1801ee470: PK_FACE_change with a PK_TRANSF (FUN_1801ef320). Only translations of planar faces here: the
   moved plane is the plane offset by v . n (exact); a rotation or a non-planar face is NOT PORTED */
uint8_t *mpk_move_faces(const uint8_t *br, size_t n, const int *faces, int nf, const double v[3], size_t *outn, char *err, size_t errn) {
    *outn = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
    std::vector<double> d((size_t)(nf > 0 ? nf : 1));
    for (int i = 0; i < nf; i++) {
        if (faces[i] < 0 || faces[i] >= fm.Extent()) { seterr(err, errn, "a face is not on the body"); return nullptr; }
        gp_Dir nn; if (!plane_normal(TopoDS::Face(fm(faces[i] + 1)), nn)) { seterr(err, errn, "NOT PORTED: Move of a non-planar face"); return nullptr; }
        d[(size_t)i] = v[0] * nn.X() + v[1] * nn.Y() + v[2] * nn.Z();
    }
    return mpk_offset_faces(br, n, faces, d.data(), nf, outn, err, errn);
}

/* FUN_1800fdf00 PK_FACE_delete_blends(n, faces) / FUN_1800ffb70 PK_FACE_delete_2 (heal): the faces go and the gap closes by extending
   the faces around it - BRepAlgoAPI_Defeaturing does the same (removes the faces, extends the neighbours).
   MF-4 (user, 2026-12-07): OCCT answers faces it cannot remove with the input unchanged and a BOPAlgo_AlertUnableToRemoveTheFeature
   warning; that is taken as the PK call's error (no unchanged body is committed). Every failure: err = sld 201 "Error Processing Solid"
   (FUN_18004f490(1, err, 0xc9), the message both FUN_1800fdf00 and FUN_1800ffb70 show for a PK error; the callers add their own boxes) */
uint8_t *mpk_delete_faces_heal(const uint8_t *br, size_t n, const int *faces, int nf, size_t *outn, char *err, size_t errn) {
    *outn = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        BRepAlgoAPI_Defeaturing df; df.SetShape(s); df.SetRunParallel(Standard_False);
        for (int i = 0; i < nf; i++) {
            if (faces[i] < 0 || faces[i] >= fm.Extent()) { seterr(err, errn, "a face is not on the body"); return nullptr; }
            df.AddFaceToRemove(fm(faces[i] + 1));
        }
        df.Build();
        if (!df.IsDone() || !ok_solid(df.Shape())) { seterr(err, errn, "Error Processing Solid"); return nullptr; }   /* sld 201 */
        if (df.HasWarning(STANDARD_TYPE(BOPAlgo_AlertUnableToRemoveTheFeature))) { seterr(err, errn, "Error Processing Solid"); return nullptr; }   /* MF-4 */
        return wr(df.Shape(), outn);
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
}

/* FUN_18002ff10 -> FUN_18002fc40: PK_ENTITY_copy_2 of the body, PK_BODY_set_type(copy, sheet 0x15e2) when it is a solid (0x15e1),
   PK_FACE_delete_from_sheet(faces) -> the sheet bodies left, each made a new solid (sld_import_add_mc). Here: the body's faces other
   than the picked ones, grouped by shared edges, each group one shell */
int mpk_delete_faces_sheet(const uint8_t *br, size_t n, const int *faces, int nf, uint8_t **out, size_t *outn, int cap, char *err, size_t errn) {
    TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return 0; }
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        int N = fm.Extent(); std::vector<char> gone((size_t)N + 1, 0);
        for (int i = 0; i < nf; i++) { if (faces[i] < 0 || faces[i] >= N) { seterr(err, errn, "a face is not on the body"); return 0; } gone[(size_t)faces[i] + 1] = 1; }
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, ef);
        std::vector<int> comp((size_t)N + 1, -1); int nc = 0;
        for (int f = 1; f <= N; f++) {
            if (gone[(size_t)f] || comp[(size_t)f] >= 0) continue;
            std::vector<int> st{ f }; comp[(size_t)f] = nc;
            while (!st.empty()) {
                int c = st.back(); st.pop_back();
                for (TopExp_Explorer e(fm(c), TopAbs_EDGE); e.More(); e.Next()) {
                    if (!ef.Contains(e.Current())) continue;
                    for (TopTools_ListIteratorOfListOfShape it(ef.FindFromKey(e.Current())); it.More(); it.Next()) {
                        int g = fm.FindIndex(it.Value()); if (g < 1 || gone[(size_t)g] || comp[(size_t)g] >= 0) continue;
                        comp[(size_t)g] = nc; st.push_back(g);
                    }
                }
            }
            nc++;
        }
        if (!nc) { seterr(err, errn, "every face of the body was removed"); return 0; }
        int k = 0;
        for (int c = 0; c < nc && k < cap; c++) {
            BRep_Builder B; TopoDS_Shell sh; B.MakeShell(sh);
            for (int f = 1; f <= N; f++) if (comp[(size_t)f] == c) B.Add(sh, fm(f));
            sh.Closed(BRep_Tool::IsClosed(sh));
            out[k] = wr(sh, &outn[k]); if (out[k]) k++;
        }
        return k;
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return 0; }
}

/* FUN_1801f98a0: PK_BODY_simplify_geom(body, 1, ...) (or PK_FACE_simplify_geom on picked faces) -> sld 834 "Number of simplifications
   made = "; FUN_1801f9bf0: PK_TOPOL_delete_redundant_2(topols, {1, 0x5f17, 0x5f20}) -> the faces + edges before minus after, sld 835. */
uint8_t *mpk_simplify(const uint8_t *br, size_t n, int *ngeom, int *nred, size_t *outn, char *err, size_t errn) {
    *outn = 0; *ngeom = *nred = 0; TopoDS_Shape s;
    if (!rd(br, n, s)) { seterr(err, errn, "the body cannot be read"); return nullptr; }
    try {
        for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) {
            const TopoDS_Face &f = TopoDS::Face(e.Current()); BRepAdaptor_Surface a(f, Standard_False);
            if (a.GetType() != GeomAbs_BSplineSurface && a.GetType() != GeomAbs_BezierSurface) continue;
            ShapeAnalysis_CanonicalRecognition cr(f); gp_Pln pl; gp_Cylinder cy; gp_Cone co; gp_Sphere sp;
            if (cr.IsPlane(1e-6, pl) || cr.IsCylinder(1e-6, cy) || cr.IsCone(1e-6, co) || cr.IsSphere(1e-6, sp)) (*ngeom)++;
        }
        int before = count(s, TopAbs_FACE) + count(s, TopAbs_EDGE);
        ShapeUpgrade_UnifySameDomain u(s, Standard_True, Standard_True, Standard_False); u.Build();
        TopoDS_Shape r = u.Shape();
        int after = count(r, TopAbs_FACE) + count(r, TopAbs_EDGE);
        *nred = before - after;
        if (*nred <= 0) { *nred = 0; return nullptr; }
        if (solid_of(s) && !ok_solid(r)) { *nred = 0; seterr(err, errn, "Error Processing Solid"); return nullptr; }
        return wr(r, outn);
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
}

/* the holes (DetectSolidHoleFeatures 0x180103760 -> FUN_180104cd0: sdetect_test_face_cyl(face, 1) + FUN_180104880). An internal
   cylinder: the face's outward normal points to the axis (the material is outside). */
int mpk_holes(const uint8_t *br, size_t n, const int *faces, int nf, MpHole *out, int cap) {
    TopoDS_Shape s; if (!rd(br, n, s)) return 0;
    int nh = 0;
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        std::vector<double> turn((size_t)(cap > 0 ? cap : 1), 0.0);
        int N = nf < 0 ? fm.Extent() : nf;
        for (int i = 0; i < N; i++) {
            int fi = nf < 0 ? i : faces[i]; if (fi < 0 || fi >= fm.Extent()) continue;
            const TopoDS_Face &f = TopoDS::Face(fm(fi + 1)); BRepAdaptor_Surface a(f, Standard_True);
            if (a.GetType() != GeomAbs_Cylinder) continue;
            gp_Cylinder cy = a.Cylinder(); gp_Ax1 ax = cy.Axis(); double r = cy.Radius();
            double u0 = a.FirstUParameter(), u1 = a.LastUParameter(), v0 = a.FirstVParameter(), v1 = a.LastVParameter();
            gp_Pnt p; gp_Vec du, dv; a.D1(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, du, dv);
            gp_Vec nrm = du.Crossed(dv); if (nrm.Magnitude() < 1e-12) continue;
            if (f.Orientation() == TopAbs_REVERSED) nrm.Reverse();
            gp_Vec toax(p, ax.Location().Translated(gp_Vec(ax.Direction()) * gp_Vec(ax.Location(), p).Dot(gp_Vec(ax.Direction()))));
            if (nrm.Dot(toax) <= 0) continue;                    /* a boss, not a hole */
            /* the extremes along +axis / -axis (PK_FACE_find_extreme), projected on the axis (FUN_180104880) */
            Bnd_Box bb; BRepBndLib::AddOptimal(f, bb, Standard_False, Standard_False);
            gp_Dir D = ax.Direction(); gp_Pnt O = ax.Location();
            double tmin = 1e300, tmax = -1e300;
            for (TopExp_Explorer e(f, TopAbs_VERTEX); e.More(); e.Next()) {
                gp_Pnt q = BRep_Tool::Pnt(TopoDS::Vertex(e.Current())); double t = gp_Vec(O, q).Dot(gp_Vec(D));
                if (t < tmin) tmin = t; if (t > tmax) tmax = t; }
            for (int k = 0; k <= 32; k++) for (int m = 0; m <= 1; m++) {   /* the boundary along v (a face without vertices: a full ring) */
                gp_Pnt q = a.Value(u0 + (u1 - u0) * k / 32.0, m ? v1 : v0); double t = gp_Vec(O, q).Dot(gp_Vec(D));
                if (t < tmin) tmin = t; if (t > tmax) tmax = t; }
            /* one hole per axis line + radius (ours: a hole split into two half faces is one hole) */
            int h = -1;
            for (int j = 0; j < nh; j++) {
                gp_Dir dj(out[j].dir[0], out[j].dir[1], out[j].dir[2]); gp_Pnt aj(out[j].a[0], out[j].a[1], out[j].a[2]);
                if (std::fabs(out[j].r - r) > 1e-6 || !dj.IsParallel(D, 1e-6)) continue;
                gp_Vec w(aj, O); if (w.Crossed(gp_Vec(D)).Magnitude() > 1e-6) continue;
                h = j; break;
            }
            if (h < 0) {
                if (nh >= cap) continue;
                h = nh++; MpHole *H = &out[h]; H->r = r; H->dir[0] = D.X(); H->dir[1] = D.Y(); H->dir[2] = D.Z(); H->face = fi; H->split = 0;
                gp_Pnt A = O.Translated(gp_Vec(D) * tmin), B = O.Translated(gp_Vec(D) * tmax);
                H->a[0] = A.X(); H->a[1] = A.Y(); H->a[2] = A.Z(); H->b[0] = B.X(); H->b[1] = B.Y(); H->b[2] = B.Z();
                turn[(size_t)h] = 0;
            } else {
                MpHole *H = &out[h]; gp_Dir Dh(H->dir[0], H->dir[1], H->dir[2]);
                double sgn = Dh.Dot(D) > 0 ? 1 : -1;
                gp_Pnt Ah(H->a[0], H->a[1], H->a[2]);
                double ta = 0, tb = gp_Vec(Ah, gp_Pnt(H->b[0], H->b[1], H->b[2])).Dot(gp_Vec(Dh));
                double s0 = gp_Vec(Ah, O).Dot(gp_Vec(Dh)), q0 = s0 + sgn * tmin, q1 = s0 + sgn * tmax;
                double lo = std::min(ta, std::min(q0, q1)), hi = std::max(tb, std::max(q0, q1));
                gp_Pnt A = Ah.Translated(gp_Vec(Dh) * lo), B = Ah.Translated(gp_Vec(Dh) * hi);
                H->a[0] = A.X(); H->a[1] = A.Y(); H->a[2] = A.Z(); H->b[0] = B.X(); H->b[1] = B.Y(); H->b[2] = B.Z();
            }
            turn[(size_t)h] += std::fabs(u1 - u0);
        }
        for (int j = 0; j < nh; j++) out[j].split = turn[(size_t)j] < 2 * M_PI - 1e-6;
    } catch (...) { return 0; }
    return nh;
}

/* Modify Feature's Ctrl pick, FUN_1801ec810(face, &r) (formats/model_prep.md 9.2.6): PK_FACE_ask_oriented_surf -> a cylinder (PK_CYL_ask)
   whose face normal is opposite the surface's (orientation false: Parasolid's cylinder normal points away from the axis, so the face's
   points towards it - an internal face, a hole; taken geometrically here as mpk_holes does) and FUN_180066b70 false (the face has a winding
   loop, PK_LOOP_type 0x1526 = FUN_180066c10: it goes all the way round; OCCT: the face's u range covers a full turn). r = the radius (part units) */
static int hole_r(const TopoDS_Face &f, double *r) {
    BRepAdaptor_Surface a(f, Standard_True);
    if (a.GetType() != GeomAbs_Cylinder) return 0;
    gp_Cylinder cy = a.Cylinder(); gp_Ax1 ax = cy.Axis();
    double u0 = a.FirstUParameter(), u1 = a.LastUParameter(), v0 = a.FirstVParameter(), v1 = a.LastVParameter();
    if (u1 - u0 < 2 * M_PI - 1e-9) return 0;                /* no winding loop: split (FUN_180066b70 true) */
    gp_Pnt p; gp_Vec du, dv; a.D1(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, du, dv);
    gp_Vec nrm = du.Crossed(dv); if (nrm.Magnitude() < 1e-12) return 0;
    if (f.Orientation() == TopAbs_REVERSED) nrm.Reverse();
    gp_Vec toax(p, ax.Location().Translated(gp_Vec(ax.Direction()) * gp_Vec(ax.Location(), p).Dot(gp_Vec(ax.Direction()))));
    if (nrm.Dot(toax) <= 0) return 0;                        /* the normal away from the axis: a boss (orientation true) */
    *r = cy.Radius(); return 1;
}
int mpk_hole_radius(const uint8_t *br, size_t n, int face, double *r) {
    TopoDS_Shape s; *r = 0; if (!rd(br, n, s)) return 0;
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        if (face < 0 || face >= fm.Extent()) return 0;
        return hole_r(TopoDS::Face(fm(face + 1)), r);
    } catch (...) { return 0; }
}
int mpk_hole_radii(const uint8_t *br, size_t n, double *r, int cap) {
    TopoDS_Shape s; if (!rd(br, n, s)) return 0;
    TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
    int k = fm.Extent() < cap ? fm.Extent() : cap;
    for (int i = 0; i < k; i++) { r[i] = -1; try { double v; if (hole_r(TopoDS::Face(fm(i + 1)), &v)) r[i] = v; } catch (...) {} }
    return k;
}
int mpk_face_near(const uint8_t *br, size_t n, const double p[3], double tol) {
    TopoDS_Shape s; if (!rd(br, n, s)) return -1;
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
        TopoDS_Vertex V = BRepBuilderAPI_MakeVertex(gp_Pnt(p[0], p[1], p[2]));
        int best = -1; double bd = tol;
        for (int i = 1; i <= fm.Extent(); i++) {
            BRepExtrema_DistShapeShape d(V, fm(i)); if (!d.IsDone()) continue;
            if (d.Value() <= bd) { bd = d.Value(); best = i - 1; }
        }
        return best;
    } catch (...) { return -1; }
}
/* From Surfaces. FUN_1800f2af0: a surface -> ps_surf_to_ps_sheet (a sheet body of the surface); a sheet solid -> its body (ent+0x68).
   FUN_1800f2290: each sheet copied, FUN_1800f3d90(body, 2, {0x35ea, 0x3602}) (the body check) drops a failing one, bs_body_heal_and_sew(n,
   bodies, tol / 1000 (mm) or / 39.37007874015748 (inch) - metres) -> the result bodies; per result PK_TOPOL_delete_redundant +
   bs_body_heal_edges, FUN_1800f3d90 again (failing: the caller asks sld 527 / 528); each kept result copied, PK_TOPOL_delete_redundant
   (the plain copy when that fails) and added (sld_import_add_mc). Here (OCCT in place of Parasolid, decision 2026-10-23): the surfaces as
   B-spline faces (as occt_edges.cpp occt_open_edges), the sheets' faces, BRepBuilderAPI_Sewing(tol) in part units; each sewn shell a body
   - closed: a solid (the help, mcsolids/Solids_fromSurfaces.htm: "If you select all surfaces, and edge gaps between surfaces are within the
   specified tolerance, Mastercam creates a solid body. Otherwise, Mastercam creates a sheet body"); delete_redundant = ShapeUpgrade_
   UnifySameDomain (as mpk_simplify; kept unmerged when that fails); the checks = BRepCheck_Analyzer */
static Handle(Geom_BSplineSurface) mp_nurbs(const MpNurbs &s) {
    if (s.nu < 2 || s.nv < 2) return nullptr;
    TColgp_Array2OfPnt P(1, s.nu, 1, s.nv); TColStd_Array2OfReal W(1, s.nu, 1, s.nv); bool rat = false;
    for (int j = 0; j < s.nv; j++) for (int i = 0; i < s.nu; i++) { const double *q = s.cp + 4 * (size_t)(j * s.nu + i); double w = q[0] > 0 ? q[0] : 1; P(i + 1, j + 1) = gp_Pnt(q[1] / w, q[2] / w, q[3] / w); W(i + 1, j + 1) = w; if (std::fabs(w - 1) > 1e-12) rat = true; }
    std::vector<double> uk, vk; std::vector<int> um, vm;
    for (int i = 0; i < s.nku; i++) { if (i && s.ku[i] == s.ku[i - 1]) um.back()++; else { uk.push_back(s.ku[i]); um.push_back(1); } }
    for (int i = 0; i < s.nkv; i++) { if (i && s.kv[i] == s.kv[i - 1]) vm.back()++; else { vk.push_back(s.kv[i]); vm.push_back(1); } }
    TColStd_Array1OfReal UK(1, (int)uk.size()), VK(1, (int)vk.size()); TColStd_Array1OfInteger UM(1, (int)um.size()), VM(1, (int)vm.size());
    for (size_t i = 0; i < uk.size(); i++) { UK((int)i + 1) = uk[i]; UM((int)i + 1) = um[i]; }
    for (size_t i = 0; i < vk.size(); i++) { VK((int)i + 1) = vk[i]; VM((int)i + 1) = vm[i]; }
    return rat ? new Geom_BSplineSurface(P, W, UK, VK, UM, VM, s.du, s.dv) : new Geom_BSplineSurface(P, UK, VK, UM, VM, s.du, s.dv);
}
int mpk_stitch(const MpNurbs *surfs, int ns, const uint8_t *const *sheets, const size_t *sheetn, int nb, double tol,
               uint8_t **out, size_t *outn, int *bad, int cap, int *nskip, char *err, size_t errn) {
    *nskip = 0;
    try {
        BRepBuilderAPI_Sewing sew(tol > 0 ? tol : 1e-6, Standard_True, Standard_True, Standard_True, Standard_False);
        int nin = 0;
        for (int i = 0; i < ns; i++) {
            Handle(Geom_BSplineSurface) g = mp_nurbs(surfs[i]);
            if (g.IsNull()) { (*nskip)++; continue; }
            BRepBuilderAPI_MakeFace mf(g, Precision::Confusion());
            if (!mf.IsDone() || !BRepCheck_Analyzer(mf.Face()).IsValid()) { (*nskip)++; continue; }
            sew.Add(mf.Face()); nin++;
        }
        for (int i = 0; i < nb; i++) {
            TopoDS_Shape s; if (!rd(sheets[i], sheetn[i], s) || !BRepCheck_Analyzer(s).IsValid()) { (*nskip)++; continue; }
            for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) sew.Add(e.Current());
            nin++;
        }
        if (!nin) { seterr(err, errn, "There are no surfaces on the screen or none have been selected"); return 0; }   /* sld 276 (post_warning 0x114) */
        sew.Perform();
        TopoDS_Shape r = sew.SewedShape();
        std::vector<TopoDS_Shell> shells;
        for (TopExp_Explorer e(r, TopAbs_SHELL); e.More(); e.Next()) shells.push_back(TopoDS::Shell(e.Current()));
        for (TopExp_Explorer e(r, TopAbs_FACE, TopAbs_SHELL); e.More(); e.Next()) { BRep_Builder B; TopoDS_Shell sh; B.MakeShell(sh); B.Add(sh, e.Current()); shells.push_back(sh); }
        int k = 0;
        for (auto &sh0 : shells) {
            if (k >= cap) break;
            TopoDS_Shape b = sh0;
            try { ShapeUpgrade_UnifySameDomain u(b, Standard_True, Standard_True, Standard_False); u.Build(); if (!u.Shape().IsNull()) b = u.Shape(); } catch (...) {}
            TopoDS_Shell sh; { TopExp_Explorer e(b, TopAbs_SHELL); if (!e.More()) continue; sh = TopoDS::Shell(e.Current()); }
            TopoDS_Shape body = sh;
            if (BRep_Tool::IsClosed(sh)) {
                BRepBuilderAPI_MakeSolid ms(sh);
                if (ms.IsDone()) { ShapeFix_Solid fx(ms.Solid()); fx.Perform(); TopoDS_Shape so = fx.Solid(); if (!so.IsNull() && vol(so) > 0) body = so; }
            }
            bad[k] = !BRepCheck_Analyzer(body).IsValid();
            out[k] = wr(body, &outn[k]); if (out[k]) k++;
        }
        return k;
    } catch (...) { seterr(err, errn, "Error Processing Solid"); return 0; }
}
/* ---- Solids > Create > Impression (formats/solid_pattern.md "Impression") */
/* sld_find_extreme 0x1800b77e0: per face (all of the body's, or those in the list) PK_FACE_find_extreme along the view k turned to dir; the
   largest dir . p. Ours: the face's tight box (BRepBndLib::AddOptimal, analytic) in a frame whose Z is dir */
int mpk_extreme(const uint8_t *br, size_t n, const int *faces, int nf, const double dir[3], double *s) {
    TopoDS_Shape S; if (!rd(br, n, S)) return 0;
    try {
        gp_Dir d(dir[0], dir[1], dir[2]); gp_Ax3 ax(gp_Pnt(0, 0, 0), d); gp_Trsf T; T.SetTransformation(ax);   /* world -> the frame (Z = dir) */
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(S, TopAbs_FACE, fm);
        bool any = false; double best = -1e300;
        for (int i = 1; i <= fm.Extent(); i++) {
            if (nf > 0) { bool in = false; for (int k = 0; k < nf; k++) if (faces[k] == i - 1) in = true; if (!in) continue; }
            TopoDS_Shape f = BRepBuilderAPI_Transform(fm(i), T, Standard_True).Shape();
            Bnd_Box b; BRepBndLib::AddOptimal(f, b, Standard_False, Standard_False); if (b.IsVoid()) continue;
            double x0, y0, z0, x1, y1, z1; b.Get(x0, y0, z0, x1, y1, z1);
            if (z1 > best) best = z1; any = true;
        }
        if (!any) return 0;
        *s = best; return 1;
    } catch (...) { return 0; }
}
/* FUN_1800ba300: PK_FACE_find_uvbox, the box centre ((u0 + u1) / 2, (v0 + v1) / 2), PK_SURF_eval (ours: BRepTools::UVBounds of the face) */
static bool uvmid(const TopoDS_Face &F, gp_Pnt &p) {
    double u0, u1, v0, v1; BRepTools::UVBounds(F, u0, u1, v0, v1);
    Handle(Geom_Surface) g = BRep_Tool::Surface(F); if (g.IsNull()) return false;
    p = g->Value(0.5 * (u0 + u1), 0.5 * (v0 + v1)); return true;
}
int mpk_face_uvmid(const uint8_t *br, size_t n, int f, double p[3]) {
    TopoDS_Shape S; if (!rd(br, n, S)) return 0;
    try { TopTools_IndexedMapOfShape fm; TopExp::MapShapes(S, TopAbs_FACE, fm); if (f < 0 || f >= fm.Extent()) return 0;
          gp_Pnt q; if (!uvmid(TopoDS::Face(fm(f + 1)), q)) return 0; p[0] = q.X(); p[1] = q.Y(); p[2] = q.Z(); return 1; } catch (...) { return 0; }
}
uint8_t *mpk_impression(const uint8_t *prism, size_t pn, const uint8_t *solid, size_t sn, const double cpt[3], const double dir[3], double tol,
                        size_t *outn, int *pieces, int *quiet, char *err, size_t errn) {
    *outn = 0; *pieces = 0; *quiet = 0;
    TopoDS_Shape P, B; if (!rd(prism, pn, P) || !rd(solid, sn, B)) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
    try {
        gp_Vec d(dir[0], dir[1], dir[2]); gp_Pnt c(cpt[0], cpt[1], cpt[2]);
        /* FUN_18023cd10: the prism's face named 0x38 (a cap) whose first edge is named 1 / 2 / 3 / 0x10 (a start-cap edge, in the chain plane:
           formats/solid_history.md 3.2) - here the planar face whose vertices all lie in the chain plane */
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(P, TopAbs_FACE, fm);
        TopoDS_Face cap; int ncap = 0;
        for (int i = 1; i <= fm.Extent(); i++) {
            const TopoDS_Face &F = TopoDS::Face(fm(i));
            BRepAdaptor_Surface su(F, Standard_False); if (su.GetType() != GeomAbs_Plane) continue;
            bool on = true; for (TopExp_Explorer e(F, TopAbs_VERTEX); e.More() && on; e.Next()) on = std::abs(gp_Vec(c, BRep_Tool::Pnt(TopoDS::Vertex(e.Current()))).Dot(d)) <= 1e-6 + tol;
            if (on) { if (!ncap) cap = F; ncap++; }
        }
        /* PK_BODY_boolean_2(prism, 1, copy of the solid, function 0x3e1e = subtract; merge_imprinted 1) */
        BRepAlgoAPI_Cut cut(P, B); cut.Build();
        if (!cut.IsDone()) { seterr(err, errn, "Failure generating boolean operation."); return nullptr; }   /* (ours: OCCT's failure; Mastercam: FUN_18004f490's Parasolid text) */
        TopoDS_Shape R = cut.Shape();
        try { ShapeUpgrade_UnifySameDomain u(R, Standard_True, Standard_True, Standard_True); u.Build(); R = u.Shape(); } catch (...) {}
        std::vector<TopoDS_Shape> sol; for (TopExp_Explorer e(R, TopAbs_SOLID); e.More(); e.Next()) if (vol(e.Current()) > 0) sol.push_back(e.Current());
        *pieces = (int)sol.size();
        if (ncap != 1) {                                  /* no selector (FUN_18023ce50 fails): the plain cut; more than one body -> sld 671 */
            if (sol.size() != 1) { seterr(err, errn, sol.empty() ? "Failure generating boolean operation." : "Boolean remove operation would result in a disjoint body,"); *quiet = sol.empty(); return nullptr; }
            return wr(sol[0], outn);
        }
        /* FUN_18023ce50: the help point = FUN_1800ba300(cap) + dir x tol_exref (part units; Mastercam divides by 1000 / 39.37 for metres) */
        gp_Pnt h; if (!uvmid(cap, h)) { seterr(err, errn, "Error Processing Solid"); return nullptr; }
        h.Translate(d.Normalized() * tol);
        for (auto &s : sol) {
            BRepClass3d_SolidClassifier cl(s, h, 1e-9);
            if (cl.State() == TopAbs_IN) return wr(s, outn);
        }
        /* no region at the help point: PK_BODY_boolean_2 fails (FUN_18004f490 shows Parasolid's error text: NOT DECODED) */
        *quiet = 1; seterr(err, errn, "the selective boolean: no piece of the result holds the help point (Parasolid's error text NOT DECODED)"); return nullptr;
    } catch (Standard_Failure &x) { seterr(err, errn, x.GetMessageString()); return nullptr; }
    catch (...) { seterr(err, errn, "OpenCASCADE failed"); return nullptr; }
}
int mpk_is_solid(const uint8_t *br, size_t n) { TopoDS_Shape s; return rd(br, n, s) && solid_of(s); }
double mpk_volume(const uint8_t *br, size_t n) { TopoDS_Shape s; if (!rd(br, n, s)) return 0; try { return vol(s); } catch (...) { return 0; } }
double mpk_area(const uint8_t *br, size_t n) { TopoDS_Shape s; if (!rd(br, n, s)) return 0; try { GProp_GProps g; BRepGProp::SurfaceProperties(s, g); return g.Mass(); } catch (...) { return 0; } }
int mpk_counts(const uint8_t *br, size_t n, int *nfaces, int *nedges) {
    TopoDS_Shape s; *nfaces = *nedges = 0; if (!rd(br, n, s)) return 0;
    *nfaces = count(s, TopAbs_FACE); *nedges = count(s, TopAbs_EDGE); return 1;
}
}   /* extern "C" */

#else   /* without OpenCASCADE */
static void nocc(char *err, size_t errn) { if (err && errn) snprintf(err, errn, "built without OpenCASCADE"); }
extern "C" {
uint8_t *mpk_offset_faces(const uint8_t *, size_t, const int *, const double *, int, size_t *outn, char *err, size_t errn) { *outn = 0; nocc(err, errn); return nullptr; }
uint8_t *mpk_move_faces(const uint8_t *, size_t, const int *, int, const double *, size_t *outn, char *err, size_t errn) { *outn = 0; nocc(err, errn); return nullptr; }
uint8_t *mpk_delete_faces_heal(const uint8_t *, size_t, const int *, int, size_t *outn, char *err, size_t errn) { *outn = 0; nocc(err, errn); return nullptr; }
int mpk_delete_faces_sheet(const uint8_t *, size_t, const int *, int, uint8_t **, size_t *, int, char *err, size_t errn) { nocc(err, errn); return 0; }
uint8_t *mpk_simplify(const uint8_t *, size_t, int *ngeom, int *nred, size_t *outn, char *err, size_t errn) { *ngeom = *nred = 0; *outn = 0; nocc(err, errn); return nullptr; }
int mpk_holes(const uint8_t *, size_t, const int *, int, MpHole *, int) { return 0; }
int mpk_face_near(const uint8_t *, size_t, const double *, double) { return -1; }
int mpk_hole_radius(const uint8_t *, size_t, int, double *r) { *r = 0; return 0; }
int mpk_hole_radii(const uint8_t *, size_t, double *, int) { return 0; }
int mpk_stitch(const MpNurbs *, int, const uint8_t *const *, const size_t *, int, double, uint8_t **, size_t *, int *, int, int *nskip, char *err, size_t errn) { *nskip = 0; nocc(err, errn); return 0; }
int mpk_extreme(const uint8_t *, size_t, const int *, int, const double *, double *) { return 0; }
int mpk_face_uvmid(const uint8_t *, size_t, int, double *) { return 0; }
uint8_t *mpk_impression(const uint8_t *, size_t, const uint8_t *, size_t, const double *, const double *, double, size_t *outn, int *pieces, int *quiet, char *err, size_t errn) { *outn = 0; *pieces = 0; *quiet = 0; nocc(err, errn); return nullptr; }
int mpk_is_solid(const uint8_t *, size_t) { return 0; }
double mpk_volume(const uint8_t *, size_t) { return 0; }
double mpk_area(const uint8_t *, size_t) { return 0; }
int mpk_counts(const uint8_t *, size_t, int *nfaces, int *nedges) { *nfaces = *nedges = 0; return 0; }
}
#endif
