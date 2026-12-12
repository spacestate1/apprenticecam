/* occt_fbm.cpp - FBM Drill's hole detection, mcgeomsld FUN_18006a400 (decomp/fbm/sld_detect.c = sld), on the XT -> OpenCASCADE
   body (the stand-in for Parasolid, user decision S-1). Each PK_ call and its mapping (ours) is named at its use. */
#include "fbm_drill.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#ifdef HAVE_OCCT
#include <algorithm>
#include <vector>
#include <set>
#include <map>
extern "C" {
#include "xt_mesh.h"
}
#include "occt/xt_occt.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <memory>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <TopExp_Explorer.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>

namespace {
using xtocc::Model; using xtocc::Node;

struct Loop { std::vector<int> edges; bool winding = false; };      /* XT EDGE node indices in fin order */
struct Face { int idx = 0; TopoDS_Face f; std::vector<Loop> loops; };
struct Cyl { int face; gp_Pnt loc; gp_Dir ax; double r; };           /* SDETECT_CYL_FACE */
struct Drill { FbmHole h; std::vector<int> faces; int loop1 = -1, loop2 = -1; };   /* loop1 / loop2: +0xe8 / +0xec, (face << 8 | loop) */

struct Body {
    const Model *m; xtocc::Result *res; std::vector<Face> faces;
    std::map<int, std::vector<int>> edge_faces;                     /* XT EDGE -> face numbers */
    const TopoDS_Edge *edge(int e) const { auto i = res->edge_of.find(e); return i == res->edge_of.end() ? nullptr : &i->second; }
};

static std::vector<gp_Pnt> sample(const TopoDS_Edge &e, int n) {
    BRepAdaptor_Curve c(e); std::vector<gp_Pnt> v;
    double a = c.FirstParameter(), b = c.LastParameter();
    for (int i = 0; i <= n; i++) v.push_back(c.Value(a + (b - a) * i / n));
    return v;
}

static void read_faces(Body &B) {
    const Model &m = *B.m;
    /* PK_BODY_ask_faces' order: the shells' face chains (read off the oracle, tools/tests/fbm_detect_oracle.sh) */
    std::vector<int> order; std::set<int> seen;
    const Node *body = nullptr; for (auto &n : m.by_idx) if (m.is(&n, "BODY")) { body = &n; break; }
    for (const Node *rg = m.pnode(body, "region"); rg; rg = m.pnode(rg, "next"))
        for (const Node *sh = m.pnode(rg, "shell"); sh; sh = m.pnode(sh, "next")) { int g = 0;
            for (int fi = m.ptr(sh, "face"); m.node(fi) && ++g < 1000000; fi = m.ptr(m.node(fi), "next")) if (B.res->face_of.count(fi) && seen.insert(fi).second) order.push_back(fi); }
    for (auto &kv : B.res->face_of) if (seen.insert(kv.first).second) order.push_back(kv.first);
    for (int fi : order) {
        Face F; F.idx = fi; F.f = B.res->face_of[fi];
        for (const Node *lp = m.pnode(m.node(fi), "loop"); lp; lp = m.pnode(lp, "next")) {
            Loop L; const Node *h0 = m.pnode(lp, "halfedge"), *h = h0; int g = 0;
            if (h0) do { int e = m.ptr(h, "edge"); if (e > 1 && m.node(e)) L.edges.push_back(e); h = m.pnode(h, "forward"); } while (h && h != h0 && ++g < 100000);
            F.loops.push_back(L);
        }
        int k = (int)B.faces.size(); B.faces.push_back(F);
        for (auto &L : F.loops) for (int e : L.edges) { auto &v = B.edge_faces[e]; if (std::find(v.begin(), v.end(), k) == v.end()) v.push_back(k); }
    }
}

/* FUN_180066c10: PK_LOOP_ask_type == 0x1526. Read (a guess from the use: a full cylinder's end circles are such loops, a partial
   face has none) as the loop that winds round the periodic face: the angle about the axis summed along the loop is a full turn */
static bool loop_winds(const Body &B, const Loop &L, const gp_Pnt &loc, const gp_Dir &ax) {
    gp_Ax2 a(loc, ax); double sum = 0; gp_Pnt cur; bool have = false;
    auto ang = [&](const gp_Pnt &p) { gp_Vec v(loc, p); return atan2(v.Dot(gp_Vec(a.YDirection())), v.Dot(gp_Vec(a.XDirection()))); };
    size_t n = L.edges.size();
    for (size_t i = 0; i < n; i++) {
        const TopoDS_Edge *e = B.edge(L.edges[i]); if (!e) return false;
        std::vector<gp_Pnt> v = sample(*e, 64);
        if (!have) {
            if (n > 1) { const TopoDS_Edge *e2 = B.edge(L.edges[1]); if (!e2) return false; std::vector<gp_Pnt> w = sample(*e2, 1);
                double d1 = std::min(v.back().Distance(w[0]), v.back().Distance(w[1])), d0 = std::min(v[0].Distance(w[0]), v[0].Distance(w[1]));
                if (d0 < d1 - 1e-9) std::reverse(v.begin(), v.end()); }
            have = true;
        } else if (v.back().Distance(cur) < v[0].Distance(cur)) std::reverse(v.begin(), v.end());
        for (size_t k = 1; k < v.size(); k++) { double d = ang(v[k]) - ang(v[k - 1]); while (d > M_PI) d -= 2 * M_PI; while (d < -M_PI) d += 2 * M_PI; sum += d; }
        cur = v.back();
    }
    return fabs(sum) > M_PI;
}

/* ours: the translated face must hold every boundary loop of the XT face - a lost one (a hole's opening) would show a solid wall where
   the part is open, and the rod tests would drop holes silently (TUTORIAL #1 TURNING's jaw). A full cylinder / cone's two winding
   loops are one wire (the seam). Planes, cylinders and cones only. */
static bool loops_kept(const Body &B, const Face &F) {
    BRepAdaptor_Surface s(F.f); gp_Pnt loc; gp_Dir ax; int wires = 0, wind = 0, loops = 0;
    if (s.GetType() == GeomAbs_Cylinder) { loc = s.Cylinder().Location(); ax = s.Cylinder().Axis().Direction(); }
    else if (s.GetType() == GeomAbs_Cone) { loc = s.Cone().Location(); ax = s.Cone().Axis().Direction(); }
    else if (s.GetType() != GeomAbs_Plane) return true;
    for (TopExp_Explorer x(F.f, TopAbs_WIRE); x.More(); x.Next()) wires++;
    for (auto &L : F.loops) { if (L.edges.empty()) continue; loops++; if (s.GetType() != GeomAbs_Plane && loop_winds(B, L, loc, ax)) wind++; }
    return wires == loops || (wind == 2 && wires == loops - 1) || loops <= 1;
}

/* the face against its surface (PK_FACE_ask_oriented_surf flag 0): for a cylinder / cone the outward normal points at the axis */
static bool is_hole_wall(const TopoDS_Face &f, const gp_Pnt &loc, const gp_Dir &ax) {
    BRepAdaptor_Surface s(f); double u0, u1, v0, v1; BRepTools::UVBounds(f, u0, u1, v0, v1);
    gp_Pnt p; gp_Vec du, dv; s.D1((u0 + u1) / 2, (v0 + v1) / 2, p, du, dv);
    gp_Vec nn = du.Crossed(dv); if (f.Orientation() == TopAbs_REVERSED) nn.Reverse();
    gp_Vec r(loc, p); r -= gp_Vec(ax) * r.Dot(gp_Vec(ax));
    return nn.Dot(r) < 0;
}

/* PK_FACE_find_extreme along d, for a cylinder / cone face along its axis: it lies on the face's boundary. The value along d from loc,
   and the loop there (FUN_18006abe0: the edge's fin on this face, its loop) kept when it winds (FUN_180066c10) */
static double extreme(const Body &B, const Face &F, int fk, const gp_Pnt &loc, const gp_Dir &d, int *loop) {
    double best = -1e300; if (loop) *loop = -1;
    std::vector<std::pair<double, int>> per;
    for (size_t l = 0; l < F.loops.size(); l++) { double bl = -1e300;
        for (int e : F.loops[l].edges) { const TopoDS_Edge *te = B.edge(e); if (!te) continue;
            for (const gp_Pnt &p : sample(*te, 128)) bl = std::max(bl, gp_Vec(loc, p).Dot(gp_Vec(d))); }
        per.push_back({ bl, (int)l }); best = std::max(best, bl); }
    if (loop) for (auto &q : per) if (q.first > best - 1e-7 && F.loops[q.second].winding) { *loop = (fk << 8) | q.second; break; }
    return best;
}

static void v3(double o[3], const gp_Pnt &p) { o[0] = p.X(); o[1] = p.Y(); o[2] = p.Z(); }
static void sw3(double *a, double *b) { for (int k = 0; k < 3; k++) std::swap(a[k], b[k]); }

/* FUN_18006afa0 (sld l.3540): the drill turned round */
static void reverse_drill(Drill &d) {
    FbmHole &h = d.h;
    for (int k = 0; k < 3; k++) h.axis[k] = -h.axis[k];
    sw3(h.p1, h.p2); sw3(h.e1, h.e2); std::swap(d.loop1, d.loop2); std::swap(h.ang1, h.ang2); std::swap(h.len1, h.len2);
    double z = h.zmin; h.zmin = h.zmax * -1.0; h.zmax = z * -1.0;
}

/* sdetect_test_drill_face (sld l.1893). Lengths here are part units (Mastercam compares metres). */
static bool test_face(const Body &B, const Cyl &c, const FbmDetectParams &P, double tol, double scale, Drill &d) {
    if (c.r / scale + tol < P.rmin / scale) return false;           /* r (metres) + tol < min / k: the tolerance is NOT scaled there */
    if (P.rmax / scale < c.r / scale - tol) return false;
    const Face &F = B.faces[c.face]; FbmHole &h = d.h;
    h.partial = 1; for (auto &L : F.loops) if (L.winding) { h.partial = 0; break; }        /* FUN_180066b70 */
    if (!P.split && h.partial) return false;
    h.reversed = 0;
    if (P.limit_plane) {                                            /* pt_equal(the view's Z, +-the axis): within tol */
        auto eq = [&](double s) { return fabs(s * c.ax.X()) <= tol && fabs(s * c.ax.Y()) <= tol && fabs(s * c.ax.Z() - 1) <= tol; };
        if (eq(1)) ; else if (eq(-1)) h.reversed = 1; else return false;
    }
    int la, lb; double a = extreme(B, F, c.face, c.loc, c.ax, &la), b = -extreme(B, F, c.face, c.loc, c.ax.Reversed(), &lb);
    gp_Pnt pa = c.loc.Translated(gp_Vec(c.ax) * a), pb = c.loc.Translated(gp_Vec(c.ax) * b);
    v3(h.p1, h.reversed ? pb : pa); v3(h.p2, h.reversed ? pa : pb);
    d.loop1 = h.reversed ? lb : la; d.loop2 = h.reversed ? la : lb;
    h.r = c.r; double s = h.reversed ? -1 : 1;
    h.axis[0] = s * c.ax.X(); h.axis[1] = s * c.ax.Y(); h.axis[2] = s * c.ax.Z();
    h.view = -1; h.blind = 0; h.ang1 = h.ang2 = h.len1 = h.len2 = 0; d.faces.push_back(c.face);
    return true;
}

/* the probe rod r' x len from `base` along `dir` against the body: PK_TOPOL_clash types 1, 2, 7 (read as interference / containment,
   not touching: guess, confirmed by the oracle's holes) -> here: part of a face of the body lies inside the rod (the rod is longer
   than the body's diagonal, so it cannot be inside the material without crossing a face). Face by face: one boolean of the whole
   body lost rods on a chuck jaw set. */
static bool rod_blocked(const Body &B, const gp_Pnt &base, const gp_Dir &dir, double r, double len) {
    TopoDS_Shape rod = BRepPrimAPI_MakeCylinder(gp_Ax2(base, dir), r, len).Shape();
    Bnd_Box rb; BRepBndLib::Add(rod, rb, false);
    for (auto &F : B.faces) {
        Bnd_Box fb; BRepBndLib::Add(F.f, fb, false); if (fb.IsOut(rb)) continue;
        BRepAlgoAPI_Common op(F.f, rod);
        if (!op.IsDone() || op.HasErrors()) throw Standard_Failure("rod");
        GProp_GProps g; BRepGProp::SurfaceProperties(op.Shape(), g);
        if (fabs(g.Mass()) > 1e-7 * r * r) return true;
    }
    return false;
}

/* FUN_180061a80 / sdetect_test_face_cone: a hole-side cone coaxial with the drill on its end loop */
static void cone_at(const Body &B, const Drill &d, int loop, bool end1, double tol, double *ang, double *len) {
    if (loop < 0) return;
    const Loop &L = B.faces[loop >> 8].loops[loop & 255];
    gp_Pnt base(d.h.p1[0], d.h.p1[1], d.h.p1[2]); gp_Dir ax(d.h.axis[0], d.h.axis[1], d.h.axis[2]);
    std::set<int> seen;
    for (int e : L.edges) { auto it = B.edge_faces.find(e); if (it == B.edge_faces.end()) continue;
        for (int k : it->second) {                                  /* FUN_180060500: the faces across the loop's edges */
            if (k == (loop >> 8) || !seen.insert(k).second) continue;
            BRepAdaptor_Surface s(B.faces[k].f); if (s.GetType() != GeomAbs_Cone) continue;
            gp_Cone c = s.Cone();
            if (!is_hole_wall(B.faces[k].f, c.Axis().Location(), c.Axis().Direction())) continue;
            if (fabs(c.Axis().Direction().Dot(ax)) < 0.9999996) continue;
            gp_Vec o(base, c.Axis().Location()); o -= gp_Vec(ax) * o.Dot(gp_Vec(ax)); if (o.Magnitude() >= tol) continue;
            double hi = extreme(B, B.faces[k], k, base, ax, nullptr), lo = -extreme(B, B.faces[k], k, base, ax.Reversed(), nullptr);
            /* a full cone face that ends in its apex has only one boundary loop: the apex is its other extreme (unverified: no part
               with a drill point to the apex under a hole; the oracle's made bodies carry no apex vertex) */
            double va = gp_Vec(base, c.Apex()).Dot(gp_Vec(ax));
            bool apex = B.faces[k].loops.size() == 1 || hi - lo < 1e-9;
            if (apex) { if (va > hi) hi = va; if (va < lo) lo = va; }
            /* the cone opens outwards (its radius grows away from the hole) -> negative (FUN_180061a80's `same`) */
            bool grows_up = va < (hi + lo) / 2;                      /* the radius grows along +axis */
            bool opens = end1 ? grows_up : !grows_up;
            *ang = 2 * fabs(c.SemiAngle()) * 180 / M_PI * (opens ? -1 : 1); *len = hi - lo;
        } }
}

/* FUN_18006a2b0 (sld l.3859): b coaxial with a; *step = 1 (and 0 returned) when their radii differ */
static bool coaxial(const FbmHole &a, const FbmHole &b, double tol, bool *step) {
    *step = false; double dp = 0, dm = 0;
    for (int k = 0; k < 3; k++) { dp = std::max(dp, fabs(a.axis[k] - b.axis[k])); dm = std::max(dm, fabs(a.axis[k] + b.axis[k])); }
    if (dp > tol) { if (a.blind && b.blind) return false; if (dm > tol) return false; }
    gp_Pnt p(b.p1[0], b.p1[1], b.p1[2]), q(a.p1[0], a.p1[1], a.p1[2]);      /* dist_pt_l_3d: b's end 1 to a's axis line */
    gp_Vec v(q, p), x(a.axis[0], a.axis[1], a.axis[2]); v -= x * v.Dot(x);
    if (v.Magnitude() > tol) return false;
    if (fabs(tol) <= fabs(b.r - a.r)) { *step = true; return false; }
    if (a.blind) return b.blind != 0 || false;
    return b.blind == 0;
}

/* FUN_18006aca0 (sld l.3979), in a's view (Top: view Z = world Z) */
static void widen(Drill &A, const Drill &Bd, bool own) {
    FbmHole &a = A.h; const FbmHole &b = Bd.h;
    double c0 = a.e1[2], z60 = a.e2[2], d8 = b.e1[2], z48 = b.e2[2], z90 = a.p1[2], z30 = a.p2[2], z78 = b.p1[2], a8 = b.p2[2];
    auto s3 = [](double *o, const double *p) { memcpy(o, p, 24); };
    auto top_b1 = [&] { s3(a.p1, b.p1); A.loop1 = Bd.loop1; a.ang1 = b.ang1; a.len1 = b.len1; };
    auto top_b2 = [&] { s3(a.p1, b.p2); A.loop1 = Bd.loop2; a.ang1 = b.ang2; a.len1 = b.len2; };
    if (d8 <= c0 || d8 < z48) {
        if (z48 <= c0) { if (own) { if (z90 < z78 && a8 <= z78) top_b1(); else if (z90 < a8) top_b2(); } }
        else { s3(a.e1, b.p2); if (own) top_b2(); }
    } else { s3(a.e1, b.p1); if (own) top_b1(); }
    auto bot_b1 = [&] { s3(a.p2, b.p1); A.loop2 = Bd.loop1; a.ang2 = b.ang1; a.len2 = b.len1; };
    auto bot_b2 = [&] { s3(a.p2, b.p2); A.loop2 = Bd.loop2; a.ang2 = b.ang2; a.len2 = b.len2; };
    if (z60 <= d8 || z48 < d8) {
        if (z60 <= z48) { if (!own) return; if (z78 < z30 && z78 <= a8) { bot_b1(); return; } if (z30 <= a8) return; }
        else { s3(a.e2, b.p2); if (!own) return; }
        bot_b2();
    } else { s3(a.e2, b.p1); if (!own) return; bot_b1(); }
}

/* sdetect_combine_drill_data (sld l.1175), param_3 = 0, without the gap limit (+0x40 >= 1e38 - tol: refused otherwise) */
static void combine(std::vector<Drill> &D, double tol) {
    for (auto &d : D) { memcpy(d.h.e1, d.h.p1, 24); memcpy(d.h.e2, d.h.p2, 24); }
    for (size_t i = 0; i < D.size(); i++)
        for (size_t j = i + 1; j < D.size(); ) {
            bool step, co = coaxial(D[i].h, D[j].h, tol, &step);
            if (step) { if (D[j].h.r <= D[i].h.r) widen(D[j], D[i], false); else widen(D[i], D[j], false); j++; continue; }
            if (!co) { j++; continue; }
            widen(D[i], D[j], true);
            for (int f : D[j].faces) if (std::find(D[i].faces.begin(), D[i].faces.end(), f) == D[i].faces.end()) D[i].faces.push_back(f);
            if (!D[i].h.partial || !D[j].h.partial) D[i].h.partial = 0;
            D.erase(D.begin() + j);
        }
}
}  // namespace

struct FbmBody { std::shared_ptr<xtocc::Schema> sch; /* m.s points into it */ Model m; xtocc::Result res; Body B; double lo[3], hi[3], diag; };
extern "C" void fbm_body_close(FbmBody *b) { delete b; }
extern "C" FbmBody *fbm_body_open(const uint8_t *xb, size_t n, double scale, char *err, size_t errn) {
    char path[2200] = "";
    if (!xt_schema_find(xb, n, path, sizeof path) || !path[0]) { snprintf(err, errn, "no Parasolid schema file for this solid"); return nullptr; }
    auto sch = xtocc::load_schema(path);
    if (!sch) { snprintf(err, errn, "cannot read the schema %s", path); return nullptr; }
    std::unique_ptr<FbmBody> q(new FbmBody); q->sch = sch; std::string e;
    if (!xtocc::parse(*sch, xb, n, q->m, e)) { snprintf(err, errn, "XT: %s", e.c_str()); return nullptr; }
    try {
        if (!xtocc::build(q->m, scale, q->res)) { snprintf(err, errn, "solid not translated (%s)", q->res.error.c_str()); return nullptr; }
        Body &B = q->B; B.m = &q->m; B.res = &q->res; read_faces(B);
        for (auto &F : B.faces) if (!loops_kept(B, F)) { snprintf(err, errn, "solid not translated (face %d lost a boundary loop)", F.idx); return nullptr; }
        Bnd_Box bb; BRepBndLib::AddOptimal(q->res.shape, bb, false); bb.Get(q->lo[0], q->lo[1], q->lo[2], q->hi[0], q->hi[1], q->hi[2]);
        double d2 = 0; for (int k = 0; k < 3; k++) d2 += (q->hi[k] - q->lo[k]) * (q->hi[k] - q->lo[k]);
        q->diag = sqrt(d2);                                         /* PK_TOPOL_find_box */
    } catch (...) { snprintf(err, errn, "OpenCASCADE failed on this solid"); return nullptr; }
    return q.release();
}
extern "C" int fbm_rod_clears(const FbmBody *b, const double p1[3], const double axis[3], double len1, double r, double nc_tol) {
    try {
        gp_Dir d(axis[0], axis[1], axis[2]); gp_Pnt p(p1[0], p1[1], p1[2]);
        return !rod_blocked(b->B, p.Translated(gp_Vec(d) * (len1 + nc_tol)), d, r, b->diag);
    } catch (...) { return -1; }
}

extern "C" int fbm_detect_xt(const uint8_t *xb, size_t n, double scale, double tol, double nc_tol, const FbmDetectParams *p, FbmHole **out, char *err, size_t errn) {
    *out = nullptr;
    if (!p->limit_plane || p->view != 1) { snprintf(err, errn, "NOT PORTED: hole detection without \"Limit search to plane\" Top"); return -1; }
    if (p->sweep_mode) { snprintf(err, errn, "NOT PORTED: the hole detection's sweep angle test"); return -1; }
    if (p->coax < 1e37) { snprintf(err, errn, "NOT PORTED: co-axial holes \"From 2 planes\" / by gap"); return -1; }
    FbmBody *fb = fbm_body_open(xb, n, scale, err, errn); if (!fb) return -1;
    std::unique_ptr<FbmBody, void (*)(FbmBody *)> keep(fb, fbm_body_close);
    try {
        Body &B = fb->B; double *lo = fb->lo, *hi = fb->hi, diag = fb->diag;
        std::vector<Cyl> cyl; std::vector<Drill> D;
        for (size_t k = 0; k < B.faces.size(); k++) {                /* sdetect_test_face_cyl(face, 1): a hole's wall */
            BRepAdaptor_Surface s(B.faces[k].f); if (s.GetType() != GeomAbs_Cylinder) continue;
            gp_Cylinder c = s.Cylinder(); Cyl C{ (int)k, c.Location(), c.Axis().Direction(), c.Radius() };
            if (!is_hole_wall(B.faces[k].f, C.loc, C.ax)) continue;
            for (auto &L : B.faces[k].loops) L.winding = loop_winds(B, L, C.loc, C.ax);
            cyl.push_back(C);
        }
        for (auto &c : cyl) { Drill d; memset(&d.h, 0, sizeof d.h); if (test_face(B, c, *p, tol, scale, d)) D.push_back(d); }
        /* sdetect_clash_test_drill_faces (sld l.327) */
        for (size_t i = 0; i < D.size(); ) {
            FbmHole &h = D[i].h; const Cyl *c = nullptr; for (auto &q : cyl) if (q.face == D[i].faces[0]) c = &q;
            double r = c->r, rr = r > 2 * nc_tol ? r - 2 * nc_tol : r > nc_tol ? r - nc_tol : r;
            gp_Vec t = gp_Vec(c->ax) * nc_tol;                      /* the cylinder's own axis, also for a reversed drill */
            gp_Pnt b1(h.p2[0], h.p2[1], h.p2[2]), b2(h.p1[0], h.p1[1], h.p1[2]);
            bool rod1 = rod_blocked(B, b1.Translated(t), c->ax, rr, diag);            /* past the +axis end: open flag B */
            bool rod2 = rod_blocked(B, b2.Translated(t.Reversed()), c->ax.Reversed(), rr, diag);   /* past the -axis end: A */
            int blind = rod1 || rod2; bool ok = !(rod1 && rod2);
            if (ok && blind && !p->blind) ok = false;
            if (ok && blind && p->limit_plane) ok = h.reversed ? !rod2 : !rod1;
            if (!ok) { D.erase(D.begin() + i); continue; }
            h.blind = blind;
            if (rod1 && !h.reversed) { reverse_drill(D[i]); h.reversed = 1; }
            i++;
        }
        for (auto &d : D) { cone_at(B, d, d.loop1, true, tol, &d.h.ang1, &d.h.len1); cone_at(B, d, d.loop2, false, tol, &d.h.ang2, &d.h.len2);
            d.h.view = p->view;                                     /* sdetect_create_view_info: +0x21 on -> every drill's view = +0x22 */
            d.h.zmax = hi[2]; d.h.zmin = lo[2]; }                   /* sdetect_create_min_max_info: every face's extremes along the view's Z */
        combine(D, tol);
        *out = (FbmHole *)malloc(sizeof(FbmHole) * (D.size() + 1));
        std::map<int, int> ord; { int k = 0; for (int ix = 2; ix < (int)fb->m.by_idx.size(); ix++) { const auto *nd = fb->m.node(ix); if (nd && fb->m.is(nd, "FACE")) ord[ix] = k++; } }   /* xt_faces' numbering */
        for (size_t i = 0; i < D.size(); i++) { FbmHole &h = D[i].h; h.nface = (int)D[i].faces.size();
            for (int q = 0; q < h.nface && q < FBM_HOLE_FACES; q++) h.face[q] = ord.count(B.faces[D[i].faces[q]].idx) ? ord[B.faces[D[i].faces[q]].idx] : -1;
            (*out)[i] = h; }
        return (int)D.size();
    } catch (...) { snprintf(err, errn, "OpenCASCADE failed on this solid"); return -1; }
}
#else
extern "C" FbmBody *fbm_body_open(const uint8_t *, size_t, double, char *err, size_t errn) { snprintf(err, errn, "built without OpenCASCADE"); return nullptr; }
extern "C" int fbm_rod_clears(const FbmBody *, const double *, const double *, double, double, double) { return -1; }
extern "C" void fbm_body_close(FbmBody *) {}
extern "C" int fbm_detect_xt(const uint8_t *, size_t, double, double, double, const FbmDetectParams *, FbmHole **out, char *err, size_t errn) { *out = nullptr; snprintf(err, errn, "built without OpenCASCADE"); return -1; }
#endif

extern "C" int fbm_detect_params(const uint8_t *r, uint32_t n, FbmDetectParams *p, char *err, size_t errn) {
    memset(p, 0, sizeof *p);
    if (!r || n < 0x13b8) { snprintf(err, errn, "no FBM Drill record"); return 0; }
    const uint8_t *q = r + 0x1368; int16_t v;                       /* op +0x1300 (record = op + 0x68) */
    memcpy(&p->rmin, q, 8); memcpy(&p->rmax, q + 8, 8); p->blind = q[0x10]; p->limit_plane = q[0x21]; memcpy(&v, q + 0x22, 2); p->view = v;
    p->split = q[0x24]; memcpy(&p->sweep_mode, q + 0x28, 4); memcpy(&p->coax, q + 0x40, 8); p->chamfers = q[0x48];
    return 1;
}
