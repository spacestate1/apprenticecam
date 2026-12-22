/* occt_solid - the solids made here on OpenCASCADE (occt_solid.h). Sources:
 *   formats/extrude.md 4 (sld_extrude 0x1800d5730: direction 4.1, distance 4.2, Both / Draft 4.3, grouping 4.5, thin wall 4.6, bodies and
 *   booleans 4.7, ps_arc_to_ps_arc 4.9), formats/solid_history.md 3 (McEptr names; 3.3 / 3.4 the Create and Cut / Boss rules decoded
 *   2026-11-18 from ps_sweep_sheet 0x1800530c0, FUN_18004a8f0, FUN_1800c6580, FUN_18003e630, FUN_18004a4b0, FUN_18004b9b0, FUN_1802656b0),
 *   formats/occt_xt.md (the XT writer viewer/occt/occt_xt.cpp).
 * Ours (labelled where used): OCCT stands in for Parasolid (user decision SOL-3): its booleans' face splitting and its history (Modified /
 * Generated / IsDeleted) stand in for Parasolid's tracking; chain gaps closed by one shared vertex per joint (formats/occt_xt.md 5);
 * the order of names inside a kind group (Parasolid's PK_BODY_ask_edges / ask_faces order is NOT DECODED); the display mesh / edge
 * discretisation; draft and thin wall geometry conventions that extrude.md marks NOT DECODED keep this program's earlier choices. */
#include <pthread.h>
#include "occt_solid.h"
#include "occt/face_ints.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef HAVE_OCCT
#include <cmath>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#include "occt/occt_xt.h"
#include "occt/xt_occt.h"
extern "C" {
#include "xt_mesh.h"
}
#include <BRepAlgoAPI_Common.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_LocalOperation.hxx>
#include <Law_BSpline.hxx>
#include <Law_BSpFunc.hxx>
#include <Law_Interpol.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GeomAPI_ExtremaCurveCurve.hxx>
#include <Geom_Line.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepLib.hxx>
#include <Geom_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Geom2dAdaptor_Curve.hxx>
#include <BRepGProp_Vinert.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <GeomConvert.hxx>
#include <GeomConvert_CompCurveToBSplineCurve.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <BSplCLib.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <functional>
#include <BRepTools_History.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepOffset_Mode.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools_ReShape.hxx>
#include <Geom_ConicalSurface.hxx>
#include <Geom_SurfaceOfRevolution.hxx>
#include <Geom2d_Curve.hxx>
#include <ElCLib.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <Message_ProgressIndicator.hxx>
#include <atomic>
#include <gp_Ax3.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GProp_GProps.hxx>
#include <Geom_Circle.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_DataMapOfShapeInteger.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Ax2d.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array2OfReal.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <Geom_BSplineSurface.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <Geom2d_Circle.hxx>
#include <Geom2d_Line.hxx>
#include <Geom2dAPI_InterCurveCurve.hxx>

/* McEptr kinds (formats/solid_history.md 3.2, as corrected 2026-11-18: ps_sweep_sheet / FUN_18004a8f0) */
enum : uint32_t {
    K_CAP_EDGE_START = 0x01,     /* a profile (sheet) edge: the edge in the chain plane, ref1 = the chain entity */
    K_CAP_EDGE_END = 0x04,       /* its swept copy on the end cap, ref1 = the entity */
    K_LATERAL_EDGE = 0x13,       /* the edge swept from a profile vertex (0x8000013), refs = the records of its two faces */
    K_NEW_EDGE = 0x18,           /* an edge made by a boolean (FUN_18003e630 0x8000018), refs = its two faces' records */
    K_SIDE_FACE = 0x1f,          /* the face swept from a chain entity, ref1 = the entity */
    K_SPLIT_EDGE = 0x2d,         /* a piece of a split edge (FUN_18004b9b0), ref1 = the record it carried before */
    K_SPLIT_FACE = 0x33,         /* a piece of a split face, ref1 = the old record */
    K_UNNAMED_FACE = 0x34,       /* a face without a name (FUN_1802656b0; edge: 0) */
    K_CAP_FACE = 0x38,           /* the start / end cap faces */
    K_TOOL = 0x10000000          /* a tool body's name in the n2 list (FUN_1800c6580) */
};

struct OcsBody {
    int ref = 1;
    TopoDS_Shape s;
    std::vector<OcsRec> recs;
    struct Op { std::vector<int> l[3]; bool named = true; std::string why; int grp = -1, tag = -1; };   /* grp: the input group (-1 all) */
    std::vector<Op> ops;
    TopTools_DataMapOfShapeInteger nm;       /* face / edge (TShape + Location) -> record */
    /* ours: the body's face / edge numbering, made once (a query per face / edge - ocs_edge_rec, ocs_edge_props, ocs_edge_smooth ... - rebuilt it for each
       one: on a 4000-edge body nearly all of a history replay's time) */
    struct Maps { TopoDS_Shape key; TopTools_IndexedMapOfShape f, e; TopTools_IndexedDataMapOfShapeListOfShape ef; bool hef = false; };
    mutable std::shared_ptr<Maps> mp;
};
static OcsBody::Maps &bmaps(const OcsBody *b) {
    static thread_local OcsBody::Maps none; if (!b || b->s.IsNull()) return none;
    if (!b->mp || !b->mp->key.IsEqual(b->s)) { b->mp = std::make_shared<OcsBody::Maps>(); b->mp->key = b->s; TopExp::MapShapes(b->s, TopAbs_FACE, b->mp->f); TopExp::MapShapes(b->s, TopAbs_EDGE, b->mp->e); }
    return *b->mp;
}
static const TopTools_IndexedDataMapOfShapeListOfShape &bmap_ef(const OcsBody *b) {   /* edge -> its faces */
    OcsBody::Maps &m = bmaps(b); if (!m.hef && !m.key.IsNull()) { TopExp::MapShapesAndAncestors(b->s, TopAbs_EDGE, TopAbs_FACE, m.ef); m.hef = true; }
    return m.ef;
}

/* ours: a long boolean / blend run on the GUI's worker thread (sld_names.cpp sld_slow_hook) reports its progress and stops at OpenCASCADE's next break
   test when asked (ocs_abort_set(1): the operation then fails with "cancelled") */
static std::atomic<int> g_abort{ 0 }; static std::atomic<double> g_prog{ 0 };
namespace {
class OcsProg : public Message_ProgressIndicator {
public:
    Standard_Boolean UserBreak() override { return g_abort.load() != 0; }
    void Show(const Message_ProgressScope &, const Standard_Boolean) override { g_prog = GetPosition(); }
};

/* user decision SOL-5c (2026-11-18): the booleans run with Parasolid's tolerance - FUN_18003e630 (ps_boolean_union / _cut / _isect ->
   PK_BODY_boolean_2) fills its options with 1e-5 (0x3ee4f8b588e368f1, decomp/solid_history/h13_boolean_naming.c l.127 / 136 / 192; the
   model is in metres, formats/occt_3d_plan.md S7) - as OCCT's fuzzy value in the part's units (0.01 mm, 3.937e-4 in) */
double g_fuzzy = 0;
/* NOT the default (2026-11-18, question back to the user): OCCT's fuzzy value merges geometry within it, and Through all extends the tool by
   exactly 1000e-5 mm (= 1e-5 m, extrude.md 4.2) past the target - the tool's end cap then fuses with the target's face (wrong hole, edges
   off their faces by 0.01 mm). Replay of the user parts: names as stored 277 -> 226 / 295 ops, volumes equal 83 -> 66 / 108, 2 failures;
   test-cube's stored cut has a NEW edge (kind 24) at the bottom, i.e. Parasolid did not merge there. So Parasolid's 1e-5 option is not an
   OCCT fuzzy value; MCAM_OCS_FUZZY=1 turns it on for comparison. */
void set_fuzzy(int metric) { const char *e = getenv("MCAM_OCS_FUZZY"); g_fuzzy = e && atoi(e) ? 1e-5 * (metric ? 1000.0 : 39.37007874015748) : 0; }
TopoDS_Shape boolop(int kind, const TopoDS_Shape &a, const TopoDS_Shape &b, bool &ok) {   /* kind 0 fuse, 1 cut, 2 common */
    std::unique_ptr<BRepAlgoAPI_BooleanOperation> o;
    if (kind == 0) o.reset(new BRepAlgoAPI_Fuse()); else if (kind == 1) o.reset(new BRepAlgoAPI_Cut()); else o.reset(new BRepAlgoAPI_Common());
    TopTools_ListOfShape A, B; A.Append(a); B.Append(b);
    o->SetArguments(A); o->SetTools(B); if (g_fuzzy > 0) o->SetFuzzyValue(g_fuzzy); o->Build();
    ok = !o->HasErrors(); return ok ? o->Shape() : TopoDS_Shape();
}
/* the volume, face by face about one point */
double volume_of(const TopoDS_Shape &s) {
    double v = 0; gp_Pnt o; bool have = false;
    for (TopExp_Explorer x(s, TopAbs_VERTEX); x.More() && !have; x.Next()) { o = BRep_Tool::Pnt(TopoDS::Vertex(x.Current())); have = true; }
    for (TopExp_Explorer x(s, TopAbs_FACE); x.More(); x.Next()) {
        const TopoDS_Face &F = TopoDS::Face(x.Current()); double q[5];
        if (face_free(F) && face_ints(F, o, q)) { v += q[4]; continue; }
        BRepGProp_Face f(F); BRepGProp_Domain d; if (!f.NaturalRestriction()) d.Init(F);
        v += f.NaturalRestriction() ? BRepGProp_Vinert(f, o).Mass() : BRepGProp_Vinert(f, d, o).Mass();
    }
    return v;
}

/* E is a seam of OpenCASCADE's (no Parasolid edge): closed on its face, and that face is the only one at it. A new edge that runs along a seam line (a pocket
   wall through the axis of a revolved face) is marked closed on that face too, but has another face on its other side: a real edge */
bool on_seam(const TopoDS_Shape &E, const TopTools_IndexedDataMapOfShapeListOfShape &ef) {
    if (!ef.Contains(E)) return false;
    const TopTools_ListOfShape &L = ef.FindFromKey(E); bool c = false;
    for (TopTools_ListIteratorOfListOfShape it(L); it.More(); it.Next()) { if (!it.Value().IsSame(L.First())) return false; if (BRep_Tool::IsClosed(TopoDS::Edge(E), TopoDS::Face(it.Value()))) c = true; }
    return c;
}

/* the record list helpers */
int add_rec(OcsBody &b, uint32_t kind, int op, int r1t = OCS_REF_NONE, int64_t r1 = 0, int r2t = OCS_REF_NONE, int64_t r2 = 0) {
    OcsRec r; r.kind = kind; r.op = op; r.r1t = r1t; r.r1 = r1; r.r2t = r2t; r.r2 = r2;
    b.recs.push_back(r); return (int)b.recs.size() - 1;
}
int rec_of(const OcsBody &b, const TopoDS_Shape &s) { return b.nm.IsBound(s) ? b.nm.Find(s) : -1; }

/* ---------------------------------------------------------------- chains -> profile faces */
struct Prof {                                   /* a chain built as edges: the edge of each entity + its joint vertices */
    std::vector<TopoDS_Edge> e;                 /* per entity, in the curve's own direction */
    std::vector<int> ent;                       /* the entity of e[i] */
    std::vector<int> pc;                        /* -1: a line / arc; a NURBS curve: the number of the piece */
    std::vector<TopoDS_Vertex> joint;           /* joint[i] = between entity i-1 and i (closed: n joints; open: n + 1) */
    TopoDS_Wire w;                              /* in chain order */
    std::vector<gp_Pnt> pts;                    /* sample points in chain order (orientation / nesting) */
    bool closed = false;
};

/* the curve of a class 0x80 record: u8 degree +0xd0, u8 doubles per pole +0xd1 (4: w, wx, wy, wz), i32 knots +0xc8, i32 poles +0xcc, the knots at +0xd8,
   the poles after them (as ps_nurb_to_ps_nurb 0x18004d020 hands them to CRBSPC) */
Handle(Geom_BSplineCurve) nurbs_curve(const unsigned char *r) {
    int nk, np, dg = r[0xd0], dm = r[0xd1]; memcpy(&nk, r + 0xc8, 4); memcpy(&np, r + 0xcc, 4);
    std::vector<double> k(nk), q((size_t)np * dm); memcpy(k.data(), r + 0xd8, 8 * (size_t)nk); memcpy(q.data(), r + 0xd8 + 8 * (size_t)nk, 8 * q.size());
    std::vector<double> u; std::vector<int> m; for (double v : k) if (u.empty() || v > u.back()) { u.push_back(v); m.push_back(1); } else m.back()++;
    TColStd_Array1OfReal U(1, (int)u.size()); TColStd_Array1OfInteger M(1, (int)u.size()); for (size_t i = 0; i < u.size(); i++) { U.SetValue((int)i + 1, u[i]); M.SetValue((int)i + 1, m[i]); }
    TColgp_Array1OfPnt P(1, np); TColStd_Array1OfReal Wt(1, np);
    for (int i = 0; i < np; i++) { const double *p = &q[(size_t)i * dm]; double w = dm == 4 ? p[0] : 1; if (dm == 4) p++; P.SetValue(i + 1, gp_Pnt(p[0] / w, p[1] / w, p[2] / w)); Wt.SetValue(i + 1, w); }
    return dm == 4 ? new Geom_BSplineCurve(P, Wt, U, M, dg) : new Geom_BSplineCurve(P, U, M, dg);
}
Handle(Geom_Curve) seg_curve(const OcsSeg &s, double &f, double &l) {
    if (s.type == 3) {                          /* the piece as a curve of its own: its poles bound it (boxes, the XT writer) */
        Handle(Geom_BSplineCurve) c = nurbs_curve(s.nb); c->Segment(s.t0, s.t1); f = c->FirstParameter(); l = c->LastParameter(); return c; }
    if (s.type == 1) {
        gp_Pnt a(s.p0[0], s.p0[1], s.p0[2]), b(s.p1[0], s.p1[1], s.p1[2]);
        f = 0; l = a.Distance(b);
        if (l < 1e-12) return nullptr;
        return new Geom_Line(a, gp_Dir(gp_Vec(a, b)));
    }
    /* formats/extrude.md 4.9: ps_arc_to_ps_arc - PK_CIRCLE centre = the arc centre, axis = the view's Z row (negated for a negative sweep),
       ref_direction = the view's X row; the entity's interval [t0, t1] on it */
    gp_Ax2 ax(gp_Pnt(s.c[0], s.c[1], s.c[2]), gp_Dir(s.ax[0], s.ax[1], s.ax[2]), gp_Dir(s.xd[0], s.xd[1], s.xd[2]));
    f = s.t0; l = s.t1;
    return new Geom_Circle(ax, s.r);
}

/* ours (formats/occt_xt.md 5, sld_regen): Mastercam chains within its chaining tolerance; the joints of the chain become one shared vertex at
   the gap's midpoint with tolerance half the gap (chain_to_pock_bound's gap closing is NOT DECODED). The entities' curves are kept exactly. */
bool build_prof(const OcsChain &c, Prof &p, std::string &err) {
    int n = c.n; if (n < 1) { err = "empty chain"; return false; }
    std::vector<Handle(Geom_Curve)> C(n); std::vector<double> F(n), L(n); std::vector<gp_Pnt> ts(n), te(n);
    for (int i = 0; i < n; i++) {
        C[i] = seg_curve(c.s[i], F[i], L[i]);
        if (C[i].IsNull()) { err = "degenerate chain entity"; return false; }
        gp_Pnt a = C[i]->Value(F[i]), b = C[i]->Value(L[i]);
        ts[i] = c.s[i].rev ? b : a; te[i] = c.s[i].rev ? a : b;
    }
    p.closed = c.closed != 0;
    int nj = p.closed ? n : n + 1;
    p.joint.resize(nj);
    BRep_Builder B; double maxgap = 0;
    for (int k = 0; k < nj; k++) {
        gp_Pnt a, b;
        if (p.closed) { a = te[(k + n - 1) % n]; b = ts[k]; }
        else if (k == 0) { a = b = ts[0]; }
        else if (k == n) { a = b = te[n - 1]; }
        else { a = te[k - 1]; b = ts[k]; }
        double g = a.Distance(b); maxgap = std::max(maxgap, g);
        B.MakeVertex(p.joint[k], gp_Pnt((a.XYZ() + b.XYZ()) / 2), std::max(1e-7, g / 2 + 1e-7));
    }
    if (maxgap > 0.01) { err = "chain gap > 0.01"; return false; }
    BRepBuilderAPI_MakeWire mw;
    for (int i = 0; i < n; i++) {
        TopoDS_Vertex vs = p.joint[i], ve = p.joint[p.closed ? (i + 1) % n : i + 1];
        TopoDS_Vertex v0 = c.s[i].rev ? ve : vs, v1 = c.s[i].rev ? vs : ve;      /* at the curve's first / last parameter */
        TopoDS_Edge E; B.MakeEdge(E, C[i], 1e-7);
        B.Add(E, v0.Oriented(TopAbs_FORWARD)); B.Add(E, v1.Oriented(TopAbs_REVERSED)); B.Range(E, F[i], L[i]);
        p.e.push_back(E); p.ent.push_back(c.s[i].ent); p.pc.push_back(c.s[i].type == 3 ? c.s[i].pc : -1);
        mw.Add(c.s[i].rev ? TopoDS::Edge(E.Reversed()) : E);
        if (!mw.IsDone()) { err = "chain not connected"; return false; }
        for (int k = 0; k < 16; k++) {
            double t = F[i] + (L[i] - F[i]) * k / 16.0; if (c.s[i].rev) t = L[i] - (L[i] - F[i]) * k / 16.0;
            p.pts.push_back(C[i]->Value(t));
        }
    }
    p.w = mw.Wire();
    return true;
}

double signed_area(const std::vector<gp_Pnt> &pts, const gp_Ax3 &pl) {   /* in the plane's coordinates, about its normal */
    double a = 0; size_t n = pts.size();
    gp_Vec X(pl.XDirection()), Y(pl.YDirection()); gp_Pnt O = pl.Location();
    for (size_t i = 0; i < n; i++) {
        gp_Vec p(O, pts[i]), q(O, pts[(i + 1) % n]);
        a += p.Dot(X) * q.Dot(Y) - q.Dot(X) * p.Dot(Y);
    }
    return a / 2;
}

/* the group's profile face: ch[0] the root loop, the rest its holes (formats/extrude.md 4.5). The plane's normal = dir side (ours: the face
   orientation does not change the prism's volume). */
bool profile_face(std::vector<Prof> &ps, gp_Dir dir, TopoDS_Face &face, std::string &err, bool oblique = false) {
    gp_Pnt o = ps[0].pts[0];
    if (oblique) {   /* the direction need not be the chain plane's normal (a vector 5 degrees off it: "Solids_6 EXERCISE" op 1): the plane's own normal, on DIR's side */
        gp_Vec n(0, 0, 0); size_t m = ps[0].pts.size(); for (size_t i = 0; i < m; i++) n += gp_Vec(o, ps[0].pts[i]).Crossed(gp_Vec(o, ps[0].pts[(i + 1) % m]));
        if (n.Magnitude() > 1e-12) { if (n.Dot(gp_Vec(dir)) < 0) n.Reverse(); if (n.Angle(gp_Vec(dir)) > 1e-5) dir = gp_Dir(n); }
    }
    gp_Ax3 pl(o, dir);
    /* the plane must hold the chain (extrude.md: sld 657 "Operation requires planar chain set", checked by the caller). Stored geometry is planar only to the system
       tolerance (a Mastercam part: lines 1.7e-7 off their arcs' plane), so the edges and joints are told their distance from it (up to 0.001); without that the face
       fails OpenCASCADE's check (found with tools/tests/sld_oracle_replay.sh) */
    {
        double dev = 0; gp_Vec nv(dir);
        for (auto &q : ps) for (auto &p : q.pts) dev = std::max(dev, std::abs(gp_Vec(o, p).Dot(nv)));
        if (dev > 5e-8 && dev <= 0.001) {
            BRep_Builder bb;
            for (auto &q : ps) { for (auto &e : q.e) bb.UpdateEdge(e, 2 * dev + 1e-7); for (auto &v : q.joint) bb.UpdateVertex(v, std::max(BRep_Tool::Tolerance(v), 2 * dev + 1e-7)); }
        }
    }
    TopoDS_Wire outer = ps[0].w;
    if (signed_area(ps[0].pts, pl) < 0) outer.Reverse();
    BRepBuilderAPI_MakeFace mf(gp_Pln(pl), outer, true);
    if (!mf.IsDone()) { err = "profile face"; return false; }
    for (size_t k = 1; k < ps.size(); k++) {
        TopoDS_Wire h = ps[k].w;
        if (signed_area(ps[k].pts, pl) > 0) h.Reverse();
        mf.Add(h);
    }
    face = mf.Face();
    if (!BRepCheck_Analyzer(face).IsValid()) { err = "profile face not valid"; return false; }
    return true;
}

/* ---------------------------------------------------------------- the swept tool + its names (ps_sweep_sheet) */
struct Tool {
    TopoDS_Shape s;
    std::vector<int> edges, faces;              /* its records: edges then faces (FUN_18004a8f0 order) */
    bool named = true; std::string why;
};

/* Create's names of one swept group (formats/solid_history.md 3.2 / 3.3): lateral edges 0x13 (refs = its two side faces), end cap edges 4,
   start cap edges 1 (ref1 = entity), side faces 0x1f (ref1 = entity), the two cap faces 0x38. Kind order as Mastercam's records (data:
   [19 x N, 4 x N, 1 x N | 31 x N, 56, 56]); the order inside a kind = chain order, joints from the last -> first one (ours). */
/* FLIP: the prism was swept from the far end towards the profile (Both directions' second half, see group_tool): the end cap edges (4) are then
   the prism's first shapes, the start edges (1) its last */
void name_prism(OcsBody &b, BRepPrimAPI_MakePrism &mp, const std::vector<Prof> &ps, int op, uint32_t flag, Tool &t, bool flip = false) {
    std::vector<std::vector<int>> side(ps.size());
    std::vector<int> lat, endc, startc, sidef;
    /* faces first (the lateral edges refer to them); listed after the edges */
    for (size_t c = 0; c < ps.size(); c++)
        for (size_t i = 0; i < ps[c].e.size(); i++) {
            TopTools_ListOfShape G = mp.Generated(ps[c].e[i]);   /* a copy: Generated() returns a list it overwrites on the next call */
            int r = -1;
            for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next())
                if (it.Value().ShapeType() == TopAbs_FACE) { r = add_rec(b, (ps[c].pc[i] >= 0 ? 0x20u : (uint32_t)K_SIDE_FACE) | flag, op, OCS_REF_ENT, ps[c].ent[i]); b.nm.Bind(it.Value(), r); break; }
            side[c].push_back(r); if (r >= 0) sidef.push_back(r);
        }
    for (size_t c = 0; c < ps.size(); c++) {
        size_t n = ps[c].e.size();
        for (size_t k = 0; k < ps[c].joint.size(); k++) {
            if (!ps[c].closed && (k == 0 || k == n)) {   /* an open chain's end vertex (thin wall: not named here) */ }
            TopTools_ListOfShape G = mp.Generated(ps[c].joint[k]);   /* a copy (see above) */
            for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next()) {
                if (it.Value().ShapeType() != TopAbs_EDGE) continue;
                TopoDS_Edge E = TopoDS::Edge(it.Value());
                if (BRep_Tool::Degenerated(E)) continue;
                size_t prev = ps[c].closed ? (k + n - 1) % n : k - 1, next = k;
                /* a seam (the vertex of a full circle: the edge lies twice on its cylinder) is no Parasolid edge: no name */
                bool seam = false;
                for (int f : { (int)prev, (int)next }) if (f >= 0 && f < (int)n && side[c][f] >= 0) {
                    TopTools_ListOfShape G2 = mp.Generated(ps[c].e[f]);
                    for (TopTools_ListIteratorOfListOfShape g2(G2); g2.More(); g2.Next())
                        if (g2.Value().ShapeType() == TopAbs_FACE && BRep_Tool::IsClosed(E, TopoDS::Face(g2.Value()))) seam = true;
                }
                if (seam) continue;
                int r1 = prev < n ? side[c][prev] : -1, r2 = next < n ? side[c][next] : -1;
                int r = add_rec(b, K_LATERAL_EDGE | flag, op, r1 >= 0 ? OCS_REF_REC : OCS_REF_NONE, r1, r2 >= 0 ? OCS_REF_REC : OCS_REF_NONE, r2);
                b.nm.Bind(E, r); lat.push_back(r);
                break;
            }
        }
    }
    for (size_t c = 0; c < ps.size(); c++)
        for (size_t i = 0; i < ps[c].e.size(); i++) {
            TopoDS_Shape L = flip ? mp.FirstShape(ps[c].e[i]) : mp.LastShape(ps[c].e[i]);
            if (!L.IsNull()) { int r = add_rec(b, (ps[c].pc[i] >= 0 ? 5u : (uint32_t)K_CAP_EDGE_END) | flag, op, OCS_REF_ENT, ps[c].ent[i]); b.nm.Bind(L, r); endc.push_back(r); }
        }
    for (size_t c = 0; c < ps.size(); c++)
        for (size_t i = 0; i < ps[c].e.size(); i++) {
            TopoDS_Shape S0 = flip ? mp.LastShape(ps[c].e[i]) : mp.FirstShape(ps[c].e[i]);
            if (!S0.IsNull()) { /* a spline's profile edge: kind 2, ref2 = its number (FUN_180038be0: FUN_180050bd0(edge i, 2, op, entity, i)) */
                int pc = ps[c].pc[i], r = pc > 0 ? add_rec(b, 2 | flag, op, OCS_REF_ENT, ps[c].ent[i], OCS_REF_VAL, pc) : add_rec(b, (pc == 0 ? 2u : (uint32_t)K_CAP_EDGE_START) | flag, op, OCS_REF_ENT, ps[c].ent[i]); b.nm.Bind(S0, r); startc.push_back(r); }
        }
    int f0 = add_rec(b, K_CAP_FACE | flag, op), f1 = add_rec(b, K_CAP_FACE | flag, op);
    b.nm.Bind(mp.FirstShape(), f0); b.nm.Bind(mp.LastShape(), f1);
    t.edges = lat; t.edges.insert(t.edges.end(), endc.begin(), endc.end()); t.edges.insert(t.edges.end(), startc.begin(), startc.end());
    t.faces = sidef; t.faces.push_back(f0); t.faces.push_back(f1);
}

/* sld-names2 (formats/surface_selection.md 7.11): a Revolve's names - FUN_180039730 mode 1 (ps_swing_sheet, decomp/solid_history/h12_cut_tracking.c
   l.1351-1910): PK_BODY_spin gives per profile edge its swept face; a profile edge named 1 (a chain entity, the sheet's start edge) is renamed 7 and
   its face named 0x22, both ref1 = the entity (2 -> 8 / 0x23, 3 -> 9 / 0x24, 0x10 -> 0x11 / 0x2c: profile kinds this port does not make). A full
   turn deletes the profile edges (PK_TOPOL_delete_redundant: here they are OpenCASCADE's seams, no name). Then each swept face's edges with no
   name yet get 0x8000014 = refs its two faces (the vertex arcs). A partial turn: the profile edge 0's other face (the start cap) is named 0x35,
   and the end of the turn carries the sheet's names (edges 1, face 0x38: measured). Every face / edge still without a name gets
   FUN_1802656b0's 0x34 / 0. An edge or face on the axis (no swept face) has none. */
void name_revol(OcsBody &b, BRepPrimAPI_MakeRevol &mr, const TopoDS_Shape &res, const std::vector<Prof> &ps, bool full, int op, uint32_t flag, Tool &t) {
    TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(res, TopAbs_FACE, rf); TopExp::MapShapes(res, TopAbs_EDGE, re);
    TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(res, TopAbs_EDGE, TopAbs_FACE, ef);
    std::vector<TopoDS_Face> swept; std::vector<int> sweptr, ed, fa;
    TopoDS_Shape cap0 = full ? TopoDS_Shape() : mr.FirstShape();
    for (size_t c = 0; c < ps.size(); c++)
        for (size_t i = 0; i < ps[c].e.size(); i++) {
            TopTools_ListOfShape G = mr.Generated(ps[c].e[i]);
            TopoDS_Shape fc;
            for (TopTools_ListIteratorOfListOfShape it(G); it.More() && fc.IsNull(); it.Next())
                if (it.Value().ShapeType() == TopAbs_FACE && rf.Contains(it.Value())) fc = it.Value();
            if (fc.IsNull()) {   /* ours: OpenCASCADE's history misses the faces next to an edge on the axis - the face (not the start cap, not named
                                    yet) through the profile edge's midpoint */
                BRepAdaptor_Curve ac(ps[c].e[i]); gp_Pnt mid = ac.Value((ac.FirstParameter() + ac.LastParameter()) / 2);
                TopoDS_Vertex mv = BRepBuilderAPI_MakeVertex(mid); int nhit = 0; TopoDS_Shape hit;
                for (int k = 1; k <= rf.Extent(); k++) {
                    if (b.nm.IsBound(rf(k)) || (!cap0.IsNull() && rf(k).IsSame(cap0))) continue;
                    BRepExtrema_DistShapeShape dd(rf(k), mv); if (dd.IsDone() && dd.Value() < 1e-6) { hit = rf(k); nhit++; }
                }
                if (nhit == 1) fc = hit;
            }
            if (fc.IsNull() || b.nm.IsBound(fc)) continue;
            int r = add_rec(b, 0x22 | flag, op, OCS_REF_ENT, ps[c].ent[i]); b.nm.Bind(fc, r); fa.push_back(r);
            swept.push_back(TopoDS::Face(fc)); sweptr.push_back(r);
        }
    if (!full) {
        TopoDS_Shape s0 = mr.FirstShape();   /* the sheet face = the start cap */
        for (TopExp_Explorer x(s0, TopAbs_FACE); x.More(); x.Next()) if (rf.Contains(x.Current()) && !b.nm.IsBound(x.Current())) { int r = add_rec(b, 0x35 | flag, op); b.nm.Bind(x.Current(), r); fa.push_back(r); }
        for (size_t c = 0; c < ps.size(); c++)
            for (size_t i = 0; i < ps[c].e.size(); i++) {
                TopoDS_Shape E = mr.FirstShape(ps[c].e[i]);
                if (E.IsNull() || !re.Contains(E) || b.nm.IsBound(E) || BRep_Tool::Degenerated(TopoDS::Edge(E))) continue;
                TopTools_ListOfShape G = mr.Generated(ps[c].e[i]); bool has = false;
                for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next()) if (it.Value().ShapeType() == TopAbs_FACE && rf.Contains(it.Value())) has = true;
                if (!has) continue;                  /* an edge on the axis: no swept face (FUN_180050bd0 on a null tag) */
                int r = add_rec(b, 0x7 | flag, op, OCS_REF_ENT, ps[c].ent[i]); b.nm.Bind(E, r); ed.push_back(r);
                /* the profile's copy at the end of the turn keeps the sheet's own names (Parasolid copies the attributes to the spin's end): the
                   entity's edge 1 there, the face 0x38 - measured on the corpus' partial revolves (CURVE 5 AXIS, TOOL AXIS CONTROL: 8 x 1 + 0x38) */
                TopoDS_Shape L = mr.LastShape(ps[c].e[i]);
                if (!L.IsNull() && re.Contains(L) && !b.nm.IsBound(L) && !BRep_Tool::Degenerated(TopoDS::Edge(L))) { int q = add_rec(b, K_CAP_EDGE_START | flag, op, OCS_REF_ENT, ps[c].ent[i]); b.nm.Bind(L, q); ed.push_back(q); }
            }
        TopoDS_Shape s1 = mr.LastShape();
        for (TopExp_Explorer x(s1, TopAbs_FACE); x.More(); x.Next()) if (rf.Contains(x.Current()) && !b.nm.IsBound(x.Current())) { int r = add_rec(b, K_CAP_FACE | flag, op); b.nm.Bind(x.Current(), r); fa.push_back(r); }
    }
    /* FUN_1802656b0's unnamed faces first (the 0x14 refs are resolved after it, FUN_180265240) */
    for (int i = 1; i <= rf.Extent(); i++) if (!b.nm.IsBound(rf(i))) { int r = add_rec(b, K_UNNAMED_FACE | flag, op); b.nm.Bind(rf(i), r); fa.push_back(r); }
    for (size_t k = 0; k < swept.size(); k++)
        for (TopExp_Explorer x(swept[k], TopAbs_EDGE); x.More(); x.Next()) {
            const TopoDS_Edge &E = TopoDS::Edge(x.Current());
            if (b.nm.IsBound(E) || BRep_Tool::Degenerated(E) || BRep_Tool::IsClosed(E, swept[k]) || !ef.Contains(E)) continue;
            const TopTools_ListOfShape &L = ef.FindFromKey(E); std::vector<int> fr;
            for (TopTools_ListIteratorOfListOfShape it(L); it.More(); it.Next()) { int r = rec_of(b, it.Value()); if (r >= 0 && (fr.empty() || fr[0] != r)) fr.push_back(r); }
            int r = add_rec(b, 0x14 | flag, op, fr.size() > 0 ? OCS_REF_REC : OCS_REF_NONE, fr.size() > 0 ? fr[0] : 0, fr.size() > 1 ? OCS_REF_REC : OCS_REF_NONE, fr.size() > 1 ? fr[1] : 0);
            b.nm.Bind(E, r); ed.push_back(r);
        }
    for (int i = 1; i <= re.Extent(); i++) {
        const TopoDS_Edge &E = TopoDS::Edge(re(i));
        if (b.nm.IsBound(E) || BRep_Tool::Degenerated(E)) continue;
        bool seam = on_seam(E, ef);
        if (seam) continue;
        int r = add_rec(b, 0 | flag, op); b.nm.Bind(E, r); ed.push_back(r);
    }
    t.edges = ed; t.faces = fa;
}

/* SPE-4 (formats/solid_history.md 10.8): a profile line nearly parallel / perpendicular to the revolve axis. OpenCASCADE's BRepSweep_Rotation
   takes such a line for an exact cylinder / plane (measured: a line 2 long whose ends differ by 5.5e-4 in radius gives Geom_CylindricalSurface
   with edge tolerance 8.2e-4; 1e-3 gives a cone) and widens the edge tolerances to cover the gap. Parasolid's spin keeps the cone: the stored XT
   of CAMSHAFT.mcam has CONE faces with sin_half_angle 2.6e-7 .. 4.6e-4 where the replay had CYLINDERs, WORM GEAR .mcam sld_163 9.6e-6 .. 2.8e-4
   (tools: viewer/occt/xt_extract.py + tools/xt_parse.py). The XT writer writes edges accurate (formats/occt_xt.md 2), so those faces' circles were
   written up to 5.4e-4 in off their surface and the reader refused the part.
   Ours (the OCCT side): such a line is revolved as a degree-1 B-spline with arc-length parameter (OCCT then makes a Geom_SurfaceOfRevolution,
   exact), and the face's surface is replaced by the cone with the same parametrisation (u the turn, v the line's arc length: the pcurves stay
   valid, shifted only by the reference point's parameter). RES = Parasolid's linear resolution (BODY.res_linear 1e-8 m, formats/occt_xt.md 2) in
   model units: a line whose ends differ by less is left to OpenCASCADE. */
static bool revol_line_misfit(const TopoDS_Edge &e, const gp_Ax1 &ax, const TopoDS_Shape &gen, double res) {
    BRepAdaptor_Curve ac(e); if (ac.GetType() != GeomAbs_Line) return false;
    TopoDS_Face F; for (TopExp_Explorer x(gen, TopAbs_FACE); x.More() && F.IsNull(); x.Next()) F = TopoDS::Face(x.Current());
    if (F.IsNull()) return false;
    BRepAdaptor_Surface su(F, Standard_False);
    gp_Pnt a = ac.Value(ac.FirstParameter()), b = ac.Value(ac.LastParameter()); gp_Lin L(ax);
    double ra = L.Distance(a), rb = L.Distance(b), ha = gp_Vec(ax.Location(), a).Dot(gp_Vec(ax.Direction())), hb = gp_Vec(ax.Location(), b).Dot(gp_Vec(ax.Direction()));
    if (su.GetType() == GeomAbs_Cylinder) return std::abs(ra - rb) > res;
    if (su.GetType() == GeomAbs_Plane) return std::abs(ha - hb) > res;
    return false;
}
/* the B-spline line of E (start vertex -> end vertex reordered so its direction has a positive component along AXD): an edge with the same
   vertices; *flip = the new edge runs the other way */
static TopoDS_Edge revol_bline(const TopoDS_Edge &E, const gp_Dir &axd, bool *flip) {
    TopoDS_Edge e = TopoDS::Edge(E.Oriented(TopAbs_FORWARD)); TopoDS_Vertex v1, v2; TopExp::Vertices(e, v1, v2);
    gp_Pnt p1 = BRep_Tool::Pnt(v1), p2 = BRep_Tool::Pnt(v2);
    *flip = gp_Vec(p1, p2).Dot(gp_Vec(axd)) < 0;
    if (*flip) { std::swap(v1, v2); std::swap(p1, p2); }
    double len = p1.Distance(p2);
    TColgp_Array1OfPnt P(1, 2); P(1) = p1; P(2) = p2; TColStd_Array1OfReal K(1, 2); K(1) = 0; K(2) = len; TColStd_Array1OfInteger M(1, 2); M(1) = 2; M(2) = 2;
    Handle(Geom_BSplineCurve) c = new Geom_BSplineCurve(P, K, M, 1);
    TopoDS_Edge n = BRepBuilderAPI_MakeEdge(Handle(Geom_Curve)(c), TopoDS::Vertex(v1.Oriented(TopAbs_FORWARD)), TopoDS::Vertex(v2.Oriented(TopAbs_REVERSED)));
    return n;
}
/* face F on a Geom_SurfaceOfRevolution of a degree-1 B-spline (revol_bline): its surface replaced by the exact cone with the same (u, v) up to a
   v shift; 0 = left as it is (not such a surface, or the cone does not reproduce it) */
static bool revol_cone_face(const TopoDS_Face &F) {
    TopLoc_Location loc; Handle(Geom_Surface) s = BRep_Tool::Surface(F, loc);
    Handle(Geom_SurfaceOfRevolution) sr = Handle(Geom_SurfaceOfRevolution)::DownCast(s);
    if (sr.IsNull()) return false;
    Handle(Geom_Curve) bcv = sr->BasisCurve(); while (auto tc = Handle(Geom_TrimmedCurve)::DownCast(bcv)) bcv = tc->BasisCurve();
    Handle(Geom_BSplineCurve) bc = Handle(Geom_BSplineCurve)::DownCast(bcv);
    if (bc.IsNull() || bc->Degree() != 1 || bc->NbPoles() != 2 || bc->IsRational()) return false;
    gp_Ax1 ax = sr->Axis(); gp_Dir Z = ax.Direction(); gp_Lin AL(ax);
    gp_Pnt pa = bc->Pole(1), pb = bc->Pole(2); double t0 = bc->FirstParameter(); double len = pa.Distance(pb); if (len <= 0) return false;
    gp_Vec Lv(pa, pb); Lv /= len;
    double cz = Lv.Dot(gp_Vec(Z)); if (!(cz > 0)) return false;
    gp_Pnt q = pa; double tq = t0; if (AL.Distance(pa) < AL.Distance(pb) * 1e-9) { q = pb; tq = t0 + len; }   /* the reference point off the axis */
    gp_Pnt O = ElCLib::Value(ElCLib::Parameter(AL, q), AL); double R = O.Distance(q); if (R <= 0) return false;
    gp_Dir X(gp_Vec(O, q)); double sx = Lv.Dot(gp_Vec(X));
    if (std::abs(Lv.Dot(gp_Vec(Z.Crossed(X)))) > 1e-12) return false;   /* a line skew to the axis: a hyperboloid */
    double ang = std::atan2(sx, cz); if (std::abs(ang) < 1e-15 || std::abs(ang) >= M_PI / 2) return false;
    Handle(Geom_ConicalSurface) co = new Geom_ConicalSurface(gp_Ax3(O, Z, X), ang, R);
    double dv = -tq;                                 /* cone v = line parameter - tq */
    double u0, u1, v0, v1; BRepTools::UVBounds(F, u0, u1, v0, v1);
    for (int i = 0; i <= 4; i++) for (int j = 0; j <= 4; j++) {
        double u = u0 + (u1 - u0) * i / 4, v = v0 + (v1 - v0) * j / 4;
        if (co->Value(u, v + dv).Distance(sr->Value(u, v)) > 1e-9 * std::max(1.0, R + len)) return false;
    }
    /* the pcurves on the old surface, then the face's surface, then the pcurves (shifted by dv) on the new one */
    struct PC { TopoDS_Edge e; Handle(Geom2d_Curve) c1, c2; double f, l, tol; };
    std::vector<PC> pcs;
    for (TopExp_Explorer x(F, TopAbs_EDGE); x.More(); x.Next()) {
        TopoDS_Edge E = TopoDS::Edge(x.Current()); bool dup = false; for (auto &p : pcs) if (p.e.IsSame(E)) dup = true; if (dup) continue;
        PC p; p.e = E; p.tol = BRep_Tool::Tolerance(E);
        if (BRep_Tool::IsClosed(E, F)) {
            p.c1 = BRep_Tool::CurveOnSurface(TopoDS::Edge(E.Oriented(TopAbs_FORWARD)), F, p.f, p.l);
            p.c2 = BRep_Tool::CurveOnSurface(TopoDS::Edge(E.Oriented(TopAbs_REVERSED)), F, p.f, p.l);
        } else p.c1 = BRep_Tool::CurveOnSurface(E, F, p.f, p.l);
        if (p.c1.IsNull()) return false;
        pcs.push_back(p);
    }
    BRep_Builder B; B.UpdateFace(F, co, loc, BRep_Tool::Tolerance(F));
    for (auto &p : pcs) {
        Handle(Geom2d_Curve) a = Handle(Geom2d_Curve)::DownCast(p.c1->Translated(gp_Vec2d(0, dv)));
        if (p.c2.IsNull()) B.UpdateEdge(p.e, a, F, p.tol);
        else { Handle(Geom2d_Curve) b = Handle(Geom2d_Curve)::DownCast(p.c2->Translated(gp_Vec2d(0, dv)));
               B.UpdateEdge(TopoDS::Edge(p.e.Oriented(TopAbs_FORWARD)), a, b, F, p.tol); }
        B.Range(p.e, F, p.f, p.l);
    }
    return true;
}

/* 4.2: Cut + Through all distances from the target's box (extended by 1000e-5 metric / 39.37007874015748e-5 inch) projected on the
   direction, from every chain point: d1 = max(box max - point), d2 = max(point - box min); a result <= tol -> 1.0 */
void through_all(const TopoDS_Shape &target, const std::vector<Prof> &ps, const gp_Dir &d, int metric, double tol, double &d1, double &d2) {
    Bnd_Box bb; BRepBndLib::AddOptimal(target, bb, false, false);
    double x0, y0, z0, x1, y1, z1; bb.Get(x0, y0, z0, x1, y1, z1);
    double mg = metric ? 1000e-5 : 39.37007874015748e-5;
    x0 -= mg; y0 -= mg; z0 -= mg; x1 += mg; y1 += mg; z1 += mg;
    double hi = -1e300, lo = 1e300;
    for (int k = 0; k < 8; k++) { gp_XYZ c(k & 1 ? x1 : x0, k & 2 ? y1 : y0, k & 4 ? z1 : z0); double v = c.Dot(d.XYZ()); hi = std::max(hi, v); lo = std::min(lo, v); }
    d1 = -1e300; d2 = -1e300;
    for (auto &p : ps) for (auto &q : p.pts) { double v = q.XYZ().Dot(d.XYZ()); d1 = std::max(d1, hi - v); d2 = std::max(d2, v - lo); }
    if (d1 <= tol) d1 = 1.0;
    if (d2 <= tol) d2 = 1.0;
}

/* the 2D offset of a planar face's boundary (thin wall, extrude.md 4.6): sharp joins (this program's earlier cl_offset_join(.., 1) rule; the
   Parasolid thicken's corner treatment is NOT DECODED) */
bool offset_face(const TopoDS_Face &f, double d, TopoDS_Shape &out) {
    if (std::abs(d) < 1e-12) { out = f; return true; }
    BRepOffsetAPI_MakeOffset mo(f, GeomAbs_Intersection);
    mo.Perform(d);
    if (!mo.IsDone()) return false;
    TopoDS_Shape w = mo.Shape();
    /* the offset wires -> a face on the same plane */
    Handle(Geom_Surface) S = BRep_Tool::Surface(f);
    std::vector<TopoDS_Wire> ws; for (TopExp_Explorer x(w, TopAbs_WIRE); x.More(); x.Next()) ws.push_back(TopoDS::Wire(x.Current()));
    if (ws.empty()) return false;
    Handle(Geom_Plane) P = Handle(Geom_Plane)::DownCast(S); if (P.IsNull()) return false;
    gp_Ax3 pl = P->Position();
    /* the largest wire is the outer one */
    auto area = [&](const TopoDS_Wire &W) { BRepBuilderAPI_MakeFace m(P->Pln(), W, true); GProp_GProps g; BRepGProp::SurfaceProperties(m.Face(), g); return std::abs(g.Mass()); };
    std::sort(ws.begin(), ws.end(), [&](const TopoDS_Wire &a, const TopoDS_Wire &b) { return area(a) > area(b); });
    BRepBuilderAPI_MakeFace mf(P->Pln(), ws[0], true);
    for (size_t i = 1; i < ws.size(); i++) mf.Add(TopoDS::Wire(ws[i].Reversed()));
    if (!mf.IsDone()) return false;
    TopoDS_Face r = mf.Face();
    if (!BRepCheck_Analyzer(r).IsValid()) { mf = BRepBuilderAPI_MakeFace(P->Pln(), ws[0], true); for (size_t i = 1; i < ws.size(); i++) mf.Add(ws[i]); r = mf.Face(); }
    (void)pl;
    out = r; return BRepCheck_Analyzer(r).IsValid();
}

/* a draft on a swept half (4.3: ps_draft_extrude_faces -> PK_FACE_install_surfs_isocline on the swept side faces). Which way a positive
   angle tapers is NOT DECODED: this program's earlier rule is kept - with a > 0 the section grows with the distance from the chain plane
   (solid25.c group_tool: offset t x h, t = tan(angle)). Neutral plane = the chain plane, pull direction = the half's sweep direction.
   OCCT's sign (BRepOffsetAPI_DraftAngle::Add): measured by tools/tests/sld_kernel_test.cpp (draft cases). */
#ifndef OCS_DRAFT_SIGN
#define OCS_DRAFT_SIGN (-1)
#endif
bool draft_half(TopoDS_Shape &s, const gp_Pnt &o, const gp_Dir &dv, double a) {
    if (std::abs(a) < 1e-12) return true;
    gp_Pln neutral(gp_Ax3(o, dv));
    BRepOffsetAPI_DraftAngle da(s);
    for (TopExp_Explorer x(s, TopAbs_FACE); x.More(); x.Next()) {
        const TopoDS_Face &F = TopoDS::Face(x.Current());
        BRepAdaptor_Surface su(F);
        if (su.GetType() == GeomAbs_Plane && std::abs(su.Plane().Axis().Direction().Dot(dv)) > 1 - 1e-9) continue;   /* the caps */
        da.Add(F, dv, OCS_DRAFT_SIGN * a, neutral);
        if (!da.AddDone()) return false;
    }
    da.Build();
    if (!da.IsDone()) return false;
    s = da.Shape();
    return true;
}

/* the band of an open chain for a thin wall (4.6; this program's earlier rule, solid25.c open_band: Direction 1 thickness on the left of
   the path, Direction 2 on the right, square ends; sharp joins = the offset curves extended to their intersection). The path runs as
   feat_groups orders it: reversed when (chain direction) x (first entity traversed reversed ? -1 : 1) > 0 (ps_sweep_wire + FUN_180097650,
   decomp/mcgeomsld_draft_sweep.c: Direction 1 goes to the side away from v = d x t). Lines and arcs are offset exactly. */
struct OSeg { int type; gp_Pnt2d a, b; gp_Pnt2d c; double r = 0; bool ccw = false; };   /* in path order; arc: centre, radius, travel about +Z */
static gp_Vec2d tan_at(const OSeg &s, bool end) {
    if (s.type == 1) { gp_Vec2d v(s.a, s.b); return v.Magnitude() > 0 ? v.Normalized() : gp_Vec2d(1, 0); }
    gp_Pnt2d p = end ? s.b : s.a; gp_Vec2d rv(s.c, p); gp_Vec2d t(-rv.Y(), rv.X()); if (!s.ccw) t.Reverse(); return t.Normalized();
}
/* the offset of segment s by w to the left (w < 0: right) as a 2D curve through its two offset end points */
static bool off_seg(const OSeg &s, double w, Handle(Geom2d_Curve) &C, gp_Pnt2d &p0, gp_Pnt2d &p1) {
    gp_Vec2d t0 = tan_at(s, false), t1 = tan_at(s, true);
    gp_Vec2d n0(-t0.Y(), t0.X()), n1(-t1.Y(), t1.X());
    p0 = s.a.Translated(n0 * w); p1 = s.b.Translated(n1 * w);
    if (s.type == 1) { C = new Geom2d_Line(p0, gp_Dir2d(t0)); return true; }
    double r = s.ccw ? s.r - w : s.r + w;                   /* left of a counter-clockwise arc = toward its centre */
    if (r <= 1e-9) return false;
    C = new Geom2d_Circle(gp_Ax2d(s.c, gp_Dir2d(1, 0)), r);
    return true;
}
/* the joint of two consecutive offset curves near q: the intersection nearest q (sharp join), or q when they meet there (tangent) */
static gp_Pnt2d join(const Handle(Geom2d_Curve) &A, const Handle(Geom2d_Curve) &B, const gp_Pnt2d &qa, const gp_Pnt2d &qb) {
    if (qa.Distance(qb) < 1e-9) return qa;
    Geom2dAPI_InterCurveCurve ic(A, B, 1e-9);
    gp_Pnt2d best = qa; double bd = 1e300; gp_Pnt2d mid((qa.XY() + qb.XY()) / 2);
    for (int i = 1; i <= ic.NbPoints(); i++) { double dd = ic.Point(i).Distance(mid); if (dd < bd) { bd = dd; best = ic.Point(i); } }
    return bd < 1e299 ? best : gp_Pnt2d((qa.XY() + qb.XY()) / 2);
}
static TopoDS_Edge edge2(const Handle(Geom2d_Curve) &C, const gp_Pnt2d &a, const gp_Pnt2d &b, int type, bool ccw_hint, double z, const OSeg &s) {
    gp_Pnt A(a.X(), a.Y(), z), B(b.X(), b.Y(), z);
    if (type == 1) return BRepBuilderAPI_MakeEdge(A, B);
    Handle(Geom2d_Circle) ci = Handle(Geom2d_Circle)::DownCast(C);
    gp_Ax2 ax(gp_Pnt(s.c.X(), s.c.Y(), z), gp_Dir(0, 0, ccw_hint ? 1 : -1), gp_Dir(1, 0, 0));
    return BRepBuilderAPI_MakeEdge(gp_Circ(ax, ci->Radius()), A, B);
}
bool open_band_face(const Prof &p, const OcsChain &c, double a, double b, double z, int flip, TopoDS_Face &face, std::string &err) {
    std::vector<OSeg> segs;
    for (int i = 0; i < c.n; i++) {
        const OcsSeg &s = c.s[i]; OSeg o; o.type = s.type;
        gp_Pnt s0 = BRep_Tool::Pnt(TopExp::FirstVertex(p.e[i], true)), s1 = BRep_Tool::Pnt(TopExp::LastVertex(p.e[i], true));
        gp_Pnt t0 = s.rev ? s1 : s0, t1 = s.rev ? s0 : s1;
        o.a = gp_Pnt2d(t0.X(), t0.Y()); o.b = gp_Pnt2d(t1.X(), t1.Y());
        if (s.type == 2) { o.c = gp_Pnt2d(s.c[0], s.c[1]); o.r = s.r; o.ccw = (s.ax[2] > 0) != (s.rev != 0); }
        segs.push_back(o);
    }
    if (flip) {                                            /* the path reversed */
        std::reverse(segs.begin(), segs.end());
        for (auto &o : segs) { std::swap(o.a, o.b); o.ccw = !o.ccw; }
    }
    size_t n = segs.size();
    std::vector<Handle(Geom2d_Curve)> L(n), R(n); std::vector<gp_Pnt2d> l0(n), l1(n), r0(n), r1(n);
    for (size_t i = 0; i < n; i++)
        if (!off_seg(segs[i], a, L[i], l0[i], l1[i]) || !off_seg(segs[i], -b, R[i], r0[i], r1[i])) { err = "thin wall: an arc offset to radius 0"; return false; }
    std::vector<gp_Pnt2d> lj(n + 1), rj(n + 1);           /* the joints along each side */
    lj[0] = l0[0]; rj[0] = r0[0]; lj[n] = l1[n - 1]; rj[n] = r1[n - 1];
    for (size_t i = 1; i < n; i++) { lj[i] = join(L[i - 1], L[i], l1[i - 1], l0[i]); rj[i] = join(R[i - 1], R[i], r1[i - 1], r0[i]); }
    BRepBuilderAPI_MakeWire mw;
    try {
        for (size_t i = 0; i < n; i++) if (lj[i].Distance(lj[i + 1]) > 1e-9) mw.Add(edge2(L[i], lj[i], lj[i + 1], segs[i].type, segs[i].ccw, z, segs[i]));
        if (lj[n].Distance(rj[n]) > 1e-9) mw.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(lj[n].X(), lj[n].Y(), z), gp_Pnt(rj[n].X(), rj[n].Y(), z)));
        for (size_t i = n; i-- > 0;) if (rj[i + 1].Distance(rj[i]) > 1e-9) mw.Add(edge2(R[i], rj[i + 1], rj[i], segs[i].type, !segs[i].ccw, z, segs[i]));
        if (rj[0].Distance(lj[0]) > 1e-9) mw.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(rj[0].X(), rj[0].Y(), z), gp_Pnt(lj[0].X(), lj[0].Y(), z)));
    } catch (...) { err = "thin wall band"; return false; }
    if (!mw.IsDone()) { err = "thin wall band not closed"; return false; }
    BRepBuilderAPI_MakeFace mf(gp_Pln(gp_Pnt(0, 0, z), gp_Dir(0, 0, 1)), mw.Wire(), true);
    if (!mf.IsDone()) { err = "thin wall band face"; return false; }
    face = mf.Face();
    if (!BRepCheck_Analyzer(face).IsValid()) { face.Reverse(); }
    if (!BRepCheck_Analyzer(face).IsValid()) { err = "thin wall band not valid (self-intersecting)"; return false; }
    return true;
}

/* ---------------------------------------------------------------- Solids > Sweep (formats/solid_sweep.md; sld_sweep_v8 0x18010f230 ->
   ps_analyse_sweep_chains 0x1800f6300, ps_flow_sheet_v8 0x1800f73a0): the path is taken entity by entity - a line sweeps the section by its
   vector (PK_BODY_sweep), an arc spins it about its circle's axis (PK_BODY_spin) - the section is first carried from where the path pierces
   its plane back to the path's start, and the pieces are united. */
struct PathSeg { Handle(Geom_Curve) C; int type; double a, b; gp_Ax1 ax; };   /* a / b: the curve parameter at the start / end of travel */
gp_Trsf path_motion(const PathSeg &s, double from, double to) {      /* the rigid motion that follows segment s from parameter `from` to `to` */
    gp_Trsf t;
    if (s.type == 1) t.SetTranslation(s.C->Value(from), s.C->Value(to));
    else t.SetRotation(s.ax, to - from);
    return t;
}
gp_Vec path_tangent(const PathSeg &s, double t) {
    gp_Pnt p; gp_Vec v; s.C->D1(t, p, v); if (s.b < s.a) v.Reverse(); v.Normalize(); return v;
}
/* the parameters where segment s meets the plane (n, o), ends included within tol */
std::vector<double> path_plane_hits(const PathSeg &s, const gp_Dir &n, const gp_Pnt &o, double tol) {
    std::vector<double> r; double lo = std::min(s.a, s.b), hi = std::max(s.a, s.b);
    if (s.type == 1) {
        double d0 = gp_Vec(o, s.C->Value(s.a)).Dot(gp_Vec(n)), d1 = gp_Vec(o, s.C->Value(s.b)).Dot(gp_Vec(n)), len = hi - lo;
        if (std::abs(d1 - d0) <= 1e-12) return r;                    /* parallel (a segment lying in the plane gives no point) */
        double u = d0 / (d0 - d1), eu = std::abs(d0) <= tol ? 0 : std::abs(d1) <= tol ? 1 : u;
        if (u >= -tol / len && u <= 1 + tol / len) r.push_back(s.a + (s.b - s.a) * u);
        else if (std::abs(d0) <= tol || std::abs(d1) <= tol) r.push_back(s.a + (s.b - s.a) * eu);
        return r;
    }
    Handle(Geom_Circle) ci = Handle(Geom_Circle)::DownCast(s.C);
    gp_Circ c = ci->Circ(); double R = c.Radius();
    double A = R * gp_Vec(c.XAxis().Direction()).Dot(gp_Vec(n)), B = R * gp_Vec(c.YAxis().Direction()).Dot(gp_Vec(n)), C = gp_Vec(o, c.Location()).Dot(gp_Vec(n));
    double M = std::hypot(A, B);
    if (M <= tol || std::abs(C) > M + tol) return r;
    double phi = std::atan2(B, A), q = std::acos(std::max(-1.0, std::min(1.0, -C / M))), et = tol / R;
    for (double t : { phi + q, phi - q }) {
        while (t < lo - et) t += 2 * M_PI;
        while (t > lo - et + 2 * M_PI) t -= 2 * M_PI;
        if (t <= hi + et) r.push_back(std::max(lo, std::min(hi, t)));
    }
    return r;
}
struct SweepPiece { TopoDS_Shape s; TopTools_DataMapOfShapeInteger nm; };      /* one path segment's body and its names (shape -> record) */
bool sweep_tool(const OcsChain &path, const TopoDS_Face &base, const gp_Dir &n, const gp_Pnt &o, double tol, TopoDS_Shape &out, int &eid, int &ecap,
                std::string &err, OcsBody &b, const std::vector<Prof> &prof, int op, uint32_t flag, Tool &t) {
    ecap = -1;
    std::vector<PathSeg> ps;
    for (int i = 0; i < path.n; i++) {
        const OcsSeg &s = path.s[i]; PathSeg q; double f, l;
        q.C = seg_curve(s, f, l);
        if (q.C.IsNull()) { eid = 243; err = "Problem in path curves"; return false; }
        q.type = s.type; q.a = s.rev ? l : f; q.b = s.rev ? f : l;
        if (s.type == 2) q.ax = Handle(Geom_Circle)::DownCast(q.C)->Circ().Axis();
        ps.push_back(q);
    }
    if (ps.empty()) { eid = 243; err = "Problem in path curves"; return false; }
    for (size_t i = path.closed ? 0 : 1; i < ps.size(); i++) {        /* neighbours (a closed path: the last and first too) within 5 degrees */
        const PathSeg &p = ps[(i + ps.size() - 1) % ps.size()];
        if (path_tangent(p, p.b).Angle(path_tangent(ps[i], ps[i].a)) > 5 * M_PI / 180) { eid = 659; err = "Path curve is not smooth within 5 degrees"; return false; }
    }
    Bnd_Box bx; BRepBndLib::AddOptimal(base, bx, Standard_False, Standard_False);
    double x0, y0, z0, x1, y1, z1; bx.Get(x0, y0, z0, x1, y1, z1);
    gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    int ks = -1; double ts = 0, best = 0;                                /* the pierce point nearest the section's box centre */
    for (size_t i = 0; i < ps.size(); i++)
        for (double t : path_plane_hits(ps[i], n, o, tol)) {
            double d = ps[i].C->Value(t).Distance(mid);
            if (ks < 0 || d < best - 1e-12) { ks = (int)i; ts = t; best = d; }
        }
    if (ks < 0) { eid = 660; err = "Section plane does not intersect path curve"; return false; }
    gp_Trsf T = path_motion(ps[ks], ts, ps[ks].a);                     /* FUN_1800f5860: back along the path to its start */
    for (int j = ks - 1; j >= 0; j--) T.PreMultiply(path_motion(ps[j], ps[j].b, ps[j].a));
    /* one segment and a closed path: two halves (ps_analyse_sweep_chains' end: CRTRCU from the start to the middle parameter, and on to the end) */
    if (ps.size() == 1 && path.closed) { PathSeg h = ps[0]; h.b = (ps[0].a + ps[0].b) / 2; ps[0].a = h.b; ps.insert(ps.begin(), h); }
    BRepBuilderAPI_Transform t0(base, T, Standard_True); TopoDS_Shape cur = t0.Shape(), all;
    struct SE { TopoDS_Edge e; int ent, pc; }; std::vector<SE> se;      /* the section's edges where the sweep stands */
    for (auto &q : prof) { for (size_t i = 0; i < q.e.size(); i++) se.push_back({ TopoDS::Edge(t0.ModifiedShape(q.e[i])), q.ent[i], q.pc[i] }); }
    std::vector<SweepPiece> pc; bool named = true; std::string why;
    eid = 250; err = "Problem creating swept surface";
    for (size_t i = 0; i < ps.size(); i++) {
        const PathSeg &s = ps[i]; pc.emplace_back(); SweepPiece &P = pc.back(); std::unique_ptr<BRepPrimAPI_MakePrism> mp; std::unique_ptr<BRepPrimAPI_MakeRevol> mr; TopoDS_Shape first, last;
        if (s.type == 1) mp.reset(new BRepPrimAPI_MakePrism(cur, gp_Vec(s.C->Value(s.a), s.C->Value(s.b))));
        else { double ang = s.b - s.a; gp_Ax1 ax = ang < 0 ? s.ax.Reversed() : s.ax; mr.reset(new BRepPrimAPI_MakeRevol(cur, ax, std::abs(ang))); }
        BRepPrimAPI_MakeSweep *mk = mp ? (BRepPrimAPI_MakeSweep *)mp.get() : mr.get();
        if (!mk->IsDone() || mk->Shape().IsNull()) return false;
        TopoDS_Shape piece = mk->Shape(); if (!BRepCheck_Analyzer(piece).IsValid()) return false;
        double v = volume_of(piece);
        if (std::abs(v) <= 1e-12) return false;                      /* e.g. a path running in the section's plane */
        first = mk->FirstShape(); last = mk->LastShape();
        /* the names (FUN_1800fa300, after PK_BODY_sweep / _spin): per section edge its copy at the segment's end 0xa (a NURBS curve's 0xb, 0x10's 0xc) and its
           side face 0x25 (0x26, 0x27), ref1 = the chain entity; the section keeps its own (the sheet's edges 1 / 2, face 0x38; a later segment's: the
           end cap it starts from, 0xa / 0x36); each edge with no name 0x8000015, refs = its two faces; then the end cap 0x36 */
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(piece, TopAbs_EDGE, TopAbs_FACE, ef);
        auto put = [&](const TopoDS_Shape &x, int r) { if (!x.IsNull() && !P.nm.IsBound(x)) P.nm.Bind(x, r); };
        std::vector<SE> ne;
        for (auto &q : se) {
            TopoDS_Shape L = mp ? mp->LastShape(q.e) : mr->LastShape(q.e), F0 = mp ? mp->FirstShape(q.e) : mr->FirstShape(q.e), fc; if (L.IsNull() || F0.IsNull()) { named = false; why = "a Sweep: a section edge without a swept copy"; continue; }
            TopTools_ListOfShape G = mk->Generated(q.e); for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next()) if (it.Value().ShapeType() == TopAbs_FACE) fc = it.Value();
            if (fc.IsNull()) { named = false; why = "a Sweep: a section edge without a side face"; continue; }
            bool sp = q.pc >= 0;
            put(fc, add_rec(b, (sp ? 0x26u : 0x25u) | flag, op, OCS_REF_ENT, q.ent));
            put(L, add_rec(b, (sp ? 0xbu : 0xau) | flag, op, OCS_REF_ENT, q.ent));
            put(F0, i ? add_rec(b, (sp ? 0xbu : 0xau) | flag, op, OCS_REF_ENT, q.ent) : q.pc > 0 ? add_rec(b, 2 | flag, op, OCS_REF_ENT, q.ent, OCS_REF_VAL, q.pc) : add_rec(b, (sp ? 2u : (uint32_t)K_CAP_EDGE_START) | flag, op, OCS_REF_ENT, q.ent));
            ne.push_back({ TopoDS::Edge(L), q.ent, q.pc });
        }
        for (TopExp_Explorer x(first, TopAbs_FACE); x.More(); x.Next()) put(x.Current(), add_rec(b, (i ? 0x36u : (uint32_t)K_CAP_FACE) | flag, op));
        for (TopExp_Explorer x(last, TopAbs_FACE); x.More(); x.Next()) put(x.Current(), add_rec(b, 0x36 | flag, op));
        if (v < 0) piece.Reverse();
        for (int k = 1; k <= ef.Extent(); k++) {
            const TopoDS_Edge &E = TopoDS::Edge(ef.FindKey(k)); if (P.nm.IsBound(E) || BRep_Tool::Degenerated(E) || on_seam(E, ef)) continue;
            int r[2] = { -1, -1 }, nr = 0; for (TopTools_ListIteratorOfListOfShape it(ef(k)); it.More() && nr < 2; it.Next()) if (P.nm.IsBound(it.Value())) r[nr++] = P.nm.Find(it.Value());
            if (nr < 2) { named = false; why = "a Sweep: an edge between faces without a name"; continue; }
            put(E, add_rec(b, 0x15 | flag, op, OCS_REF_REC, r[0], OCS_REF_REC, r[1]));
        }
        P.s = piece; cur = last; se = ne;
    }
    if (pc.size() == 1) { all = pc[0].s; for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(pc[0].nm); it.More(); it.Next()) b.nm.Bind(it.Key(), it.Value()); }
    else {
        /* PK_BODY_unite_bodies(the first piece, the others): the side faces of neighbouring pieces stay apart (only an edge with one face on both sides is
           deleted, PK_TOPOL_delete_redundant); an entity of two pieces keeps the later piece's
           record (measured: TUTORIAL 3's closed path stores 8 x 0xa and no 1, the ring where the last piece meets the section is the piece's end copy); what is left without a name: 0x8000015 */
        BRepAlgoAPI_Fuse fu; TopTools_ListOfShape A, B; A.Append(pc[0].s); for (size_t i = 1; i < pc.size(); i++) B.Append(pc[i].s);
        fu.SetArguments(A); fu.SetTools(B); fu.Build(); if (fu.HasErrors() || fu.Shape().IsNull()) return false;
        all = fu.Shape(); int ns = 0; TopoDS_Shape one; for (TopExp_Explorer x(all, TopAbs_SOLID); x.More(); x.Next()) { ns++; one = x.Current(); }
        if (ns != 1) return false;
        all = one;
        TopTools_IndexedMapOfShape rm; TopExp::MapShapes(all, TopAbs_FACE, rm); TopExp::MapShapes(all, TopAbs_EDGE, rm);
        for (auto &P : pc) for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(P.nm); it.More(); it.Next()) {
            if (fu.IsDeleted(it.Key())) continue;
            TopTools_ListOfShape M = fu.Modified(it.Key()); if (M.IsEmpty()) M.Append(it.Key()); int nimg = 0;
            for (TopTools_ListIteratorOfListOfShape q(M); q.More(); q.Next()) if (rm.Contains(q.Value())) { nimg++; if (b.nm.IsBound(q.Value())) b.nm.UnBind(q.Value()); b.nm.Bind(q.Value(), it.Value()); }
            if (nimg > 1) { named = false; why = "a Sweep: uniting the path's pieces splits an entity (not handled)"; }
        }
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(all, TopAbs_EDGE, TopAbs_FACE, ef);
        for (int k = 1; k <= ef.Extent(); k++) {
            const TopoDS_Edge &E = TopoDS::Edge(ef.FindKey(k)); if (b.nm.IsBound(E) || BRep_Tool::Degenerated(E) || on_seam(E, ef)) continue;
            int r[2] = { -1, -1 }, nr = 0; for (TopTools_ListIteratorOfListOfShape it(ef(k)); it.More() && nr < 2; it.Next()) if (b.nm.IsBound(it.Value())) r[nr++] = b.nm.Find(it.Value());
            if (nr < 2) { named = false; why = "a Sweep: a united edge between faces without a name"; continue; }
            b.nm.Bind(E, add_rec(b, 0x15 | flag, op, OCS_REF_REC, r[0], OCS_REF_REC, r[1]));
        }
        for (int i = 1; i <= rm.Extent(); i++) if (rm(i).ShapeType() == TopAbs_FACE && !b.nm.IsBound(rm(i))) { named = false; why = "a Sweep: a united face without a name"; }
    }
    if (all.IsNull() || !BRepCheck_Analyzer(all).IsValid() || volume_of(all) <= 1e-12) return false;
    /* the records of the body, edges then faces, by kind as the Extrude's (FUN_18004a8f0 gives Parasolid's own order: not known here) */
    { TopTools_IndexedMapOfShape em, fm; TopExp::MapShapes(all, TopAbs_EDGE, em); TopExp::MapShapes(all, TopAbs_FACE, fm);
      for (int i = 1; i <= em.Extent(); i++) if (b.nm.IsBound(em(i))) t.edges.push_back(b.nm.Find(em(i)));
      for (int i = 1; i <= fm.Extent(); i++) if (b.nm.IsBound(fm(i))) t.faces.push_back(b.nm.Find(fm(i)));
      auto by = [&](int x, int y) { uint32_t p = b.recs[x].kind & 0x7ffffff, q = b.recs[y].kind & 0x7ffffff; return p > q; };
      std::stable_sort(t.edges.begin(), t.edges.end(), by); std::stable_sort(t.faces.begin(), t.faces.end(), [&](int x, int y) { return by(y, x); }); }
    t.named = named; t.why = why;
    if (getenv("OCS_DEBUG")) { Bnd_Box bb; BRepBndLib::AddOptimal(all, bb, Standard_False, Standard_False); double q[6]; bb.Get(q[0], q[1], q[2], q[3], q[4], q[5]);
        fprintf(stderr, "sweep: %zu pieces, box %g %g %g - %g %g %g, volume %g\n", pc.size(), q[0], q[1], q[2], q[3], q[4], q[5], volume_of(all)); }
    eid = 0; err.clear(); out = all;
    return true;
}

/* ---------------------------------------------------------------- Solids > Loft (formats/solid_loft.md; sld_loft 0x18010b560 -> ps_loft_chains
   0x1800f7a00, FUN_1800f7fe0): each section chain becomes one B-curve (PK_CURVE_make_bcurve per entity, PK_BCURVE_combine) that keeps the chain's
   start point and direction, then one surface is lofted through them (ruled: between each pair) and the first and last sections are capped */
bool loft_tool(const OcsGroup &g, bool ruled, TopoDS_Shape &out, std::string &err) {
    BRepOffsetAPI_ThruSections ts(Standard_True, ruled ? Standard_True : Standard_False, 1e-6);
    ts.CheckCompatibility(Standard_False);                              /* no re-matching of start points: the chains as picked */
    for (int c = 0; c < g.nch; c++) {
        const OcsChain &ch = g.ch[c]; GeomConvert_CompCurveToBSplineCurve cc(Convert_TgtThetaOver2);
        for (int i = 0; i < ch.n; i++) {
            double f, l; Handle(Geom_Curve) C = seg_curve(ch.s[i], f, l);
            if (C.IsNull()) { err = "degenerate chain entity"; return false; }
            Handle(Geom_TrimmedCurve) t = new Geom_TrimmedCurve(C, f, l);
            Handle(Geom_BSplineCurve) b = GeomConvert::CurveToBSplineCurve(t, Convert_TgtThetaOver2);
            if (ch.s[i].rev) b->Reverse();
            if (!cc.Add(b, 0.01, Standard_True, Standard_True)) { err = "chain not connected"; return false; }
        }
        Handle(Geom_BSplineCurve) b = cc.BSplineCurve();
        TColStd_Array1OfReal k(1, b->NbKnots()); b->Knots(k); BSplCLib::Reparametrize(0.0, 1.0, k); b->SetKnots(k);
        BRepBuilderAPI_MakeEdge me(b); if (!me.IsDone()) { err = "section edge"; return false; }
        BRepBuilderAPI_MakeWire mw(me.Edge()); if (!mw.IsDone()) { err = "section wire"; return false; }
        ts.AddWire(mw.Wire());
    }
    ts.Build();
    if (!ts.IsDone()) { err = "loft failed"; return false; }
    TopoDS_Shape s = ts.Shape();
    if (s.IsNull() || !BRepCheck_Analyzer(s).IsValid()) { err = "loft surface not valid (twisted sections?)"; return false; }
    double v = volume_of(s);
    if (std::abs(v) <= 1e-9) { err = "empty loft"; return false; }
    if (v < 0) s.Reverse();
    out = s; return true;
}

/* the boolean BO's result R0 with Parasolid's merge of the topology it imprinted (named_boolean; the inputs IN = (names, shape), the first the
   target / blank, each its own body):
   SLD-N3 step 1 (formats/surface_selection.md 7.14): FUN_18003e630 runs PK_BODY_boolean_2 with option byte +0x20 = 1
       (decomp/solid_history/h13_boolean_naming.c l.162 local_118 = 1, both the body and the face branch) - [inferred from Parasolid's
       documented option order, no Parasolid header here: merge_imprinted = PK_LOGICAL_true], i.e. Parasolid removes the redundant topology the
       boolean imprinted. OpenCASCADE keeps it: here ShapeUpgrade_UnifySameDomain with its history (as ocs_boolean). The record a merged face /
       edge keeps: see the source choice below. Which redundant topology Parasolid merges is NOT DECODED (inside PK_BODY_boolean_2); here
       [inferred from the corpus' stored lists, a question for the user] only what the boolean made redundant: two faces (edges) are merged
       when they come from the two different bodies (a target face and a tool face) or are pieces of one input face (edge); faces (edges) of
       one body with different records stay apart (KeepShape on the edge (vertex) between them), as do faces / edges with no input record.
       MCAM_OCS_NO_UNIFY=1 turns it off for comparison. */
void merge_imprinted(const TopoDS_Shape &R0, BRepAlgoAPI_BooleanOperation &bo, const std::vector<std::pair<const TopTools_DataMapOfShapeInteger *, TopoDS_Shape>> &in,
                     TopoDS_Shape &R, Handle(BRepTools_History) &uh) {
    R = R0; uh.Nullify();
    const char *nu = getenv("MCAM_OCS_NO_UNIFY");
    if (nu && atoi(nu)) return;
    /* each R0 face / edge -> its input records (+1000000 x the input it came from) */
    std::map<int, std::set<long>> s0[2];
    TopTools_IndexedMapOfShape f0, e0; TopExp::MapShapes(R0, TopAbs_FACE, f0); TopExp::MapShapes(R0, TopAbs_EDGE, e0);
    auto pre = [&](const TopTools_DataMapOfShapeInteger &names, const TopoDS_Shape &sh, TopAbs_ShapeEnum ty, long body) {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(sh, ty, m); const TopTools_IndexedMapOfShape &rm = ty == TopAbs_FACE ? f0 : e0;
        for (int i = 1; i <= m.Extent(); i++) {
            const TopoDS_Shape &S = m(i); if (!names.IsBound(S) || bo.IsDeleted(S)) continue;
            long key = body * 1000000L + names.Find(S);
            TopTools_ListOfShape M = bo.Modified(S);
            if (M.IsEmpty()) { if (rm.Contains(S)) s0[ty == TopAbs_FACE ? 0 : 1][rm.FindIndex(S)].insert(key); continue; }
            for (TopTools_ListIteratorOfListOfShape it(M); it.More(); it.Next()) if (it.Value().ShapeType() == ty && rm.Contains(it.Value())) s0[ty == TopAbs_FACE ? 0 : 1][rm.FindIndex(it.Value())].insert(key);
        }
    };
    for (size_t k = 0; k < in.size(); k++) { pre(*in[k].first, in[k].second, TopAbs_EDGE, (long)k); pre(*in[k].first, in[k].second, TopAbs_FACE, (long)k); }
    /* may two sub-shapes with these sources merge: both named, and (different bodies or one record) */
    auto may = [&](const std::set<long> &a, const std::set<long> &b) {
        if (a.empty() || b.empty()) return false;
        for (long x : a) for (long y : b) if (x != y && x / 1000000L == y / 1000000L) return false;
        return true;
    };
    ShapeUpgrade_UnifySameDomain u(R0, Standard_True, Standard_True, Standard_False);
    TopTools_IndexedDataMapOfShapeListOfShape ef0, ve0; TopExp::MapShapesAndAncestors(R0, TopAbs_EDGE, TopAbs_FACE, ef0); TopExp::MapShapesAndAncestors(R0, TopAbs_VERTEX, TopAbs_EDGE, ve0);
    for (int i = 1; i <= ef0.Extent(); i++) {
        const TopTools_ListOfShape &L = ef0(i); if (L.Extent() != 2) continue;
        int a = f0.FindIndex(L.First()), b = f0.FindIndex(L.Last());
        if (!may(s0[0][a], s0[0][b])) u.KeepShape(ef0.FindKey(i));
    }
    for (int i = 1; i <= ve0.Extent(); i++) {
        TopTools_IndexedMapOfShape es; for (TopTools_ListIteratorOfListOfShape it(ve0(i)); it.More(); it.Next()) es.Add(it.Value());
        if (es.Extent() != 2) continue;
        if (!may(s0[1][e0.FindIndex(es(1))], s0[1][e0.FindIndex(es(2))])) u.KeepShape(ve0.FindKey(i));
    }
    u.Build();
    if (!u.Shape().IsNull() && BRepCheck_Analyzer(u.Shape()).IsValid()) { R = u.Shape(); uh = u.History(); }
    if (getenv("OCS_DEBUG")) { TopTools_IndexedMapOfShape a, b; TopExp::MapShapes(R0, TopAbs_FACE, a); TopExp::MapShapes(u.Shape(), TopAbs_FACE, b);
        fprintf(stderr, "merge_imprinted: faces %d -> %d, %s\n", a.Extent(), b.Extent(), uh.IsNull() ? "NOT USED (invalid or null)" : "used"); }
}

/* one group's tool body. Names follow ps_sweep_sheet for a plain sweep (Create / Cut / Boss, Distance / Through all, Reverse); Both
   directions, Draft and Thin wall make the body but their names are NOT DECODED (t.named = false). */
bool group_tool(OcsBody &b, const OcsGroup &g, const OcsParams &p, const TopoDS_Shape *target, double tol, int metric, int op, uint32_t flag,
                Tool &t, int &eid, int &ecap, std::string &err) {
    std::vector<Prof> ps(g.nch);
    for (int c = 0; c < g.nch; c++) if (!build_prof(g.ch[c], ps[c], err)) { eid = 337; ecap = 201; return false; }
    bool anyopen = false; for (auto &q : ps) if (!q.closed) anyopen = true;
    if (p.loft) {                                                           /* Solids > Loft: the group's chains are the sections */
        TopoDS_Shape lf;
        if (anyopen) { eid = 645; ecap = 201; err = "Operation requires closed chains"; return false; }
        if (g.nch < 2) { eid = 646; ecap = -1; err = "at least two contours are required"; return false; }
        if (!loft_tool(g, p.ruled != 0, lf, err)) { eid = 219; ecap = -1; return false; }
        t.s = lf; t.named = false; t.why = "a Loft (ps_loft_chains' face / edge names are not ported)";
        return true;
    }
    if (p.sweep && anyopen) { eid = 645; ecap = 201; err = "Operation requires closed chains"; return false; }   /* sld_sweep_v8: FUN_18000aef0, sld 645 */
    if (!p.thin && anyopen) { eid = 680; ecap = -1; return false; }        /* 4.5: sld 680, message_box_ok(0x2a8, -1, -1) */
    if (p.sweep) {                                                          /* Solids > Sweep: the section lies in the plane through its chain, normal g.dir */
        gp_Dir n(g.dir[0], g.dir[1], g.dir[2]); TopoDS_Face sec; TopoDS_Shape sw;
        if (!profile_face(ps, n, sec, err)) { eid = 657; ecap = -1; return false; }
        if (!p.path || p.path->n < 1) { eid = 243; ecap = -1; err = "no path chain"; return false; }
        if (!sweep_tool(*p.path, sec, n, ps[0].pts[0], tol, sw, eid, ecap, err, b, ps, op, flag, t)) return false;
        t.s = sw; return true;
    }
    gp_Dir d(g.dir[0], g.dir[1], g.dir[2]);
    if (p.reverse) d.Reverse();                                             /* 4.1: P+0x39 Reverse all */
    double d1 = p.rev ? 1.0 : p.dist, d2 = d1;
    if (!p.rev && p.type == 1 && p.method == 1 && target) through_all(*target, ps, d, metric, tol, d1, d2);
    if (d1 <= tol || (p.both && d2 <= tol)) { eid = 315; ecap = 201; return false; }   /* ps_sweep_sheet 0x13b */
    std::vector<Prof> closed_ps; std::vector<int> open_ix;
    for (int c = 0; c < g.nch; c++) { if (ps[c].closed) closed_ps.push_back(ps[c]); else open_ix.push_back(c); }
    TopoDS_Face base;
    if (!closed_ps.empty() && !profile_face(closed_ps, d, base, err, !p.rev && !p.thin && !p.draft)) { eid = p.thin ? 557 : 337; ecap = 201; return false; }
    gp_Pnt o = ps[0].pts[0];
    if (p.rev) {                                                            /* Solids > Revolve (sld_revolve 0x1800e8fc0 -> ps_swing_sheet -> FUN_180039730, formats/solid_revolve.md) */
        if (p.thin || anyopen) { eid = 682; ecap = -1; err = "Chains must be closed to revolve into a solid body."; return false; }   /* sld 682 (0x2aa); thin-wall revolve is not ported */
        gp_Pnt a(p.rax[0], p.rax[1], p.rax[2]), bpt(p.rax[3], p.rax[4], p.rax[5]);
        if (a.Distance(bpt) <= tol) { eid = 311; ecap = 201; err = "Invalid swing axis."; return false; }          /* sld 311 */
        double sw = (p.ra1 - p.ra0) * M_PI / 180.0;
        if (std::abs(sw) <= 1e-9) { eid = 310; ecap = 201; err = "Invalid swing angle."; return false; }            /* sld 310 */
        while (sw > 2 * M_PI + 1e-7) sw -= 2 * M_PI;                       /* FUN_180039730: the sweep brought into -(2 pi + tol) .. 2 pi + tol by whole turns (450 degrees = 90); a negative one stays negative */
        while (sw < -(2 * M_PI + 1e-7)) sw += 2 * M_PI;
        bool full = std::abs(std::abs(sw) - 2 * M_PI) < 1e-7;
        gp_Dir ad(gp_Vec(a, bpt)); gp_Ax1 ax(a, ad);
        /* the start angle (FUN_180039730: the spun body rotated by it afterwards) - here the profile is rotated first: the same body, and the
           spin's history stays on the profile's own edges */
        TopoDS_Face bf = base; std::vector<Prof> rps = ps;
        if (std::abs(p.ra0) > 1e-12) {
            gp_Trsf tr; tr.SetRotation(ax, p.ra0 * M_PI / 180.0);
            BRepBuilderAPI_Transform bt(base, tr, Standard_True); bf = TopoDS::Face(bt.Shape());
            for (auto &q : rps) for (auto &e : q.e) e = TopoDS::Edge(bt.ModifiedShape(e));
        }
        gp_Ax1 axu = full || sw >= 0 ? ax : ax.Reversed();
        std::unique_ptr<BRepPrimAPI_MakeRevol> mr(full ? new BRepPrimAPI_MakeRevol(bf, ax) : new BRepPrimAPI_MakeRevol(bf, axu, std::abs(sw)));
        TopoDS_Shape rv = mr->Shape();
        {   /* SPE-4: lines OpenCASCADE took for a cylinder / plane (revol_line_misfit) revolved again as B-spline lines, their faces made exact cones */
            double res = 1e-5 * (metric ? 1.0 : 1.0 / 25.4);   /* 1e-8 m in part units */
            std::vector<std::pair<int, int>> mis;
            if (!rv.IsNull()) for (size_t c = 0; c < rps.size(); c++) for (size_t i = 0; i < rps[c].e.size(); i++) {
                TopTools_ListOfShape G = mr->Generated(rps[c].e[i]); TopoDS_Compound cg; BRep_Builder bb; bb.MakeCompound(cg);
                for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next()) bb.Add(cg, it.Value());
                if (revol_line_misfit(rps[c].e[i], axu, cg, res)) mis.push_back({ (int)c, (int)i });
            }
            if (getenv("OCS_DEBUG")) fprintf(stderr, "revolve: %zu profile lines taken for cylinders / planes\n", mis.size());
            if (!mis.empty()) {
                BRepTools_ReShape rs; std::vector<TopoDS_Edge> ne;
                for (auto &m : mis) { bool flip = false; TopoDS_Edge n = revol_bline(rps[m.first].e[m.second], axu.Direction(), &flip);
                    rs.Replace(rps[m.first].e[m.second].Oriented(TopAbs_FORWARD), flip ? n.Reversed() : n); ne.push_back(n); }
                TopoDS_Face bf2 = TopoDS::Face(rs.Apply(bf)); std::vector<Prof> rps2 = rps;
                for (auto &q : rps2) for (auto &e : q.e) e = TopoDS::Edge(rs.Value(e));
                std::unique_ptr<BRepPrimAPI_MakeRevol> mr2(full ? new BRepPrimAPI_MakeRevol(bf2, ax) : new BRepPrimAPI_MakeRevol(bf2, axu, std::abs(sw)));
                TopoDS_Shape rv2 = mr2->IsDone() ? mr2->Shape() : TopoDS_Shape();
                bool ok = !rv2.IsNull();
                if (ok) for (auto &m : mis) {
                    TopTools_ListOfShape G = mr2->Generated(rps2[m.first].e[m.second]);
                    for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next()) if (it.Value().ShapeType() == TopAbs_FACE && !revol_cone_face(TopoDS::Face(it.Value()))) ok = false;
                }
                if (getenv("OCS_DEBUG")) fprintf(stderr, "revolve: cones %d valid %d\n", (int)ok, ok ? (int)BRepCheck_Analyzer(rv2).IsValid() : -1);
                if (ok && BRepCheck_Analyzer(rv2).IsValid()) { mr = std::move(mr2); rv = rv2; bf = bf2; rps = rps2; }
            }
        }
        if (rv.IsNull() || volume_of(rv) <= 1e-12) { eid = 557; ecap = 201; err = "the revolve is empty (a profile crossing the axis?)"; return false; }
        t.s = rv;
        bool plainprof = true; for (int c = 0; c < g.nch; c++) if (!ps[c].closed) plainprof = false;
        if (plainprof) name_revol(b, *mr, rv, rps, full, op, flag, t);
        else { t.named = false; t.why = "a Revolve of open chains"; }
        return true;
    }
    /* 4.3: the draft angle per half - P+0x44 Reverse (DraftOutward) negates it; the second half of Both uses Split ? P+0x44 : !P+0x44. The sign: with P+0x44 off the
       section narrows along the sweep, with it on it widens (settled 2026-11-26 against bodies Mastercam saved: tools/tests/sld_oracle_replay.sh; before that the two
       were the wrong way round) */
    double A = p.draft ? -p.draft_ang : 0;
    double a1 = p.draft_rev ? -A : A, a2 = (p.split ? p.draft_rev : !p.draft_rev) ? -A : A;
    bool plain = !p.thin && !p.both && std::abs(A) < 1e-12;
    if (plain) {                                                            /* the swept profile with Mastercam's names */
        BRepPrimAPI_MakePrism mp(base, gp_Vec(d) * d1, Standard_False, Standard_True);
        if (!mp.IsDone()) { eid = 557; ecap = 201; return false; }
        t.s = mp.Shape();
        name_prism(b, mp, ps, op, flag, t);
        return true;
    }
    if (!p.thin && !p.both && std::abs(A) >= 1e-12) {
        /* sld-names2 (formats/surface_selection.md 7.12): Draft (one direction, not thin). ps_draft_extrude_faces installs isocline surfaces on the swept
           side faces (PK_FACE_install_surfs_isocline, extrude.md 4.3): the faces / edges stay the prism's, so do their names - the 34 corpus Draft
           ops store a plain prism's names (e.g. CURVE 5 AXIS op 1, a Boss: n2 = 4 x 0x13 / 4 / 1 / 0x1f + 2 x 0x38). Here: the prism named by
           name_prism, then drafted (draft_half) and the names moved to the drafted faces / edges (BRepBuilderAPI_ModifyShape::ModifiedShape) */
        BRepPrimAPI_MakePrism mp(base, gp_Vec(d) * d1, Standard_False, Standard_True);
        if (!mp.IsDone()) { eid = 557; ecap = 201; return false; }
        TopoDS_Shape pr = mp.Shape();
        name_prism(b, mp, ps, op, flag, t);
        gp_Pln neutral(gp_Ax3(o, d));
        BRepOffsetAPI_DraftAngle da(pr);
        for (TopExp_Explorer x(pr, TopAbs_FACE); x.More(); x.Next()) {
            const TopoDS_Face &F = TopoDS::Face(x.Current());
            BRepAdaptor_Surface su(F);
            if (su.GetType() == GeomAbs_Plane && std::abs(su.Plane().Axis().Direction().Dot(d)) > 1 - 1e-9) continue;   /* the caps */
            da.Add(F, d, OCS_DRAFT_SIGN * a1, neutral);
            if (!da.AddDone()) { eid = 555; ecap = 201; return false; }
        }
        da.Build();
        if (!da.IsDone()) { eid = 555; ecap = 201; return false; }
        TopTools_IndexedMapOfShape old; TopExp::MapShapes(pr, TopAbs_FACE, old); TopExp::MapShapes(pr, TopAbs_EDGE, old);
        for (int i = 1; i <= old.Extent(); i++) {
            if (!b.nm.IsBound(old(i))) continue;
            int r = b.nm.Find(old(i)); TopoDS_Shape nw = da.ModifiedShape(old(i));
            b.nm.UnBind(old(i)); if (!nw.IsNull()) b.nm.Bind(nw, r);
        }
        t.s = da.Shape();
        return true;
    }
    if (!p.thin && p.both && std::abs(A) < 1e-12) {
        /* SLD-N3 (formats/surface_selection.md 7.16; replaces sld-names2's single prism, 7.12): Both directions without draft. Mastercam sweeps the
           profile sheet d1 and a copy of the sheet d2 the other way (ps_sweep_sheet twice: each names its own sweep - lateral 0x13, the far edges 4,
           side faces 0x1f, the sheet's edges keep their kind 1 - decomp/solid_history/h10_sweep_naming.c l.294-383) and unites them
           (ps_boolean_union, decomp/extrude/b2.c l.2478-2530; FUN_18003e630, merge of the imprinted topology as named_boolean, 7.14). The union
           leaves the far edges of both halves (4 x 2 per entity) and one side face / lateral edge per entity (the halves' coplanar ones merged, the
           first half's record kept), the start edges (1) and the sheets' caps inside: as stored in 501 of the corpus' 521 Both ops without
           draft / thin wall (7.16). A split piece or a new edge in the union: not handled (the tool is left unnamed). */
        /* the second half as the sheet copy moved d2 back and swept d2 forward (name_prism flip: the same names as a sweep the other way;
           ours - OpenCASCADE merges the halves' side faces only when their surfaces run the same way) */
        gp_Trsf tr; tr.SetTranslation(gp_Vec(d) * -d2);
        BRepBuilderAPI_Transform cp(base, tr, Standard_True); TopoDS_Face b2 = TopoDS::Face(cp.Shape());
        std::vector<Prof> ps2 = ps;
        for (auto &q : ps2) { for (auto &e : q.e) e = TopoDS::Edge(cp.ModifiedShape(e)); for (auto &v : q.joint) v = TopoDS::Vertex(cp.ModifiedShape(v)); }
        BRepPrimAPI_MakePrism m1(base, gp_Vec(d) * d1, Standard_False, Standard_True), m2(b2, gp_Vec(d) * d2, Standard_False, Standard_True);
        if (!m1.IsDone() || !m2.IsDone()) { eid = 557; ecap = 201; return false; }
        Tool t1, t2; TopTools_DataMapOfShapeInteger n1, n2;
        name_prism(b, m1, ps, op, flag, t1);
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(b.nm); it.More(); it.Next()) n1.Bind(it.Key(), it.Value());
        b.nm.Clear();
        name_prism(b, m2, ps2, op, flag, t2, true);
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(b.nm); it.More(); it.Next()) n2.Bind(it.Key(), it.Value());
        b.nm.Clear();
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(n1); it.More(); it.Next()) b.nm.Bind(it.Key(), it.Value());
        BRepAlgoAPI_Fuse fu(m1.Shape(), m2.Shape());
        if (fu.HasErrors() || fu.Shape().IsNull()) { eid = 557; ecap = 201; return false; }
        TopoDS_Shape R, R0 = fu.Shape(); Handle(BRepTools_History) uh;
        std::vector<std::pair<const TopTools_DataMapOfShapeInteger *, TopoDS_Shape>> in = { { &n1, m1.Shape() }, { &n2, m2.Shape() } };
        merge_imprinted(R0, fu, in, R, uh);
        t.s = R;
        /* the names on the union: each input entity's images (the fuse's, then the merge's); an entity with 2+ images, or a result entity with no
           input name: not handled */
        TopTools_IndexedMapOfShape rm; TopExp::MapShapes(R, TopAbs_FACE, rm); TopExp::MapShapes(R, TopAbs_EDGE, rm);
        TopTools_IndexedMapOfShape r0m; TopExp::MapShapes(R0, TopAbs_FACE, r0m); TopExp::MapShapes(R0, TopAbs_EDGE, r0m);
        TopTools_DataMapOfShapeInteger fin; bool ok = true;
        for (int k = 0; k < 2 && ok; k++) {
            const TopTools_DataMapOfShapeInteger &nm = k ? n2 : n1;
            for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(nm); it.More() && ok; it.Next()) {
                const TopoDS_Shape &S = it.Key(); if (fu.IsDeleted(S)) continue;
                std::vector<TopoDS_Shape> a, img;
                TopTools_ListOfShape M = fu.Modified(S);
                if (M.IsEmpty()) { if (r0m.Contains(S)) a.push_back(S); }
                else for (TopTools_ListIteratorOfListOfShape q(M); q.More(); q.Next()) if (r0m.Contains(q.Value())) a.push_back(q.Value());
                for (auto &x : a) {
                    if (uh.IsNull()) { img.push_back(x); continue; }
                    if (uh->IsRemoved(x)) continue;
                    TopTools_ListOfShape H = uh->Modified(x);
                    if (H.IsEmpty()) { if (rm.Contains(x)) img.push_back(x); continue; }
                    for (TopTools_ListIteratorOfListOfShape q(H); q.More(); q.Next()) if (rm.Contains(q.Value())) { bool dup = false; for (auto &y : img) if (y.IsSame(q.Value())) dup = true; if (!dup) img.push_back(q.Value()); }
                }
                if (img.size() > 1) { ok = false; break; }
                for (auto &x : img) if (!fin.IsBound(x)) fin.Bind(x, it.Value());   /* the first half's record wins (merged entities) */
            }
        }
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(R, TopAbs_EDGE, TopAbs_FACE, ef);
        for (int i = 1; i <= rm.Extent() && ok; i++) {
            if (fin.IsBound(rm(i))) continue;
            if (rm(i).ShapeType() == TopAbs_EDGE) {          /* OCCT's seams / degenerated edges: no Parasolid edge (formats/occt_xt.md 2) */
                const TopoDS_Edge &E = TopoDS::Edge(rm(i)); bool sm = BRep_Tool::Degenerated(E);
                if (on_seam(E, ef)) sm = true;
                if (sm) continue;
            }
            ok = false;
        }
        b.nm.Clear();
        if (!ok) { t.named = false; t.why = "Both directions: the union of the two sweeps splits an entity or makes a new one (not handled)"; return true; }
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(fin); it.More(); it.Next()) b.nm.Bind(it.Key(), it.Value());
        std::set<int> live; for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(fin); it.More(); it.Next()) live.insert(it.Value());
        t.edges.clear(); t.faces.clear();
        for (int r : t1.edges) if (live.count(r)) t.edges.push_back(r);
        for (int r : t2.edges) if (live.count(r)) t.edges.push_back(r);
        for (int r : t1.faces) if (live.count(r)) t.faces.push_back(r);
        for (int r : t2.faces) if (live.count(r)) t.faces.push_back(r);
        return true;
    }
    /* the section(s) to sweep: not thin = the profile; thin (4.6) = the closed chains' wall between the offsets (Direction 1 inward,
       Direction 2 outward: WPF ThinWallInward / OutwardDistance) and every open chain's band */
    double t1 = p.thin_dir != 1 ? p.thick : 0, t2 = p.thin_dir != 0 ? p.thick2 : 0;
    std::vector<TopoDS_Face> secs; std::vector<TopoDS_Face> holes_of;   /* thin closed: outer offset face + inner offset face (cut) */
    TopoDS_Shape fo, fi;
    if (!p.thin) secs.push_back(base);
    else {
        if (!closed_ps.empty()) {
            if (!offset_face(base, t2, fo) || (t1 > 0 && !offset_face(base, -t1, fi))) { eid = 557; ecap = 201; return false; }
        }
        if (!open_ix.empty() && p.draft && !p.draft_ends && std::abs(A) > 1e-12) {
            eid = 555; ecap = 201; err = "Draft of an open chain's thin wall without Draft ends: not on OpenCASCADE (the end faces would be drafted)"; return false; }
        for (int c : open_ix) {
            int cd = g.dir[2] < 0 ? -1 : 1, r = g.ch[c].n && g.ch[c].s[0].rev ? -1 : 1;
            TopoDS_Face band;
            if (!open_band_face(ps[c], g.ch[c], t1, t2, ps[c].pts[0].Z(), cd * r > 0, band, err)) { eid = 557; ecap = 201; return false; }
            secs.push_back(band);
        }
    }
    auto half = [&](const gp_Dir &dv, double len, double a, TopoDS_Shape &out) -> bool {
        std::vector<TopoDS_Shape> parts;
        if (p.thin && !fo.IsNull()) {
            TopoDS_Shape po = BRepPrimAPI_MakePrism(fo, gp_Vec(dv) * len, Standard_True).Shape();
            if (!draft_half(po, o, dv, a)) return false;
            if (!fi.IsNull()) {
                TopoDS_Shape pi = BRepPrimAPI_MakePrism(fi, gp_Vec(dv) * len, Standard_True).Shape();
                if (!draft_half(pi, o, dv, -a)) return false;               /* the inner wall: the band widens with the outer one (region offset) */
                bool okb; po = boolop(1, po, pi, okb); if (!okb) return false;
            }
            parts.push_back(po);
        }
        for (auto &f : secs) {
            TopoDS_Shape pr = BRepPrimAPI_MakePrism(f, gp_Vec(dv) * len, Standard_True).Shape();
            if (!draft_half(pr, o, dv, a)) return false;
            parts.push_back(pr);
        }
        if (parts.empty()) return false;
        out = parts[0];
        for (size_t i = 1; i < parts.size(); i++) { bool okb; out = boolop(0, out, parts[i], okb); if (!okb) return false; }
        return true;
    };
    TopoDS_Shape h1, h2;
    if (!half(d, d1, a1, h1)) { eid = std::abs(A) > 0 ? 555 : 557; ecap = 201; return false; }
    t.s = h1;
    if (p.both) {                                                           /* 4.3: the copy swept d2 the other way, then united */
        gp_Dir dm = d; dm.Reverse();
        if (!half(dm, d2, a2, h2)) { eid = std::abs(A) > 0 ? 555 : 557; ecap = 201; return false; }
        bool okb; t.s = boolop(0, h1, h2, okb); if (!okb) { eid = 557; ecap = 201; return false; }
    }
    t.named = false; t.why = p.thin ? "Thin wall" : p.both ? "Both directions" : "Draft";
    return true;
}

/* ---------------------------------------------------------------- booleans with Mastercam's names (FUN_18003e630 / FUN_18004a4b0) */
/* KIND 0 fuse, 1 cut, 2 common. BEPTR (SLD-N3, formats/surface_selection.md 7.15): a Solids > Boolean op (sld_boolean) - tool t's solid eptr; its
   records are copies of the tool solid's (bound in res.nm), named as ps_handle_imprinted_entities does (no n2 list); NULL = an Extrude Cut / Boss */
bool named_boolean(OcsBody &res, const OcsBody &target, std::vector<Tool> &tools, int kind, int op, std::string &err, const std::vector<int64_t> *beptr = nullptr, bool pat = false) {
    TopTools_ListOfShape args, tl; args.Append(target.s);
    for (auto &t : tools) tl.Append(t.s);
    std::unique_ptr<BRepAlgoAPI_BooleanOperation> bo;
    if (kind == 1) bo.reset(new BRepAlgoAPI_Cut()); else if (kind == 2) bo.reset(new BRepAlgoAPI_Common()); else bo.reset(new BRepAlgoAPI_Fuse());
    bo->SetArguments(args); bo->SetTools(tl); if (g_fuzzy > 0) bo->SetFuzzyValue(g_fuzzy);
    /* B-spline faces (a body op's copy) make the intersection slow (20 s per Boolean in TUTORIAL #1 TURNING): those run on all cores */
    { bool bs = false; auto chk = [&](const TopoDS_Shape &q) { for (TopExp_Explorer x(q, TopAbs_FACE); x.More() && !bs; x.Next()) if (BRepAdaptor_Surface(TopoDS::Face(x.Current()), Standard_False).GetType() == GeomAbs_BSplineSurface) bs = true; };
      for (auto &t : tools) chk(t.s); if (bs) { bo->SetRunParallel(Standard_True);
          /* 150 of the 1260 edge / face pairs there take 75 of 79 s (B-spline edges of 700 poles against 4 x 130 pole faces, 0.5 - 1 s each) and most
             do not touch: pairs are sorted out by oriented boxes as well (BOPAlgo: "SetUseOBB"; only the filter, the intersections stay the same) */
          bo->SetUseOBB(Standard_True); } }
    { Handle(OcsProg) pi = new OcsProg; bo->Build(pi->Start()); }
    if (g_abort.load()) { err = "cancelled"; return false; }
    if (bo->HasErrors()) { err = "boolean failed"; return false; }
    TopoDS_Shape R0 = bo->Shape();
    if (R0.IsNull() || volume_of(R0) <= 0) { err = "no body"; return false; }
    TopoDS_Shape R = R0; Handle(BRepTools_History) uh;
    { std::vector<std::pair<const TopTools_DataMapOfShapeInteger *, TopoDS_Shape>> in; in.push_back({ &target.nm, target.s });
      for (auto &t : tools) in.push_back({ &res.nm, t.s });
      merge_imprinted(R0, *bo, in, R, uh); }
    OcsBody::Op &O = res.ops[op];
    /* n2 (FUN_1800c6580): the tools' names, edges then faces per tool, concatenated, walked backwards */
    std::vector<int> fw;
    for (auto &t : tools) { fw.insert(fw.end(), t.edges.begin(), t.edges.end()); fw.insert(fw.end(), t.faces.begin(), t.faces.end()); }
    O.l[1].assign(fw.rbegin(), fw.rend());
    if (beptr || pat) O.l[1].clear();                         /* sld_boolean sets no n2 (FUN_1802655b0 not called, formats/solid_boolean_save.md 1) */
    /* the result's faces / edges and where they came from */
    TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(R, TopAbs_FACE, rf); TopExp::MapShapes(R, TopAbs_EDGE, re);
    TopTools_IndexedMapOfShape r0f, r0e; TopExp::MapShapes(R0, TopAbs_FACE, r0f); TopExp::MapShapes(R0, TopAbs_EDGE, r0e);
    /* the images of an input sub-shape on the final result: the boolean's (Modified / IsDeleted), then the unification's (Modified / IsRemoved) */
    auto images = [&](const TopoDS_Shape &S, TopAbs_ShapeEnum ty, std::vector<TopoDS_Shape> &img) {
        img.clear();
        if (bo->IsDeleted(S)) return;
        const TopTools_IndexedMapOfShape &m0 = ty == TopAbs_FACE ? r0f : r0e, &m1 = ty == TopAbs_FACE ? rf : re;
        TopTools_ListOfShape M = bo->Modified(S);   /* a copy: the next Modified() call reuses the list */
        std::vector<TopoDS_Shape> a;
        if (M.IsEmpty()) { if (m0.Contains(S)) a.push_back(S); }
        else for (TopTools_ListIteratorOfListOfShape it(M); it.More(); it.Next()) if (it.Value().ShapeType() == ty && m0.Contains(it.Value())) a.push_back(it.Value());
        for (auto &x : a) {
            if (uh.IsNull()) { img.push_back(x); continue; }
            if (uh->IsRemoved(x)) continue;
            TopTools_ListOfShape H = uh->Modified(x);
            if (H.IsEmpty()) { if (m1.Contains(x)) img.push_back(x); continue; }
            for (TopTools_ListIteratorOfListOfShape it(H); it.More(); it.Next()) if (it.Value().ShapeType() == ty && m1.Contains(it.Value())) img.push_back(it.Value());
        }
        std::vector<TopoDS_Shape> u;
        for (auto &x : img) { bool dup = false; for (auto &y : u) if (y.IsSame(x)) dup = true; if (!dup) u.push_back(x); }
        img = u;
    };
    /* per result sub-shape every input record reaching it: (record, from the target, split) */
    struct Src { int r; bool tgt; bool sp; int grp; int tl; };   /* grp: the Parasolid entity the piece belongs to (see edge_groups); tl: the tool (-1 target) */
    std::map<int, std::vector<Src>> srcs[2];           /* [face 0 / edge 1] result index -> sources */
    std::vector<std::pair<int, int>> tgt_recs[2];      /* target records in pre-op order (edges then faces): (record, image count) */
    /* Parasolid's closed edges (formats/occt_xt.md 2: a closed edge has no vertex or one, XT reference p.21 / 92-93) have no seam vertex: where
       OpenCASCADE's pieces of one input edge meet at a vertex no other Parasolid edge ends at (only the pieces, seams and degenerated edges),
       Parasolid has one edge - [inferred from the stored lists, a question for the user] the pieces joined there count as one entity: one
       record, a split piece (0x2d) only when two or more such groups remain */
    TopTools_IndexedDataMapOfShapeListOfShape fve, fef; TopExp::MapShapesAndAncestors(R, TopAbs_VERTEX, TopAbs_EDGE, fve); TopExp::MapShapesAndAncestors(R, TopAbs_EDGE, TopAbs_FACE, fef);
    auto real_edge = [&](const TopoDS_Edge &E) {
        if (BRep_Tool::Degenerated(E)) return false;
        return !on_seam(E, fef);
    };
    int ngrp = 0;
    auto edge_groups = [&](const std::vector<TopoDS_Shape> &img, std::vector<int> &g) {   /* union-find over the free vertices; returns the group count */
        size_t n = img.size(); std::vector<int> par(n); for (size_t i = 0; i < n; i++) par[i] = (int)i;
        std::function<int(int)> fnd = [&](int x) { return par[x] == x ? x : par[x] = fnd(par[x]); };
        for (size_t i = 0; i < n; i++) for (size_t j = i + 1; j < n; j++) {
            TopoDS_Vertex a0, a1, b0, b1; TopExp::Vertices(TopoDS::Edge(img[i]), a0, a1); TopExp::Vertices(TopoDS::Edge(img[j]), b0, b1);
            for (const TopoDS_Vertex &v : { a0, a1 }) {
                if (v.IsNull() || !(v.IsSame(b0) || v.IsSame(b1)) || !fve.Contains(v)) continue;
                bool other = false;
                for (TopTools_ListIteratorOfListOfShape it(fve.FindFromKey(v)); it.More(); it.Next()) {
                    bool piece = false; for (auto &x : img) if (it.Value().IsSame(x)) piece = true;
                    if (!piece && real_edge(TopoDS::Edge(it.Value()))) other = true;
                }
                if (!other) par[fnd((int)i)] = fnd((int)j);
            }
        }
        std::map<int, int> id; g.assign(n, 0);
        for (size_t i = 0; i < n; i++) { int rt = fnd((int)i); if (!id.count(rt)) id[rt] = ngrp++; g[i] = id[rt]; }
        return (int)id.size();
    };
    auto scan = [&](const TopTools_DataMapOfShapeInteger &names, const TopoDS_Shape &in, TopAbs_ShapeEnum ty, bool is_target, int tl) {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(in, ty, m);
        const TopTools_IndexedMapOfShape &rm = ty == TopAbs_FACE ? rf : re; int k = ty == TopAbs_FACE ? 0 : 1;
        std::vector<TopoDS_Shape> img; std::vector<int> g;
        for (int i = 1; i <= m.Extent(); i++) {
            const TopoDS_Shape &S = m(i);
            if (!names.IsBound(S)) continue;
            int r = names.Find(S);
            images(S, ty, img);
            int ng;
            if (ty == TopAbs_EDGE) ng = edge_groups(img, g);
            else { g.clear(); for (size_t q = 0; q < img.size(); q++) g.push_back(ngrp++); ng = (int)img.size(); }
            if (is_target) tgt_recs[k].push_back({ r, (int)img.size() });
            for (size_t q = 0; q < img.size(); q++) srcs[k][rm.FindIndex(img[q])].push_back({ r, is_target, ng > 1, g[q], tl });
        }
    };
    scan(target.nm, target.s, TopAbs_EDGE, true, -1); scan(target.nm, target.s, TopAbs_FACE, true, -1);
    for (size_t t = 0; t < tools.size(); t++) { scan(res.nm, tools[t].s, TopAbs_EDGE, false, (int)t); scan(res.nm, tools[t].s, TopAbs_FACE, false, (int)t); }
    /* the record a result entity carries. One source: as before (FUN_18003e630 / FUN_18004b9b0 / FUN_18004a4b0, solid_history.md 3.2.1). Several
       (entities merged by the unification): [inferred from the stored lists, a question for the user] the target's record, unsplit, wins; two
       different target records on one merged entity: NOT DECODED (Parasolid's attribute merge behaviour) - the op is marked unnamed */
    TopTools_DataMapOfShapeInteger orig, split, grpof, toolof;   /* result sub-shape -> record it came from; split: 1 = one of 2+ pieces; its group; its tool */
    std::string merge_why;
    for (int k = 0; k < 2; k++) for (auto &e : srcs[k]) {
        const std::vector<Src> &v = e.second; const Src *pick = nullptr; std::set<int> trec;
        for (auto &s : v) if (s.tgt) trec.insert(s.r);
        if (v.size() == 1) pick = &v[0];
        else if (trec.size() > 1) { merge_why = "a face / edge merged from two named faces / edges of the target (NOT DECODED: which record Parasolid keeps)"; pick = nullptr;
            for (auto &s : v) if (s.tgt) { pick = &s; break; } }
        else if (trec.size() == 1) { for (auto &s : v) if (s.tgt) { pick = &s; break; } }
        else pick = &v[0];
        const TopoDS_Shape &X = k ? re(e.first) : rf(e.first);
        bool sp = pick->sp; if (v.size() > 1 && pick->tgt) { int c = 0; for (auto &s : v) if (s.tgt && s.r == pick->r) c++; if (c > 1) sp = false; }
        orig.Bind(X, pick->r); split.Bind(X, sp ? 1 : 0); grpof.Bind(X, pick->grp); toolof.Bind(X, pick->tl);
        if (getenv("OCS_DEBUG") && v.size() > 1) {
            fprintf(stderr, "merge %s %d:", k ? "edge" : "face", e.first);
            for (auto &s : v) fprintf(stderr, " r%d(k%x %s%s)", s.r, res.recs[s.r].kind, s.tgt ? "T" : "t", s.sp ? " sp" : "");
            Bnd_Box bb; BRepBndLib::Add(X, bb); double a, b, c, d2, e2, f2; bb.Get(a, b, c, d2, e2, f2);
            fprintf(stderr, " box %.3f %.3f %.3f / %.3f %.3f %.3f\n", a, b, c, d2, e2, f2);
        }
    }
    /* a Pattern (FUN_1800e6330 l.669-684 of its decompile): every edge of an instance's face loses its name and record (FUN_180041d20 / FUN_180041de0) */
    if (pat) { TopTools_IndexedDataMapOfShapeListOfShape e2; TopExp::MapShapesAndAncestors(R, TopAbs_EDGE, TopAbs_FACE, e2);
        for (int i = 1; i <= e2.Extent(); i++) { if (!orig.IsBound(e2.FindKey(i))) continue;
            for (TopTools_ListIteratorOfListOfShape it(e2(i)); it.More(); it.Next()) if (toolof.IsBound(it.Value()) && toolof.Find(it.Value()) >= 0) { orig.UnBind(e2.FindKey(i)); break; } } }
    const uint32_t new_edge = pat ? 0x54u : (uint32_t)K_NEW_EDGE;
    std::vector<int> gone_e, gone_f;                   /* n3: target records no longer on the result (deleted, split, or merged away) */
    for (int k = 0; k < 2; k++) for (auto &tr : tgt_recs[k]) {
        int r = tr.first; bool kept = false;
        if (tr.second >= 1) for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(orig); it.More(); it.Next())
            if (it.Value() == r && !split.Find(it.Key())) { kept = true; break; }
        if (!kept) (k ? gone_e : gone_f).push_back(r);
    }
    /* names of the result: faces first (a new edge's refs are its faces' final names), listed after the edges */
    TopTools_DataMapOfShapeInteger fin;
    std::vector<int> n1e, n1f; std::map<int, int> tool_copy, piece_rec;
    auto name_one = [&](const TopoDS_Shape &S, bool face, std::vector<int> &lst) {
        if (orig.IsBound(S)) {
            int r = orig.Find(S); bool sp = split.Find(S) != 0; int tl = toolof.Find(S);
            if (beptr && tl >= 0) {
                /* a Boolean op's tool entity (decomp/solid_history/h12_cut_tracking.c ps_handle_imprinted_entities l.2255-2316, on every entity
                   ps_sel_tool_body marked with the tool solid, h23_imprint.c FUN_180050f00): with a record -> 0x3d (edge) / 0x3e (face), ref1 = that
                   record (the tool solid's), ref2 = the tool solid; a split piece (FUN_18004b9b0's 0x2d / 0x33 of this op) -> 0x43 / 0x44, ref1 = the
                   piece's ref1 (the tool record), ref2 = the tool solid. One record per Parasolid entity (the closed-edge groups above) */
                int key = sp ? grpof.Find(S) : -2 - r; std::map<int, int> &cache = sp ? piece_rec : tool_copy;
                auto pc = cache.find(key); if (pc != cache.end()) { fin.Bind(S, pc->second); return; }
                int q = add_rec(res, sp ? (face ? 0x44u : 0x43u) : (face ? 0x3eu : 0x3du), op, OCS_REF_REC, r, OCS_REF_VAL, (*beptr)[tl]);
                lst.push_back(q); fin.Bind(S, q); cache[key] = q; return;
            }
            if (pat && tl >= 0) {                            /* every instance face its own 0x55 (a face in two pieces: two) */
                OcsRec c = res.recs[r]; c.kind &= 0x7ffffff; c.op = op; res.recs.push_back(c); int q = (int)res.recs.size() - 1; lst.push_back(q); fin.Bind(S, q); return; }
            if (sp) { int gp = grpof.Find(S); auto pc = piece_rec.find(gp); if (pc != piece_rec.end()) { fin.Bind(S, pc->second); return; }   /* another OCCT piece of the same Parasolid piece */
                      int q = add_rec(res, face ? K_SPLIT_FACE : K_SPLIT_EDGE, op, OCS_REF_REC, r); lst.push_back(q); fin.Bind(S, q); piece_rec[gp] = q; return; }
            if (res.recs[r].kind & K_TOOL) {                /* a surviving tool entity: a copy of its tool name (kind & 0x7ffffff) */
                auto cp = tool_copy.find(r); if (cp != tool_copy.end()) { fin.Bind(S, cp->second); return; }   /* OCCT's second piece of one Parasolid edge */
                OcsRec c = res.recs[r]; c.kind &= 0x7ffffff; c.op = op;
                res.recs.push_back(c); int q = (int)res.recs.size() - 1; lst.push_back(q); fin.Bind(S, q); tool_copy[r] = q; return; }
            fin.Bind(S, r); return;                          /* a target entity kept / modified, not split: keeps its name */
        }
        if (face) { int q = add_rec(res, K_UNNAMED_FACE, op); lst.push_back(q); fin.Bind(S, q); return; }
        fin.Bind(S, -1);                                     /* a new edge: named below (needs the faces) */
    };
    for (int i = 1; i <= rf.Extent(); i++) name_one(rf(i), true, n1f);
    TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(R, TopAbs_EDGE, TopAbs_FACE, ef);
    for (int i = 1; i <= re.Extent(); i++) {
        /* OCCT's seams (an edge closed on its face) and degenerated edges are no Parasolid edges (formats/occt_xt.md 2: the writer drops
           them): no name */
        bool seam = BRep_Tool::Degenerated(TopoDS::Edge(re(i))) || on_seam(re(i), ef);
        if (seam) { fin.Bind(re(i), -1); continue; }
        name_one(re(i), false, n1e);
        if (fin.Find(re(i)) >= 0) continue;
        /* FUN_18003e630: an edge with no name after the boolean gets 0x8000018 with refs = its two faces (ps_get_edge_faces; bit 27 resolved
           to the faces' final names by FUN_1802652b0) */
        int fr[2] = { -1, -1 }, k = 0;
        if (ef.Contains(re(i))) for (TopTools_ListIteratorOfListOfShape it(ef.FindFromKey(re(i))); it.More() && k < 2; it.Next()) {
            int q = fin.IsBound(it.Value()) ? fin.Find(it.Value()) : -1;
            if (k == 1 && it.Value().IsSame(ef.FindFromKey(re(i)).First())) continue;
            fr[k++] = q;
        }
        /* the closed-edge rule above for new edges: an edge already named here that meets this one at a vertex no other Parasolid edge ends at,
           between the same two faces, is the same Parasolid edge (OCCT's seam vertex) - one record */
        int same = -1;
        { TopoDS_Vertex v0, v1; TopExp::Vertices(TopoDS::Edge(re(i)), v0, v1);
          for (const TopoDS_Vertex &v : { v0, v1 }) {
              if (same >= 0 || v.IsNull() || !fve.Contains(v)) continue;
              std::vector<TopoDS_Shape> rl;
              for (TopTools_ListIteratorOfListOfShape it(fve.FindFromKey(v)); it.More(); it.Next()) if (real_edge(TopoDS::Edge(it.Value()))) { bool d = false; for (auto &x : rl) if (x.IsSame(it.Value())) d = true; if (!d) rl.push_back(it.Value()); }
              if (rl.size() != 2) continue;
              const TopoDS_Shape &o = rl[0].IsSame(re(i)) ? rl[1] : rl[0];
              if (o.IsSame(re(i)) || !fin.IsBound(o) || orig.IsBound(o)) continue;
              int qo = fin.Find(o); if (qo < 0 || res.recs[qo].kind != new_edge || res.recs[qo].op != op) continue;
              const OcsRec &R2 = res.recs[qo];
              if ((R2.r1 == fr[0] && R2.r2 == fr[1]) || (R2.r1 == fr[1] && R2.r2 == fr[0])) same = qo;
          } }
        if (same >= 0) { fin.Bind(re(i), same); continue; }
        int q = add_rec(res, new_edge, op, fr[0] >= 0 ? OCS_REF_REC : OCS_REF_NONE, fr[0], fr[1] >= 0 ? OCS_REF_REC : OCS_REF_NONE, fr[1]);
        n1e.push_back(q); fin.Bind(re(i), q);
    }
    if (getenv("OCS_DEBUG")) {
        for (int i = 1; i <= re.Extent(); i++) { int q = fin.Find(re(i)); BRepAdaptor_Curve c(TopoDS::Edge(re(i)));
            fprintf(stderr, "ocs: edge %d type %d orig %d split %d rec %d kind %x", i, (int)c.GetType(), orig.IsBound(re(i)) ? orig.Find(re(i)) : -1,
                    split.IsBound(re(i)) ? split.Find(re(i)) : -1, q, q >= 0 ? res.recs[q].kind : 0);
            TopoDS_Vertex v0, v1; TopExp::Vertices(TopoDS::Edge(re(i)), v0, v1);
            for (const TopoDS_Vertex &v : { v0, v1 }) if (!v.IsNull()) { gp_Pnt pp = BRep_Tool::Pnt(v); int nr = 0;
                if (fve.Contains(v)) for (TopTools_ListIteratorOfListOfShape it(fve.FindFromKey(v)); it.More(); it.Next()) if (real_edge(TopoDS::Edge(it.Value()))) nr++;
                fprintf(stderr, " v(%.3f %.3f %.3f)x%d", pp.X(), pp.Y(), pp.Z(), nr); }
            fprintf(stderr, "\n"); }
        for (int i = 1; i <= rf.Extent(); i++) { int q = fin.Find(rf(i)); BRepAdaptor_Surface su(TopoDS::Face(rf(i)));
            fprintf(stderr, "ocs: face %d type %d orig %d split %d rec %d kind %x\n", i, (int)su.GetType(), orig.IsBound(rf(i)) ? orig.Find(rf(i)) : -1,
                    split.IsBound(rf(i)) ? split.Find(rf(i)) : -1, q, q >= 0 ? res.recs[q].kind : 0); }
    }
    O.l[0] = n1e; O.l[0].insert(O.l[0].end(), n1f.begin(), n1f.end());
    O.l[2] = gone_e; O.l[2].insert(O.l[2].end(), gone_f.begin(), gone_f.end());
    if (!merge_why.empty()) { O.named = false; O.why = merge_why; }
    /* the result's names */
    res.nm.Clear();
    for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(fin); it.More(); it.Next()) if (it.Value() >= 0) res.nm.Bind(it.Key(), it.Value());
    res.s = R;
    return true;
}

/* the schema of a Parasolid version, found as the app finds the part solids' schemas (xt_mesh.c xt_schema_find: MCAM_SCHEMA_DIR, paths.conf
   "schema", ./schema) */
std::shared_ptr<xtocc::Schema> schema_for(int pk) {
    static std::map<int, std::shared_ptr<xtocc::Schema>> cache;
    auto it = cache.find(pk); if (it != cache.end()) return it->second;
    std::string hdr = pk == 28 ? "SCH=SCH_2800143_28002;" : "SCH=SCH_2700142_26105;";
    char path[2200] = "";
    std::shared_ptr<xtocc::Schema> s;
    if (xt_schema_find((const uint8_t *)hdr.data(), hdr.size(), path, sizeof path) && path[0]) s = xtocc::load_schema(path);
    cache[pk] = s; return s;
}

}  // namespace

/* FUZZ-F8 (ours, formats/user_decisions.md): an XT -> OpenCASCADE translation asked for on the GUI thread (every caller of xtocc::build: Model Prep,
   the Solids edits, the face / edge queries, the display mesh made there) runs on the GUI's worker with the progress / Cancel window (sld_slow_run ->
   the app's sld_slow_hook: nothing shown for 250 ms, then the window, input to it alone, the main window's commands refused). The worker translates
   its own copies (xt_occt build); Cancel stops it at its next check, the caller's translation then fails with "cancelled" and the GUI thread goes on
   only after the worker ended (no other OpenCASCADE call of the GUI runs meanwhile but the windows' painting). Other threads (the op computation,
   LOAD-1b's display meshes) and a translation inside a slow run translate in place, as before. */
extern "C" int sld_slow_run(void (*fn)(void *), void *ctx, const char *what);
namespace {
const pthread_t g_main_thread = pthread_self();   /* (static initialisation runs on the main thread) */
int xt_run_on_worker(void (*fn)(void *), void *ctx) {
    if (!pthread_equal(pthread_self(), g_main_thread)) return 0;
    sld_slow_run(fn, ctx, "Converting the solid...");
    return 1;
}
struct XtHooks { XtHooks() { xtocc::run_hook = xt_run_on_worker; xtocc::abort_hook = [] { return g_abort.load(); }; xtocc::progress_hook = [](double v) { g_prog = v; }; } } g_xt_hooks;
}  // namespace

/* ================================================================ C API */
extern "C" {

int ocs_xt_cancelled(void) { return xtocc::last_cancelled() ? 1 : 0; }   /* FUZZ-F8: this thread's last XT translation was cancelled */
void ocs_abort_set(int on) { g_abort = on ? 1 : 0; if (on) return; g_prog = 0; }
int ocs_aborted(void) { return g_abort.load(); }
double ocs_progress(void) { return g_prog.load(); }
OcsBody *ocs_ref(OcsBody *b) { if (b) b->ref++; return b; }
void ocs_unref(OcsBody *b) { if (b && --b->ref <= 0) delete b; }

int ocs_extrude(const OcsBody *target, const OcsGroup *g, int ng, const OcsParams *p, double tol, int metric, OcsBody ***out, int *nout,
                int *err_id, int *err_cap, char *err, size_t errn) {
    *out = nullptr; *nout = 0; *err_id = 0; *err_cap = -1; if (err && errn) err[0] = 0;
    if (ng < 1) { *err_id = 337; *err_cap = 201; return 0; }
    set_fuzzy(metric);
    std::string e;
    try {
        if (p->type == 0) {                                 /* 4.7 Create: each group its own new body, one op each */
            std::vector<OcsBody *> bs;
            for (int i = 0; i < ng; i++) {
                OcsBody *b = new OcsBody; b->ops.resize(1);
                Tool t;
                if (!group_tool(*b, g[i], *p, nullptr, tol, metric, 0, 0, t, *err_id, *err_cap, e)) { delete b; for (auto *x : bs) ocs_unref(x); if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
                b->s = t.s;
                b->ops[0].l[0] = t.edges; b->ops[0].l[0].insert(b->ops[0].l[0].end(), t.faces.begin(), t.faces.end());
                b->ops[0].named = t.named; b->ops[0].why = t.why; b->ops[0].grp = i;
                if (!t.named) b->nm.Clear();
                if (getenv("OCS_DEBUG")) {
                    TopTools_IndexedMapOfShape fm, em; TopExp::MapShapes(b->s, TopAbs_FACE, fm); TopExp::MapShapes(b->s, TopAbs_EDGE, em);
                    for (int q = 1; q <= fm.Extent(); q++) { int r = rec_of(*b, fm(q)); fprintf(stderr, "ocs: create face %d rec %d kind %x\n", q, r, r >= 0 ? b->recs[r].kind : 0); }
                    for (int q = 1; q <= em.Extent(); q++) { int r = rec_of(*b, em(q)); fprintf(stderr, "ocs: create edge %d rec %d kind %x\n", q, r, r >= 0 ? b->recs[r].kind : 0); }
                }
                bs.push_back(b);
            }
            *out = (OcsBody **)malloc(sizeof(OcsBody *) * bs.size()); for (size_t i = 0; i < bs.size(); i++) (*out)[i] = bs[i];
            *nout = (int)bs.size(); return 1;
        }
        if (!target) return 0;
        /* Cut: ps_boolean_cut(target, tools); Boss: ps_boolean_union. 4.7: "Create a single operation" (or an edit) -> FUN_1800d2c80, all
           groups' tools in one boolean = one op; otherwise FUN_1800d38f0, one result (op) per group, in group order */
        OcsBody *r = new OcsBody(*target); r->ref = 1;
        int nrun = p->single || ng == 1 ? 1 : ng;
        for (int run = 0; run < nrun; run++) {
            int g0 = nrun == 1 ? 0 : run, g1 = nrun == 1 ? ng : run + 1;
            OcsBody before(*r); before.ref = 1;
            int op = (int)r->ops.size(); r->ops.resize(op + 1); r->ops[op].grp = nrun == 1 ? -1 : run;
            std::vector<Tool> tools(g1 - g0);
            bool named = true; std::string why;
            for (int i = g0; i < g1; i++) {
                if (!group_tool(*r, g[i], *p, &before.s, tol, metric, op, K_TOOL, tools[i - g0], *err_id, *err_cap, e)) { delete r; if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
                if (!tools[i - g0].named) { named = false; why = tools[i - g0].why; }
            }
            bool prev_named = true; for (auto &o : before.ops) if (!o.named) prev_named = false;
            if (!named_boolean(*r, before, tools, p->type == 1, op, e)) { delete r; *err_id = 559; *err_cap = 553; if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
            if (!named || !prev_named) { r->ops[op].named = false; r->ops[op].why = named ? "an earlier op's names" : why; }
        }
        *out = (OcsBody **)malloc(sizeof(OcsBody *)); (*out)[0] = r; *nout = 1;
        return 1;
    } catch (Standard_Failure &x) {
        if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); *err_id = 557; *err_cap = 201; return 0;
    } catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); *err_id = 557; *err_cap = 201; return 0; }
}

OcsBody *ocs_primitive(int prim, const double *pv, char *err, size_t errn) {
    /* the same builder as Solids > Simple (sld_basic_primitive -> sld_primitive_tag): the frame of cui_sldsave.c build_prim_op, the names of ocs_prim_ax */
    if (prim == 15) {
        double x0 = std::min(pv[0], pv[1]), x1 = std::max(pv[0], pv[1]), y0 = std::min(pv[2], pv[3]), y1 = std::max(pv[2], pv[3]), z0 = std::min(pv[4], pv[5]), z1 = std::max(pv[4], pv[5]);
        double org[3] = { 0.5 * (x0 + x1), 0.5 * (y0 + y1), z0 }, A[3] = { 0, 0, 1 }, X[3] = { 1, 0, 0 }, d[6] = { x1 - x0, y1 - y0, z1 - z0, 0, 0, 0 };
        return ocs_prim_ax(0, org, A, X, d, err, errn);
    }
    if (prim == 17) {
        double A[3] = { pv[5], pv[6], pv[7] }, u[3] = { 1, 0, 0 };   /* cad FUN_18005b220: ref = norm((dir x u) x dir), u = (1,0,0) unless dir is about X, then (0,0,1) */
        if (!(fabs(A[1]) > 1e-9 || fabs(A[2]) > 1e-9)) { u[0] = 0; u[2] = 1; }
        gp_Vec a(A[0], A[1], A[2]), t = a.Crossed(gp_Vec(u[0], u[1], u[2])), x = t.Crossed(a);
        if (x.Magnitude() < 1e-12) { if (err) snprintf(err, errn, "the cylinder's axis is zero"); return nullptr; }
        x.Normalize(); double X[3] = { x.X(), x.Y(), x.Z() }, d[6] = { pv[0], pv[1], 0, 360, 0, 0 };
        return ocs_prim_ax(1, pv + 2, A, X, d, err, errn);
    }
    if (err) snprintf(err, errn, "not a primitive"); return nullptr;
}


namespace { bool seam_or_degen(const TopoDS_Edge &E, const TopTools_IndexedDataMapOfShapeListOfShape &ef); }
/* a solid primitive in a given frame (Solids > Simple: sld_basic_primitive types 0xf block, 0x10 cone, 0x11 cylinder, 0x12 sphere, 0x13 torus; the geometry is the Surfaces tab's
   builder, occt_prim.cpp occt_prim_faces): kind 0 block (the centre of the z = 0 face at org, sizes d0 x d1 x d2 along ref / A x ref / A), 1 cylinder (r, h, a0, a1),
   2 sphere (r, a0, a1), 3 cone (r0, r1, h, a0, a1), 4 torus (R, r, a0, a1); angles in degrees, a0 >= a1 wraps (full when the sweep is 360). */
OcsBody *ocs_prim_ax(int kind, const double org[3], const double axis[3], const double ref[3], const double d[6], char *err, size_t errn) {
    try {
        gp_Dir A(axis[0], axis[1], axis[2]), X(ref[0], ref[1], ref[2]);
        TopoDS_Shape S;
        if (kind == 0) {
            gp_Dir Y = A.Crossed(X);
            gp_Pnt c(org[0] - 0.5 * d[0] * X.X() - 0.5 * d[1] * Y.X(), org[1] - 0.5 * d[0] * X.Y() - 0.5 * d[1] * Y.Y(), org[2] - 0.5 * d[0] * X.Z() - 0.5 * d[1] * Y.Z());
            S = BRepPrimAPI_MakeBox(gp_Ax2(c, A, X), d[0], d[1], d[2]).Shape();
        } else {
            double a0 = kind == 1 ? d[2] : kind == 2 ? d[1] : kind == 3 ? d[3] : d[2], a1 = kind == 1 ? d[3] : kind == 2 ? d[2] : kind == 3 ? d[4] : d[3];
            double sw = a1 - a0; while (sw <= 0) sw += 360.0;
            int full = sw >= 360.0 - 1e-9; double ang = sw * M_PI / 180.0;
            gp_Ax2 ax(gp_Pnt(org[0], org[1], org[2]), A, X);
            if (fabs(a0) > 1e-12) ax.Rotate(gp_Ax1(ax.Location(), A), a0 * M_PI / 180.0);
            if (kind == 1) S = full ? BRepPrimAPI_MakeCylinder(ax, d[0], d[1]).Shape() : BRepPrimAPI_MakeCylinder(ax, d[0], d[1], ang).Shape();
            else if (kind == 2) S = full ? BRepPrimAPI_MakeSphere(ax, d[0]).Shape() : BRepPrimAPI_MakeSphere(ax, d[0], ang).Shape();
            else if (kind == 3) {
                if (fabs(d[0] - d[1]) < 1e-12) S = full ? BRepPrimAPI_MakeCylinder(ax, d[0], d[2]).Shape() : BRepPrimAPI_MakeCylinder(ax, d[0], d[2], ang).Shape();
                else S = full ? BRepPrimAPI_MakeCone(ax, d[0], d[1], d[2]).Shape() : BRepPrimAPI_MakeCone(ax, d[0], d[1], d[2], ang).Shape();
            } else S = full ? BRepPrimAPI_MakeTorus(ax, d[0], d[1]).Shape() : BRepPrimAPI_MakeTorus(ax, d[0], d[1], ang).Shape();
        }
        if (S.IsNull() || volume_of(S) <= 0) { if (err) snprintf(err, errn, "the primitive is empty"); return nullptr; }
        OcsBody *b = new OcsBody; b->ops.resize(1); b->s = S;
        /* the names (formats/solid_primitive_save.md 2): the builders name every face 0x3c with ref1 = its index (FUN_180050bb0(face, 0x3c, 0, i)) and
           every edge 0x1e (0x800001e) with refs = the records of its two faces (ps_get_edge_faces); sld_primitive -> FUN_1802656b0 copies those names
           into the op's records, edges first (PK_BODY_ask_edges), then faces. Indices measured on Mastercam-saved parts (CUT PATTERN BOX block, DRILL
           OUTPUT FORMAT cone, TUTORIAL 3 cylinder, Elephant / CURVE 5 AXIS spheres and torus): block 1 +A, 2 -(A x ref), 3 -ref, 4 +(A x ref), 5 -A,
           6 +ref, its 12 edges in the stored order; cylinder / cone 1 the base cap, 2 the top cap, 3 the side, edges (side, base) then (side, top);
           sphere / torus one face 1, no edge. The swept forms (a start / end angle other than 0 / 360: ps_create_*'s FUN_180033e60 / FUN_180032e30 /
           FUN_180034720 / FUN_180035190) and a pointed cone are NOT DECODED: the op is left unnamed (the save keeps such a body as a brick). */
        TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(S, TopAbs_FACE, rf); TopExp::MapShapes(S, TopAbs_EDGE, re);
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(S, TopAbs_EDGE, TopAbs_FACE, ef);
        double a0 = kind == 1 ? d[2] : kind == 2 ? d[1] : kind == 3 ? d[3] : kind == 4 ? d[2] : 0, a1 = kind == 1 ? d[3] : kind == 2 ? d[2] : kind == 3 ? d[4] : kind == 4 ? d[3] : 360;
        bool full = kind == 0 || (a0 < 1e-6 && a1 > 360.0 - 1e-6);                     /* ps_create_*: a0 < tol and a1 > 360 - tol -> the full builder */
        if (kind == 3 && !(d[0] > 1e-9 && d[1] > 1e-9)) full = false;                  /* a pointed cone: FUN_1800331f0's 3-point profile, NOT DECODED */
        if (!full) { b->ops[0].named = false; b->ops[0].why = "a Simple primitive with a start / end angle or a pointed cone (its face / edge names are NOT DECODED)"; return b; }
        gp_Dir Y = A.Crossed(X);
        gp_Pnt O(org[0], org[1], org[2]);
        double h = kind == 0 ? d[2] : kind == 1 ? d[1] : kind == 3 ? d[2] : 0;
        std::vector<int> fidx(rf.Extent() + 1, 0);                                    /* the face's index (1-based) */
        for (int i = 1; i <= rf.Extent(); i++) {
            GProp_GProps g; BRepGProp::SurfaceProperties(rf(i), g); gp_Vec v(O, g.CentreOfMass());
            double za = v.Dot(gp_Vec(A)), zx = v.Dot(gp_Vec(X)), zy = v.Dot(gp_Vec(Y));
            if (kind == 2 || kind == 4) fidx[i] = 1;
            else if (kind == 0) {
                double cz = za - 0.5 * h, ax = fabs(zx) / d[0], ay = fabs(zy) / d[1], az = fabs(cz) / d[2];
                if (az >= ax && az >= ay) fidx[i] = cz > 0 ? 1 : 5; else if (ay >= ax) fidx[i] = zy < 0 ? 2 : 4; else fidx[i] = zx < 0 ? 3 : 6;
            } else {
                BRepAdaptor_Surface su(TopoDS::Face(rf(i)), Standard_False);
                fidx[i] = su.GetType() != GeomAbs_Plane ? 3 : za < 0.5 * h ? 1 : 2;
            }
        }
        std::vector<std::pair<int, int>> eord;                                        /* the edges by their two face indices, in the stored order */
        if (kind == 0) eord = { { 2, 1 }, { 3, 1 }, { 4, 1 }, { 6, 1 }, { 3, 2 }, { 4, 3 }, { 6, 4 }, { 2, 6 }, { 6, 5 }, { 4, 5 }, { 3, 5 }, { 2, 5 } };
        else if (kind == 1 || kind == 3) eord = { { 3, 1 }, { 3, 2 } };
        int nfi = kind == 0 ? 6 : kind == 2 || kind == 4 ? 1 : 3;
        std::vector<int> erec, frec(7, -1);
        for (size_t k = 0; k < eord.size(); k++) erec.push_back(add_rec(*b, 0x1e, 0));
        for (int fi = 1; fi <= nfi; fi++) {
            int r = add_rec(*b, 0x3c, 0, OCS_REF_VAL, fi); frec[fi] = r;
            int n = 0; for (int i = 1; i <= rf.Extent(); i++) if (fidx[i] == fi) { b->nm.Bind(rf(i), r); n++; }
            if (n != 1) { b->ops[0].named = false; b->ops[0].why = "internal: a primitive face was not identified"; }
        }
        int found = 0;
        for (int i = 1; i <= re.Extent(); i++) {
            const TopoDS_Edge &E = TopoDS::Edge(re(i)); if (seam_or_degen(E, ef)) continue;
            const TopTools_ListOfShape &L = ef.FindFromKey(E); if (L.Extent() != 2) continue;
            int f1 = fidx[rf.FindIndex(L.First())], f2 = fidx[rf.FindIndex(L.Last())];
            for (size_t k = 0; k < eord.size(); k++)
                if ((eord[k].first == f1 && eord[k].second == f2) || (eord[k].first == f2 && eord[k].second == f1)) {
                    OcsRec &R = b->recs[erec[k]]; R.r1t = OCS_REF_REC; R.r1 = frec[eord[k].first]; R.r2t = OCS_REF_REC; R.r2 = frec[eord[k].second];
                    b->nm.Bind(E, erec[k]); found++; break; }
        }
        if (found != (int)eord.size()) { b->ops[0].named = false; b->ops[0].why = "internal: a primitive edge was not identified"; }
        for (size_t k = 0; k < erec.size(); k++) b->ops[0].l[0].push_back(erec[k]);
        for (int fi = 1; fi <= nfi; fi++) b->ops[0].l[0].push_back(frec[fi]);
        return b;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return nullptr; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return nullptr; }
}

static bool clash(const TopoDS_Shape &a, const TopoDS_Shape &b) {
    /* PsClashTest (mcgeomsld 0x1800308d0): a clash that is not abutting = shared volume (solid25.c body_clash's reading) */
    bool okb; TopoDS_Shape c = boolop(2, a, b, okb); if (!okb) return false;
    return volume_of(c) > 1e-9;
}
/* FUN_1800d9d40 for one chain record: sld_find_extreme of the whole body along the record's direction d (PK_FACE_find_extreme per face,
   the max point first, then the min) measured from the record's anchor a: (min, max) of (P - a) . d - here the tight box of the body in a
   frame whose Z is d and whose origin is a (BRepBndLib::AddOptimal, as SLN-13) */
static bool ext_pair(const TopoDS_Shape &s, const double a[3], const double d[3], double out[2]) {
    gp_Vec v(d[0], d[1], d[2]); if (v.Magnitude() < 1e-12) return false;
    gp_Trsf T; T.SetTransformation(gp_Ax3(gp_Pnt(a[0], a[1], a[2]), gp_Dir(v)));
    TopoDS_Shape t = BRepBuilderAPI_Transform(s, T, Standard_True).Shape();
    Bnd_Box b; BRepBndLib::AddOptimal(t, b, false, false); if (b.IsVoid()) return false;
    double x0, y0, z0, x1, y1, z1; b.Get(x0, y0, z0, x1, y1, z1); out[0] = z0; out[1] = z1; return true;
}
/* FUN_1800da960 (decomp/extrude/b3.c) over bodies[0..nb-1] with the test op ep: a body stays when every group's tool clashes with it, or
   (revtest = param_4, Both directions off) the group's tool with Reverse all toggled does - that group is flagged (flip[k]); of those the
   smallest mean of min(|s0|, |s1|) over the groups' records (FUN_1800d9d40: anc / dir given -> ext_pair per record k; NULL -> the body's Z
   faces against the chain planes, this program's Z-plane chains), within tol the fewest flags, first wins. pairs (2 ng) = the winner's */
static int body_pick(OcsBody *const *bs, int nb, const OcsGroup *g, int ng, const OcsParams &ep, bool revtest, const double *anc, const double *dir,
                     double tol, int metric, int *flip, double *pairs) {
    OcsBody scratch; scratch.ops.resize(1);
    std::vector<TopoDS_Shape> fw(ng), rv;
    int eid, ecap; std::string e;
    for (int k = 0; k < ng; k++) { Tool t; if (!group_tool(scratch, g[k], ep, nullptr, tol, metric, 0, 0, t, eid, ecap, e)) return -1; fw[k] = t.s; }
    if (revtest && !ep.both) {
        OcsParams er = ep; er.reverse = !er.reverse; rv.resize(ng);
        for (int k = 0; k < ng; k++) { Tool t; if (!group_tool(scratch, g[k], er, nullptr, tol, metric, 0, 0, t, eid, ecap, e)) { rv.clear(); break; } rv[k] = t.s; }
    }
    int best = -1; double bv = 1e38; int bn = 0; std::vector<int> fl(ng); std::vector<double> pr(2 * ng);
    for (int i = 0; i < nb; i++) {
        bool ok = true; int n = 0; std::fill(fl.begin(), fl.end(), 0);
        for (int k = 0; ok && k < ng; k++) {
            if (clash(bs[i]->s, fw[k])) continue;
            if ((int)rv.size() != ng || !clash(bs[i]->s, rv[k])) ok = false; else { fl[k] = 1; n++; }
        }
        if (!ok) continue;
        double sum = 0;
        if (anc) {
            for (int k = 0; ok && k < ng; k++) { if (!ext_pair(bs[i]->s, anc + 3 * k, dir + 3 * k, &pr[2 * k])) ok = false;   /* FUN_1800dc090 fails: the body goes */
                else { double a = std::abs(pr[2 * k]), b = std::abs(pr[2 * k + 1]); sum += a < b ? a : b; } }
            if (!ok) continue;
        } else {
            Bnd_Box b1; BRepBndLib::AddOptimal(bs[i]->s, b1, false, false); double a0, a1, a2, c0, c1, c2; b1.Get(a0, a1, a2, c0, c1, c2);
            for (int k = 0; k < ng; k++) { double zc = g[k].ch[0].s[0].p0[2]; if (g[k].ch[0].s[0].type == 2) zc = g[k].ch[0].s[0].c[2];
                double a = std::abs(c2 - zc), b = std::abs(a2 - zc); sum += a < b ? a : b; }
        }
        double v = sum / ng;
        if (best < 0 || (std::abs(v - bv) >= tol ? v < bv : n < bn)) {
            best = i; bv = v; bn = n;
            if (flip) for (int k = 0; k < ng; k++) flip[k] = fl[k];
            if (pairs) for (int k = 0; k < 2 * ng; k++) pairs[k] = pr[k];
        }
    }
    return best;
}
int ocs_target_search(OcsBody *const *bs, int nb, const OcsGroup *g, int ng, const OcsParams *p0, double tol, int metric, int *flip) {
    if (nb < 1 || ng < 1) return -1;
    set_fuzzy(metric);
    try {
        /* FUN_1800da210: the extents of the bodies and the chains; FUN_1800d8d70: the test op = the panel's with method Distance and
           Distance = that box's diagonal; type, target and trim cleared (FUN_1800d26d0) */
        Bnd_Box bb;
        for (int i = 0; i < nb; i++) BRepBndLib::Add(bs[i]->s, bb);
        for (int k = 0; k < ng; k++) for (int c = 0; c < g[k].nch; c++) for (int s = 0; s < g[k].ch[c].n; s++) {
            const OcsSeg &q = g[k].ch[c].s[s]; bb.Add(gp_Pnt(q.p0[0], q.p0[1], q.p0[2])); bb.Add(gp_Pnt(q.p1[0], q.p1[1], q.p1[2]));
            if (q.type == 2) for (int a = 0; a < 3; a++) { bb.Add(gp_Pnt(q.c[0] - q.r, q.c[1] - q.r, q.c[2])); bb.Add(gp_Pnt(q.c[0] + q.r, q.c[1] + q.r, q.c[2])); }
        }
        double x0, y0, z0, x1, y1, z1; bb.Get(x0, y0, z0, x1, y1, z1);
        OcsParams ep = *p0; ep.type = 0; ep.method = 0; ep.dist = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0));
        return body_pick(bs, nb, g, ng, ep, true, nullptr, nullptr, tol, metric, flip, nullptr);
    } catch (...) { return -1; }
}
/* FUN_1800d96f0's body search: FUN_1800da960(app, bodies, op, 0, 1, 0) with the panel's op, method forced to Distance (local_e8 = 0 at
   P+0x10), its own Distance; param_4 = 0: no reversed tools, so every group's tool must clash. anc / dir: the FUN_1800d9330 records
   (3 x ng each, record k for group k as FUN_1800da960 indexes them); pairs (2 x ng): the chosen body's (min, max) per record */
int ocs_auto_body(OcsBody *const *bs, int nb, const OcsGroup *g, int ng, const OcsParams *p0, const double *anc, const double *dir, double tol, int metric, double *pairs) {
    if (nb < 1 || ng < 1) return -1;
    set_fuzzy(metric);
    try {
        OcsParams ep = *p0; ep.type = 0; ep.method = 0;
        return body_pick(bs, nb, g, ng, ep, false, anc, dir, tol, metric, nullptr, pairs);
    } catch (...) { return -1; }
}

double ocs_volume(const OcsBody *b) { try { return b && !b->s.IsNull() ? volume_of(b->s) : 0; } catch (...) { return 0; } }
int ocs_bbox(const OcsBody *b, double lo[3], double hi[3]) {
    if (!b || b->s.IsNull()) return 0;
    try { Bnd_Box bb; BRepBndLib::AddOptimal(b->s, bb, false, false); if (bb.IsVoid()) return 0; bb.Get(lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]); return 1; }
    catch (...) { return 0; }
}
int ocs_nfaces(const OcsBody *b) { return bmaps(b).f.Extent(); }
int ocs_nedges(const OcsBody *b) { return bmaps(b).e.Extent(); }
int ocs_valid(const OcsBody *b) { try { return b && BRepCheck_Analyzer(b->s).IsValid() ? 1 : 0; } catch (...) { return 0; } }

/* ours: the display tessellation (Mastercam's ps_gen_disp_list tolerance is not used here) */
int ocs_mesh(const OcsBody *b, double defl, float **out) { return ocs_mesh_faces(b, defl, out, nullptr, nullptr); }
/* ours: the faces in TopExp order - the order occt_xt.cpp writes the XT FACE nodes, so xt_brep_topo's face f (the solid pick's topology) = entry f */
extern "C++" double occt_display_deflection(const TopoDS_Shape &F, double defl, double ang, char *err, size_t errn);   /* occt_mesh.cpp (FUZZ-F9) */
int ocs_mesh_faces(const OcsBody *b, double defl, float **out, int **fntri, int *nface) {
    *out = nullptr; if (fntri) *fntri = nullptr; if (nface) *nface = 0; if (!b || b->s.IsNull()) return 0;
    try {
        /* FUZZ-F9 (ours): a huge body (Solids > Torus of radius 1000) shaded coarser, refused when its mesh would not fit the memory left;
           every other body meshed as before */
        char e[200] = ""; double d = occt_display_deflection(b->s, defl > 0 ? defl : 0.01, 0.35, e, sizeof e);
        if (!(d > 0)) { fprintf(stderr, "solid display: %s\n", e); return 0; }
        BRepMesh_IncrementalMesh m(b->s, d, Standard_False, 0.35, Standard_False);
        std::vector<float> v; int nt = 0; std::vector<int> fc;
        for (TopExp_Explorer x(b->s, TopAbs_FACE); x.More(); x.Next()) {
            const TopoDS_Face &F = TopoDS::Face(x.Current()); TopLoc_Location loc;
            fc.push_back(0);
            Handle(Poly_Triangulation) T = BRep_Tool::Triangulation(F, loc); if (T.IsNull()) continue;
            bool rev = F.Orientation() == TopAbs_REVERSED;
            BRepAdaptor_Surface su(F, Standard_False);
            for (int i = 1; i <= T->NbTriangles(); i++) {
                int a, c, d; T->Triangle(i).Get(a, c, d); if (rev) std::swap(c, d);
                for (int k : { a, c, d }) {
                    gp_Pnt p = T->Node(k).Transformed(loc.Transformation());
                    gp_Vec n(0, 0, 1);
                    if (T->HasUVNodes()) { gp_Pnt2d uv = T->UVNode(k); gp_Pnt q; gp_Vec du, dv; su.D1(uv.X(), uv.Y(), q, du, dv); n = du.Crossed(dv);
                        if (n.Magnitude() > 1e-15) { n.Normalize(); if (rev) n.Reverse(); } else n = gp_Vec(0, 0, 1); }
                    v.push_back((float)p.X()); v.push_back((float)p.Y()); v.push_back((float)p.Z());
                    v.push_back((float)n.X()); v.push_back((float)n.Y()); v.push_back((float)n.Z());
                }
                nt++; fc.back()++;
            }
        }
        *out = (float *)malloc(sizeof(float) * (v.size() ? v.size() : 1)); if (!v.empty()) memcpy(*out, v.data(), sizeof(float) * v.size());
        if (fntri && nface) { *fntri = (int *)malloc(sizeof(int) * (fc.size() ? fc.size() : 1)); if (*fntri) { if (!fc.empty()) memcpy(*fntri, fc.data(), sizeof(int) * fc.size()); *nface = (int)fc.size(); } }
        return nt;
    } catch (...) { return 0; }
}

/* the B-rep edges for display (sld_draw_solid_wire draws the body's edges; seams are OCCT's, not Parasolid edges: left out) */
int ocs_edges(const OcsBody *b, double defl, float **out) {
    *out = nullptr; if (!b || b->s.IsNull()) return 0;
    try {
        std::vector<float> v; int ns = 0;
        const TopTools_IndexedDataMapOfShapeListOfShape &ef = bmap_ef(b);
        for (int i = 1; i <= ef.Extent(); i++) {
            const TopoDS_Edge &E = TopoDS::Edge(ef.FindKey(i));
            if (BRep_Tool::Degenerated(E)) continue;
            bool seam = on_seam(E, ef);
            if (seam) continue;
            BRepAdaptor_Curve c(E);
            GCPnts_TangentialDeflection d(c, 0.1, defl > 0 ? defl : 0.01);
            for (int k = 1; k < d.NbPoints(); k++) {
                gp_Pnt p = d.Value(k), q = d.Value(k + 1);
                float s[6] = { (float)p.X(), (float)p.Y(), (float)p.Z(), (float)q.X(), (float)q.Y(), (float)q.Z() };
                v.insert(v.end(), s, s + 6); ns++;
            }
        }
        *out = (float *)malloc(sizeof(float) * (v.size() ? v.size() : 1)); if (!v.empty()) memcpy(*out, v.data(), sizeof(float) * v.size());
        return ns;
    } catch (...) { return 0; }
}

int ocs_hit(const OcsBody *b, const double o[3], const double d[3], double *t) {
    if (!b || b->s.IsNull()) return 0;
    try {
        IntCurvesFace_ShapeIntersector in; in.Load(b->s, 1e-7);
        gp_Lin L(gp_Pnt(o[0], o[1], o[2]), gp_Dir(d[0], d[1], d[2]));
        in.Perform(L, 0, 1e300);
        if (!in.IsDone() || in.NbPnt() < 1) return 0;
        double best = 1e300; for (int i = 1; i <= in.NbPnt(); i++) best = std::min(best, in.WParameter(i));
        double l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        *t = best / (l > 0 ? l : 1); return 1;
    } catch (...) { return 0; }
}

uint8_t *ocs_xt_ex(const OcsBody *b, double scale, int pk, const char *key, const char *date, int entinfo, size_t *n, int *ne, int *nf,
                   char *err, size_t errn) {
    *n = 0; if (ne) *ne = 0; if (nf) *nf = 0;
    if (!b || b->s.IsNull()) { if (err) snprintf(err, errn, "no body"); return nullptr; }
    auto S = schema_for(pk);
    if (!S) { if (err) snprintf(err, errn, "no Parasolid schema file (sch_%s.s_t: paths.conf schema)", pk == 28 ? "28002" : "26105"); return nullptr; }
    try {
        occxt::Options o; o.scale = scale; o.pk = pk; o.key = key ? key : "sld_1"; if (date) o.date = date; o.mc_entinfo = entinfo != 0;
        std::vector<uint8_t> v; occxt::Report r;
        if (!occxt::write(b->s, *S, o, v, r)) {
            std::string u; for (auto &x : r.unmapped) { if (u.find(x) == std::string::npos) u += (u.empty() ? "" : "; ") + x; }
            if (err) snprintf(err, errn, "XT writer: %s%s%s", r.error.c_str(), u.empty() ? "" : " ", u.c_str()); return nullptr; }
        if (ne) *ne = r.counts.count("EDGE") ? r.counts["EDGE"] : 0;
        if (nf) *nf = r.counts.count("FACE") ? r.counts["FACE"] : 0;
        uint8_t *m = (uint8_t *)malloc(v.size()); memcpy(m, v.data(), v.size()); *n = v.size(); return m;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "XT writer: %s", x.GetMessageString()); return nullptr; }
    catch (...) { if (err) snprintf(err, errn, "XT writer failed"); return nullptr; }
}
uint8_t *ocs_xt(const OcsBody *b, double scale, int pk, const char *key, size_t *n, char *err, size_t errn) {
    return ocs_xt_ex(b, scale, pk, key, nullptr, 0, n, nullptr, nullptr, err, errn);
}

uint8_t *ocs_brep(const OcsBody *b, size_t *n) {
    *n = 0; if (!b) return nullptr;
    std::ostringstream os; BRepTools::Write(b->s, os);
    std::string s = os.str(); uint8_t *m = (uint8_t *)malloc(s.size() + 1); memcpy(m, s.data(), s.size()); m[s.size()] = 0; *n = s.size(); return m;
}
OcsBody *ocs_from_brep(const uint8_t *s, size_t n) {
    try { std::istringstream is(std::string((const char *)s, n)); BRep_Builder B; OcsBody *b = new OcsBody; BRepTools::Read(b->s, is, B);
          if (b->s.IsNull()) { delete b; return nullptr; } return b; } catch (...) { return nullptr; }
}
/* a sheet (or any shape) as a "brick": op 0 names every edge kind 0 and every face 0x34 with no refs (ps_import_solid -> FUN_1802656b0's unnamed path,
   formats/solid_import_save.md; WORM GEAR's sheet solids: SldBodyOp records 4 x 0 + 1 x 0x34 before their Thicken) */
OcsBody *ocs_brick_from_brep(const uint8_t *s, size_t n) {
    OcsBody *b = ocs_from_brep(s, n); if (!b) return nullptr;
    b->ops.resize(1);
    TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(b->s, TopAbs_FACE, rf); TopExp::MapShapes(b->s, TopAbs_EDGE, re);
    for (int i = 1; i <= re.Extent(); i++) { int r = add_rec(*b, 0, 0); b->nm.Bind(re(i), r); b->ops[0].l[0].push_back(r); }
    for (int i = 1; i <= rf.Extent(); i++) { int r = add_rec(*b, K_UNNAMED_FACE, 0); b->nm.Bind(rf(i), r); b->ops[0].l[0].push_back(r); }
    return b;
}
/* Solids > Thicken (formats/solid_thicken.md; sld_thicken 0x18016b250 -> ps_thicken_sheet_op 0x180055d20 -> PK_BODY_thicken_3(body, front, back)): dir 0
   (Direction 1) front 0 / back t1, dir 1 (Direction 2) front t2 / back 0, dir 2 (Both) front t2 / back t1; front = along the sheet's face normal.
   front + back < 1e-8 fails (ps_thicken_sheet_op). Ours: BRepOffsetAPI_MakeThickSolid::MakeThickSolidBySimple (a Both sheet is first moved back by
   MakeOffsetShape::PerformBySimple). Names (ps_thicken_sheet_op's tracking, measured on WORM GEAR's 8 Thicken ops): a face swept from a sheet edge
   0x2f (ref1 = the edge's record), the offset copy of a sheet face 0x31 (ref1 = the face's record), an edge between two swept faces 0x1a, an edge
   between a swept face and an offset face 0x19 (refs = the two faces' records); the sheet's own faces / edges keep their records. Both (the sheet face
   moved) is built UNNAMED (NOT DECODED). */
int ocs_thicken(const OcsBody *b, int dir, double t1, double t2, OcsBody **out, char *err, size_t errn) {
    *out = nullptr;
    double front = dir == 0 ? 0 : t2, back = dir == 1 ? 0 : t1;
    if (front + back < 1e-8) { if (err) snprintf(err, errn, "Thicken operation failed."); return 0; }   /* ps_thicken_sheet_op: false -> sld 567 */
    try {
        TopTools_IndexedMapOfShape sf, se; TopExp::MapShapes(b->s, TopAbs_FACE, sf); TopExp::MapShapes(b->s, TopAbs_EDGE, se);
        if (sf.Extent() < 1) { if (err) snprintf(err, errn, "Thicken operation requires a sheet solid."); return 0; }
        TopoDS_Shape base = b->s;
        if (front > 0 && back > 0) {
            BRepOffsetAPI_MakeOffsetShape mv; mv.PerformBySimple(b->s, -back);
            if (!mv.IsDone()) { if (err) snprintf(err, errn, "Thicken operation failed."); return 0; }
            base = mv.Shape();
        }
        BRepOffsetAPI_MakeThickSolid mk; mk.MakeThickSolidBySimple(base, front > 0 && back > 0 ? front + back : front > 0 ? front : -back);
        if (!mk.IsDone() || mk.Shape().IsNull()) { if (err) snprintf(err, errn, "Thicken operation failed."); return 0; }
        TopoDS_Shape S = mk.Shape();
        if (volume_of(S) < 0) S.Reverse();                                         /* ours: OCCT returns the thickened solid inside out for a positive offset */
        OcsBody *r = new OcsBody; r->s = S; r->recs = b->recs; r->ops = b->ops; int op = (int)r->ops.size(); r->ops.resize(op + 1);
        if (front > 0 && back > 0) { r->ops[op].named = false; r->ops[op].why = "Thicken Both (the names of the moved sheet face are NOT DECODED)"; *out = r; return 1; }
        /* the faces: on a sheet face (kept), at the thickness from one (its offset copy), else swept from the sheet edge lying on it */
        double t = front > 0 ? front : back, tol = 1e-6 * std::max(1.0, t);
        TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(S, TopAbs_FACE, rf); TopExp::MapShapes(S, TopAbs_EDGE, re);
        std::vector<int> fk(rf.Extent() + 1, 0), fr(rf.Extent() + 1, -1);   /* kind: 1 kept, 2 offset, 3 swept; the record */
        auto dist = [](const TopoDS_Shape &a, const TopoDS_Shape &c) { BRepExtrema_DistShapeShape d(a, c); return d.IsDone() ? d.Value() : 1e300; };
        auto mid = [](const TopoDS_Shape &f) {                                     /* a point on the face (the middle of its UV box) / the edge (its middle parameter) */
            gp_Pnt p; if (f.ShapeType() == TopAbs_FACE) { double u0, u1, v0, v1; BRepTools::UVBounds(TopoDS::Face(f), u0, u1, v0, v1); p = BRepAdaptor_Surface(TopoDS::Face(f)).Value(0.5 * (u0 + u1), 0.5 * (v0 + v1)); }
            else { BRepAdaptor_Curve c(TopoDS::Edge(f)); p = c.Value(0.5 * (c.FirstParameter() + c.LastParameter())); }
            return BRepBuilderAPI_MakeVertex(p).Vertex(); };
        int nkept = 0;
        for (int i = 1; i <= rf.Extent(); i++) {
            TopoDS_Vertex c = mid(rf(i));
            for (int k = 1; k <= sf.Extent() && !fk[i]; k++) {
                double dd = dist(c, sf(k)); int sr = rec_of(*b, sf(k));
                if (dd < tol) { fk[i] = 1; fr[i] = sr; nkept++; }
                else if (fabs(dd - t) < tol) { fk[i] = 2; fr[i] = add_rec(*r, 0x31, op, sr >= 0 ? OCS_REF_REC : OCS_REF_NONE, sr); }
            }
            if (!fk[i]) {
                for (int k = 1; k <= se.Extent(); k++) if (dist(mid(se(k)), rf(i)) < tol) {
                    int sr = rec_of(*b, se(k)); fk[i] = 3; fr[i] = add_rec(*r, 0x2f, op, sr >= 0 ? OCS_REF_REC : OCS_REF_NONE, sr); break; }
            }
        }
        bool ok = nkept > 0;
        for (int i = 1; i <= rf.Extent(); i++) { if (!fk[i] || fr[i] < 0) ok = false; else r->nm.Bind(rf(i), fr[i]); }
        TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(S, TopAbs_EDGE, TopAbs_FACE, ef);
        std::vector<int> e1a, e19;
        for (int i = 1; i <= re.Extent(); i++) {
            const TopoDS_Edge &E = TopoDS::Edge(re(i)); if (seam_or_degen(E, ef)) continue;
            const TopTools_ListOfShape &L = ef.FindFromKey(E); if (L.Extent() != 2) { ok = false; continue; }
            int a = rf.FindIndex(L.First()), c = rf.FindIndex(L.Last()), ka = fk[a], kc = fk[c], rr = -1;
            if (ka == 1 || kc == 1) {                                                  /* a sheet edge: its own record */
                TopoDS_Vertex m = mid(E); for (int k = 1; k <= se.Extent(); k++) if (dist(m, se(k)) < tol) { rr = rec_of(*b, se(k)); break; }
            } else if (ka == 3 && kc == 3) { rr = add_rec(*r, 0x1a, op, OCS_REF_REC, fr[a], OCS_REF_REC, fr[c]); e1a.push_back(rr); }
            else if ((ka == 3 && kc == 2) || (ka == 2 && kc == 3)) { int s3 = ka == 3 ? a : c, s2 = ka == 3 ? c : a; rr = add_rec(*r, 0x19, op, OCS_REF_REC, fr[s3], OCS_REF_REC, fr[s2]); e19.push_back(rr); }
            if (rr < 0) ok = false; else r->nm.Bind(E, rr);
        }
        /* n1 in the stored order: the 0x1a edges, the 0x19 edges, the 0x2f faces, the 0x31 faces (WORM GEAR) */
        for (int x : e1a) r->ops[op].l[0].push_back(x);
        for (int x : e19) r->ops[op].l[0].push_back(x);
        for (int k = 2; k <= 3; k++) for (int i = 1; i <= rf.Extent(); i++) if (fk[i] == (k == 2 ? 3 : 2)) r->ops[op].l[0].push_back(fr[i]);
        if (!ok) { r->ops[op].named = false; r->ops[op].why = "Thicken: a face / edge of the result was not traced to the sheet"; }
        *out = r; return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "Thicken operation failed. (OpenCASCADE: %s)", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "Thicken operation failed."); return 0; }
}
OcsBody *ocs_from_xt(const uint8_t *xb, size_t n, double scale, char *err, size_t errn) {
    char path[2200] = "";
    if (!xt_schema_find(xb, n, path, sizeof path) || !path[0]) { if (err) snprintf(err, errn, "no Parasolid schema file for this solid"); return nullptr; }
    auto S = xtocc::load_schema(path); if (!S) { if (err) snprintf(err, errn, "cannot read %s", path); return nullptr; }
    try {
        xtocc::Model m; std::string e; if (!xtocc::parse(*S, xb, n, m, e)) { if (err) snprintf(err, errn, "XT: %s", e.c_str()); return nullptr; }
        xtocc::Result r; if (!xtocc::build(m, scale, r)) { if (err) snprintf(err, errn, "XT: %s", r.error.c_str()); return nullptr; }
        OcsBody *b = new OcsBody; b->s = r.shape;
        /* a compound of one solid -> the solid */
        TopExp_Explorer x(r.shape, TopAbs_SOLID); if (x.More()) { TopoDS_Shape one = x.Current(); x.Next(); if (!x.More()) b->s = one; }
        return b;
    } catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return nullptr; }
}

/* sld-names2 (formats/surface_selection.md 7.10): a SldBodyOp's body (its own XT copy) with the op's records as FUN_1802656b0 makes them over
   FUN_18004a8f0's list: every edge kind 0, then every face kind 0x34, in the body's edge / face list order (ENODES / FNODES: XT node indices,
   xt_body_order_nodes). NULL + err when the XT does not translate or a listed node has no OCCT shape */
OcsBody *ocs_brick_from_xt(const uint8_t *xb, size_t n, double scale, const int *enodes, int ne, const int *fnodes, int nf, char *err, size_t errn) {
    char path[2200] = "";
    if (!xt_schema_find(xb, n, path, sizeof path) || !path[0]) { if (err) snprintf(err, errn, "no Parasolid schema file for this solid"); return nullptr; }
    auto S = xtocc::load_schema(path); if (!S) { if (err) snprintf(err, errn, "cannot read %s", path); return nullptr; }
    try {
        xtocc::Model m; std::string e; if (!xtocc::parse(*S, xb, n, m, e)) { if (err) snprintf(err, errn, "XT: %s", e.c_str()); return nullptr; }
        xtocc::Result r; if (!xtocc::build(m, scale, r)) { if (err) snprintf(err, errn, "XT not translated: %s", r.error.c_str()); return nullptr; }
        OcsBody *b = new OcsBody; b->s = r.shape;
        TopExp_Explorer x(r.shape, TopAbs_SOLID); if (x.More()) { TopoDS_Shape one = x.Current(); x.Next(); if (!x.More()) b->s = one; }
        b->ops.resize(1);
        for (int i = 0; i < ne; i++) {
            auto it = r.edge_of.find(enodes[i]); if (it == r.edge_of.end()) { if (err) snprintf(err, errn, "XT edge node %d has no OpenCASCADE edge", enodes[i]); delete b; return nullptr; }
            int q = add_rec(*b, 0, 0); b->nm.Bind(it->second, q); b->ops[0].l[0].push_back(q);
        }
        for (int i = 0; i < nf; i++) {
            auto it = r.face_of.find(fnodes[i]); if (it == r.face_of.end()) { if (err) snprintf(err, errn, "XT face node %d has no OpenCASCADE face", fnodes[i]); delete b; return nullptr; }
            int q = add_rec(*b, K_UNNAMED_FACE, 0); b->nm.Bind(it->second, q); b->ops[0].l[0].push_back(q);
        }
        return b;
    } catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return nullptr; }
}
int ocs_nrecs(const OcsBody *b) { return b ? (int)b->recs.size() : 0; }
const OcsRec *ocs_rec(const OcsBody *b, int i) { return b && i >= 0 && i < (int)b->recs.size() ? &b->recs[i] : nullptr; }
int ocs_nops(const OcsBody *b) { return b ? (int)b->ops.size() : 0; }
int ocs_op_list(const OcsBody *b, int op, int list, const int **idx) {
    *idx = nullptr; if (!b || op < 0 || op >= (int)b->ops.size() || list < 0 || list > 2) return 0;
    *idx = b->ops[op].l[list].data(); return (int)b->ops[op].l[list].size();
}
int ocs_op_named(const OcsBody *b, int op, char *why, size_t wn) {
    if (!b || op < 0 || op >= (int)b->ops.size()) { if (why) snprintf(why, wn, "no such op"); return 0; }
    if (why) snprintf(why, wn, "%s", b->ops[op].why.c_str());
    return b->ops[op].named ? 1 : 0;
}
int ocs_op_group(const OcsBody *b, int op) { return b && op >= 0 && op < (int)b->ops.size() ? b->ops[op].grp : -1; }
int ocs_op_tag(const OcsBody *b, int op) { return b && op >= 0 && op < (int)b->ops.size() ? b->ops[op].tag : -1; }
void ocs_op_set_tag(OcsBody *b, int op, int tag) { if (b && op >= 0 && op < (int)b->ops.size()) b->ops[op].tag = tag; }
int ocs_face_rec(const OcsBody *b, int face) {
    const TopTools_IndexedMapOfShape &m = bmaps(b).f; return face >= 0 && face < m.Extent() ? rec_of(*b, m(face + 1)) : -1;
}
int ocs_edge_rec(const OcsBody *b, int edge) {
    const TopTools_IndexedMapOfShape &m = bmaps(b).e; return edge >= 0 && edge < m.Extent() ? rec_of(*b, m(edge + 1)) : -1;
}

}  /* extern "C" */


/* ================================================================ Constant Fillet (formats/solid_fillet.md 3 / 5; occt_solid.h) */
namespace {
const uint32_t K_BLEND_FACE = 0x2e;     /* FUN_180036580: a blend face, ref1 = the record of the edge under it (topols[i]) */
const uint32_t K_BLEND_EDGE = 0x17;     /* 0x8000017: an edge of a blend face / any edge without a record, refs = its two faces */

/* what a face / edge of the shape being filleted came from: rec = its record before the op (-1 none), split = one of 2+ pieces,
   blend >= -1: a blend face (value = the record of the edge it replaced, -1 none: a vertex blend or an edge without a record) */
struct Prov { int rec = -1; bool split = false; int blend = -3; };

bool seam_or_degen(const TopoDS_Edge &E, const TopTools_IndexedDataMapOfShapeListOfShape &ef) {
    if (BRep_Tool::Degenerated(E)) return true;
    return on_seam(E, ef);
}

/* ours: OCCT rebuilds an edge / face it only trims (a neighbour of a fillet) as a new shape on the same 3D curve / surface, without
   history; Parasolid keeps the entity (its record stays, FUN_18004a4b0 lists only entities without a record). Such a shape is matched to the
   old one by its curve / surface handle. */
Handle(Geom_Curve) curve_of(const TopoDS_Shape &E) { double f, l; TopLoc_Location L; return BRep_Tool::Curve(TopoDS::Edge(E), L, f, l); }
Handle(Geom_Surface) surf_of(const TopoDS_Shape &F) { TopLoc_Location L; return BRep_Tool::Surface(TopoDS::Face(F), L); }

/* one MakeFillet build on S with edges L; the provenance (pv, indexed through P) carried to the result; rest = the input edges still to
   fillet (mitered), mapped to their images */
struct ChamEdge { double g1, g2; TopoDS_Face f1, f2; };     /* ocs_chamfer: the distances on the first face / the other one (Parasolid's range1 / range2) */
struct VarEdge { std::vector<double> s, r; };          /* ocs_var_fillet: the radius points of an edge (normalized edge parameter, radius) */
struct VarLaws { const std::vector<VarEdge> *ve; bool linear; };
bool var_laws(BRepFilletAPI_MakeFillet &mm, const std::vector<TopoDS_Edge> &L, const VarLaws &vl, std::string &err);
/* why the builder has no result, for the message (ours): OpenCASCADE's own report - the faulty contours (ChFiDS_ErrorStatus, where the first one is) and the
   faulty corners. MM = NULL: the chamfer / shell builder, which reports nothing */
std::string blend_why(BRepFilletAPI_MakeFillet *mm, const std::vector<TopoDS_Edge> &L, const char *what) {
    char b[420]; int nc = 0, nf = 0, nv = 0; std::string at;
    if (mm) try {
        nc = mm->NbContours(); nf = mm->NbFaultyContours(); nv = mm->NbFaultyVertices();
        if (nf > 0) {
            int ic = mm->FaultyContour(1); const char *st = "no reason given";
            switch (mm->StripeStatus(ic)) {
            case ChFiDS_StartsolFailure: st = "no start point for the blend was found (radius too large for the faces there?)"; break;
            case ChFiDS_WalkingFailure: st = "the blend could not be followed along the edge (radius too large?)"; break;
            case ChFiDS_TwistedSurface: st = "the blend surface twists (radius too large for the curvature?)"; break;
            default: break;
            }
            double x = 0, y = 0, z = 0; if (mm->NbEdges(ic) > 0) { BRepAdaptor_Curve c(mm->Edge(ic, 1)); gp_Pnt p = c.Value((c.FirstParameter() + c.LastParameter()) / 2); x = p.X(); y = p.Y(); z = p.Z(); }
            char q[220]; snprintf(q, sizeof q, "; the first one near X%.4g Y%.4g Z%.4g: %s", x, y, z, st); at = q;
        } else if (nv > 0) {
            gp_Pnt p = BRep_Tool::Pnt(mm->FaultyVertex(1)); char q[160]; snprintf(q, sizeof q, "; the first corner at X%.4g Y%.4g Z%.4g", p.X(), p.Y(), p.Z()); at = q;
        }
    } catch (Standard_Failure &) {}
    if (nf || nv) snprintf(b, sizeof b, "OpenCASCADE's %s builder (used here in place of Mastercam's Parasolid) failed on %d of %d edge chains and %d corners%s", what, nf, nc, nv, at.c_str());
    else snprintf(b, sizeof b, "OpenCASCADE's %s builder (used here in place of Mastercam's Parasolid) failed on these %d edges and reports no place", what, (int)L.size());
    return b;
}
/* ours (the reason OCCT's chamfer gives none, found 2026-12-12 on the TITAN 1M tutorial: a 0.01 chamfer along the top edges of a block whose
   vertical corners carry R0.01 fillets): a picked edge that is a circular arc whose chamfer distance on a face lying on the arc's centre side
   reaches the radius - the chamfer's edge on that face would be the arc offset to radius 0 (equal) or past its centre (larger).
   BRepFilletAPI_MakeChamfer has no result there (equal) or an invalid body (larger); Parasolid builds it. Returns "" when no such edge */
static std::string cham_arc_why(const std::vector<TopoDS_Edge> &E, const std::vector<ChamEdge> &CH) {
    for (size_t i = 0; i < E.size() && i < CH.size(); i++) try {
        BRepAdaptor_Curve c(E[i]); if (c.GetType() != GeomAbs_Circle) continue;
        double r = c.Circle().Radius(); gp_Pnt C = c.Circle().Location(), P = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
        gp_Vec v(P, C); if (v.Magnitude() < 1e-12) continue; v.Normalize();
        for (int k = 0; k < 2; k++) {
            const TopoDS_Face &F = k ? CH[i].f2 : CH[i].f1; double g = k ? CH[i].g2 : CH[i].g1;
            if (F.IsNull() || g < r - 1e-7) continue;
            BRepClass_FaceClassifier fc(F, P.Translated(v * std::min(r * 0.25, 1e-3)), 1e-7);
            if (fc.State() != TopAbs_IN) continue;
            char b[400]; snprintf(b, sizeof b, "; the cause: the chamfer distance %.6g on a face reaches the centre of the arc edge of radius %.6g at X%.4g Y%.4g Z%.4g "
                "(a round of that radius the chain runs over): the chamfer's edge on that face would shrink to a point%s - OpenCASCADE cannot build that (Parasolid can). "
                "A chamfer distance smaller than %.6g is built", g, r, P.X(), P.Y(), P.Z(), g > r + 1e-7 ? " and turn over" : "", r);
            return b;
        }
    } catch (Standard_Failure &) {}
    return "";
}
bool fillet_step(TopoDS_Shape &S, std::vector<TopoDS_Edge> &L, double r, std::vector<Prov> &pv, TopTools_DataMapOfShapeInteger &P,
                 std::vector<TopoDS_Edge> &rest, std::string &err, const std::vector<ChamEdge> *ch = nullptr,
                 BRepBuilderAPI_MakeShape *ext = nullptr, const std::vector<TopoDS_Shape> *gens = nullptr, const VarLaws *vl = nullptr) {
    std::unique_ptr<BRepFilletAPI_LocalOperation> mfp;
    if (ext) {}                                                       /* ocs_shell: the maker is built by the caller (gens = the shapes whose offsets are the new faces) */
    else if (ch) {                                                         /* PK_EDGE_set_blend_chamfer: ranges on the two faces */
        auto *mc = new BRepFilletAPI_MakeChamfer(S); mfp.reset(mc);
        for (size_t i = 0; i < L.size(); i++) {
            if (g_abort.load()) { err = "cancelled"; return false; }
            g_prog = (double)i / (double)L.size();
            if ((*ch)[i].f1.IsNull()) mc->Add((*ch)[i].g1, L[i]); else mc->Add((*ch)[i].g1, (*ch)[i].g2, L[i], (*ch)[i].f1);
        }
    } else {
        auto *mm = new BRepFilletAPI_MakeFillet(S, ChFi3d_Rational); mfp.reset(mm);
        for (size_t i = 0; i < L.size(); i++) {   /* (a body's thousands of edges: nearly all of the time is here, so Cancel is looked at per edge) */
            if (g_abort.load()) { err = "cancelled"; return false; }
            g_prog = (double)i / (double)L.size(); mm->Add(vl ? (*vl->ve)[i].r[0] : r, L[i]);
        }
        if (vl && !var_laws(*mm, L, *vl, err)) return false;
    }
    BRepBuilderAPI_MakeShape &mf = ext ? *ext : (BRepBuilderAPI_MakeShape &)*mfp;
    if (!ext) { Handle(OcsProg) pi = new OcsProg; mf.Build(pi->Start()); }
    if (g_abort.load()) { err = "cancelled"; return false; }
    if (!mf.IsDone()) { err = blend_why(ext || ch ? nullptr : static_cast<BRepFilletAPI_MakeFillet *>(mfp.get()), L, ext ? "shell" : ch ? "chamfer" : "fillet"); return false; }
    TopoDS_Shape R = mf.Shape();
    if (R.IsNull()) { err = "no result"; return false; }
    TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(R, TopAbs_FACE, rf); TopExp::MapShapes(R, TopAbs_EDGE, re);
    TopTools_DataMapOfShapeInteger NP;
    std::map<const Standard_Transient *, int> ecurve, fsurf;          /* old edge curve / face surface -> provenance (unmatched only) */
    auto carry = [&](TopAbs_ShapeEnum ty) {
        TopTools_IndexedMapOfShape m; TopExp::MapShapes(S, ty, m);
        const TopTools_IndexedMapOfShape &rm = ty == TopAbs_FACE ? rf : re;
        for (int i = 1; i <= m.Extent(); i++) {
            const TopoDS_Shape &X = m(i);
            if (!P.IsBound(X)) continue;
            int q = P.Find(X);
            if (rm.Contains(X)) { NP.Bind(X, q); continue; }
            if (mf.IsDeleted(X)) continue;
            TopTools_ListOfShape M = mf.Modified(X);
            std::vector<TopoDS_Shape> img;
            for (TopTools_ListIteratorOfListOfShape it(M); it.More(); it.Next()) if (it.Value().ShapeType() == ty && rm.Contains(it.Value())) img.push_back(it.Value());
            if (img.empty()) {                                       /* no history: the curve / surface match below (ours) */
                if (ty == TopAbs_EDGE) { Handle(Geom_Curve) c = curve_of(X); if (!c.IsNull()) ecurve[c.get()] = q; }
                else { Handle(Geom_Surface) s = surf_of(X); if (!s.IsNull()) fsurf[s.get()] = q; }
                continue;
            }
            for (auto &y : img) { Prov p = pv[q]; if (img.size() > 1) p.split = true; pv.push_back(p); NP.Bind(y, (int)pv.size() - 1); }
        }
    };
    carry(TopAbs_FACE); carry(TopAbs_EDGE);
    /* the blend faces: Generated(edge) -> the edge's record; Generated(vertex) -> a vertex blend (no edge record) */
    std::vector<TopoDS_Shape> GL; if (gens) GL = *gens; else for (auto &e : L) GL.push_back(e);
    for (auto &e : GL) {
        int er = P.IsBound(e) ? pv[P.Find(e)].rec : -1;
        if (P.IsBound(e) && pv[P.Find(e)].split) er = -1;
        TopTools_ListOfShape G = mf.Generated(e);
        for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next())
            if (it.Value().ShapeType() == TopAbs_FACE && rf.Contains(it.Value()) && !NP.IsBound(it.Value())) { Prov p; p.blend = er; pv.push_back(p); NP.Bind(it.Value(), (int)pv.size() - 1); }
    }
    TopTools_IndexedMapOfShape vm; TopExp::MapShapes(S, TopAbs_VERTEX, vm);
    for (int i = 1; i <= vm.Extent(); i++) {
        TopTools_ListOfShape G = mf.Generated(vm(i));
        for (TopTools_ListIteratorOfListOfShape it(G); it.More(); it.Next())
            if (it.Value().ShapeType() == TopAbs_FACE && rf.Contains(it.Value()) && !NP.IsBound(it.Value())) { Prov p; p.blend = -1; pv.push_back(p); NP.Bind(it.Value(), (int)pv.size() - 1); }
    }
    for (int i = 1; i <= re.Extent(); i++) if (!NP.IsBound(re(i))) {
        Handle(Geom_Curve) c = curve_of(re(i)); auto f = c.IsNull() ? ecurve.end() : ecurve.find(c.get());
        if (f != ecurve.end()) { NP.Bind(re(i), f->second); ecurve.erase(f); }
    }
    for (int i = 1; i <= rf.Extent(); i++) if (!NP.IsBound(rf(i))) {
        Handle(Geom_Surface) s = surf_of(rf(i)); auto f = s.IsNull() ? fsurf.end() : fsurf.find(s.get());
        if (f != fsurf.end()) { NP.Bind(rf(i), f->second); fsurf.erase(f); }
    }
    /* the edges still to fillet (mitered): their images in R (FUN_18004b210 maps a replaced input edge to its successor) */
    std::vector<TopoDS_Edge> nr;
    for (auto &e : rest) {
        if (re.Contains(e)) { nr.push_back(e); continue; }
        if (mf.IsDeleted(e)) continue;
        TopTools_ListOfShape M = mf.Modified(e); bool any = false;
        for (TopTools_ListIteratorOfListOfShape it(M); it.More(); it.Next()) if (it.Value().ShapeType() == TopAbs_EDGE && re.Contains(it.Value())) { nr.push_back(TopoDS::Edge(it.Value())); any = true; }
        if (!any) { Handle(Geom_Curve) c = curve_of(e);
            for (int i = 1; i <= re.Extent() && !c.IsNull(); i++) if (curve_of(re(i)).get() == c.get()) { nr.push_back(TopoDS::Edge(re(i))); break; } }
    }
    rest = nr;
    S = R; P = NP;
    return true;
}

/* ocs_var_fillet's radius laws (formats/solid_fillet.md 12.6): per contour, the points of its edges (s = normalized edge parameter, FUN_18003a820) placed on
   the contour by their arc length (the edges in contour order, each traversed along the contour), SetRadius(UandR, IC, 1) with U relative to the contour.
   OCCT interpolates UandR (Law_Interpol); Smooth = the points as they are; Linear = the straight lines between the points sampled 16 times per segment
   (with two points UandR is exactly linear; the sampling keeps the law within 0.03 % of the closed-form volume of a 2-4-2 law, ~/mastercam-re/work/occt/fillet2
   lawtest.cpp). ours: Parasolid's law between the points (BLECVR with / without option 0x3e85) is NOT DECODED; SetLaw needs the spine built (not usable). */
bool var_laws(BRepFilletAPI_MakeFillet &mm, const std::vector<TopoDS_Edge> &L, const VarLaws &vl, std::string &err) {
    for (int ic = 1; ic <= mm.NbContours(); ic++) {
        int ne = mm.NbEdges(ic); std::vector<TopoDS_Edge> ce; std::vector<int> ci; std::vector<double> len; std::vector<bool> fwd;
        for (int j = 1; j <= ne; j++) {
            TopoDS_Edge Ej = mm.Edge(ic, j); int idx = -1;
            for (size_t i = 0; i < L.size(); i++) if (L[i].IsSame(Ej)) idx = (int)i;
            if (idx < 0) { err = "NOT PORTED: a variable fillet whose tangent chain (Propagate along tangencies) runs over an edge that has no radius points"; return false; }
            ce.push_back(L[idx]); ci.push_back(idx);
            BRepAdaptor_Curve ac(L[idx]); double l = GCPnts_AbscissaPoint::Length(ac, ac.FirstParameter(), ac.LastParameter());
            if (!(l > 0)) { err = "an edge of zero length"; return false; }
            len.push_back(l);
        }
        for (int j = 0; j < ne; j++) {                          /* the direction of each edge along the contour: by the vertex shared with its neighbour */
            TopoDS_Vertex a1, a2; TopExp::Vertices(ce[j], a1, a2); bool f = true;
            if (ne > 1) {
                int o = j + 1 < ne ? j + 1 : j - 1; TopoDS_Vertex b1, b2; TopExp::Vertices(ce[o], b1, b2);
                bool endShared = a2.IsSame(b1) || a2.IsSame(b2), startShared = a1.IsSame(b1) || a1.IsSame(b2);
                f = o > j ? endShared && !(startShared && !endShared) : startShared;
                if (o > j && !endShared && startShared) f = false;
            }
            fwd.push_back(f);
        }
        double tot = 0; for (double l : len) tot += l;
        std::vector<std::pair<double, double>> ur; double cum = 0;
        for (int j = 0; j < ne; j++) {
            const VarEdge &v = (*vl.ve)[ci[j]];
            if (v.s.size() < 2 || v.s.size() != v.r.size()) { err = "a variable fillet edge needs two radius points"; return false; }
            BRepAdaptor_Curve ac(ce[j]); double t0 = ac.FirstParameter(), t1 = ac.LastParameter();
            for (size_t i = 0; i < v.s.size(); i++) {
                if (!(v.r[i] > 0)) { err = "NOT PORTED: a radius of 0 at a variable fillet point (OpenCASCADE's blend needs a positive radius)"; return false; }
                double a = v.s[i] <= 0 ? 0 : v.s[i] >= 1 ? len[j] : GCPnts_AbscissaPoint::Length(ac, t0, t0 + v.s[i] * (t1 - t0));
                ur.push_back({ (cum + (fwd[j] ? a : len[j] - a)) / tot, v.r[i] });
            }
            cum += len[j];
        }
        std::stable_sort(ur.begin(), ur.end(), [](const std::pair<double, double> &x, const std::pair<double, double> &y) { return x.first < y.first; });
        std::vector<std::pair<double, double>> q; for (auto &x : ur) { if (!q.empty() && x.first - q.back().first < 1e-9) q.back() = x; else q.push_back(x); }
        if (q.size() < 2) { err = "a variable fillet contour needs two distinct radius points"; return false; }
        q.front().first = 0; q.back().first = 1;
        std::vector<std::pair<double, double>> d;
        for (size_t i = 0; i < q.size(); i++) {
            d.push_back(q[i]);
            if (vl.linear && q.size() > 2 && i + 1 < q.size()) for (int k = 1; k < 16; k++) { double t = k / 16.0; d.push_back({ q[i].first + t * (q[i + 1].first - q[i].first), q[i].second + t * (q[i + 1].second - q[i].second) }); }
        }
        TColgp_Array1OfPnt2d pr(1, (int)d.size()); for (size_t i = 0; i < d.size(); i++) pr((int)i + 1) = gp_Pnt2d(d[i].first, d[i].second);
        mm.SetRadius(pr, ic, 1);
    }
    return true;
}
}  // namespace

namespace {
const uint32_t K_SHELL_FACE = 0x32, K_SHELL_FACE0 = 0x3a, K_SHELL_EDGE = 0x1c;   /* ps_shell_body / FUN_180051510 (formats/solid_shell.md): faces made from a source face with / without a record, edges */
}
/* the names of a blend-like op's result (FUN_180036580's tail + FUN_18004b9b0 + FUN_18004a4b0; ps_shell_body's loop with kinds 0x32 / 0x3a faces and 0x1c edges for shell) */
static void name_result(OcsBody *r, const OcsBody *b, TopoDS_Shape &S, TopTools_DataMapOfShapeInteger &P, std::vector<Prov> &pv, int op, int mode) {
    const bool shell = mode == 1;   /* 0 blend (fillet / chamfer), 1 shell, 2 boolean: a new edge is 0x18 (FUN_18003e630 0x8000018, solid_history.md 3.2) */
    /* the names (FUN_180036580's tail + FUN_18004b9b0 + FUN_18004a4b0): faces first (an edge's refs are faces' final names) */
    TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(S, TopAbs_FACE, rf); TopExp::MapShapes(S, TopAbs_EDGE, re);
    TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(S, TopAbs_EDGE, TopAbs_FACE, ef);
    TopTools_DataMapOfShapeInteger fin; std::vector<int> n1e, n1f; std::vector<char> kept(r->recs.size(), 0);
    for (int i = 1; i <= rf.Extent(); i++) {
        int q = P.IsBound(rf(i)) ? P.Find(rf(i)) : -1; Prov pr = q >= 0 ? pv[q] : Prov();
        int nr;
        if (pr.blend >= -1) nr = shell ? (pr.blend >= 0 ? add_rec(*r, K_SHELL_FACE, op, OCS_REF_REC, pr.blend) : add_rec(*r, K_SHELL_FACE0, op)) : add_rec(*r, K_BLEND_FACE, op, pr.blend >= 0 ? OCS_REF_REC : OCS_REF_NONE, pr.blend >= 0 ? pr.blend : 0);
        else if (pr.rec >= 0 && pr.split) nr = add_rec(*r, K_SPLIT_FACE, op, OCS_REF_REC, pr.rec);
        else if (pr.rec >= 0 && !kept[pr.rec]) { fin.Bind(rf(i), pr.rec); kept[pr.rec] = 1; continue; }
        else nr = add_rec(*r, K_UNNAMED_FACE, op);
        n1f.push_back(nr); fin.Bind(rf(i), nr);
    }
    for (int i = 1; i <= re.Extent(); i++) {
        const TopoDS_Edge &E1 = TopoDS::Edge(re(i));
        if (seam_or_degen(E1, ef)) continue;                         /* no Parasolid edge (formats/occt_xt.md 2) */
        int q = P.IsBound(E1) ? P.Find(E1) : -1; Prov pr = q >= 0 ? pv[q] : Prov();
        int nr;
        if (pr.rec >= 0 && pr.split) nr = add_rec(*r, K_SPLIT_EDGE, op, OCS_REF_REC, pr.rec);
        else if (pr.rec >= 0 && !kept[pr.rec]) { fin.Bind(E1, pr.rec); kept[pr.rec] = 1; continue; }
        else {
            int fr[2] = { -1, -1 }, k = 0;
            if (ef.Contains(E1)) for (TopTools_ListIteratorOfListOfShape it(ef.FindFromKey(E1)); it.More() && k < 2; it.Next()) {
                if (k == 1 && it.Value().IsSame(ef.FindFromKey(E1).First())) continue;
                fr[k++] = fin.IsBound(it.Value()) ? fin.Find(it.Value()) : -1;
            }
            nr = add_rec(*r, shell ? K_SHELL_EDGE : mode == 2 ? 0x18 : K_BLEND_EDGE, op, fr[0] >= 0 ? OCS_REF_REC : OCS_REF_NONE, fr[0], fr[1] >= 0 ? OCS_REF_REC : OCS_REF_NONE, fr[1]);
        }
        n1e.push_back(nr); fin.Bind(E1, nr);
    }
    /* n3: the input's records that are no longer on the body (edges first, then faces, as FUN_18004a8f0 lists them) */
    std::vector<int> ge, gf;
    TopTools_IndexedMapOfShape bf, be; TopExp::MapShapes(b->s, TopAbs_FACE, bf); TopExp::MapShapes(b->s, TopAbs_EDGE, be);
    for (int i = 1; i <= be.Extent(); i++) { int q = rec_of(*b, be(i)); if (q >= 0 && !kept[q]) ge.push_back(q); }
    for (int i = 1; i <= bf.Extent(); i++) { int q = rec_of(*b, bf(i)); if (q >= 0 && !kept[q]) gf.push_back(q); }
    OcsBody::Op &O = r->ops[op];
    O.l[0] = n1e; O.l[0].insert(O.l[0].end(), n1f.begin(), n1f.end());
    O.l[2] = ge; O.l[2].insert(O.l[2].end(), gf.begin(), gf.end());
    bool prev = true; for (int k = 0; k < op; k++) if (!r->ops[k].named) prev = false;
    if (!prev) { O.named = false; O.why = "an earlier op's names"; }
    r->nm.Clear();
    for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(fin); it.More(); it.Next()) r->nm.Bind(it.Key(), it.Value());
    r->s = S;
}
extern "C" {
static int blend_run(const OcsBody *b, const int *edges, int ne, double radius, int mitered, const OcsChamP *cp, const int *sides, OcsBody **out, char *err, size_t errn);
int ocs_fillet(const OcsBody *b, const int *edges, int ne, const OcsFilP *p, OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull() || !p || !(p->radius > 0)) { if (err) snprintf(err, errn, "no body / radius"); return 0; }
    return blend_run(b, edges, ne, p->radius, p->mitered, nullptr, nullptr, out, err, errn);
}
/* the interior dihedral angle of the solid at the edge (ps_get_edge_angle, formats/solid_chamfer.md 2): the angle between the two faces' inward
   directions at the middle of the edge, 2 pi minus it when the solid lies on the reflex side; 0 = not found */
static double edge_theta(const OcsBody *b, const TopoDS_Edge &E, const TopoDS_Face &F1, const TopoDS_Face &F2) {
    double t0, t1; Handle(Geom2d_Curve) c1 = BRep_Tool::CurveOnSurface(E, F1, t0, t1), c2 = BRep_Tool::CurveOnSurface(E, F2, t0, t1);
    if (c1.IsNull() || c2.IsNull()) return 0;
    double tm = 0.5 * (t0 + t1); BRepAdaptor_Curve ac(E); gp_Pnt P; gp_Vec T; ac.D1(tm, P, T);
    if (T.Magnitude() < 1e-12) return 0; T.Normalize();
    gp_Vec in[2]; const TopoDS_Face *FF[2] = { &F1, &F2 }; Handle(Geom2d_Curve) cc[2] = { c1, c2 };
    for (int k = 0; k < 2; k++) {
        gp_Pnt2d q; gp_Vec2d d2; double u0, u1; Handle(Geom2d_Curve) c = BRep_Tool::CurveOnSurface(E, *FF[k], u0, u1); c->D1(0.5 * (u0 + u1), q, d2);
        BRepAdaptor_Surface sf(*FF[k]); gp_Pnt SP; gp_Vec Su, Sv; sf.D1(q.X(), q.Y(), SP, Su, Sv);
        bool ok = false;
        for (int sg = -1; sg <= 1 && !ok; sg += 2) {                       /* the side of the edge's pcurve that is inside the face */
            gp_Vec2d nrm(-d2.Y() * sg, d2.X() * sg); double l = nrm.Magnitude(); if (l < 1e-14) return 0; nrm /= l;
            double h = 1e-4 * (sf.LastUParameter() - sf.FirstUParameter() + sf.LastVParameter() - sf.FirstVParameter());
            BRepClass_FaceClassifier fc(*FF[k], gp_Pnt2d(q.X() + nrm.X() * h, q.Y() + nrm.Y() * h), 1e-9);
            if (fc.State() == TopAbs_IN) { gp_Vec v = Su * nrm.X() + Sv * nrm.Y(); v -= T * v.Dot(T); if (v.Magnitude() < 1e-14) return 0; v.Normalize(); in[k] = v; ok = true; }
        }
        if (!ok) return 0;
    }
    double c = in[0].Dot(in[1]); c = c > 1 ? 1 : c < -1 ? -1 : c; double th = acos(c);
    gp_Vec bis = in[0] + in[1]; if (bis.Magnitude() < 1e-9) return th;
    bis.Normalize(); double hh = 1e-3 * (1.0 + P.XYZ().Modulus());
    BRepClass3d_SolidClassifier sc(b->s, gp_Pnt(P.XYZ() + bis.XYZ() * hh), 1e-7);
    return sc.State() == TopAbs_IN ? th : 2 * M_PI - th;
}
int ocs_chamfer(const OcsBody *b, const int *edges, const int *sides, int ne, const OcsChamP *p, OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull() || !p || !(p->d1 > 0)) { if (err) snprintf(err, errn, "no body / distance"); return 0; }
    return blend_run(b, edges, ne, 0, 0, p, sides, out, err, errn);
}
static int blend_run(const OcsBody *b, const int *edges, int ne, double radius, int mitered, const OcsChamP *cp, const int *sides, OcsBody **out, char *err, size_t errn) {
    struct OcsFilP2 { double radius; int mitered; } P2 = { radius, mitered }; const OcsFilP2 *p = &P2;
    try {
        OcsBody *r = new OcsBody(*b); r->ref = 1;
        int op = (int)r->ops.size(); r->ops.resize(op + 1);
        TopTools_IndexedMapOfShape em; TopExp::MapShapes(b->s, TopAbs_EDGE, em);
        std::vector<TopoDS_Edge> E; std::vector<ChamEdge> CH; bool chamfered = cp != nullptr;
        TopTools_IndexedMapOfShape fmap; TopExp::MapShapes(b->s, TopAbs_FACE, fmap);
        for (int i = 0; i < ne; i++) if (edges[i] >= 0 && edges[i] < em.Extent()) {
            TopoDS_Edge e = TopoDS::Edge(em(edges[i] + 1)); bool dup = false;
            for (auto &x : E) if (x.IsSame(e)) dup = true;
            if (dup) continue;
            if (chamfered) {                                                  /* FUN_180032890 steps 1-4 (formats/solid_chamfer.md 2) */
                int f[2]; if (ocs_edge_faces(b, edges[i], f) < 2) continue;   /* a smooth / one-face edge has no chamfer */
                if (ocs_edge_smooth(b, edges[i])) continue;                    /* PK_EDGE_is_smooth: skipped */
                TopoDS_Face F1 = TopoDS::Face(fmap(f[0] + 1)), F2 = TopoDS::Face(fmap(f[1] + 1));
                double th = edge_theta(b, e, F1, F2);
                if (th > 0) th = fabs(M_PI - th);                              /* ps_get_edge_angle = acos(n1 . n2) of the outward normals = the turning angle (oracle: tools/peloader --ps, a 120 degree prism edge) */
                if (th <= 0) { delete r; if (err) snprintf(err, errn, "the angle between the faces of an edge could not be found (message 0x13d)"); return 0; }
                double d1 = cp->d1, d2 = cp->d1;
                if (cp->type == 1) d2 = cp->d2;
                else if (cp->type == 2) {
                    double a = cp->d2 * M_PI / 180;
                    if (th - 1e-7 < a) { delete r; if (err) snprintf(err, errn, "the chamfer angle must be smaller than the angle between the faces (message 0x13f)"); return 0; }
                    d2 = sin(a) * d1 / cos((a - th) + M_PI / 2);
                }
                double phi = M_PI - th, s1 = sin(phi);
                if (fabs(s1) < 1e-7) continue;                                  /* |cross| < tol: message 0x141 in Mastercam; a flat edge is skipped above */
                /* Parasolid's ranges (|t|, |s|) = ((d1 - d2 cos phi) / sin phi, (d1 cos phi - d2) / sin phi) put d1 / d2 as the lengths along the faces (verified on the
                   real kernel, tools/peloader --ps: a 120 degree prism edge, d1 = 0.01 / d2 = 0.02 gives 0.01 along the first fin's face and 0.02 along the other): OCCT's
                   MakeChamfer takes those lengths directly. */
                int side = sides ? sides[i] : 0;
                ChamEdge ce; ce.g1 = side ? d2 : d1; ce.g2 = side ? d1 : d2; ce.f1 = F1; ce.f2 = F2; CH.push_back(ce);
            }
            E.push_back(e);
        }
        if (E.empty()) { *out = r; return 1; }                         /* FUN_180036310: nothing left, success, no change */
        std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P;       /* provenance = the input names */
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(b->nm); it.More(); it.Next()) { Prov q; q.rec = it.Value(); pv.push_back(q); P.Bind(it.Key(), (int)pv.size() - 1); }
        TopoDS_Shape S = b->s; std::string e;
        if (!p->mitered) {                                             /* all edges in one PK_EDGE_set_blend_constant + PK_BODY_fix_blends */
            std::vector<TopoDS_Edge> none;
            if (!fillet_step(S, E, p->radius, pv, P, none, e, chamfered ? &CH : nullptr)) { delete r; if (chamfered) e += cham_arc_why(E, CH); if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
        } else {                                                       /* ps_fillet's per-edge loop: one edge, then the rest carried */
            std::vector<TopoDS_Edge> rest(E.begin(), E.end());
            while (!rest.empty()) {
                std::vector<TopoDS_Edge> one(1, rest[0]); rest.erase(rest.begin());
                if (!fillet_step(S, one, p->radius, pv, P, rest, e)) { delete r; if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
            }
        }
        if (volume_of(S) <= 0 || !BRepCheck_Analyzer(S).IsValid()) { delete r; if (err) snprintf(err, errn, "the %s body is not valid%s", chamfered ? "chamfered" : "filleted", chamfered ? cham_arc_why(E, CH).c_str() : ""); return 0; }
        name_result(r, b, S, P, pv, op, false);
        *out = r; return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}

/* Variable Fillet (formats/solid_fillet.md 12; occt_solid.h): one MakeFillet with every edge (sld_var_fillet: one BLECVR per edge, then one fix of the body,
   FUN_18003a820 / FUN_180036580), the radius laws of var_laws; names as the constant fillet's */
int ocs_var_fillet(const OcsBody *b, const int *edges, int ne, const int *k, const double *const *s, const double *const *r, int linear,
                   OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull()) { if (err) snprintf(err, errn, "no body"); return 0; }
    try {
        OcsBody *R = new OcsBody(*b); R->ref = 1;
        int op = (int)R->ops.size(); R->ops.resize(op + 1);
        TopTools_IndexedMapOfShape em; TopExp::MapShapes(b->s, TopAbs_EDGE, em);
        std::vector<TopoDS_Edge> E; std::vector<VarEdge> V;
        for (int i = 0; i < ne; i++) if (edges[i] >= 0 && edges[i] < em.Extent()) {
            TopoDS_Edge e = TopoDS::Edge(em(edges[i] + 1)); bool dup = false;
            for (auto &x : E) if (x.IsSame(e)) dup = true;
            if (dup) continue;
            VarEdge ve; for (int j = 0; j < k[i]; j++) { ve.s.push_back(s[i][j]); ve.r.push_back(r[i][j]); }
            E.push_back(e); V.push_back(ve);
        }
        if (E.empty()) { *out = R; return 1; }
        std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P;
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(b->nm); it.More(); it.Next()) { Prov q; q.rec = it.Value(); pv.push_back(q); P.Bind(it.Key(), (int)pv.size() - 1); }
        TopoDS_Shape S = b->s; std::string e; std::vector<TopoDS_Edge> none; VarLaws vl = { &V, linear != 0 };
        if (!fillet_step(S, E, 0, pv, P, none, e, nullptr, nullptr, nullptr, &vl)) { delete R; if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
        if (volume_of(S) <= 0 || !BRepCheck_Analyzer(S).IsValid()) { delete R; if (err) snprintf(err, errn, "the filleted body is not valid"); return 0; }
        name_result(R, b, S, P, pv, op, false);
        *out = R; return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}
int ocs_edge_verts(const OcsBody *b, int edge, int v[2]) {
    v[0] = v[1] = -1; if (!b || b->s.IsNull()) return 0;
    TopTools_IndexedMapOfShape em, vm; TopExp::MapShapes(b->s, TopAbs_EDGE, em); TopExp::MapShapes(b->s, TopAbs_VERTEX, vm);
    if (edge < 0 || edge >= em.Extent()) return 0;
    TopoDS_Vertex V1, V2; TopExp::Vertices(TopoDS::Edge(em(edge + 1)), V1, V2);
    if (!V1.IsNull()) v[0] = vm.FindIndex(V1) - 1;
    if (!V2.IsNull()) v[1] = vm.FindIndex(V2) - 1;
    return 1;
}
int ocs_edge_eval(const OcsBody *b, int edge, double s, double p[3]) {
    if (!b || b->s.IsNull()) return 0;
    const TopTools_IndexedMapOfShape &em = bmaps(b).e; if (edge < 0 || edge >= em.Extent()) return 0;
    try { BRepAdaptor_Curve ac(TopoDS::Edge(em(edge + 1))); gp_Pnt q = ac.Value(ac.FirstParameter() + s * (ac.LastParameter() - ac.FirstParameter()));
          p[0] = q.X(); p[1] = q.Y(); p[2] = q.Z(); return 1; } catch (...) { return 0; }
}
int ocs_edge_nearest(const OcsBody *b, int edge, const double o[3], const double d[3], double *s, double *dist) {
    if (!b || b->s.IsNull()) return 0;
    const TopTools_IndexedMapOfShape &em = bmaps(b).e; if (edge < 0 || edge >= em.Extent()) return 0;
    try {
        BRepAdaptor_Curve ac(TopoDS::Edge(em(edge + 1))); double t0 = ac.FirstParameter(), t1 = ac.LastParameter();
        gp_Dir dir(d[0], d[1], d[2]); gp_Lin ln(gp_Pnt(o[0], o[1], o[2]), dir);
        /* sampled, then refined by halving around the best sample (ours: PK_TOPOL_range_vector's method is Parasolid's) */
        int N = 200; double bt = t0, bd = 1e300;
        for (int i = 0; i <= N; i++) { double t = t0 + (t1 - t0) * i / N; double dd = ln.Distance(ac.Value(t)); if (dd < bd) { bd = dd; bt = t; } }
        double h = (t1 - t0) / N;
        for (int it = 0; it < 60; it++) { h *= 0.5; for (int sg = -1; sg <= 1; sg += 2) { double t = bt + sg * h; if (t < t0 || t > t1) continue; double dd = ln.Distance(ac.Value(t)); if (dd < bd) { bd = dd; bt = t; } } }
        *s = (t1 > t0) ? (bt - t0) / (t1 - t0) : 0; *dist = bd; return 1;
    } catch (...) { return 0; }
}
/* Face to Face Fillet (formats/solid_fillet.md 13): the edges common to a face of each set; each is filleted with the radius in one MakeFillet (the
   rolling-ball blend between the two walls along their common edge - the same surface PK_FACE_make_blend makes there, [inferred] 13.6) */
int ocs_fxf(const OcsBody *b, const int *f1, int n1, const int *f2, int n2, double radius, int propagate, OcsBody **out, int *why, char *err, size_t errn) {
    *out = nullptr; *why = 0; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull() || !(radius > 0)) { if (err) snprintf(err, errn, "no body / radius"); return 0; }
    try {
        TopTools_IndexedMapOfShape fm, em; TopExp::MapShapes(b->s, TopAbs_FACE, fm); TopExp::MapShapes(b->s, TopAbs_EDGE, em);
        const TopTools_IndexedDataMapOfShapeListOfShape &ef = bmap_ef(b);
        auto in = [&](const TopoDS_Shape &F, const int *fs, int n) { for (int i = 0; i < n; i++) if (fs[i] >= 0 && fs[i] < fm.Extent() && fm(fs[i] + 1).IsSame(F)) return true; return false; };
        std::vector<int> common;
        for (int i = 1; i <= em.Extent(); i++) {
            if (!ef.Contains(em(i))) continue;
            const TopTools_ListOfShape &l = ef.FindFromKey(em(i)); if (l.Extent() != 2) continue;
            const TopoDS_Shape &A = l.First(), &B = l.Last();
            if (A.IsSame(B)) continue;                                         /* a seam */
            if ((in(A, f1, n1) && in(B, f2, n2)) || (in(B, f1, n1) && in(A, f2, n2))) {
                if (ocs_edge_smooth(b, i - 1)) continue;                       /* tangent walls meet without an edge to blend */
                common.push_back(i - 1);
            }
        }
        if (common.empty()) { *why = 1; if (err) snprintf(err, errn, "the two face sets have no common edge"); return 0; }
        if (!propagate) {                                                     /* OCCT's contour runs over tangent edges: only when it stays on the common edges */
            BRepFilletAPI_MakeFillet mf(b->s, ChFi3d_Rational);
            for (int e : common) mf.Add(radius, TopoDS::Edge(em(e + 1)));
            for (int ic = 1; ic <= mf.NbContours(); ic++) for (int j = 1; j <= mf.NbEdges(ic); j++) {
                bool ok = false; for (int e : common) if (em(e + 1).IsSame(mf.Edge(ic, j))) ok = true;
                if (!ok) { *why = 2; if (err) snprintf(err, errn, "the tangent continuation of a common edge leaves the face sets"); return 0; }
            }
        }
        OcsFilP p = { radius, 0, 0, 1 };
        if (!ocs_fillet(b, common.data(), (int)common.size(), &p, out, err, errn)) return 0;
        /* FUN_180035800's names: a blend face is kind 0x53 with ref1 / ref2 = the records of its two walls (PK_FACE_make_blend's topols pair: the selection-1 face,
           the selection-2 face; corpus: Benchmark 3_0 ops 17-19, ref1 = list A's first, ref2 = its second); here the walls are the common edge's two faces.
           A blend face without an edge under it (a vertex blend) keeps no refs (ours). */
        OcsBody *R = *out; int op = (int)R->ops.size() - 1;
        for (int ri : R->ops[op].l[0]) {
            OcsRec &rc = R->recs[ri]; if (rc.kind != 0x2e) continue;
            rc.kind = 0x53;
            if (rc.r1t != OCS_REF_REC) { rc.r1t = rc.r2t = OCS_REF_NONE; rc.r1 = rc.r2 = 0; continue; }
            int er = (int)rc.r1; int64_t w1 = -1, w2 = -1;
            for (int e : common) { if (rec_of(*b, em(e + 1)) != er) continue;
                const TopTools_ListOfShape &l = ef.FindFromKey(em(e + 1)); const TopoDS_Shape &A = l.First(), &B = l.Last();
                bool a1 = in(A, f1, n1); w1 = rec_of(*b, a1 ? A : B); w2 = rec_of(*b, a1 ? B : A); break; }
            rc.r1t = w1 >= 0 ? OCS_REF_REC : OCS_REF_NONE; rc.r1 = w1 >= 0 ? w1 : 0; rc.r2t = w2 >= 0 ? OCS_REF_REC : OCS_REF_NONE; rc.r2 = w2 >= 0 ? w2 : 0;
        }
        return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}


/* Shell (formats/solid_shell.md; sld_shell 0x180166370 -> ps_shell_body 0x1800510b0 -> PK_BODY_hollow_2): faces = the faces to open (the pierce faces), none = a closed cavity.
   dir 0 (Direction 1): offset -t1 (inward); dir 1 (Direction 2): +t2 (outward); dir 2 (Both): the body hollowed by -t1 united with a copy hollowed by +t2.
   Names (ps_shell_body, FUN_180051510): a face made from a source face = kind 0x32 refs its record (0x3a none), an edge without a name = 0x1c refs its two faces.
   Cavity and Both are built but their names are not made (the op is marked unnamed: the save says why). OCCT's sharp-corner join (GeomAbs_Intersection) stands in for PK's. */
int ocs_shell(const OcsBody *b, const int *faces, int nf, const OcsShellP *p, OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull() || !p) { if (err) snprintf(err, errn, "no body"); return 0; }
    const double tol = 1e-5;
    try {
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(b->s, TopAbs_FACE, fm);
        TopTools_ListOfShape closing; std::vector<int> open;
        for (int i = 0; i < nf; i++) if (faces[i] >= 0 && faces[i] < fm.Extent()) { bool dup = false; for (int k : open) if (k == faces[i]) dup = true; if (!dup) { open.push_back(faces[i]); closing.Append(fm(faces[i] + 1)); } }
        if (nf > 0 && open.empty()) { if (err) snprintf(err, errn, "Shell input face(s) not found."); return 0; }
        if ((int)open.size() >= fm.Extent()) { if (err) snprintf(err, errn, "Cannot shell body with all faces open."); return 0; }      /* sld 338 */
        OcsBody *r = new OcsBody(*b); r->ref = 1; int op = (int)r->ops.size(); r->ops.resize(op + 1);
        auto make = [&](const TopoDS_Shape &S, double off, bool named, std::vector<Prov> *pv, TopTools_DataMapOfShapeInteger *P, TopoDS_Shape &R, std::string &e) -> bool {
            TopTools_ListOfShape cl; TopTools_IndexedMapOfShape f2; TopExp::MapShapes(S, TopAbs_FACE, f2);
            for (int k : open) cl.Append(fm(k + 1));
            if (open.empty()) {                                      /* a closed hollow: the body minus its own inward offset */
                BRepOffsetAPI_MakeOffsetShape mo; mo.PerformByJoin(S, off, tol, BRepOffset_Skin, false, false, GeomAbs_Intersection);
                if (!mo.IsDone()) { e = "BRepOffsetAPI_MakeOffsetShape: not done"; return false; }
                BRepAlgoAPI_Cut cut(S, mo.Shape()); if (!cut.IsDone()) { e = "cut of the inner offset failed"; return false; }
                R = cut.Shape(); return !R.IsNull();
            }
            BRepOffsetAPI_MakeThickSolid mk; mk.MakeThickSolidByJoin(S, cl, off, tol, BRepOffset_Skin, false, false, GeomAbs_Intersection);
            if (!mk.IsDone()) { e = "BRepOffsetAPI_MakeThickSolid: not done"; return false; }
            if (!named) { R = mk.Shape(); return !R.IsNull(); }
            std::vector<TopoDS_Shape> gens; for (int i = 1; i <= f2.Extent(); i++) { bool o = false; for (int k : open) if (fm(k + 1).IsSame(f2(i))) o = true; if (!o) gens.push_back(f2(i)); }
            std::vector<TopoDS_Edge> none, rest; TopoDS_Shape S2 = S;
            if (!fillet_step(S2, none, 0, *pv, *P, rest, e, nullptr, &mk, &gens)) return false;
            R = S2; return true;
        };
        std::string e; TopoDS_Shape R; bool named = open.size() > 0 && p->dir != 2;
        std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P;
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(b->nm); it.More(); it.Next()) { Prov q; q.rec = it.Value(); pv.push_back(q); P.Bind(it.Key(), (int)pv.size() - 1); }
        bool ok;
        if (p->dir == 2) {
            TopoDS_Shape A, B;
            ok = make(b->s, -p->t1, false, nullptr, nullptr, A, e) && make(b->s, p->t2, false, nullptr, nullptr, B, e);
            if (ok) { BRepAlgoAPI_Fuse fu(A, B); ok = fu.IsDone() && !fu.Shape().IsNull(); if (ok) R = fu.Shape(); else e = "union of the two shells failed"; }
        } else ok = make(b->s, p->dir == 1 ? p->t2 : -p->t1, named, &pv, &P, R, e);
        if (!ok) { delete r; if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
        TopoDS_Shape S = R;
        if (volume_of(S) <= 0 || !BRepCheck_Analyzer(S).IsValid()) { delete r; if (err) snprintf(err, errn, "the shelled body is not valid"); return 0; }
        if (named) name_result(r, b, S, P, pv, op, true);
        else { r->nm.Clear(); r->s = S; r->ops[op].named = false; r->ops[op].why = p->dir == 2 ? "Shell in both directions (the union's names are not made)" : "a closed hollow (its names are not made)"; }
        *out = r; return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}


/* Solids > Create > Boolean (formats/solid_boolean.md; sld_boolean 0x18010d590 -> ps_boolean_cut / _isect / _union -> FUN_18003e630 -> PK_BODY_boolean_2): type 11 Remove (target - tools),
   12 Common (target and every tool), 13 Add (union), the tools in turn. A result with no solid: sld 658 "Boolean operation would destroy target" (0x292); more than one solid:
   "would result in a disjoint body" (sld 671 remove / 672 common / 668 add - the report is read after the call, here by counting the solids). Same-domain faces are merged
   (ps_handle_imprinted_entities' job, ours: ShapeUpgrade_UnifySameDomain). The result's names are not made (the op is marked unnamed: the save says why). 0 on failure: *eid = the sld id. */
/* the names through a modelling step with history (hist: Modified / IsDeleted of the maker): every bound face / edge of the old shape that is still in the new one keeps its provenance, a
   modified one hands it to its images (several images = a split piece, FUN_18004b9b0's 0x2d / 0x33) */
static void carry_hist(const TopoDS_Shape &Sold, const TopoDS_Shape &Snew, const TopTools_DataMapOfShapeInteger &P, std::vector<Prov> &pv, TopTools_DataMapOfShapeInteger &NP,
                       const std::function<void(const TopoDS_Shape &, TopTools_ListOfShape &)> &modified, const std::function<bool(const TopoDS_Shape &)> &deleted) {
    for (int k = 0; k < 2; k++) {
        TopAbs_ShapeEnum ty = k ? TopAbs_EDGE : TopAbs_FACE;
        TopTools_IndexedMapOfShape om, nm; TopExp::MapShapes(Sold, ty, om); TopExp::MapShapes(Snew, ty, nm);
        for (int i = 1; i <= om.Extent(); i++) {
            const TopoDS_Shape &X = om(i); if (!P.IsBound(X)) continue;
            int q = P.Find(X);
            if (nm.Contains(X)) { if (!NP.IsBound(X)) NP.Bind(X, q); continue; }
            if (deleted(X)) continue;
            TopTools_ListOfShape M; modified(X, M);
            std::vector<TopoDS_Shape> img;
            for (TopTools_ListIteratorOfListOfShape it(M); it.More(); it.Next()) if (it.Value().ShapeType() == ty && nm.Contains(it.Value())) img.push_back(it.Value());
            for (auto &y : img) { Prov pr = pv[q]; if (img.size() > 1) pr.split = true; pv.push_back(pr); if (!NP.IsBound(y)) NP.Bind(y, (int)pv.size() - 1); }
        }
    }
}
int ocs_boolean(const OcsBody *t, OcsBody *const *tools, int nt, int type, OcsBody **out, int *eid, char *err, size_t errn) {
    *out = nullptr; if (eid) *eid = 0; if (err && errn) err[0] = 0;
    if (!t || t->s.IsNull() || nt < 1 || (type != 11 && type != 12 && type != 13)) { if (err) snprintf(err, errn, "no target / tool"); return 0; }
    try {
        TopoDS_Shape R = t->s;
        /* the names: the target's records are carried through each step (the tools' own entities have no name here: they become unnamed faces 0x34 / edges 0x18 with their faces'
           records - the tools' records belong to the tool solids' ops, FUN_1802656b0 would have to copy a record of another solid: ASSUMED, formats/solid_boolean_save.md) */
        std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P;
        for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(t->nm); it.More(); it.Next()) { Prov q; q.rec = it.Value(); pv.push_back(q); P.Bind(it.Key(), (int)pv.size() - 1); }
        for (int i = 0; i < nt; i++) {
            if (!tools[i] || tools[i]->s.IsNull()) { if (err) snprintf(err, errn, "empty tool"); return 0; }
            int kind = type == 13 ? 0 : type == 11 ? 1 : 2;
            std::unique_ptr<BRepAlgoAPI_BooleanOperation> o;
            if (kind == 0) o.reset(new BRepAlgoAPI_Fuse()); else if (kind == 1) o.reset(new BRepAlgoAPI_Cut()); else o.reset(new BRepAlgoAPI_Common());
            TopTools_ListOfShape A, B; A.Append(R); B.Append(tools[i]->s);
            o->SetArguments(A); o->SetTools(B); if (g_fuzzy > 0) o->SetFuzzyValue(g_fuzzy); o->Build();
            if (o->HasErrors() || o->Shape().IsNull()) { if (eid) *eid = type == 13 ? 539 : type == 11 ? 553 : 554; if (err) snprintf(err, errn, "the boolean failed"); return 0; }
            TopoDS_Shape R2 = o->Shape(); TopTools_DataMapOfShapeInteger NP;
            BRepAlgoAPI_BooleanOperation *mk = o.get();
            carry_hist(R, R2, P, pv, NP, [&](const TopoDS_Shape &x, TopTools_ListOfShape &m) { m = mk->Modified(x); }, [&](const TopoDS_Shape &x) { return mk->IsDeleted(x) ? true : false; });
            R = R2; P = NP;
        }
        int ns = 0; for (TopExp_Explorer ex(R, TopAbs_SOLID); ex.More(); ex.Next()) ns++;
        if (ns == 0 || volume_of(R) <= 1e-12) { if (eid) *eid = 658; if (err) snprintf(err, errn, "Boolean operation would destroy target"); return 0; }
        { ShapeUpgrade_UnifySameDomain u(R, Standard_True, Standard_True, Standard_False); u.Build();
          if (!u.Shape().IsNull() && BRepCheck_Analyzer(u.Shape()).IsValid()) {
              Handle(BRepTools_History) h = u.History(); TopTools_DataMapOfShapeInteger NP;
              carry_hist(R, u.Shape(), P, pv, NP, [&](const TopoDS_Shape &x, TopTools_ListOfShape &m) { if (!h.IsNull()) m = h->Modified(x); }, [&](const TopoDS_Shape &x) { return !h.IsNull() && h->IsRemoved(x) ? true : false; });
              R = u.Shape(); P = NP; } }
        ns = 0; for (TopExp_Explorer ex(R, TopAbs_SOLID); ex.More(); ex.Next()) ns++;
        if (ns > 1) { if (eid) *eid = type == 13 ? 668 : type == 11 ? 671 : 672; if (err) snprintf(err, errn, "the boolean would result in a disjoint body"); return 0; }
        if (!BRepCheck_Analyzer(R).IsValid()) { if (eid) *eid = type == 13 ? 539 : type == 11 ? 553 : 554; if (err) snprintf(err, errn, "the result is not valid"); return 0; }
        OcsBody *r = new OcsBody(*t); r->ref = 1; int op = (int)r->ops.size(); r->ops.resize(op + 1);
        name_result(r, t, R, P, pv, op, 2);          /* n1 / n3 and the final names (sets r->s = R) */
        *out = r; return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}
/* SLD-N3 (formats/surface_selection.md 7.15): a stored Boolean op (types 11 Remove / 12 Common / 13 Add) replayed with Mastercam's names, for the
   history replay (sld_names.cpp). sld_boolean (~/mastercam-re/work/occt/plan/sld_core.c l.2734-2960): ps_sel_tool_body marks every tool entity
   with its tool solid, FUN_18004a8f0 snapshots the target, ONE PK_BODY_boolean_2 with all the tools (ps_boolean_cut / _isect / _union ->
   FUN_18003e630: new edges 0x18, FUN_18004b900 / FUN_18004b9b0 split pieces), FUN_18004be00 + the target snapshot lose the tool mark,
   ps_handle_imprinted_entities names the tool entities (0x3d / 0x3e / 0x43 / 0x44), FUN_18004a4b0 + FUN_180265420 / FUN_1802656b0: n3 / n1;
   no n2. TOOLS[i] = the tool solids' replayed bodies, TEPTR[i] their solid eptrs; their records are copied into the result (op =
   OCS_FOREIGN_OP - tool i's op index in its body, OCS_FOREIGN_TOOL x i added: see occt_solid.h) so the tool records' contents stay readable.
   The merge of redundant topology as named_boolean (inferred, 7.14). 0 on failure. */
int ocs_boolean_replay(const OcsBody *t, OcsBody *const *tools, const int64_t *teptr, int nt, int tbase, int type, OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!t || t->s.IsNull() || nt < 1 || (type != 11 && type != 12 && type != 13)) { if (err) snprintf(err, errn, "no target / tool"); return 0; }
    try {
        OcsBody *r = new OcsBody(*t); r->ref = 1; int op = (int)r->ops.size(); r->ops.resize(op + 1);
        std::vector<Tool> tl(nt); std::vector<int64_t> ep(teptr, teptr + nt);
        for (int i = 0; i < nt; i++) {
            if (!tools[i] || tools[i]->s.IsNull()) { delete r; if (err) snprintf(err, errn, "empty tool"); return 0; }
            int base = (int)r->recs.size();
            for (const OcsRec &c0 : tools[i]->recs) {
                OcsRec c = c0; c.op = OCS_FOREIGN_OP - c0.op - OCS_FOREIGN_TOOL * (tbase + i);
                if (c.r1t == OCS_REF_REC) c.r1 += base;
                if (c.r2t == OCS_REF_REC) c.r2 += base;
                r->recs.push_back(c);
            }
            tl[i].s = tools[i]->s;
            for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(tools[i]->nm); it.More(); it.Next()) r->nm.Bind(it.Key(), it.Value() + base);
        }
        set_fuzzy(0); std::string e;
        if (!named_boolean(*r, *t, tl, type == 11 ? 1 : type == 12 ? 2 : 0, op, e, &ep)) { delete r; if (err) snprintf(err, errn, "%s", e.c_str()); return 0; }
        int ns = 0; for (TopExp_Explorer ex(r->s, TopAbs_SOLID); ex.More(); ex.Next()) ns++;
        if (ns != 1) { delete r; if (err) snprintf(err, errn, ns ? "the boolean gives several solids" : "the boolean gives no solid"); return 0; }
        bool prev = true; for (int k = 0; k < op; k++) if (!r->ops[k].named) prev = false;
        for (int i = 0; i < nt; i++) for (auto &o : tools[i]->ops) if (!o.named) prev = false;
        if (!prev && r->ops[op].named) { r->ops[op].named = false; r->ops[op].why = "an earlier op's names"; }
        *out = r; return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}

/* a stored Pattern of features (formats/solid_pattern.md "Replay"; mcgeomsld.dll sld_pattern 0x1800e7ae0 with params[0] == 1, FUN_1800e6330). The feature
   ops' tool bodies are made again at every regen (FUN_1800e4ad0 -> FUN_1800e5470 for an Extrude Cut / Boss: FUN_1800e5da0 with the op's chains and
   params; SLD_PATTERN_TOOL_DATA +8 = the op is not a Boss). Per tool body, in order: PK_FACE_instance_tools(target faces, tool faces, the transforms,
   function 0x3e1e subtract / 0x3e1f unite) - here one boolean with all the instances as tools. Each new face: the record of the tool face it copies,
   looked up by content in the feature op's n1 list, then n2 (several: the nearest box centre, each record once) -> 0x55, ref1 = that record, ref2 =
   the transform's number; the edges of the new faces lose their names. After all tools every edge without a name: 0x54, refs = its two faces. */
static gp_Pnt box_mid(const TopoDS_Shape &s) { Bnd_Box b; BRepBndLib::AddOptimal(s, b, Standard_False); double a, c, d, e, f, g; b.Get(a, c, d, e, f, g); return gp_Pnt((a + e) / 2, (c + f) / 2, (d + g) / 2); }
int ocs_pattern_replay(const OcsBody *t, const OcsPatFeat *pf, int nf, const double (*m)[12], const int *ix, int nx, double tol, int metric, OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!t || t->s.IsNull() || nf < 1 || nx < 1) { if (err) snprintf(err, errn, "no body / feature / instance"); return 0; }
    OcsBody *r = nullptr;
    try {
        set_fuzzy(metric);
        r = new OcsBody(*t); r->ref = 1; int op = (int)r->ops.size(), nrec0 = (int)r->recs.size(); r->ops.resize(op + 1);
        auto fail = [&](const std::string &w) { delete r; if (err) snprintf(err, errn, "%s", w.c_str()); return 0; };
        std::set<int> gone;
        for (int f = 0; f < nf; f++) for (int q = 0; q < pf[f].ng; q++) {
            if (pf[f].opi < 0 || pf[f].opi >= op) return fail("the patterned op is not before the pattern");
            OcsBody scratch; scratch.ops.resize(1); Tool tb; int eid = 0, ecap = 0; std::string e;
            if (!group_tool(scratch, pf[f].g[q], pf[f].p, &t->s, tol, metric, 0, 0, tb, eid, ecap, e)) return fail("the patterned op's tool body: " + e);
            if (!tb.named) return fail("the patterned op's tool body has no decoded names (" + tb.why + ")");
            TopTools_IndexedMapOfShape tf; TopExp::MapShapes(tb.s, TopAbs_FACE, tf); const int64_t ph = (int64_t)1 << 40;   /* ph + j: tool face j, resolved below */
            std::vector<Tool> tl(nx); OcsBody before(*r); before.ref = 1;
            for (int i = 0; i < nx; i++) {
                gp_Trsf T; T.SetValues(m[i][0], m[i][1], m[i][2], m[i][3], m[i][4], m[i][5], m[i][6], m[i][7], m[i][8], m[i][9], m[i][10], m[i][11]);
                BRepBuilderAPI_Transform X(tb.s, T, Standard_True); tl[i].s = X.Shape();
                for (int j = 1; j <= tf.Extent(); j++) r->nm.Bind(X.ModifiedShape(tf(j)), add_rec(*r, 0x55, op, OCS_REF_REC, ph + j, ix[i] ? OCS_REF_VAL : OCS_REF_NONE, ix[i]));
            }
            r->ops[op].l[0].clear(); r->ops[op].l[2].clear();
            if (!named_boolean(*r, before, tl, pf[f].p.type == 1, op, e, nullptr, true)) return fail(e);
            for (int x : r->ops[op].l[2]) if (x < nrec0) gone.insert(x);
            /* the tool faces with a copy on the result (PK_FACE_instance_tools' items), each to its record in the feature op's lists */
            std::set<int> live; for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(r->nm); it.More(); it.Next()) { const OcsRec &k = r->recs[it.Value()]; if (k.kind == 0x55 && k.op == op && k.r1 >= ph) live.insert((int)(k.r1 - ph)); }
            std::vector<int> rec(tf.Extent() + 1, -1); std::set<int> used;
            for (int i : live) {
                int sr = rec_of(scratch, tf(i)); if (sr < 0) return fail("an instance's face copies a tool face without a name");
                const OcsRec c = scratch.recs[sr]; gp_Pnt mid = box_mid(tf(i)); double bd = 1e300;
                for (int l = 0; l < 2 && rec[i] < 0; l++) for (int x : r->ops[pf[f].opi].l[l]) {
                    const OcsRec &k = r->recs[x];
                    if ((k.kind & 0x7ffffff) != (c.kind & 0x7ffffff) || k.r1t != c.r1t || k.r1 != c.r1 || k.r2t != c.r2t || k.r2 != c.r2 || used.count(x)) continue;
                    double d = 1e200; for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(before.nm); it.More(); it.Next()) if (it.Value() == x) d = std::min(d, mid.Distance(box_mid(it.Key())));
                    if (rec[i] < 0 || d < bd) { rec[i] = x; bd = d; } }
                if (rec[i] < 0) return fail("an instance's face copies a face the patterned op has no record of");
                used.insert(rec[i]);
            }
            for (auto &k : r->recs) if (k.kind == 0x55 && k.op == op && k.r1 >= ph) { int j = (int)(k.r1 - ph); if (rec[j] >= 0) k.r1 = rec[j]; else { k.r1t = OCS_REF_NONE; k.r1 = 0; } }
            /* the edges named here are named again after the last tool (0x54 is given once, to what is left without a name) */
            if (f + 1 < nf || q + 1 < pf[f].ng) { TopTools_ListOfShape u; for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(r->nm); it.More(); it.Next()) if (r->recs[it.Value()].op == op && r->recs[it.Value()].kind == 0x54) u.Append(it.Key());
                for (TopTools_ListIteratorOfListOfShape it(u); it.More(); it.Next()) r->nm.UnBind(it.Value()); }
        }
        int ns = 0; for (TopExp_Explorer ex(r->s, TopAbs_SOLID); ex.More(); ex.Next()) ns++;
        if (ns != 1) return fail(ns ? "the pattern gives several solids" : "the pattern gives no solid");
        OcsBody::Op &O = r->ops[op]; O.l[0].clear(); O.l[1].clear(); O.l[2].clear(); std::set<int> seen;
        for (TopAbs_ShapeEnum ty : { TopAbs_EDGE, TopAbs_FACE }) { TopTools_IndexedMapOfShape mm; TopExp::MapShapes(r->s, ty, mm);
            for (int i = 1; i <= mm.Extent(); i++) { int x = rec_of(*r, mm(i)); if (x < 0 || !seen.insert(x).second) continue;
                if (r->recs[x].op == op) { O.l[0].push_back(x); if (r->recs[x].kind == K_UNNAMED_FACE) { O.named = false; O.why = "an instance's face without a record in the patterned op"; } } } }
        for (int x : gone) if (!seen.count(x)) O.l[2].push_back(x);
        for (int k = 0; k < op; k++) if (!r->ops[k].named && O.named) { O.named = false; O.why = "an earlier op's names"; }
        *out = r; return 1;
    } catch (Standard_Failure &x) { delete r; if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { delete r; if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}


}  /* extern "C" */

/* ================================================================ Trim (formats/solid_trim_plane.md) and Draft (formats/solid_draft.md): names */
namespace {
/* ps_trim_to_sheet 0x180056780 / ps_trim_to_surf 0x180057000: every face of the section, and every face with neither mcEntinfoPtr nor mcEptrPtr,
   FUN_180050bb0(face, 0x40, op, 0, 0); the edges of the section faces lose both attributes (FUN_180041d20 / FUN_180041de0 = PK_ENTITY_delete_attribs of
   CNC/mcEntinfoPtr / CNC/mcEptrPtr, decomp/solid_history/h4_attdefs.c order); then every edge without a name 0x800003f, refs = its two faces
   (ps_get_edge_faces); FUN_18004b900 / FUN_18004b9b0 the split pieces (0x2d / 0x33). Corpus: ROTARY ADVANCED sld_32 op 6 = 8 x 0x3f + 1 x 0x40. */
const uint32_t K_TRIM_FACE = 0x40, K_TRIM_EDGE = 0x3f;
/* ps_draft_faces 0x180042260: each drafted face FUN_180050bd0(face, 'A' + edge mode, op, its record before (FUN_180049740 = mcEptrPtr), 0) and its
   mcEptrPtr deleted (FUN_180041de0); after PK_FACE_install_surfs_isocline every edge of a 0x41 / 0x42 face loses its mcEptrPtr and gets 0x800001b
   (refs = its two faces), edge mode: the face's ref2 = the record of its hinge edge (param_4[i]); then every edge without a record 0x800001b;
   FUN_18004b900 / FUN_18004b9b0. Corpus: Draft Face ops 4 x 0x1b + 1 x 0x41 (RASTER / Benchmark), Draft to Edge 0x1b + 0x42 with ref2 set (Swarf Milling). */
const uint32_t K_DRAFT_FACE = 0x41, K_DRAFT_FACE_EDGE = 0x42, K_DRAFT_EDGE = 0x1b;
struct TdFace { int r1 = -1, r2 = -1; };

/* the names of a Trim (mode 0) / Draft (1) / Draft to Edge (2) result S of body b (P / pv: the provenance of S's faces and edges, carry_hist;
   drafted: S's drafted faces -> td). n1 = the new records, edges first then faces (FUN_18004a4b0 -> FUN_1802656b0, solid_history.md 3.2.1); n3 = the
   records of b gone from S (FUN_180265420). The order inside a kind group is OCCT's (Parasolid's NOT DECODED, as name_result). */
void name_td(OcsBody *r, const OcsBody *b, const TopoDS_Shape &S, const TopTools_DataMapOfShapeInteger &P, const std::vector<Prov> &pv, int op, int mode,
             const TopTools_DataMapOfShapeInteger &drafted, const std::vector<TdFace> &td) {
    TopTools_IndexedMapOfShape rf, re; TopExp::MapShapes(S, TopAbs_FACE, rf); TopExp::MapShapes(S, TopAbs_EDGE, re);
    TopTools_IndexedDataMapOfShapeListOfShape ef; TopExp::MapShapesAndAncestors(S, TopAbs_EDGE, TopAbs_FACE, ef);
    TopTools_DataMapOfShapeInteger fin; std::vector<int> n1e, n1f; std::vector<char> kept(r->recs.size(), 0);
    TopTools_MapOfShape force;
    for (int i = 1; i <= rf.Extent(); i++) {
        const TopoDS_Shape &Fc = rf(i);
        int q = P.IsBound(Fc) ? P.Find(Fc) : -1; Prov pr = q >= 0 ? pv[q] : Prov();
        int nr;
        if (drafted.IsBound(Fc)) {
            const TdFace &t = td[drafted.Find(Fc)];
            nr = add_rec(*r, mode == 2 ? K_DRAFT_FACE_EDGE : K_DRAFT_FACE, op, t.r1 >= 0 ? OCS_REF_REC : OCS_REF_NONE, t.r1 >= 0 ? t.r1 : 0, t.r2 >= 0 ? OCS_REF_REC : OCS_REF_NONE, t.r2 >= 0 ? t.r2 : 0);
            for (TopExp_Explorer x(Fc, TopAbs_EDGE); x.More(); x.Next()) force.Add(x.Current());
        }
        else if (pr.rec >= 0 && pr.split) nr = add_rec(*r, K_SPLIT_FACE, op, OCS_REF_REC, pr.rec);
        else if (pr.rec >= 0 && !kept[pr.rec]) { fin.Bind(Fc, pr.rec); kept[pr.rec] = 1; continue; }
        else {
            nr = add_rec(*r, mode == 0 ? K_TRIM_FACE : K_UNNAMED_FACE, op);
            if (mode == 0) for (TopExp_Explorer x(Fc, TopAbs_EDGE); x.More(); x.Next()) force.Add(x.Current());
        }
        n1f.push_back(nr); fin.Bind(Fc, nr);
    }
    for (int i = 1; i <= re.Extent(); i++) {
        const TopoDS_Edge &E1 = TopoDS::Edge(re(i));
        if (seam_or_degen(E1, ef)) continue;                         /* no Parasolid edge (formats/occt_xt.md 2) */
        int q = P.IsBound(E1) ? P.Find(E1) : -1; Prov pr = q >= 0 ? pv[q] : Prov();
        bool fo = force.Contains(E1);
        int nr;
        if (!fo && pr.rec >= 0 && pr.split) nr = add_rec(*r, K_SPLIT_EDGE, op, OCS_REF_REC, pr.rec);
        else if (!fo && pr.rec >= 0 && !kept[pr.rec]) { fin.Bind(E1, pr.rec); kept[pr.rec] = 1; continue; }
        else {
            int fr[2] = { -1, -1 }, k = 0;
            if (ef.Contains(E1)) for (TopTools_ListIteratorOfListOfShape it(ef.FindFromKey(E1)); it.More() && k < 2; it.Next()) {
                if (k == 1 && it.Value().IsSame(ef.FindFromKey(E1).First())) continue;
                fr[k++] = fin.IsBound(it.Value()) ? fin.Find(it.Value()) : -1;
            }
            nr = add_rec(*r, mode == 0 ? K_TRIM_EDGE : K_DRAFT_EDGE, op, fr[0] >= 0 ? OCS_REF_REC : OCS_REF_NONE, fr[0], fr[1] >= 0 ? OCS_REF_REC : OCS_REF_NONE, fr[1]);
        }
        n1e.push_back(nr); fin.Bind(E1, nr);
    }
    std::vector<int> ge, gf;
    TopTools_IndexedMapOfShape bf, be; TopExp::MapShapes(b->s, TopAbs_FACE, bf); TopExp::MapShapes(b->s, TopAbs_EDGE, be);
    for (int i = 1; i <= be.Extent(); i++) { int q = rec_of(*b, be(i)); if (q >= 0 && !kept[q]) ge.push_back(q); }
    for (int i = 1; i <= bf.Extent(); i++) { int q = rec_of(*b, bf(i)); if (q >= 0 && !kept[q]) gf.push_back(q); }
    OcsBody::Op &O = r->ops[op];
    O.l[0] = n1e; O.l[0].insert(O.l[0].end(), n1f.begin(), n1f.end());
    O.l[2] = ge; O.l[2].insert(O.l[2].end(), gf.begin(), gf.end());
    bool prev = true; for (int k = 0; k < op; k++) if (!r->ops[k].named) prev = false;
    if (!prev) { O.named = false; O.why = "an earlier op's names"; }
    r->nm.Clear();
    for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(fin); it.More(); it.Next()) r->nm.Bind(it.Key(), it.Value());
    r->s = S;
}
/* the provenance of b's named faces / edges (Prov.rec = the record) */
void prov_of(const OcsBody *b, std::vector<Prov> &pv, TopTools_DataMapOfShapeInteger &P) {
    for (TopTools_DataMapIteratorOfDataMapOfShapeInteger it(b->nm); it.More(); it.Next()) { Prov q; q.rec = it.Value(); pv.push_back(q); P.Bind(it.Key(), (int)pv.size() - 1); }
}
/* a result of b with one more op, named by name_td */
OcsBody *td_result(const OcsBody *b, const TopoDS_Shape &S, const TopTools_DataMapOfShapeInteger &P, const std::vector<Prov> &pv, int mode, const TopTools_DataMapOfShapeInteger &drafted, const std::vector<TdFace> &td) {
    OcsBody *r = new OcsBody(*b); r->ref = 1; int op = (int)r->ops.size(); r->ops.resize(op + 1);
    name_td(r, b, S, P, pv, op, mode, drafted, td);
    return r;
}
/* the other side of a Split solid (sld_trim with param_7 = 1 - the app's OK call 0x18019eafd passes Split solid (app+0x2c00) != 0 -: ps_trim_to_* section a copy of the
   body with the opposite token 0x4719 and PK_ENTITY_copy each piece): a new solid; how Mastercam records it is NOT DECODED (the copies' history), so its op is
   unnamed and the save writes it as a brick */
OcsBody *other_side(const OcsBody *b, const TopoDS_Shape &S) {
    OcsBody *r = new OcsBody(*b); r->ref = 1; r->nm.Clear(); r->s = S; int op = (int)r->ops.size(); r->ops.resize(op + 1);
    r->ops[op].named = false; r->ops[op].why = "the other side of a Split solid (a new solid made by PK_ENTITY_copy; its records are NOT DECODED)";
    return r;
}
gp_Dir face_out_normal(const TopoDS_Face &F) {                 /* the outward normal at the face's parametric middle */
    BRepAdaptor_Surface s(F); double u = 0.5 * (s.FirstUParameter() + s.LastUParameter()), v = 0.5 * (s.FirstVParameter() + s.LastVParameter());
    gp_Pnt p; gp_Vec du, dv; s.D1(u, v, p, du, dv); gp_Vec n = du.Crossed(dv); if (n.Magnitude() < 1e-14) return gp_Dir(0, 0, 1);
    gp_Dir d(n); if (F.Orientation() == TopAbs_REVERSED) d.Reverse(); return d;
}
}  // namespace

extern "C" {
/* Solids > Modify > Trim by Plane (sld_newTrimByPlane -> sld_trim type 1 -> PK_PLANE_create + ps_trim_to_surf -> PK_BODY_section_with_surf token 0x4718; formats/solid_trim_plane.md):
   the body cut by the plane, the normal side kept (0x4718 on the real kernel, tools/tests/ps_oracle_solid.sh 2026-11-25); a flipped body = the normal negated (sld_trim: the
   per-body flip vector negates P+0x20 before the op stores it). Ours: the common of the body with a big box on the kept side (OCCT's half-space booleans are fragile), the
   history through BRepAlgoAPI_Common and ShapeUpgrade_UnifySameDomain; names as ps_trim_to_surf (name_td mode 0). split: the other side as a second body (other_side). */
int ocs_trim_plane(const OcsBody *b, const double org[3], const double nrm[3], int split, int flip, OcsBody *out[2], int *nout, char *err, size_t errn) {
    *nout = 0; out[0] = out[1] = nullptr; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull()) { if (err) snprintf(err, errn, "no body"); return 0; }
    try {
        gp_Vec nv(nrm[0], nrm[1], nrm[2]); if (nv.Magnitude() < 1e-9) { if (err) snprintf(err, errn, "no plane"); return 0; }
        gp_Dir N(nv); gp_Pnt O(org[0], org[1], org[2]);
        Bnd_Box bb; BRepBndLib::Add(b->s, bb); double x0, y0, z0, x1, y1, z1; bb.Get(x0, y0, z0, x1, y1, z1);
        double L = 4 * (std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0)) + O.Distance(gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)) + 1.0);
        gp_Dir X = std::abs(N.Z()) < 0.9 ? gp_Dir(N.Crossed(gp_Dir(0, 0, 1))) : gp_Dir(N.Crossed(gp_Dir(1, 0, 0)));
        auto side = [&](bool normal_side) -> TopoDS_Shape {
            gp_Dir D = normal_side ? N : N.Reversed(); gp_Dir DX = X, DY = D.Crossed(DX);
            gp_Pnt c(O.X() - 0.5 * L * DX.X() - 0.5 * L * DY.X(), O.Y() - 0.5 * L * DX.Y() - 0.5 * L * DY.Y(), O.Z() - 0.5 * L * DX.Z() - 0.5 * L * DY.Z());
            return BRepPrimAPI_MakeBox(gp_Ax2(c, D, DX), L, L, L).Shape(); };
        int nres = split ? 2 : 1;
        for (int k = 0; k < nres; k++) {
            BRepAlgoAPI_Common o; TopTools_ListOfShape A, B; A.Append(b->s); B.Append(side(k == 0 ? !flip : flip));
            o.SetArguments(A); o.SetTools(B); if (g_fuzzy > 0) o.SetFuzzyValue(g_fuzzy); o.Build();
            TopoDS_Shape R = o.HasErrors() ? TopoDS_Shape() : o.Shape();
            if (R.IsNull() || volume_of(R) <= 1e-9) { if (k == 0) { if (err) snprintf(err, errn, "the trim leaves nothing"); return 0; } continue; }
            std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P, NP; prov_of(b, pv, P);
            carry_hist(b->s, R, P, pv, NP, [&](const TopoDS_Shape &x, TopTools_ListOfShape &m) { m = o.Modified(x); }, [&](const TopoDS_Shape &x) { return o.IsDeleted(x) ? true : false; });
            P = NP;
            { ShapeUpgrade_UnifySameDomain u(R, Standard_True, Standard_True, Standard_False); u.Build();
              if (!u.Shape().IsNull() && BRepCheck_Analyzer(u.Shape()).IsValid()) {
                  Handle(BRepTools_History) h = u.History(); TopTools_DataMapOfShapeInteger NP2;
                  carry_hist(R, u.Shape(), P, pv, NP2, [&](const TopoDS_Shape &x, TopTools_ListOfShape &m) { if (!h.IsNull()) m = h->Modified(x); }, [&](const TopoDS_Shape &x) { return !h.IsNull() && h->IsRemoved(x) ? true : false; });
                  R = u.Shape(); P = NP2; } }
            if (k == 0) { TopTools_DataMapOfShapeInteger none; std::vector<TdFace> td; out[(*nout)++] = td_result(b, R, P, pv, 0, none, td); }
            else out[(*nout)++] = other_side(b, R);
        }
        return *nout > 0;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}

/* Solids > Modify > Trim to Surface/Sheet (sld_newTrimToSurfSheet -> sld_trim type 2 / 3 -> ps_trim_to_sheet -> PK_BODY_section_with_sheet_2, token 0x4718 + flip; the
   tool: type 2 the surface as a sheet (FUN_1800f3150 / ps_surf_untrimmed_to_ps_sheet for "Use parent surface"), type 3 the sheet solid's own body). Ours: the tool face(s)
   split the body (BRepAlgoAPI_Splitter); a piece is on the front side when its outward normal at a tool face points against the tool's normal (the side the sheet normal
   points to, as the plane's 0x4718 keeps the normal side). Kept: the front pieces (the back with flip). ps_trim_to_sheet: no piece kept or (not mode 3) more than one ->
   sld 673 "Solid trim operation would destroy solid." (*eid 673); the section not cutting the body in two -> sld 674 "Probable cause: surface does not completely bisect solids"
   (*eid 674). Names as ps_trim_to_sheet (name_td mode 0). split: the other side pieces as new bodies (other_side), out has room for 8. */
int ocs_trim_sheet(const OcsBody *b, const OcsNurbs *surf, const OcsBody *sheet, int split, int flip, OcsBody **out, int *nout, int *eid, char *err, size_t errn) {
    *nout = 0; if (eid) *eid = 0; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull() || (!surf && (!sheet || sheet->s.IsNull()))) { if (err) snprintf(err, errn, "no body / tool"); return 0; }
    try {
        TopoDS_Shape tool;
        if (surf) {
            TColgp_Array2OfPnt Pp(1, surf->nu, 1, surf->nv); TColStd_Array2OfReal W(1, surf->nu, 1, surf->nv); bool rat = false;
            for (int j = 0; j < surf->nv; j++) for (int i = 0; i < surf->nu; i++) { const double *q = surf->cp + 4 * (size_t)(j * surf->nu + i); double w = q[0] > 0 ? q[0] : 1;
                Pp(i + 1, j + 1) = gp_Pnt(q[1] / w, q[2] / w, q[3] / w); W(i + 1, j + 1) = w; if (std::fabs(w - 1) > 1e-12) rat = true; }
            std::vector<double> uk, vk; std::vector<int> um, vm;
            for (int i = 0; i < surf->nku; i++) { if (i && surf->ku[i] == surf->ku[i - 1]) um.back()++; else { uk.push_back(surf->ku[i]); um.push_back(1); } }
            for (int i = 0; i < surf->nkv; i++) { if (i && surf->kv[i] == surf->kv[i - 1]) vm.back()++; else { vk.push_back(surf->kv[i]); vm.push_back(1); } }
            TColStd_Array1OfReal UK(1, (int)uk.size()), VK(1, (int)vk.size()); TColStd_Array1OfInteger UM(1, (int)um.size()), VM(1, (int)vm.size());
            for (size_t i = 0; i < uk.size(); i++) { UK((int)i + 1) = uk[i]; UM((int)i + 1) = um[i]; }
            for (size_t i = 0; i < vk.size(); i++) { VK((int)i + 1) = vk[i]; VM((int)i + 1) = vm[i]; }
            Handle(Geom_BSplineSurface) g = rat ? new Geom_BSplineSurface(Pp, W, UK, VK, UM, VM, surf->du, surf->dv) : new Geom_BSplineSurface(Pp, UK, VK, UM, VM, surf->du, surf->dv);
            tool = BRepBuilderAPI_MakeFace(g, 1e-7).Face();
        } else tool = sheet->s;
        BRepAlgoAPI_Splitter sp; TopTools_ListOfShape A, T; A.Append(b->s); T.Append(tool); sp.SetArguments(A); sp.SetTools(T); if (g_fuzzy > 0) sp.SetFuzzyValue(g_fuzzy); sp.Build();
        if (sp.HasErrors() || sp.Shape().IsNull()) { if (eid) *eid = 552; if (err) snprintf(err, errn, "the section failed"); return 0; }
        std::vector<TopoDS_Shape> pcs; for (TopExp_Explorer ex(sp.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) pcs.push_back(ex.Current());
        if (pcs.size() < 2) { if (eid) *eid = 674; if (err) snprintf(err, errn, "the surface does not cut the body in two"); return 0; }
        TopTools_IndexedMapOfShape tf; TopExp::MapShapes(tool, TopAbs_FACE, tf);
        std::vector<TopoDS_Shape> keep, other;
        for (auto &pc : pcs) {
            int side = 0;
            for (int i = 1; i <= tf.Extent() && !side; i++) {
                TopTools_ListOfShape M = sp.Modified(tf(i)); M.Append(tf(i));
                for (TopTools_ListIteratorOfListOfShape it(M); it.More() && !side; it.Next()) {
                    for (TopExp_Explorer ex(pc, TopAbs_FACE); ex.More() && !side; ex.Next()) {
                        if (!ex.Current().IsSame(it.Value())) continue;
                        TopoDS_Face pf = TopoDS::Face(ex.Current()); gp_Dir on = face_out_normal(pf);
                        /* the tool's normal at the same point: the image keeps the tool face's surface; its orientation in the tool */
                        BRepAdaptor_Surface s(pf, Standard_False); double u = 0.5 * (s.FirstUParameter() + s.LastUParameter()), v = 0.5 * (s.FirstVParameter() + s.LastVParameter());
                        gp_Pnt p; gp_Vec du, dv; s.D1(u, v, p, du, dv); gp_Vec tn = du.Crossed(dv); if (tf(i).Orientation() == TopAbs_REVERSED) tn.Reverse();
                        if (tn.Magnitude() < 1e-14) continue;
                        side = on.Dot(gp_Dir(tn)) < 0 ? 1 : -1;
                    }
                }
            }
            if (!side) { if (eid) *eid = 674; if (err) snprintf(err, errn, "a piece does not touch the surface"); return 0; }
            ((side > 0) != (flip != 0) ? keep : other).push_back(pc);
        }
        if (keep.size() != 1) { if (eid) *eid = 673; if (err) snprintf(err, errn, "%zu pieces on the kept side", keep.size()); return 0; }
        std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P, NP; prov_of(b, pv, P);
        carry_hist(b->s, keep[0], P, pv, NP, [&](const TopoDS_Shape &x, TopTools_ListOfShape &m) { m = sp.Modified(x); }, [&](const TopoDS_Shape &x) { return sp.IsDeleted(x) ? true : false; });
        TopTools_DataMapOfShapeInteger none; std::vector<TdFace> td;
        out[(*nout)++] = td_result(b, keep[0], NP, pv, 0, none, td);
        if (split) for (size_t i = 0; i < other.size() && *nout < 8; i++) out[(*nout)++] = other_side(b, other[i]);
        return 1;
    } catch (Standard_Failure &x) { if (eid) *eid = 552; if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (eid) *eid = 552; if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}

/* Solids > Modify > Draft (sld_newDraftFace(0..3) -> sld_draftface 0x180113b60 -> ps_draft_faces 0x180042260 -> PK_FACE_install_surfs_isocline(faces, references, direction,
   angle); formats/solid_draft.md). The reference per face: mode 0 Face the reference face's plane (FUN_180113960), direction = its outward normal (FUN_1801137c0: the
   oriented plane's axis); 1 Plane / 3 Extrude: the plane p->org / p->nrm, direction p->dir; 2 Edge: the face's hinge edge (list B), direction p->dir. p->rev negates the
   direction (sld_draftface: types 0 / 1 with P+0x71; the caller applies the other modes' Reverse). angle in radians: negative -> |angle| and the direction negated
   (ps_draft_faces). Parasolid's sign (tools/peloader --ps DRAFT, 2026-11-25): a positive angle widens the part going away from the reference, against the direction.
   OCCT BRepOffsetAPI_DraftAngle: Add(face, -direction, -angle, neutral plane with axis -direction); an edge hinge needs the edge in one plane at right angles to the
   direction (ours: DraftAngle takes a neutral plane; a non-planar hinge is refused). Names as ps_draft_faces (name_td mode 1 / 2). */
int ocs_draft2(const OcsBody *b, const OcsDraftP *p, const int *faces, int nf, double angle, OcsBody **out, char *err, size_t errn) {
    *out = nullptr; if (err && errn) err[0] = 0;
    if (!b || b->s.IsNull() || nf < 1 || !p) { if (err) snprintf(err, errn, "no faces"); return 0; }
    try {
        TopTools_IndexedMapOfShape fm, em; TopExp::MapShapes(b->s, TopAbs_FACE, fm); TopExp::MapShapes(b->s, TopAbs_EDGE, em);
        gp_Vec dv; gp_Pnt org; gp_Dir pn(0, 0, 1);
        if (p->mode == 0) {
            if (p->ref_face < 0 || p->ref_face >= fm.Extent()) { if (err) snprintf(err, errn, "no reference face"); return 0; }
            TopoDS_Face R = TopoDS::Face(fm(p->ref_face + 1)); BRepAdaptor_Surface rs(R);
            if (rs.GetType() != GeomAbs_Plane) { if (err) snprintf(err, errn, "the reference face is not planar"); return 0; }   /* sld 592 "Warning: Face is not flat." (FUN_1801137c0) */
            gp_Pln Pl = rs.Plane(); gp_Dir n = Pl.Axis().Direction(); if (!Pl.Position().Direct()) n.Reverse(); if (R.Orientation() == TopAbs_REVERSED) n.Reverse();
            dv = gp_Vec(n); org = Pl.Location(); pn = n;
        } else {
            dv = gp_Vec(p->dir[0], p->dir[1], p->dir[2]); org = gp_Pnt(p->org[0], p->org[1], p->org[2]);
            gp_Vec nn(p->nrm[0], p->nrm[1], p->nrm[2]); if (p->mode != 2) { if (nn.Magnitude() < 1e-12) { if (err) snprintf(err, errn, "no plane"); return 0; } pn = gp_Dir(nn); }
        }
        if (dv.Magnitude() < 1e-12) { if (err) snprintf(err, errn, "no direction"); return 0; }
        if (p->rev) dv.Reverse();
        if (std::abs(angle) < 1e-12) { if (err) snprintf(err, errn, "no angle"); return 0; }
        if (angle < 0) { angle = -angle; dv.Reverse(); }
        gp_Dir d(dv), dO = d.Reversed();
        BRepOffsetAPI_DraftAngle da(b->s);
        std::vector<TdFace> td(nf); std::vector<TopoDS_Shape> src(nf);
        for (int i = 0; i < nf; i++) {
            if (faces[i] < 0 || faces[i] >= fm.Extent() || (p->mode == 0 && faces[i] == p->ref_face)) { if (err) snprintf(err, errn, "bad face"); return 0; }
            TopoDS_Face Fc = TopoDS::Face(fm(faces[i] + 1)); src[i] = Fc; td[i].r1 = rec_of(*b, Fc);
            gp_Pln neutral;
            if (p->mode == 2) {
                int e = p->ref_edges ? p->ref_edges[i] : -1;
                if (e < 0 || e >= em.Extent()) { if (err) snprintf(err, errn, "no hinge edge"); return 0; }
                TopoDS_Edge E = TopoDS::Edge(em(e + 1)); td[i].r2 = rec_of(*b, E);
                BRepAdaptor_Curve c(E); gp_Pnt e0 = c.Value(c.FirstParameter()); double h0 = gp_Vec(e0.XYZ()).Dot(gp_Vec(d));
                for (int k = 1; k <= 16; k++) { gp_Pnt q = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 16.0);
                    if (std::abs(gp_Vec(q.XYZ()).Dot(gp_Vec(d)) - h0) > 1e-6 * (1 + std::abs(h0))) { if (err) snprintf(err, errn, "the hinge edge is not in a plane at right angles to the draft direction (not ported)"); return 0; } }
                neutral = gp_Pln(gp_Ax3(e0, dO));
            } else neutral = gp_Pln(gp_Ax3(org, pn.Dot(dO) >= 0 ? pn : pn.Reversed()));
            da.Add(Fc, dO, -angle, neutral);
            if (!da.AddDone()) { if (err) snprintf(err, errn, "a face cannot be drafted"); return 0; }
        }
        da.Build();
        if (!da.IsDone()) { if (err) snprintf(err, errn, "the draft failed"); return 0; }
        TopoDS_Shape S = da.Shape();
        if (S.IsNull() || volume_of(S) <= 0 || !BRepCheck_Analyzer(S).IsValid()) { if (err) snprintf(err, errn, "the drafted body is not valid"); return 0; }
        std::vector<Prov> pv; TopTools_DataMapOfShapeInteger P, NP; prov_of(b, pv, P);
        /* DraftAngle's history: Modified, else ModifiedShape (BRepBuilderAPI_ModifyShape: every face / edge it rebuilt) */
        auto dmod = [&](const TopoDS_Shape &x, TopTools_ListOfShape &m) { m = da.Modified(x); if (m.IsEmpty()) { TopoDS_Shape y = da.ModifiedShape(x); if (!y.IsNull()) m.Append(y); } };
        carry_hist(b->s, S, P, pv, NP, dmod, [](const TopoDS_Shape &) { return false; });
        TopTools_IndexedMapOfShape sf; TopExp::MapShapes(S, TopAbs_FACE, sf); TopTools_DataMapOfShapeInteger drafted;
        for (int i = 0; i < nf; i++) {
            if (sf.Contains(src[i])) { drafted.Bind(src[i], i); continue; }
            TopTools_ListOfShape M; dmod(src[i], M);
            for (TopTools_ListIteratorOfListOfShape it(M); it.More(); it.Next()) if (it.Value().ShapeType() == TopAbs_FACE && sf.Contains(it.Value()) && !drafted.IsBound(it.Value())) drafted.Bind(it.Value(), i);
        }
        *out = td_result(b, S, NP, pv, p->mode == 2 ? 2 : 1, drafted, td);
        return 1;
    } catch (Standard_Failure &x) { if (err) snprintf(err, errn, "OpenCASCADE: %s", x.GetMessageString()); return 0; }
    catch (...) { if (err) snprintf(err, errn, "OpenCASCADE failed"); return 0; }
}
/* Draft Faces with the reference face (mode 0): ocs_draft2 */
int ocs_draft(const OcsBody *b, int ref_face, const int *faces, int nf, double angle, OcsBody **out, char *err, size_t errn) {
    OcsDraftP p; memset(&p, 0, sizeof p); p.mode = 0; p.ref_face = ref_face;
    return ocs_draft2(b, &p, faces, nf, angle, out, err, errn);
}

OcsBody *ocs_moved(const OcsBody *b, const double m[12]) {
    if (!b || b->s.IsNull()) return nullptr;
    try {
        gp_Trsf t; t.SetValues(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
        TopoDS_Shape S = BRepBuilderAPI_Transform(b->s, t, Standard_True).Shape(); if (S.IsNull()) return nullptr;
        OcsBody *r = new OcsBody; r->ops.resize(1); r->ops[0].named = false; r->ops[0].why = "a pattern instance"; r->s = S; return r;
    } catch (...) { return nullptr; }
}
/* the body with its own faces / edges (the geometry shared, no triangulation): what the history cache (sld_names.cpp) keeps and hands out - an
   OpenCASCADE boolean may raise the tolerances of its arguments and a mesh changes bounding boxes, so a body that has been used is not the
   body that was made. Same face / edge order (the copy keeps the structure); NULL when that does not hold */
OcsBody *ocs_copy(const OcsBody *b) {
    if (!b || b->s.IsNull()) return nullptr;
    try {
        TopoDS_Shape S = BRepBuilderAPI_Copy(b->s, Standard_False, Standard_False).Shape(); if (S.IsNull()) return nullptr;
        OcsBody *r = new OcsBody; r->s = S; r->recs = b->recs; r->ops = b->ops; int bound = 0;
        for (TopAbs_ShapeEnum ty : { TopAbs_FACE, TopAbs_EDGE }) {
            TopTools_IndexedMapOfShape m0, m1; TopExp::MapShapes(b->s, ty, m0); TopExp::MapShapes(S, ty, m1);
            if (m0.Extent() != m1.Extent()) { delete r; return nullptr; }
            for (int i = 1; i <= m0.Extent(); i++) if (b->nm.IsBound(m0(i))) { r->nm.Bind(m1(i), b->nm.Find(m0(i))); bound++; }
        }
        (void)bound; return r;
    } catch (...) { return nullptr; }
}
void ocs_op_unname(OcsBody *b, int op, const char *why) { if (b && op >= 0 && op < (int)b->ops.size()) { b->ops[op].named = false; b->ops[op].why = why ? why : "unnamed"; } }

int ocs_edge_faces(const OcsBody *b, int edge, int f[2]) {
    f[0] = f[1] = -1; const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || edge < 0 || edge >= em.Extent()) return 0;
    const TopTools_IndexedDataMapOfShapeListOfShape &ef = bmap_ef(b);
    int k = 0; const TopoDS_Shape &E = em(edge + 1);
    if (ef.Contains(E)) for (TopTools_ListIteratorOfListOfShape it(ef.FindFromKey(E)); it.More() && k < 2; it.Next()) {
        int fi = fm.FindIndex(it.Value()) - 1; if (fi < 0 || (k == 1 && fi == f[0])) continue; f[k++] = fi; }
    return k;
}
int ocs_edge_smooth_tol(const OcsBody *b, int edge, double tol) {
    int f[2]; if (ocs_edge_faces(b, edge, f) < 2) return 0;
    try {
        const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e;
        return BRepLib::ContinuityOfFaces(TopoDS::Edge(em(edge + 1)), TopoDS::Face(fm(f[0] + 1)), TopoDS::Face(fm(f[1] + 1)), tol) >= GeomAbs_G1 ? 1 : 0;
    } catch (...) { return 0; }
}
int ocs_edge_smooth(const OcsBody *b, int edge) { return ocs_edge_smooth_tol(b, edge, 1.0e-10); }
int ocs_face_edges(const OcsBody *b, int face, int **out) {
    *out = nullptr; const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || face < 0 || face >= fm.Extent()) return 0;
    const TopTools_IndexedDataMapOfShapeListOfShape &ef = bmap_ef(b);
    std::vector<int> v; TopTools_IndexedMapOfShape fe; TopExp::MapShapes(fm(face + 1), TopAbs_EDGE, fe);
    for (int i = 1; i <= fe.Extent(); i++) { if (seam_or_degen(TopoDS::Edge(fe(i)), ef)) continue; int k = em.FindIndex(fe(i)); if (k > 0) v.push_back(k - 1); }
    *out = (int *)malloc(sizeof(int) * (v.size() + 1)); for (size_t i = 0; i < v.size(); i++) (*out)[i] = v[i];
    return (int)v.size();
}
static bool tangent_at(const TopoDS_Edge &a, const TopoDS_Edge &c, const TopoDS_Vertex &v) {
    auto tan = [&](const TopoDS_Edge &e, gp_Vec &t) {
        BRepAdaptor_Curve C(e); double u = BRep_Tool::Parameter(v, e); gp_Pnt p; C.D1(u, p, t);
        if (t.Magnitude() < 1e-12) return false; t.Normalize(); return true; };
    gp_Vec t1, t2; if (!tan(a, t1) || !tan(c, t2)) return false;
    return t1.IsParallel(t2, 1e-6);
}
int ocs_tangent_edges(const OcsBody *b, int edge, int **out) {
    *out = nullptr; const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || edge < 0 || edge >= em.Extent()) return 0;
    TopTools_IndexedDataMapOfShapeListOfShape ve; TopExp::MapShapesAndAncestors(b->s, TopAbs_VERTEX, TopAbs_EDGE, ve);
    const TopTools_IndexedDataMapOfShapeListOfShape &ef = bmap_ef(b);
    std::vector<int> v(1, edge); std::vector<char> in(em.Extent(), 0); in[edge] = 1;
    try {
        for (size_t k = 0; k < v.size(); k++) {
            const TopoDS_Edge &E = TopoDS::Edge(em(v[k] + 1));
            for (TopExp_Explorer x(E, TopAbs_VERTEX); x.More(); x.Next()) {
                const TopoDS_Vertex &V = TopoDS::Vertex(x.Current());
                if (!ve.Contains(V)) continue;
                for (TopTools_ListIteratorOfListOfShape it(ve.FindFromKey(V)); it.More(); it.Next()) {
                    int j = em.FindIndex(it.Value()) - 1; if (j < 0 || in[j]) continue;
                    const TopoDS_Edge &E2 = TopoDS::Edge(it.Value());
                    if (seam_or_degen(E2, ef)) continue;
                    if (tangent_at(E, E2, V)) { in[j] = 1; v.push_back(j); }
                }
            }
        }
    } catch (...) {}
    *out = (int *)malloc(sizeof(int) * v.size()); for (size_t i = 0; i < v.size(); i++) (*out)[i] = v[i];
    return (int)v.size();
}
int ocs_tangent_faces_tol(const OcsBody *b, int face, double tol, int **out) {
    *out = nullptr; const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || face < 0 || face >= fm.Extent()) return 0;
    std::vector<int> v(1, face); std::vector<char> in(fm.Extent(), 0); in[face] = 1;
    for (size_t k = 0; k < v.size(); k++) {
        int *fe = nullptr; int n = ocs_face_edges(b, v[k], &fe);
        for (int i = 0; i < n; i++) { if (!ocs_edge_smooth_tol(b, fe[i], tol)) continue; int f[2]; int c = ocs_edge_faces(b, fe[i], f);
            for (int j = 0; j < c; j++) if (f[j] >= 0 && !in[f[j]]) { in[f[j]] = 1; v.push_back(f[j]); } }
        free(fe);
    }
    *out = (int *)malloc(sizeof(int) * v.size()); for (size_t i = 0; i < v.size(); i++) (*out)[i] = v[i];
    return (int)v.size();
}
int ocs_tangent_faces(const OcsBody *b, int face, int **out) { return ocs_tangent_faces_tol(b, face, 1.0e-10, out); }
/* the same for a part solid's XT, FACE in XT node index order (xt_faces / xt_brep_topo order = xt_occt's face_of keys): the XT is built
   on OpenCASCADE (xt_occt) and the faces are mapped back by face_of (ours: the glue; the rule is sld_add_tangent_face_sel's) */
int ocs_xt_tangent_faces(const uint8_t *xb, size_t n, double scale, int face, double tol, int **out) {
    *out = nullptr; char path[2200] = "";
    if (!xt_schema_find(xb, n, path, sizeof path) || !path[0]) return 0;
    auto S = xtocc::load_schema(path); if (!S) return 0;
    try {
        xtocc::Model m; std::string e; if (!xtocc::parse(*S, xb, n, m, e)) return 0;
        xtocc::Result r; if (!xtocc::build(m, scale, r)) return 0;
        std::vector<TopoDS_Face> xf; for (auto &kv : r.face_of) xf.push_back(kv.second);   /* std::map: node index order */
        if (face < 0 || face >= (int)xf.size()) return 0;
        OcsBody b; b.s = r.shape;
        TopTools_IndexedMapOfShape fm; TopExp::MapShapes(b.s, TopAbs_FACE, fm);
        std::vector<int> o2x(fm.Extent(), -1);
        for (int i = 0; i < (int)xf.size(); i++) { int k = fm.FindIndex(xf[i]); if (k > 0) o2x[k - 1] = i; }
        int start = fm.FindIndex(xf[face]) - 1; if (start < 0) return 0;
        int *v = nullptr, c = ocs_tangent_faces_tol(&b, start, tol, &v), k = 0;
        *out = (int *)malloc(sizeof(int) * (c + 1));
        for (int i = 0; i < c; i++) if (v[i] >= 0 && v[i] < (int)o2x.size() && o2x[v[i]] >= 0) (*out)[k++] = o2x[v[i]];
        free(v); return k;
    } catch (...) { return 0; }
}
/* Draft to Edge's direction pick (FUN_1801cbba0): a planar face -> its plane's normal, negated when the face is reversed against its surface (FUN_1801c9e40:
   PK_PLANE_ask + PK_FACE_ask_oriented_surf) = the outward normal; a line edge -> PK_LINE_ask's axis, negated when the edge runs against its curve (ours: the
   OCCT edge's orientation stands in for the PK edge / curve sense). 0 = neither (MessageBeep, the prompt again) */
int ocs_is_solid(const OcsBody *b) { if (!b) return 0; TopExp_Explorer ex(b->s, TopAbs_SOLID); return ex.More() ? 1 : 0; }   /* 0: a sheet body (is_solid_a_sheet) */
int ocs_sub_dir(const OcsBody *b, int kind, int idx, double d[3]) {
    if (!b) return 0;
    try {
        const TopTools_IndexedMapOfShape &m = kind ? bmaps(b).e : bmaps(b).f;
        if (idx < 0 || idx >= m.Extent()) return 0;
        if (!kind) {
            TopoDS_Face F = TopoDS::Face(m(idx + 1)); BRepAdaptor_Surface s(F); if (s.GetType() != GeomAbs_Plane) return 0;
            gp_Pln P = s.Plane(); gp_Dir n = P.Axis().Direction(); if (!P.Position().Direct()) n.Reverse(); if (F.Orientation() == TopAbs_REVERSED) n.Reverse();
            d[0] = n.X(); d[1] = n.Y(); d[2] = n.Z(); return 1;
        }
        TopoDS_Edge E = TopoDS::Edge(m(idx + 1)); BRepAdaptor_Curve c(E); if (c.GetType() != GeomAbs_Line) return 0;
        gp_Dir a = c.Line().Direction(); if (E.Orientation() == TopAbs_REVERSED) a.Reverse();
        d[0] = a.X(); d[1] = a.Y(); d[2] = a.Z(); return 1;
    } catch (...) { return 0; }
}
int ocs_sub_center(const OcsBody *b, int kind, int idx, double c[3]) {
    const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull()) return 0;
    const TopTools_IndexedMapOfShape &m = kind ? em : fm; if (idx < 0 || idx >= m.Extent()) return 0;
    try { Bnd_Box bb; BRepBndLib::Add(m(idx + 1), bb, false); if (bb.IsVoid()) return 0; double lo[3], hi[3];
          bb.Get(lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]); for (int k = 0; k < 3; k++) c[k] = (lo[k] + hi[k]) / 2; return 1; } catch (...) { return 0; }
}
/* SS-5 (ours, formats/surface_selection.md 7.9): a face's geometric fingerprint for matching the faces of two bodies of the same shape (a
   replay against the stored XT): p[0] surface type (GeomAbs_SurfaceType), p[1] area, p[2..4] centroid (BRepGProp) */
int ocs_face_props(const OcsBody *b, int idx, double p[5]) {
    const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || idx < 0 || idx >= fm.Extent()) return 0;
    try { const TopoDS_Face &F = TopoDS::Face(fm(idx + 1)); return face_props(F, p) ? 1 : 0; } catch (...) { return 0; }
}
/* SLD-EDGE-a (ours, an undecoded stand-in, formats/user_decisions.md): an edge's fingerprint as ocs_face_props' - p[0] curve type
   (GeomAbs_CurveType), p[1] length, p[2..4] centre of mass (BRepGProp::LinearProperties) */
int ocs_edge_props(const OcsBody *b, int idx, double p[5]) {
    const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || idx < 0 || idx >= em.Extent()) return 0;
    try { const TopoDS_Edge &E = TopoDS::Edge(em(idx + 1)); if (BRep_Tool::Degenerated(E)) return 0; BRepAdaptor_Curve cu(E); GProp_GProps g; BRepGProp::LinearProperties(E, g);
          gp_Pnt c = g.CentreOfMass(); p[0] = (double)cu.GetType(); p[1] = g.Mass(); p[2] = c.X(); p[3] = c.Y(); p[4] = c.Z(); return 1; } catch (...) { return 0; }
}
int ocs_find_rec(const OcsBody *b, int kind, int rec) {
    const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull() || rec < 0) return -1;
    const TopTools_IndexedMapOfShape &m = kind ? em : fm;
    for (int i = 1; i <= m.Extent(); i++) if (rec_of(*b, m(i)) == rec) return i - 1;
    return -1;
}
int ocs_pick(const OcsBody *b, const double o[3], const double d[3], double ap, int *face, int *edge, double *t) {
    *face = *edge = -1; *t = 0; const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull()) return 0;
    try {
        gp_Dir D(d[0], d[1], d[2]); gp_Pnt O(o[0], o[1], o[2]); gp_Lin L(O, D);
        IntCurvesFace_ShapeIntersector in; in.Load(b->s, 1e-7); in.Perform(L, -1e300, 1e300);
        double best = 1e300;
        if (in.IsDone()) for (int i = 1; i <= in.NbPnt(); i++) if (in.WParameter(i) < best) {
            best = in.WParameter(i); *face = fm.FindIndex(in.Face(i)) - 1; }
        /* edges: the closest within ap of the ray (sampled at 65 points), taken when not behind the face hit */
        const TopTools_IndexedDataMapOfShapeListOfShape &ef = bmap_ef(b);
        double ebest = 1e300, eperp = ap;
        for (int i = 1; i <= em.Extent(); i++) {
            const TopoDS_Edge &E = TopoDS::Edge(em(i)); if (seam_or_degen(E, ef)) continue;
            BRepAdaptor_Curve C(E); double f = C.FirstParameter(), l = C.LastParameter();
            for (int k = 0; k <= 64; k++) {
                gp_Pnt p = C.Value(f + (l - f) * k / 64.0); gp_Vec v(O, p); double along = v.Dot(gp_Vec(D));
                double perp = (v - gp_Vec(D) * along).Magnitude();
                if (perp < eperp - 1e-12 || (perp <= eperp && along < ebest)) { eperp = perp; ebest = along; *edge = i - 1; }
            }
        }
        if (*edge >= 0 && (*face < 0 || ebest <= best + ap)) *t = ebest; else { *edge = -1; *t = best; }
        return *face >= 0 || *edge >= 0;
    } catch (...) { return 0; }
}
int ocs_sub_lines(const OcsBody *b, int kind, int idx, double defl, float **out) {
    *out = nullptr; const TopTools_IndexedMapOfShape &fm = bmaps(b).f, &em = bmaps(b).e; if (!b || b->s.IsNull()) return 0;
    std::vector<int> es;
    if (kind == 1) { if (idx < 0 || idx >= em.Extent()) return 0; es.push_back(idx); }
    else { int *fe = nullptr; int n = ocs_face_edges(b, idx, &fe); for (int i = 0; i < n; i++) es.push_back(fe[i]); free(fe); }
    std::vector<float> v; int ns = 0;
    try {
        for (int e : es) {
            BRepAdaptor_Curve c(TopoDS::Edge(em(e + 1)));
            GCPnts_TangentialDeflection d(c, 0.1, defl > 0 ? defl : 0.01);
            for (int k = 1; k < d.NbPoints(); k++) { gp_Pnt p = d.Value(k), q = d.Value(k + 1);
                float s[6] = { (float)p.X(), (float)p.Y(), (float)p.Z(), (float)q.X(), (float)q.Y(), (float)q.Z() }; v.insert(v.end(), s, s + 6); ns++; }
        }
    } catch (...) {}
    *out = (float *)malloc(sizeof(float) * (v.size() + 1)); if (!v.empty()) memcpy(*out, v.data(), sizeof(float) * v.size());
    return ns;
}
}  /* extern "C" */

#else   /* without OpenCASCADE */
extern "C" {
static void nocc(char *err, size_t errn) { if (err && errn) snprintf(err, errn, "built without OpenCASCADE"); }
int ocs_extrude(const OcsBody *, const OcsGroup *, int, const OcsParams *, double, int, OcsBody ***out, int *nout, int *eid, int *ecap, char *err, size_t errn) {
    *out = nullptr; *nout = 0; *eid = 0; *ecap = -1; nocc(err, errn); return 0; }
OcsBody *ocs_primitive(int, const double *, char *err, size_t errn) { nocc(err, errn); return nullptr; }
OcsBody *ocs_prim_ax(int, const double *, const double *, const double *, const double *, char *err, size_t errn) { nocc(err, errn); return nullptr; }
int ocs_target_search(OcsBody *const *, int, const OcsGroup *, int, const OcsParams *, double, int, int *) { return -1; }
int ocs_auto_body(OcsBody *const *, int, const OcsGroup *, int, const OcsParams *, const double *, const double *, double, int, double *) { return -1; }
OcsBody *ocs_ref(OcsBody *b) { return b; }
void ocs_unref(OcsBody *) {}
double ocs_volume(const OcsBody *) { return 0; }
int ocs_bbox(const OcsBody *, double *, double *) { return 0; }
int ocs_mesh(const OcsBody *, double, float **out) { *out = nullptr; return 0; }
int ocs_mesh_faces(const OcsBody *, double, float **out, int **fntri, int *nface) { *out = nullptr; if (fntri) *fntri = nullptr; if (nface) *nface = 0; return 0; }
int ocs_edges(const OcsBody *, double, float **out) { *out = nullptr; return 0; }
int ocs_hit(const OcsBody *, const double *, const double *, double *) { return 0; }
int ocs_nfaces(const OcsBody *) { return 0; }
int ocs_nedges(const OcsBody *) { return 0; }
int ocs_valid(const OcsBody *) { return 0; }
uint8_t *ocs_xt(const OcsBody *, double, int, const char *, size_t *n, char *err, size_t errn) { *n = 0; nocc(err, errn); return nullptr; }
uint8_t *ocs_xt_ex(const OcsBody *, double, int, const char *, const char *, int, size_t *n, int *, int *, char *err, size_t errn) { *n = 0; nocc(err, errn); return nullptr; }
uint8_t *ocs_brep(const OcsBody *, size_t *n) { *n = 0; return nullptr; }
OcsBody *ocs_from_brep(const uint8_t *, size_t) { return nullptr; }
OcsBody *ocs_from_xt(const uint8_t *, size_t, double, char *err, size_t errn) { nocc(err, errn); return nullptr; }
OcsBody *ocs_brick_from_xt(const uint8_t *, size_t, double, const int *, int, const int *, int, char *err, size_t errn) { nocc(err, errn); return nullptr; }
int ocs_nrecs(const OcsBody *) { return 0; }
const OcsRec *ocs_rec(const OcsBody *, int) { return nullptr; }
int ocs_nops(const OcsBody *) { return 0; }
int ocs_op_list(const OcsBody *, int, int, const int **idx) { *idx = nullptr; return 0; }
int ocs_op_named(const OcsBody *, int, char *why, size_t wn) { nocc(why, wn); return 0; }
int ocs_op_group(const OcsBody *, int) { return -1; }
int ocs_op_tag(const OcsBody *, int) { return -1; }
void ocs_op_set_tag(OcsBody *, int, int) {}
int ocs_face_rec(const OcsBody *, int) { return -1; }
int ocs_edge_rec(const OcsBody *, int) { return -1; }
int ocs_fillet(const OcsBody *, const int *, int, const OcsFilP *, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_chamfer(const OcsBody *, const int *, const int *, int, const OcsChamP *, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_var_fillet(const OcsBody *, const int *, int, const int *, const double *const *, const double *const *, int, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_edge_verts(const OcsBody *, int, int v[2]) { v[0] = v[1] = -1; return 0; }
int ocs_edge_eval(const OcsBody *, int, double, double *) { return 0; }
int ocs_edge_nearest(const OcsBody *, int, const double *, const double *, double *, double *) { return 0; }
int ocs_fxf(const OcsBody *, const int *, int, const int *, int, double, int, OcsBody **out, int *why, char *err, size_t errn) { *out = nullptr; *why = 0; nocc(err, errn); return 0; }
int ocs_shell(const OcsBody *, const int *, int, const OcsShellP *, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_thicken(const OcsBody *, int, double, double, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
OcsBody *ocs_brick_from_brep(const uint8_t *, size_t) { return nullptr; }
int ocs_trim_plane(const OcsBody *, const double *, const double *, int, int, OcsBody *out[2], int *nout, char *err, size_t errn) { *nout = 0; out[0] = out[1] = nullptr; nocc(err, errn); return 0; }
int ocs_draft(const OcsBody *, int, const int *, int, double, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_draft2(const OcsBody *, const OcsDraftP *, const int *, int, double, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_trim_sheet(const OcsBody *, const OcsNurbs *, const OcsBody *, int, int, OcsBody **, int *nout, int *eid, char *err, size_t errn) { *nout = 0; if (eid) *eid = 0; nocc(err, errn); return 0; }
OcsBody *ocs_moved(const OcsBody *, const double *) { return nullptr; }
OcsBody *ocs_copy(const OcsBody *) { return nullptr; }
void ocs_abort_set(int) {}
int ocs_xt_cancelled(void) { return 0; }
int ocs_aborted(void) { return 0; }
double ocs_progress(void) { return 0; }
void ocs_op_unname(OcsBody *, int, const char *) { }
int ocs_boolean(const OcsBody *, OcsBody *const *, int, int, OcsBody **out, int *eid, char *err, size_t errn) { *out = nullptr; if (eid) *eid = 0; nocc(err, errn); return 0; }
int ocs_pattern_replay(const OcsBody *, const OcsPatFeat *, int, const double (*)[12], const int *, int, double, int, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_boolean_replay(const OcsBody *, OcsBody *const *, const int64_t *, int, int, int, OcsBody **out, char *err, size_t errn) { *out = nullptr; nocc(err, errn); return 0; }
int ocs_edge_smooth(const OcsBody *, int) { return 0; }
int ocs_face_edges(const OcsBody *, int, int **out) { *out = nullptr; return 0; }
int ocs_edge_faces(const OcsBody *, int, int f[2]) { f[0] = f[1] = -1; return 0; }
int ocs_tangent_edges(const OcsBody *, int, int **out) { *out = nullptr; return 0; }
int ocs_tangent_faces(const OcsBody *, int, int **out) { *out = nullptr; return 0; }
int ocs_tangent_faces_tol(const OcsBody *, int, double, int **out) { *out = nullptr; return 0; }
int ocs_edge_smooth_tol(const OcsBody *, int, double) { return 0; }
int ocs_xt_tangent_faces(const uint8_t *, size_t, double, int, double, int **out) { *out = nullptr; return 0; }
int ocs_sub_center(const OcsBody *, int, int, double *) { return 0; }
int ocs_sub_dir(const OcsBody *, int, int, double *) { return 0; }
int ocs_is_solid(const OcsBody *) { return 0; }
int ocs_find_rec(const OcsBody *, int, int) { return -1; }
int ocs_face_props(const OcsBody *, int, double *) { return 0; }
int ocs_edge_props(const OcsBody *, int, double *) { return 0; }
int ocs_pick(const OcsBody *, const double *, const double *, double, int *face, int *edge, double *t) { *face = *edge = -1; *t = 0; return 0; }
int ocs_sub_lines(const OcsBody *, int, int, double, float **out) { *out = nullptr; return 0; }
}
#endif
