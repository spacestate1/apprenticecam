/* sld_names - SS-5 (user decision 2026-11-29; formats/surface_selection.md 7.9): which McEptr record names which face / edge of a PART solid.
 *
 * Mastercam names a face only through its CNC/mcEptrPtr attribute, which the XT does not carry (solid_history.md 3.1); the link face -> record
 * is rebuilt when the history is replayed (FUN_18026b6b0: each op's regen, then FUN_180265240 / FUN_1802656b0), and the replayed records are
 * matched to the stored ones BY CONTENT (FUN_1802645c0 / FUN_18002abd0: kind, op, refs - two-ref kinds in either order). A toolpath's stored
 * face id resolves to a stored record (FUN_18026a240) and through it to the replayed face (FUN_180274280: the face whose mcEptrPtr is that
 * record), after the rollback to the toolpath op (FUN_18026c170).
 *
 * Here: the stored history is replayed on OpenCASCADE (ocs_extrude, the Extrude / Cut / Boss port; the op chains from the part's entities as
 * tools/tests/sld_replay_test.cpp does), every replayed op's names are checked against the stored ones (the same content, as multisets), and a
 * stored record is matched to the replayed record of the same content - kind, op id, ref1 / ref2 (an entity's eptr, another record's content,
 * recursively; the two refs unordered). A face's record is the one ocs_face_rec gives on the replayed body.
 *   NOT DECODED -> refused: records of identical content (e.g. the two caps 0x38 0 / 0 of one Extrude): which stored record Parasolid's
 *   face order (PK_BODY_ask_faces) gives which face is not known; ops that are not Extrude / Cut / Boss (no stored-op replay here).
 * The replayed body's faces are matched to the stored XT's faces by geometry (ours, glue: same surface type, area and centroid within 1e-6 of
 * the body size, one candidate each way) - the XT and the replay are the same shape (sld_replay_test: equal volume). */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include <iterator>
#include <mutex>
#include <atomic>
#include <unordered_map>
extern "C" {
#include "mcam_load.h"
#include "sld_ops.h"
#include "mcsurf.h"
#include "xt_mesh.h"
#include "occt_mesh.h"
#include "sld_names.h"
#include "sldtoolp.h"
}
#include "occt_solid.h"
#include "occt_solid_ent.h"

#ifdef HAVE_OCCT
namespace {
struct Loop { std::vector<OcsSeg> s; std::vector<double> poly; double area = 0; int parent = -1, depth = 0; };
/* an entity by its eptr; sld-xform-edit: also by its session token MCAM_EPTR_TOKEN(index) (an entity made here has no eptr until the part is saved -
   the chain copies a Transform of a solid makes, formats/solid_xform.md 3) */
int find_ent(const McamFile *F, uint64_t eptr) {
    if ((eptr >> 62) == 1) { uint64_t i = eptr & 0xffffffffull; return i < (uint64_t)F->nents && F->ents[i].type ? (int)i : -1; }
    for (int i = 0; i < F->nents; i++) if (F->ents[i].type && (uint64_t)F->ents[i].eptr == eptr) return i; return -1; }
/* an entity's reference as a record stores it: its eptr, or (made here) its session token */
uint64_t ent_ref(const McamFile *F, int64_t v) { return v >= 0 && v < F->nents ? (F->ents[v].eptr ? (uint64_t)F->ents[v].eptr : (1ull << 62) | (uint64_t)v) : 0; }
void sample(const OcsSeg &s, double u, double p[3]) {
    if (s.type == 3) { double o[3][3]; mcs_eval_nurbs(s.nb, 0, s.t0 + (s.t1 - s.t0) * u, o); for (int k = 0; k < 3; k++) p[k] = o[0][k]; return; }
    if (s.type == 1) { for (int k = 0; k < 3; k++) p[k] = s.p0[k] + (s.p1[k] - s.p0[k]) * u; return; }
    double t = s.t0 + (s.t1 - s.t0) * u, Y[3] = { s.ax[1] * s.xd[2] - s.ax[2] * s.xd[1], s.ax[2] * s.xd[0] - s.ax[0] * s.xd[2], s.ax[0] * s.xd[1] - s.ax[1] * s.xd[0] };
    for (int k = 0; k < 3; k++) p[k] = s.c[k] + s.r * (cos(t) * s.xd[k] + sin(t) * Y[k]);
}
bool inside(const std::vector<double> &poly, double x, double y) {
    bool in = false; size_t n = poly.size() / 2;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        double xi = poly[2 * i], yi = poly[2 * i + 1], xj = poly[2 * j], yj = poly[2 * j + 1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}
/* the kinds whose ref1 is a chain entity's eptr (solid_history.md 3.2: 1, 4 / 5 / 6 / 0x12, 0x1f / 0x20 / 0x21 / 0x2b, and the profile kinds 2 / 3 / 0x10) */
/* + the revolve's (FUN_180039730 mode 1, 7.11): 7 / 8 / 9 / 0x11 (profile edges) and 0x22 / 0x23 / 0x24 / 0x2c (swept faces), ref1 = the entity;
   the sweep's (FUN_1800fa300): 0xa / 0xb / 0xc (the section edges' copies) and 0x25 / 0x26 / 0x27 (side faces) */
bool entref(uint32_t kind) { uint32_t b = kind & 0x7ffffff; return b == 1 || b == 4 || b == 0x1f || b == 5 || b == 6 || b == 0x12 || b == 0x20 || b == 0x21 || b == 0x2b || b == 2 || b == 3 || b == 0x10
                                                         || b == 7 || b == 8 || b == 9 || b == 0x11 || b == 0x22 || b == 0x23 || b == 0x24 || b == 0x2c
                                                         || b == 0xa || b == 0xb || b == 0xc || b == 0x25 || b == 0x26 || b == 0x27; }
}

struct SldNames {
    OcsBody *body = nullptr;
    std::vector<SldOp> ops; std::vector<int> replayed;     /* every stored op (sld_op_read); the stored op index of each replayed op */
    std::map<uint64_t, const SldEptr *> byid;               /* FUN_18026a240's rule: the ops from the last, list n1 then n2, the first id match */
    std::map<uint64_t, std::string> ssig; std::map<int, std::string> rsig;
    const McamFile *F = nullptr;
    std::vector<uint64_t> fid[2]; std::vector<std::string> fwhy[2];   /* per replayed face / edge: the stored record id (0 = none) and why */
    std::vector<std::string> fsig[2];                                    /* per replayed face / edge: its name's content */
    std::vector<int> f2xt, xt2f; int nxt = 0;
    std::vector<int> e2xt;                                               /* SLD-EDGE-a: per replayed edge its stored XT EDGE node (0 = none) */
    std::set<int> ford;                                                  /* faces whose id came from the XT face list order (7.10) */
    std::vector<SldNames *> tools;                                       /* SLD-N3 (7.15): the tool solids of the replayed Boolean op, replayed */
    int depth = 0;
    std::string why;
    bool bodyonly = false;                                               /* sld_names_make_body: no face / edge names, no XT match */
    int node = -1;                                                       /* the history cache's node of BODY (0 = none: not cacheable) */
    std::string sig_stored(uint64_t id, int depth);
    std::string sig_entry(const SldEptr *e, int depth);
    std::string sig_replay(int rec, int depth);
    std::vector<uint64_t> rec_ids();                                     /* per record of BODY the stored id of the op list entry it is (0 = in no list) */
    std::unordered_map<uint64_t, int> eidx;                              /* find_ent's answer per eptr (the first entity), made once */
    int find(uint64_t eptr);
};
int SldNames::find(uint64_t eptr) {
    if ((eptr >> 62) == 1) return find_ent(F, eptr);
    if (eidx.empty()) for (int i = F->nents - 1; i >= 0; i--) if (F->ents[i].type) eidx[(uint64_t)F->ents[i].eptr] = i;
    auto it = eidx.find(eptr); return it == eidx.end() ? -1 : it->second;
}
std::string SldNames::sig_entry(const SldEptr *e, int depth) {
    char h[64]; snprintf(h, sizeof h, "%x/%u(", e->kind, e->op);
    std::string a, b;
    auto one = [&](uint64_t r) -> std::string {
        if (!r) return "0";
        char t[40];
        if (entref(e->kind)) { snprintf(t, sizeof t, "E%llx", (unsigned long long)r); return t; }
        if (byid.count(r)) return depth > 64 ? std::string("R?") : sig_stored(r, depth + 1);
        for (SldNames *T : tools) if (T->byid.count(r)) return depth > 64 ? std::string("R?") : T->sig_stored(r, depth + 1);   /* a tool solid's record (7.15) */
        snprintf(t, sizeof t, "V%llx", (unsigned long long)r); return t;
    };
    a = one(e->ref1); b = entref(e->kind) ? std::string("0") : one(e->ref2);
    if (entref(e->kind) && e->ref2) { char t[40]; snprintf(t, sizeof t, "V%llx", (unsigned long long)e->ref2); b = t; }   /* a spline's piece number (FUN_180038be0) */
    if (b < a) std::swap(a, b);                            /* two-ref kinds in either order (FUN_18002abd0) */
    return h + a + "," + b + ")";
}
std::string SldNames::sig_stored(uint64_t id, int depth) {
    auto c = ssig.find(id); if (c != ssig.end()) return c->second;
    auto it = byid.find(id); if (it == byid.end()) return "?";
    std::string s = sig_entry(it->second, depth); ssig[id] = s; return s;
}
std::string SldNames::sig_replay(int rec, int depth) {
    auto c = rsig.find(rec); if (c != rsig.end()) return c->second;
    const OcsRec *r = ocs_rec(body, rec); if (!r) return "?";
    int opid = r->op >= 0 && r->op < (int)replayed.size() ? (int)ops[replayed[r->op]].id : -1;
    if (r->op <= OCS_FOREIGN_OP) {                         /* a copy of a tool solid's record (ocs_boolean_replay): that solid's op id */
        int x = OCS_FOREIGN_OP - r->op, ti = x / OCS_FOREIGN_TOOL, oi = x % OCS_FOREIGN_TOOL;
        opid = ti < (int)tools.size() && oi < (int)tools[ti]->replayed.size() ? (int)tools[ti]->ops[tools[ti]->replayed[oi]].id : -1;
    }
    char h[64]; snprintf(h, sizeof h, "%x/%d(", r->kind, opid);
    auto one = [&](int t, int64_t v) -> std::string {
        char s[40];
        if (t == OCS_REF_ENT) { snprintf(s, sizeof s, "E%llx", (unsigned long long)ent_ref(F, v)); return s; }
        if (t == OCS_REF_REC) return depth > 64 ? std::string("R?") : sig_replay((int)v, depth + 1);
        if (t == OCS_REF_VAL) { snprintf(s, sizeof s, "V%llx", (unsigned long long)v); return s; }
        return "0";
    };
    std::string a = one(r->r1t, r->r1), b = one(r->r2t, r->r2);
    if (b < a) std::swap(a, b);
    std::string s = h + a + "," + b + ")"; rsig[rec] = s; return s;
}

/* a replay whose names equal the stored ones: each op's stored entries paired with its replayed records by content, the k-th of a content with the
   k-th (FUN_1802645c0, as sld_names_rewrite pairs them) */
std::vector<uint64_t> SldNames::rec_ids() {
    std::vector<uint64_t> id((size_t)std::max(ocs_nrecs(body), 1), 0);
    for (size_t j = 0; j < replayed.size(); j++) { const SldOp &op = ops[replayed[j]];
        for (int l = 0; l < 2; l++) {
            const int *ix; int m = ocs_op_list(body, (int)j, l, &ix); int sn = l == 0 ? op.n1 : op.n2; const SldEptr *se = l == 0 ? op.e1 : op.e2;
            std::unordered_map<std::string, std::vector<uint64_t>> by; for (int i = sn - 1; i >= 0; i--) by[sig_entry(&se[i], 0)].push_back(se[i].id);
            for (int q = 0; q < m; q++) { auto it = by.find(sig_replay(ix[q], 0)); if (it == by.end() || it->second.empty()) continue; if (ix[q] >= 0 && !id[ix[q]]) id[ix[q]] = it->second.back(); it->second.pop_back(); }
        } }
    return id;
}

/* a stored McSldEntOp pick on the current replayed body: the record's entity (FUN_180274280 after the replay's content match), several with its name:
   FUN_180269310's nearest box centre; id 0 (33 corpus edges): among the entities with no name, the nearest box centre (as cui_fillet.c fil_resolve) */
static int resolve_live(SldNames *N, int kind, uint64_t id, const double pt[3], std::string &w) {
    int m = kind ? ocs_nedges(N->body) : ocs_nfaces(N->body), best = -1, cand = 0; double bd = 1e300;
    std::string g = id ? N->sig_stored(id, 0) : std::string();
    if (id && g == "?") { w = "a picked id names no record of the history"; return -1; }
    for (int i = 0; i < m; i++) {
        int r = kind ? ocs_edge_rec(N->body, i) : ocs_face_rec(N->body, i);
        if (id ? (r < 0 || N->sig_replay(r, 0) != g) : r >= 0) continue;
        cand++; double c[3]; if (!ocs_sub_center(N->body, kind, i, c)) continue;
        double d = std::hypot(std::hypot(c[0] - pt[0], c[1] - pt[1]), c[2] - pt[2]); if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) { w = std::string("a picked ") + (kind ? "edge" : "face") + " is not on the replayed body"; return -1; }
    if (!id && bd > 1e-6) { w = "an unnamed pick matches no unnamed entity's box centre"; return -1; }
    (void)cand; return best;
}
/* the blend ops on OpenCASCADE, from the stored op as cui_sldsave.c writes the new-solid ones (formats/solid_fillet.md 6 / 12 / 13, solid_chamfer.md):
   McSldEntOp +0x90 whole body, list A faces, list B edges (+ the chamfer's side bytes), SLD_FILLET_PARAMS / SLD_CHAMFER_PARAMS / SLD_FXF_FILLET_PARAMS;
   the edge set as cui_fillet.c fil_apply builds it (FUN_180096570: body -> all edges, face -> its edges, edge; smooth edges dropped, FUN_180036310) */
static OcsBody *replay_blend(SldNames *N, const SldOp &op, std::string &w) {
    OcsBody *b = N->body, *out = nullptr; char err[300] = "";
    std::vector<int> FA, EB;
    for (int i = 0; i < op.na; i++) { int f = resolve_live(N, 0, op.ida[i], op.pta[i], w); if (f < 0) return nullptr; FA.push_back(f); }
    for (int i = 0; i < op.nb; i++) { int e = resolve_live(N, 1, op.idb[i], op.ptb[i], w); if (e < 0) return nullptr; EB.push_back(e); }
    if (op.cls == SLD_CLS_FXF) {
        SldFxfP x; sld_fxfp_get(op.XP, &x);
        if (x.type != 0 || x.curv || op.xhelp) { w = "a Face to Face Fillet of a type / option not ported (Width, Hold line, continuous curvature, help point)"; return nullptr; }
        int n1 = op.xn1 < 0 ? 0 : op.xn1 > (int)FA.size() ? (int)FA.size() : op.xn1, why = 0;
        if (!ocs_fxf(b, FA.data(), n1, FA.data() + n1, (int)FA.size() - n1, x.radius, x.propagate, &out, &why, err, sizeof err)) { w = std::string("the Face to Face Fillet failed (") + err + ")"; return nullptr; }
        return out;
    }
    if (op.cls == SLD_CLS_FILLET && op.nvr > 0) {   /* Variable Fillet: list B's edges with their radius points (FUN_180281880 items) */
        SldFilP p; sld_filp_get(op.FP, &p);
        if (op.nvr != (int)EB.size()) { w = "a variable fillet whose radius items do not match its edges"; return nullptr; }
        std::vector<std::vector<double>> S(op.nvr), R(op.nvr); std::vector<const double *> s(op.nvr), r(op.nvr); std::vector<int> K(op.nvr);
        for (int i = 0; i < op.nvr; i++) { K[i] = op.vrk[i]; S[i].resize(K[i] + 1); R[i].resize(K[i] + 1);
            for (int j = 0; j < K[i]; j++) { memcpy(&S[i][j], &op.vra[i][j], 8); memcpy(&R[i][j], &op.vrb[i][j], 8); } s[i] = S[i].data(); r[i] = R[i].data(); }
        if (!ocs_var_fillet(b, EB.data(), (int)EB.size(), K.data(), s.data(), r.data(), p.type == 1, &out, err, sizeof err)) { w = std::string("the variable fillet failed (") + err + ")"; return nullptr; }
        return out;
    }
    int nE = ocs_nedges(b); std::vector<int> E; std::vector<char> in(nE + 1, 0); std::vector<int> side;
    auto add = [&](int x) { if (x >= 0 && x < nE && !in[x]) { in[x] = 1; E.push_back(x); } };
    if (op.ex90) for (int i = 0; i < nE; i++) add(i);
    else { for (int f : FA) { int *fe = nullptr, m = ocs_face_edges(b, f, &fe); for (int i = 0; i < m; i++) add(fe[i]); free(fe); } for (int e : EB) add(e); }
    std::vector<int> E2; for (int e : E) if (!ocs_edge_smooth(b, e)) E2.push_back(e);
    if (op.cls == SLD_CLS_CHAMFER) {
        SldChamP c; sld_champ_get(op.FP, &c);
        side.assign(E2.size(), 0);
        for (size_t i = 0; i < E2.size(); i++) {   /* the side byte: a picked face is the edge's second face; a picked edge: its stored byte (op +0xc0 list) */
            int ef[2]; if (ocs_edge_faces(b, E2[i], ef) < 2) continue;
            int via = op.ex90;
            for (int f : FA) if (f == ef[0] || f == ef[1]) { via = 1; if (f == ef[1]) side[i] = 1; break; }
            if (!via) for (size_t j = 0; j < EB.size(); j++) if (EB[j] == E2[i]) side[i] = op.exc0 && op.bfl ? op.bfl[j] : 0;
        }
        /* Propagate off (+0x19 0): OpenCASCADE always follows tangent edges (SOL-F1), so the replay equals Mastercam's only when no picked edge continues
           tangentially - a continuation would add blend faces, which the names check after the op rejects (the stored lists are the guard) */
        OcsChamP cp = { c.type, c.d1, c.d2, c.b19, c.b18 };   /* +0x18 mitered, +0x19 propagate (cui_sldsave.c's mapping) */
        if (!ocs_chamfer(b, E2.data(), side.data(), (int)E2.size(), &cp, &out, err, sizeof err)) { w = std::string("the chamfer failed (") + err + ")"; return nullptr; }
        return out;
    }
    SldFilP p; sld_filp_get(op.FP, &p);
    if (p.type != 0) { w = "a fillet of type " + std::to_string(p.type) + " without radius items"; return nullptr; }
    /* Propagate off: as the chamfer's - guarded by the names check */
    OcsFilP fp = { p.radius, p.overflow, p.mitered, p.propagate };
    if (!ocs_fillet(b, E2.data(), (int)E2.size(), &fp, &out, err, sizeof err)) { w = std::string("the fillet failed (") + err + ")"; return nullptr; }
    return out;
}
/* sld-xform-edit (formats/solid_xform.md 5): the replays of the ops whose kernel and names the session commands already port.
   - SldPrimitiveOp (types 0xf..0x13; sld_primitive -> sld_primitive_tag(P + 8) -> ps_create_*): ocs_prim_ax over SLD_PRIMITIVE_PARAMS (formats/solid_primitive_save.md 1:
     origin +8, A / ref +0x20 / +0x38 - the sphere's +0x28 / +0x40 with its radius at +0x20 - and the numbers from +0x68), named as the builders name it (2); the first op only.
   - SldThickenOp (0x1d; sld_thicken -> ps_thicken_sheet_op): ocs_thicken(direction P+4, Direction 1 P+8, Direction 2 P+0x10) on the sheet before it (formats/solid_thicken.md 2).
   - SldShellOp (0x14; sld_shell -> ps_shell_body): list A = the faces left open, resolved by their records (FUN_180269310, as the blends'); SLD_SHELL_PARAMS
     direction +0xc, thicknesses +0x10 / +0x18 (formats/solid_shell.md 1).
   - SldDraftFaceOp (0x19; sld_draftface 0x180113b60, regen FUN_18027a460): list A = the faces (type 0: the reference face last), list B = type 2's hinge edges;
     SLD_DRAFTFACE_PARAMS angle +8 (degrees), direction +0x10, plane +0x28 / +0x40; +0x71 Reverse negates the direction for types 0 / 1 (formats/solid_draft.md).
     Type 3 (to Extrude: the direction from the extrude op that made the faces, cui_fillet.c draft_extrude_ref) is NOT PORTED here.
   Every one is then held to the stored names (the caller's check), as the other replays. */
static OcsBody *replay_more(SldNames *N, const SldOp &op, std::string &w) {
    char err[300] = ""; OcsBody *out = nullptr;
    auto rd = [](const uint8_t *p) { double v; memcpy(&v, p, 8); return v; };
    auto ri = [](const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; };
    if (op.cls == SLD_CLS_PRIM) {
        if (N->body) { w = "a primitive after another op (NOT DECODED: which body it replaces)"; return nullptr; }
        const uint8_t *P = op.PP; int t = ri(P); double org[3], A[3], R[3], d[6] = { 0 }; int kind;
        memcpy(org, P + 8, 24);
        if (t == SLD_OP_PRIM_SPHERE) { kind = 2; memcpy(A, P + 0x28, 24); memcpy(R, P + 0x40, 24); d[0] = rd(P + 0x20); d[1] = rd(P + 0x70); d[2] = rd(P + 0x78); }
        else {
            memcpy(A, P + 0x20, 24); memcpy(R, P + 0x38, 24);
            kind = t == SLD_OP_PRIM_BLOCK ? 0 : t == SLD_OP_PRIM_CYL ? 1 : t == SLD_OP_PRIM_CONE ? 3 : t == SLD_OP_PRIM_TORUS ? 4 : -1;
            if (kind < 0) { w = "a primitive of type " + std::to_string(t); return nullptr; }
            int nd = kind == 0 ? 3 : kind == 3 ? 5 : 4; for (int i = 0; i < nd; i++) d[i] = rd(P + 0x68 + 8 * i);
        }
        out = ocs_prim_ax(kind, org, A, R, d, err, sizeof err);
        if (!out) w = std::string("the primitive failed (") + err + ")";
        return out;
    }
    if (!N->body) { w = "no body before it"; return nullptr; }
    if (op.cls == SLD_CLS_THICKEN) {
        if (!ocs_thicken(N->body, ri(op.FP + 4), rd(op.FP + 8), rd(op.FP + 0x10), &out, err, sizeof err)) { w = std::string("the thicken failed (") + err + ")"; return nullptr; }
        return out;
    }
    std::vector<int> FA, EB;
    for (int i = 0; i < op.na; i++) { int f = resolve_live(N, 0, op.ida[i], op.pta[i], w); if (f < 0) return nullptr; FA.push_back(f); }
    for (int i = 0; i < op.nb; i++) { int e = resolve_live(N, 1, op.idb[i], op.ptb[i], w); if (e < 0) return nullptr; EB.push_back(e); }
    if (op.cls == SLD_CLS_SHELL) {
        SldShellP s; sld_shellp_get(op.FP, &s); OcsShellP sp = { s.dir, s.t1, s.t2 };
        if (!ocs_shell(N->body, FA.data(), (int)FA.size(), &sp, &out, err, sizeof err)) { w = std::string("the shell failed (") + err + ")"; return nullptr; }
        return out;
    }
    SldDraftP d; sld_draftp_get(op.TP, &d);
    if (d.type == 3) { w = "a Draft to Extrude (the direction from the extrude op: NOT PORTED in the replay)"; return nullptr; }
    if (d.type == 1 && d.assoc && d.plane_id) { w = "a Draft associated to a plane (NOT PORTED)"; return nullptr; }
    OcsDraftP p; memset(&p, 0, sizeof p); p.mode = d.type;
    for (int k = 0; k < 3; k++) { p.dir[k] = d.dir[k]; p.org[k] = d.org[k]; p.nrm[k] = d.nrm[k]; }
    p.rev = (d.type == 0 || d.type == 1) && d.reverse;
    std::vector<int> F2 = FA;
    if (d.type == 0) { if (F2.size() < 2) { w = "a Draft to Face with no face to draft"; return nullptr; } p.ref_face = F2.back(); F2.pop_back(); }
    if (d.type == 2) { if (EB.size() != F2.size()) { w = "a Draft to Edge whose edges do not pair with its faces"; return nullptr; } p.ref_edges = EB.data(); }
    if (!ocs_draft2(N->body, &p, F2.data(), (int)F2.size(), d.angle * M_PI / 180.0, &out, err, sizeof err)) { w = std::string("the draft failed (") + err + ")"; return nullptr; }
    return out;
}
/* an op's closed chains as groups: each outer loop and its holes nested in the plane of the first chain (ours: the plane by Newell's normal of the chain
   points). L / GCH hold what G points to */
static bool closed_groups(SldNames *N, const SldOp &op, std::vector<Loop> &L, std::vector<std::vector<OcsChain>> &gch, std::vector<OcsGroup> &G, std::string &w) {
    const McamFile *F = N->F; std::vector<std::vector<OcsSeg>> S(op.nch); std::vector<std::vector<double>> P3(op.nch);
    for (int c = 0; c < op.nch; c++) {
        for (int e = 0; e < op.cnt[c]; e++) {
            int i = find_ent(F, op.ent[c][e]); OcsSeg sg;
            if (i < 0 || !ocs_seg_of_ent(&F->ents[i], op.rev[c][e], i, &sg)) { w = "a chain entity is not in the part / not a line or arc"; return false; }
            S[c].push_back(sg);
        }
        for (auto &sg : S[c]) for (int q = 0; q < 16; q++) { double pt[3]; sample(sg, sg.rev ? 1 - q / 16.0 : q / 16.0, pt); for (int k = 0; k < 3; k++) P3[c].push_back(pt[k]); }
    }
    if (op.nch < 1) { w = "no chain"; return false; }
    double n[3] = { 0, 0, 0 }; const std::vector<double> &Q = P3[0]; size_t m = Q.size() / 3;
    for (size_t i = 0; i < m; i++) { size_t j = (i + 1) % m; const double *a = &Q[3 * i], *b = &Q[3 * j];
        n[0] += (a[1] - b[1]) * (a[2] + b[2]); n[1] += (a[2] - b[2]) * (a[0] + b[0]); n[2] += (a[0] - b[0]) * (a[1] + b[1]); }
    double nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (nl < 1e-12) { w = "the profile is not planar / closed"; return false; }
    for (double &v : n) v /= nl;
    double u[3] = { 1, 0, 0 }; if (std::abs(n[0]) > 0.9) { u[0] = 0; u[1] = 1; }
    double d = u[0] * n[0] + u[1] * n[1] + u[2] * n[2]; for (int k = 0; k < 3; k++) u[k] -= d * n[k];
    double ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); for (double &x : u) x /= ul;
    double v[3] = { n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
    L.resize(op.nch);
    for (int c = 0; c < op.nch; c++) {
        L[c].s = S[c];
        for (size_t i = 0; i < P3[c].size() / 3; i++) { const double *q = &P3[c][3 * i]; L[c].poly.push_back(q[0] * u[0] + q[1] * u[1] + q[2] * u[2]); L[c].poly.push_back(q[0] * v[0] + q[1] * v[1] + q[2] * v[2]); }
        double ar = 0; size_t mm = L[c].poly.size() / 2; for (size_t i = 0; i < mm; i++) { size_t j = (i + 1) % mm; ar += L[c].poly[2 * i] * L[c].poly[2 * j + 1] - L[c].poly[2 * j] * L[c].poly[2 * i + 1]; }
        L[c].area = std::abs(ar / 2);
    }
    for (int i = 0; i < op.nch; i++) { double best = 1e300;
        for (int j = 0; j < op.nch; j++) if (i != j && L[j].area > L[i].area && inside(L[j].poly, L[i].poly[0], L[i].poly[1]) && L[j].area < best) { best = L[j].area; L[i].parent = j; } }
    for (auto &l : L) { int dd = 0; for (int q = l.parent; q >= 0; q = L[q].parent) dd++; l.depth = dd; }
    for (int i = 0; i < op.nch; i++) {
        if (L[i].depth % 2) continue;
        std::vector<OcsChain> chs; chs.push_back({ L[i].s.data(), (int)L[i].s.size(), 1 });
        for (int j = 0; j < op.nch; j++) if (L[j].parent == i && L[j].depth % 2) chs.push_back({ L[j].s.data(), (int)L[j].s.size(), 1 });
        gch.push_back(chs); OcsGroup g; g.ch = nullptr; g.nch = (int)chs.size(); for (int q = 0; q < 3; q++) g.dir[q] = n[q]; G.push_back(g);
    }
    for (size_t i = 0; i < G.size(); i++) G[i].ch = gch[i].data();
    return true;
}
/* sld-names2 (formats/surface_selection.md 7.11): a SldRevolveOp (types 5 Create / 3 Cut / 4 Boss) on ocs_extrude's revolve. SLD_REVOLVE_PARAMS as
   stored (measured on the corpus' 30 revolves against their chains): +0x10 the axis line's eptr, +0x18 the pick parameter on it (FUN_180111cb0: the
   axis runs from the end nearest the pick, >= 0.5 from its second end), +0x20 / +0x28 start / end angle (radians), +0x40 / +0x48 the thin
   wall's thicknesses. SPE-5, decoded (formats/solid_revolve.md "Axis, Reverse Axis, flags"): sld_revolve (0x1800e8fc0) reads the byte +0x30
   (the reverse flag, ps_swing_sheet / ps_swing_wire's 7th argument), the byte +0x38 (Thin Wall: != 0 -> the wire path ps_swing_wire with +0x3c
   the direction and +0x40 / +0x48), +0x31..+0x37 / +0x39..+0x3b are padding no code reads. FUN_180039730 with the reverse flag: sweep = start -
   end instead of end - start, and the start rotation by -start instead of start (the PK_TRANSF_create_rotation angle's sign bit flipped) - the
   same PK calls as the op with -start / -end, so the replay negates both. Thin wall: ps_swing_wire's replay and names are NOT PORTED - refused.
   No corpus op sets either byte (185 / 185). The chains: one group, the outer loop and its holes nested in the profile's plane (ours: the plane by
   Newell's normal of the chain points). */
static OcsBody *replay_revolve(SldNames *N, const SldOp &op, std::string &w) {
    const McamFile *F = N->F;
    uint64_t axe; double pk, a0, a1; memcpy(&axe, op.RP + 0x10, 8); memcpy(&pk, op.RP + 0x18, 8); memcpy(&a0, op.RP + 0x20, 8); memcpy(&a1, op.RP + 0x28, 8);
    if (op.RP[0x38]) { w = "a thin-wall revolve (SLD_REVOLVE_PARAMS +0x38: ps_swing_wire, NOT PORTED)"; return nullptr; }
    if (op.RP[0x30]) { a0 = -a0; a1 = -a1; }           /* FUN_180039730's reverse flag (above) */
    int ai = find_ent(F, axe);
    if (ai < 0 || F->ents[ai].type != E_LINE) { w = "the revolve's axis is not a line of the part"; return nullptr; }
    const Ent &A = F->ents[ai];
    std::vector<Loop> L; std::vector<std::vector<OcsChain>> gch; std::vector<OcsGroup> G; if (!closed_groups(N, op, L, gch, G, w)) return nullptr;
    OcsParams p; memset(&p, 0, sizeof p);
    p.type = op.type == 5 ? 0 : op.type == 3 ? 1 : 2; p.single = 1; p.rev = 1;
    double P0[3] = { A.a.x, A.a.y, A.a.z }, P1[3] = { A.b.x, A.b.y, A.b.z };
    if (pk >= 0.5) std::swap(P0, P1);
    for (int k = 0; k < 3; k++) { p.rax[k] = P0[k]; p.rax[3 + k] = P1[k]; }
    p.ra0 = a0 * 180 / M_PI; p.ra1 = a1 * 180 / M_PI;
    if (p.type != 0 && !N->body) { w = "a revolve cut / boss with no body before it"; return nullptr; }
    OcsBody **out = nullptr; int nout = 0, eid, ecap; char err[256] = "";
    if (!ocs_extrude(p.type == 0 ? nullptr : N->body, G.data(), (int)G.size(), &p, mc_systol.tol, mcam_is_metric(F), &out, &nout, &eid, &ecap, err, sizeof err) || nout != 1) {
        for (int i = 0; i < nout; i++) ocs_unref(out[i]); free(out);
        w = std::string("the replay failed (") + (nout > 1 ? "several bodies" : err) + ")"; return nullptr; }
    OcsBody *r = out[0]; free(out); return r;
}
/* a Sweep / Sweep Cut / Sweep Boss (types 8 / 6 / 7, SldSweepOpV8; formats/solid_sweep.md): the section chains, the path's entities in order (op +0xe8), the first
   one's direction (+0xf4 = CHAIN_ENT +0x18: 1 = from its end to its start, as the chains' own), the others' by connecting to the one before. The
   path is closed when its ends meet (CHAIN +8). A spline path (FUN_1800f9680, PORT 5 AXIS) is not replayed */
static OcsBody *replay_sweep(SldNames *N, const SldOp &op, std::string &w) {
    const McamFile *F = N->F; std::vector<Loop> L; std::vector<std::vector<OcsChain>> gch; std::vector<OcsGroup> G;
    if (!closed_groups(N, op, L, gch, G, w)) return nullptr;
    std::vector<OcsSeg> P; double e0[3] = { 0, 0, 0 }, e1[3] = { 0, 0, 0 };
    auto dist = [](const double *a, const double *b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); };
    double tol = 10 * mc_systol.tol;
    for (int i = 0; i < op.npath; i++) {
        int k = N->find(op.path[i]); OcsSeg sg;
        if (k < 0) { w = "a path entity is not in the part"; return nullptr; }
        if (F->ents[k].type != E_LINE && F->ents[k].type != E_ARC) { w = "its path runs along a spline (not replayed here: only lines and arcs)"; return nullptr; }
        int rev = i == 0 ? op.path0 == 1 : 0;
        if (!ocs_seg_of_ent(&F->ents[k], rev, k, &sg)) { w = "a path entity is not a line or arc"; return nullptr; }
        double a[3], b[3]; sample(sg, rev ? 1 : 0, a); sample(sg, rev ? 0 : 1, b);
        if (i && dist(a, e1) > tol) { if (dist(b, e1) > tol || !ocs_seg_of_ent(&F->ents[k], 1, k, &sg)) { w = "its path is not connected"; return nullptr; } std::swap(a, b); }
        if (i == 0) memcpy(e0, a, sizeof e0);
        memcpy(e1, b, sizeof e1); P.push_back(sg);
    }
    if (P.empty()) { w = "no path"; return nullptr; }
    OcsChain path = { P.data(), (int)P.size(), dist(e0, e1) <= tol };
    OcsParams p; memset(&p, 0, sizeof p); p.type = op.type == SLD_OP_SWEEP ? 0 : op.type == SLD_OP_SWEEP_CUT ? 1 : 2; p.single = 1; p.sweep = 1; p.path = &path;
    if (p.type != 0 && !N->body) { w = "a sweep cut / boss with no body before it"; return nullptr; }
    OcsBody **out = nullptr; int nout = 0, eid, ecap; char err[256] = "";
    if (!ocs_extrude(p.type == 0 ? nullptr : N->body, G.data(), (int)G.size(), &p, mc_systol.tol, mcam_is_metric(F), &out, &nout, &eid, &ecap, err, sizeof err) || nout != 1) {
        for (int i = 0; i < nout; i++) ocs_unref(out[i]); free(out);
        w = std::string("the replay failed (") + (nout > 1 ? "several bodies" : err) + ")"; return nullptr; }
    OcsBody *r = out[0]; free(out); return r;
}
extern "C" SldNames *sld_names_make(const McamFile *F, const Solid *S, int upto, char *why, size_t wn) { return sld_names_make_raw(F, S, S->ops_raw, S->ops_n, upto, 0, why, wn); }
/* the replay of ops block RAW (S's stored one, or an edited copy: sld_pedit.c); STRICT: each replayed op's third list (op+0x80, the records
   the op removed) is checked against the stored one as well */
static SldNames *sld_names_make_raw_d(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int upto, int strict, int depth, char *why, size_t wn, bool bodyonly = false);
static SldNames *make_raw_slow(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int upto, int strict, char *why, size_t wn, bool bo);
extern "C" SldNames *sld_names_make_raw(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int upto, int strict, char *why, size_t wn) {
    return make_raw_slow(F, S, raw, rawn, upto, strict, why, wn, false);
}
/* the same when only the body (sld_names_body) and its op lists are wanted: the replay and the name checks, without the matching of the faces / edges to
   the stored XT (half the time of a replay from the cache) */
extern "C" SldNames *sld_names_make_body(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int strict, char *why, size_t wn) {
    return make_raw_slow(F, S, raw, rawn, -1, strict, why, wn, true);
}
static SldNames *make_raw_slow(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int upto, int strict, char *why, size_t wn, bool bo) {
    struct C { const McamFile *F; const Solid *S; const uint8_t *raw; size_t rawn; int upto, strict; char *why; size_t wn; bool bo; SldNames *r; } c = { F, S, raw, rawn, upto, strict, why, wn, bo, nullptr };
    sld_slow_run([](void *p) { C *x = (C *)p; x->r = sld_names_make_raw_d(x->F, x->S, x->raw, x->rawn, x->upto, x->strict, 0, x->why, x->wn, x->bo); }, &c, "Rebuilding the solid's history...");
    return c.r;
}
extern "C" { int (*sld_slow_hook)(void (*fn)(void *), void *ctx, const char *what); }
static int slow_cancelled;
extern "C" int sld_slow_run(void (*fn)(void *), void *ctx, const char *what) {
    static std::atomic<int> active{ 0 };               /* one at a time: a run inside a run (the worker's own calls) just runs */
    if (active.fetch_add(1)) { fn(ctx); active--; return !ocs_aborted(); }
    ocs_abort_set(0);
    if (!sld_slow_hook || !sld_slow_hook(fn, ctx, what)) fn(ctx);
    slow_cancelled = ocs_aborted(); ocs_abort_set(0);
    active--; return !slow_cancelled;
}
extern "C" int sld_slow_cancelled(void) { return slow_cancelled; }
/* ours: the history cache. Mastercam's fillet preview is sld_fillet(preview) on the live body, whose faces / edges still carry their names from the last
   regen (formats/solid_fillet.md 1.3 / 4): only the fillet is made. Here the names need the replay, so every replayed op's body is kept: a node =
   (the node of the body before it, the op's inputs) -> the body after it. The inputs: the op's stored bytes without its record lists (what it made is its
   result, not an input), the chained entities' geometry, the content of the records its picks name, the units / tolerance. A hit is a copy of the body as it
   was when made (ocs_copy); the names check after the op runs as after a replay. MCAM_NO_HIST_CACHE=1 turns it off (the tests' comparison). */
namespace {
/* ours: the stored XT's face / edge fingerprints (occt_xt_face_props / occt_xt_edge_props), kept for the last few XTs: they follow from the XT's bytes,
   the scale and (faces) the node list alone */
struct XtProps { std::vector<uint8_t> key; std::vector<double> p; std::vector<int> en; int n; char err[256]; };
std::vector<XtProps> xtp; std::mutex xtp_mu;
std::vector<uint8_t> xtp_key(const uint8_t *x, size_t n, double sc, int kind, const int *nodes, int nn) {
    std::vector<uint8_t> k(x, x + n); auto put = [&](const void *q, size_t m) { k.insert(k.end(), (const uint8_t *)q, (const uint8_t *)q + m); };
    put(&sc, 8); put(&kind, 4); if (nodes) put(nodes, sizeof(int) * (size_t)nn); return k;
}
int xt_props(const uint8_t *x, size_t n, double sc, int kind, const int *nodes, int nn, int **en, double **out, char *err, size_t errn) {
    std::vector<uint8_t> k = xtp_key(x, n, sc, kind, nodes, nn);
    { std::lock_guard<std::mutex> l(xtp_mu); for (auto &e : xtp) if (e.key == k) {
        snprintf(err, errn, "%s", e.err); if (e.n <= 0) return e.n;
        *out = (double *)malloc(sizeof(double) * (e.p.size() + 1)); memcpy(*out, e.p.data(), sizeof(double) * e.p.size());
        if (kind) { *en = (int *)malloc(sizeof(int) * (e.en.size() + 1)); memcpy(*en, e.en.data(), sizeof(int) * e.en.size()); }
        return e.n; } }
    XtProps e; e.key = k; char e2[256] = "";
    e.n = kind ? occt_xt_edge_props(x, n, sc, en, out, e2, sizeof e2) : occt_xt_face_props(x, n, sc, nodes, nn, out, e2, sizeof e2);
    snprintf(e.err, sizeof e.err, "%s", e2); snprintf(err, errn, "%s", e2);
    if (e.n > 0) { e.p.assign(*out, *out + 5 * (size_t)e.n); if (kind) e.en.assign(*en, *en + e.n); }
    if (e.n <= 0 && ocs_xt_cancelled()) return e.n;                                      /* FUZZ-F8: cancelled, no verdict kept */
    std::lock_guard<std::mutex> l(xtp_mu); xtp.push_back(e); if (xtp.size() > 8) xtp.erase(xtp.begin());
    return e.n;
}
struct HNode { OcsBody *b; int id; unsigned long long used; };
std::map<std::string, HNode> hc; int hc_next = 1; unsigned long long hc_tick; std::recursive_mutex hc_mu; int hc_hits, hc_miss;
const size_t HC_MAX = 48;
bool hc_on() { static const bool on = !(getenv("MCAM_NO_HIST_CACHE") && atoi(getenv("MCAM_NO_HIST_CACHE"))); return on; }
void hc_put(std::string &k, const void *p, size_t n) { k.append((const char *)p, n); }
/* the key of op (k-th of the history) on node PARENT (-1 = no body yet); empty = not cacheable */
std::string hc_key(SldNames *N, const SldOp &op, int parent) {
    std::string k; if (!hc_on() || parent == 0) return k;
    const McamFile *F = N->F;
    SldOp c = op; c.n1 = c.n2 = c.n3 = 0; size_t n = 0; uint8_t *b = sld_op_write(&c, &n); if (!b) return k;
    int m = mcam_is_metric(F); const char *fz = getenv("MCAM_OCS_FUZZY"); int fzi = fz ? atoi(fz) : 0;
    hc_put(k, &parent, 4); hc_put(k, &m, 4); hc_put(k, &fzi, 4); hc_put(k, &mc_systol.tol, 8); hc_put(k, &op.type, 4); hc_put(k, &op.cls, 4); hc_put(k, &n, sizeof n); hc_put(k, b, n); free(b);
    auto ent = [&](int i) { hc_put(k, &i, 4); if (i < 0) return; const Ent &e = F->ents[i];
        hc_put(k, &e.type, sizeof e.type); hc_put(k, &e.a, sizeof e.a); hc_put(k, &e.b, sizeof e.b); hc_put(k, &e.c, sizeof e.c); hc_put(k, &e.r, sizeof e.r);
        hc_put(k, &e.a0, sizeof e.a0); hc_put(k, &e.sw, sizeof e.sw); hc_put(k, &e.vw, sizeof e.vw); hc_put(k, e.vm, sizeof e.vm);
        if (e.type == E_SPLINE && e.crv >= 0 && e.crv < F->ncrvs && F->crvs[e.crv].n > 0x68) hc_put(k, F->crvs[e.crv].rec + 0x68, F->crvs[e.crv].n - 0x68); };
    if (op.cls == SLD_CLS_EXTRUDE || op.cls == SLD_CLS_REVOLVE || op.cls == SLD_CLS_SWEEP) for (int q = 0; q < op.nch; q++) for (int e = 0; e < op.cnt[q]; e++) ent(N->find(op.ent[q][e]));
    if (op.cls == SLD_CLS_SWEEP) for (int q = 0; q < op.npath; q++) ent(N->find(op.path[q]));
    if (op.cls == SLD_CLS_REVOLVE) { uint64_t ax; memcpy(&ax, op.RP + 0x10, 8); ent(N->find(ax)); }
    for (int i = 0; i < op.na; i++) { k += op.ida[i] ? N->sig_stored(op.ida[i], 0) : "0"; k += ';'; }
    for (int i = 0; i < op.nb; i++) { k += op.idb[i] ? N->sig_stored(op.idb[i], 0) : "0"; k += ';'; }
    if (op.cls == SLD_CLS_BOOL) for (SldNames *T : N->tools) { if (T->node <= 0) return std::string(); hc_put(k, &T->node, 4); }
    return k;
}
OcsBody *hc_get(const std::string &k, int *node) {
    if (k.empty()) return nullptr;
    std::lock_guard<std::recursive_mutex> l(hc_mu); auto it = hc.find(k); if (it == hc.end()) { hc_miss++; return nullptr; }
    OcsBody *c = ocs_copy(it->second.b); if (!c) return nullptr;
    it->second.used = ++hc_tick; *node = it->second.id; hc_hits++; return c;
}
int hc_set(const std::string &k, const OcsBody *b) {      /* called right after the op, before the body is used: the node id, 0 = not kept */
    if (k.empty()) return 0;
    OcsBody *c = ocs_copy(b); if (!c) return 0;
    std::lock_guard<std::recursive_mutex> l(hc_mu);
    auto it = hc.find(k); if (it != hc.end()) { ocs_unref(c); return it->second.id; }
    if (hc.size() >= HC_MAX) { auto o = hc.begin(); for (auto q = hc.begin(); q != hc.end(); ++q) if (q->second.used < o->second.used) o = q; ocs_unref(o->second.b); hc.erase(o); }
    int id = hc_next++; hc[k] = { c, id, ++hc_tick }; return id;
}
}
/* an Extrude / Cut / Boss op's chains as the kernel's groups (each root loop with its holes) and its params; L and GCH hold what G points to */
static bool ext_groups(SldNames *N, const SldOp &op, std::vector<Loop> &L, std::vector<std::vector<OcsChain>> &gch, std::vector<OcsGroup> &G, OcsParams &p, std::string &w) {
    const McamFile *F = N->F;
    SldExtP P; sld_extp_get(op.P, &P);
    L.assign(op.nch, Loop());
    for (int c = 0; c < op.nch; c++) {
        for (int e = 0; e < op.cnt[c]; e++) {
            int i = N->find(op.ent[c][e]); OcsSeg s, s2[2];
            if (i >= 0 && F->ents[i].type == E_SPLINE) {   /* a NURBS curve; a parametric spline (class 8: convert_spline_to_nb) occurs in no Extrude of the samples */
                int cr = F->ents[i].crv, n2 = cr >= 0 && cr < F->ncrvs ? ocs_nurbs_segs(&F->ents[i], &F->crvs[cr], op.rev[c][e], i, s2) : 0;
                if (!n2) { w = "its chain has a spline that is not a NURBS curve"; return false; }
                if (P.draft || P.thin) { w = "a spline chain with Draft / Thin wall"; return false; }
                for (int q = 0; q < n2; q++) L[c].s.push_back(s2[q]);
                continue; }
            if (i < 0 || !ocs_seg_of_ent(&F->ents[i], op.rev[c][e], i, &s)) { w = "a chain entity is not in the part / not a line or arc"; return false; }
            L[c].s.push_back(s);
        }
        /* the loops' nesting in the chain's plane (SLD_EXT_CHAIN_DATA: normal +6, x axis +9; sld-xform-edit: a transformed solid's chains need not lie
           in XY) - the stored Top plane gives the x / y of before */
        const double *nz = op.cdata ? op.cdata[c] + 6 : nullptr, *nx = op.cdata ? op.cdata[c] + 9 : nullptr; double ux[3] = { 1, 0, 0 }, uy[3] = { 0, 1, 0 };
        if (nz && std::abs(nz[0] * nz[0] + nz[1] * nz[1] + nz[2] * nz[2] - 1) < 1e-6 && std::abs(nx[0] * nx[0] + nx[1] * nx[1] + nx[2] * nx[2] - 1) < 1e-6) {
            for (int q = 0; q < 3; q++) ux[q] = nx[q];
            uy[0] = nz[1] * nx[2] - nz[2] * nx[1]; uy[1] = nz[2] * nx[0] - nz[0] * nx[2]; uy[2] = nz[0] * nx[1] - nz[1] * nx[0]; }
        for (auto &s : L[c].s) for (int q = 0; q < 16; q++) { double p[3]; double u = s.rev ? 1 - q / 16.0 : q / 16.0; sample(s, u, p);
            L[c].poly.push_back(p[0] * ux[0] + p[1] * ux[1] + p[2] * ux[2]); L[c].poly.push_back(p[0] * uy[0] + p[1] * uy[1] + p[2] * uy[2]); }
        double ar = 0; size_t m = L[c].poly.size() / 2; for (size_t i = 0; i < m; i++) { size_t j = (i + 1) % m; ar += L[c].poly[2 * i] * L[c].poly[2 * j + 1] - L[c].poly[2 * j] * L[c].poly[2 * i + 1]; }
        L[c].area = std::abs(ar / 2);
    }
    for (int i = 0; i < op.nch; i++) { double best = 1e300;
        for (int j = 0; j < op.nch; j++) if (i != j && L[j].area > L[i].area && inside(L[j].poly, L[i].poly[0], L[i].poly[1]) && L[j].area < best) { best = L[j].area; L[i].parent = j; } }
    for (auto &l : L) { int d = 0; for (int p = l.parent; p >= 0; p = L[p].parent) d++; l.depth = d; }
    gch.clear(); G.clear();
    for (int i = 0; i < op.nch; i++) {
        if (L[i].depth % 2) continue;
        std::vector<OcsChain> chs; chs.push_back({ L[i].s.data(), (int)L[i].s.size(), 1 });
        for (int j = 0; j < op.nch; j++) if (L[j].parent == i && L[j].depth % 2) chs.push_back({ L[j].s.data(), (int)L[j].s.size(), 1 });
        gch.push_back(chs); OcsGroup g; g.ch = nullptr; g.nch = (int)chs.size(); for (int q = 0; q < 3; q++) g.dir[q] = op.cdata[i][q]; G.push_back(g);
    }
    for (size_t i = 0; i < G.size(); i++) G[i].ch = gch[i].data();
    memset(&p, 0, sizeof p);
    p.type = P.type; p.method = P.method; p.reverse = P.reverse; p.both = P.both; p.split = P.split; p.draft = P.draft; p.draft_rev = P.draft_rev; p.single = 1;
    p.thin = P.thin; p.thin_dir = P.thin_dir; p.draft_ends = P.draft_ends; p.dist = P.dist; p.draft_ang = P.draft_ang; p.thick = P.thick; p.thick2 = P.thick2;
    return true;
}
/* a stored Pattern (SldPatternOp, type 0x1f) of features, replayed: formats/solid_pattern.md "Replay". Only Circular (P+8 == 1, FUN_1800e3fa0) patterns of
   Extrude Cut / Boss ops: the other kinds and feature ops occur in no part here (no oracle for their names) */
static OcsBody *replay_pattern(SldNames *N, const SldOp &op, std::string &w) {
    auto i32 = [&](int o) { int32_t v; memcpy(&v, op.PT + o, 4); return v; }; auto dbl = [&](int o) { double v; memcpy(&v, op.PT + o, 8); return v; };
    if (!N->body) { w = "a Pattern with no body before it"; return nullptr; }
    if (i32(0) != 1) { w = "a Pattern of solid bodies is not replayed here"; return nullptr; }
    if (i32(8) != 1) { w = "only a Circular Pattern is replayed here (not Rectangular / Manual)"; return nullptr; }
    int nf = op.npf; std::vector<std::vector<Loop>> L(nf); std::vector<std::vector<std::vector<OcsChain>>> gch(nf); std::vector<std::vector<OcsGroup>> G(nf); std::vector<OcsPatFeat> pf(nf);
    for (int i = 0; i < nf; i++) {
        int j = -1; for (size_t q = 0; q < N->replayed.size(); q++) if ((int32_t)N->ops[N->replayed[q]].id == op.pf[i]) j = (int)q;
        if (j < 0) { w = "a patterned op is not before the Pattern"; return nullptr; }
        const SldOp &fo = N->ops[N->replayed[j]];
        if (fo.type != SLD_OP_EXTRUDE_CUT && fo.type != SLD_OP_EXTRUDE_BOSS) { w = "a Pattern of other ops than Extrude Cut / Boss is not replayed here"; return nullptr; }
        if (!ext_groups(N, fo, L[i], gch[i], G[i], pf[i].p, w)) return nullptr;
        pf[i].g = G[i].data(); pf[i].ng = (int)G[i].size(); pf[i].opi = j;
    }
    /* FUN_1800e3fa0: the axis = P+0x40 (the plane's Z) through u (P+0x58) x X (P+0x10) + v (P+0x60) x Y (P+0x28); step = 360 / n when full (P+0x78), angle /
       (n - 1) when limited to the sweep (P+0x79, n >= 2), else the angle (P+0x70, degrees), reversed by P+0x7a; instance 0 is the feature itself (P+0 == 1).
       The transforms are numbered from 0 without it; the numbers in op +0x1a8 are left out (FUN_1800e6330's first loop) */
    int n = i32(0x68); double ang = dbl(0x70); if (n < 2 || n > 4096) { w = "a Pattern with no instance"; return nullptr; }
    double st = (op.PT[0x78] ? 360.0 / n : op.PT[0x79] ? ang / (n - 1) : ang) * 0.01745329251994329; if (op.PT[0x7a]) st = -st;
    double o[3], z[3]; for (int q = 0; q < 3; q++) { o[q] = dbl(0x58) * dbl(0x10 + 8 * q) + dbl(0x60) * dbl(0x28 + 8 * q); z[q] = dbl(0x40 + 8 * q); }
    double zl = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]); if (!(zl > 0)) { w = "the Pattern's plane is empty"; return nullptr; } for (double &q : z) q /= zl;
    std::vector<std::array<double, 12>> M; std::vector<int> ix;
    for (int i = 1; i < n; i++) {
        bool off = false; for (int q = 0; q < op.npx; q++) if (op.px[q] == i - 1) off = true;
        if (off) continue;
        double a = i * st, c = std::cos(a), s = std::sin(a), R[3][3];
        for (int u = 0; u < 3; u++) for (int v = 0; v < 3; v++) { double k = u == v ? 0 : ((v - u + 3) % 3 == 1 ? -z[3 - u - v] : z[3 - u - v]); R[u][v] = (u == v ? c : 0) + (1 - c) * z[u] * z[v] + s * k; }
        std::array<double, 12> m; for (int u = 0; u < 3; u++) { for (int v = 0; v < 3; v++) m[4 * u + v] = R[u][v]; m[4 * u + 3] = o[u] - (R[u][0] * o[0] + R[u][1] * o[1] + R[u][2] * o[2]); }
        M.push_back(m); ix.push_back(i - 1);
    }
    if (M.empty()) { w = "a Pattern with no instance"; return nullptr; }
    OcsBody *out = nullptr; char e[300] = "";
    if (!ocs_pattern_replay(N->body, pf.data(), nf, (const double (*)[12])M.data(), ix.data(), (int)M.size(), mc_systol.tol, mcam_is_metric(N->F), &out, e, sizeof e)) { w = std::string("the Pattern failed (") + e + ")"; return nullptr; }
    return out;
}
static SldNames *sld_names_make_raw_d(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int upto, int strict, int depth, char *why, size_t wn, bool bodyonly) {
    SldNames *N = new SldNames; N->F = F; N->depth = depth; N->bodyonly = bodyonly;
    auto fail = [&](const std::string &w) -> SldNames * { snprintf(why, wn, "%s", w.c_str()); sld_names_free(N); return nullptr; };
    if (!raw || rawn < 22 || S->ver < 0x19) return fail("no readable history (ops version 0x19 or later)");
    if (!S->hist_ok) return fail("the history does not parse");
    const uint8_t *b = raw; uint32_t cnt = b[18] | b[19] << 8 | b[20] << 16 | (uint32_t)b[21] << 24; size_t o = 22;
    for (uint32_t k = 0; k < cnt; k++) {
        int t = (int)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); size_t sz = b[o + 4] | b[o + 5] << 8 | b[o + 6] << 16 | (uint32_t)b[o + 7] << 24; o += 8;
        SldOp op; char err[256];
        if (!sld_op_read(t, b + o, sz, S->ver, &op, err, sizeof err)) return fail(std::string("op ") + std::to_string(k) + ": " + err);
        o += sz; N->ops.push_back(op);
    }
    auto opn = [&](int k) { int t = N->ops[k].type; return "op " + std::to_string(k) + " (" + (t >= 0 && t < 32 ? SLD_OPNAME[t] : "unknown") + ")"; };
    int n = (int)N->ops.size(); if (upto < 0 || upto > n) upto = n;
    if (S->pos != S->nops && upto > S->pos) upto = S->pos;   /* a rolled-back history: the body is the one at the position (FUN_18026c170) */
    for (int k = n - 1; k >= 0; k--) {                       /* FUN_18026a240: the ops from the last to the first, each op's n1 then n2 */
        const SldOp &op = N->ops[k];
        for (int i = 0; i < op.n2; i++) N->byid[op.e2[i].id] = &op.e2[i];
        for (int i = 0; i < op.n1; i++) N->byid[op.e1[i].id] = &op.e1[i];
    }
    /* the replay (sld_replay_test.cpp's, ops up to UPTO) */
    for (int k = 0; k < upto; k++) {
        SldOp &op = N->ops[k];
        if (op.type == 0x18 || op.type == 0x1b || op.type == 0x1c) continue;   /* toolpath ops: no geometry (mc_opType_is_toolpath) */
        std::string hk = op.cls == SLD_CLS_BOOL ? std::string() : hc_key(N, op, N->node);   /* (a Boolean: after its tools' replay, below) */
        int hid = 0; OcsBody *hb = hc_get(hk, &hid);
        if (hb) { if (N->body) ocs_unref(N->body); N->body = hb; }
        else if (op.cls == SLD_CLS_FILLET || op.cls == SLD_CLS_CHAMFER || op.cls == SLD_CLS_FXF) {   /* SS-5 follow-up (user 2026-11-29): the blends */
            if (!N->body) return fail(opn(k) + ": a blend with no body before it");
            /* ours: a blend that failed fails again with the same input (a preview retries with the rewritten history): not computed twice */
            static std::mutex fmu; static std::unordered_map<std::string, std::string> fails;
            std::string w; OcsBody *nb = nullptr; bool known = false;
            if (!hk.empty()) { std::lock_guard<std::mutex> l(fmu); auto it = fails.find(hk); if (it != fails.end()) { w = it->second; known = true; } }
            if (!known) { nb = replay_blend(N, op, w);
                if (!nb && !hk.empty() && !ocs_aborted()) { std::lock_guard<std::mutex> l(fmu); if (fails.size() >= 32) fails.clear(); fails[hk] = w; } }
            if (!nb) return fail(opn(k) + ": " + w);
            ocs_unref(N->body); N->body = nb;
        } else if (op.cls == SLD_CLS_BODY) {   /* sld-names2: a SldBodyOp - its own body copy, named as FUN_1802656b0 over FUN_18004a8f0's list (7.10) */
            if (N->body) return fail(opn(k) + ": a body op after other ops (NOT DECODED: which body it replaces)");
            XtSchema *xs = op.bxt ? xt_schema_for(op.bxt, op.nbxt) : nullptr; int *en = nullptr, *fn = nullptr, ne = 0, nfn = 0; char e2[256] = "";
            if (!xs || !xt_body_order_nodes(xs, op.bxt, op.nbxt, 1, &en, &ne, &fn, &nfn, e2)) return fail(opn(k) + ": the body op's own copy: " + (xs ? e2 : "no schema / no copy"));
            double sc0 = mcam_is_metric(F) ? 1000.0 : 1000.0 / 25.4;
            OcsBody *nb = ocs_brick_from_xt(op.bxt, op.nbxt, sc0, en, ne, fn, nfn, e2, sizeof e2);
            free(en); free(fn);
            if (!nb) return fail(opn(k) + ": the body op's copy: " + e2);
            N->body = nb;
        } else if (op.cls == SLD_CLS_BOOL) {   /* SLD-N3 (formats/surface_selection.md 7.15): Boolean Remove / Common / Add (types 11 / 12 / 13) */
            if (!N->body) return fail(opn(k) + ": a Boolean with no body before it");
            if (depth > 8) return fail(opn(k) + ": Boolean tools nested too deep");
            /* the tool solids (SldBooleanOp's list = the tool solids' eptrs, formats/solid_boolean_save.md 1; a solid's eptr = its ops header
               +0x0a, solid_history.md 2.1), each replayed from its own history (a tool solid keeps it, sld_solid_is_tool) */
            std::vector<OcsBody *> tb; std::vector<int64_t> te; int tb0 = (int)N->tools.size();   /* several Booleans in one history: the tools numbered through (solid_history.md 10.13) */
            for (int i = 0; i < op.ntool; i++) {
                const Solid *TS = nullptr;
                for (int si = 0; si < F->nsolids && !TS; si++) { const Solid *X = &F->solids[si]; uint64_t e = 0; if (X->ops_raw && X->ops_n >= 18) memcpy(&e, X->ops_raw + 10, 8); if (e && e == op.tool[i] && X != S) TS = X; }
                if (!TS) return fail(opn(k) + ": a Boolean tool solid is not in the part");
                char w2[300] = ""; SldNames *T = sld_names_make_raw_d(F, TS, TS->ops_raw, TS->ops_n, -1, 0, depth + 1, w2, sizeof w2);
                if (!T) return fail(opn(k) + ": the Boolean's tool solid " + TS->name + " is not replayed (" + w2 + ")");
                N->tools.push_back(T);
                for (int q = 0; q < ocs_nrecs(T->body); q++) if (ocs_rec(T->body, q)->op < 0) return fail(opn(k) + ": a Boolean tool made by another Boolean (not handled here)");
                tb.push_back(T->body); te.push_back((int64_t)op.tool[i]);
            }
            OcsBody *nb = nullptr; char e2[300] = "";
            hk = hc_key(N, op, N->node); hb = nb = hc_get(hk, &hid);
            if (!nb && !ocs_boolean_replay(N->body, tb.data(), te.data(), (int)tb.size(), tb0, op.type, &nb, e2, sizeof e2)) return fail(opn(k) + ": the boolean failed (" + e2 + ")");
            ocs_unref(N->body); N->body = nb;
        } else if (op.cls == SLD_CLS_PRIM || op.cls == SLD_CLS_THICKEN || op.cls == SLD_CLS_SHELL || op.cls == SLD_CLS_DRAFT) {   /* sld-xform-edit (formats/solid_xform.md 5) */
            std::string w; OcsBody *nb = replay_more(N, op, w);
            if (!nb) return fail(opn(k) + ": " + w);
            if (N->body) ocs_unref(N->body);
            N->body = nb;
        } else if (op.cls == SLD_CLS_PATTERN) {   /* formats/solid_pattern.md "Replay" */
            std::string w; OcsBody *nb = replay_pattern(N, op, w);
            if (!nb) return fail(opn(k) + ": " + w);
            ocs_unref(N->body); N->body = nb;
        } else if (op.cls == SLD_CLS_SWEEP) {
            std::string w; OcsBody *nb = replay_sweep(N, op, w);
            if (!nb) return fail(opn(k) + ": " + w);
            if (N->body) ocs_unref(N->body);
            N->body = nb;
        } else if (op.cls == SLD_CLS_REVOLVE) {   /* sld-names2 (7.11): Revolve / Revolve Cut / Revolve Boss (types 5 / 3 / 4) */
            std::string w; OcsBody *nb = replay_revolve(N, op, w);
            if (!nb) return fail(opn(k) + ": " + w);
            if (N->body) ocs_unref(N->body);
            N->body = nb;
        } else {
        if (op.cls != SLD_CLS_EXTRUDE) return fail(opn(k) + " is not replayed here: only Extrude / Cut / Boss, Revolve, Sweep, Boolean, the body op, Fillet, Chamfer, Face to Face Fillet, Shell, Thicken, Draft, the primitives");
        std::vector<Loop> L; std::vector<std::vector<OcsChain>> gch; std::vector<OcsGroup> G; OcsParams p; std::string gw;
        if (!ext_groups(N, op, L, gch, G, p, gw)) return fail(opn(k) + ": " + gw);
        OcsBody **out = nullptr; int nout = 0, eid, ecap; char err[256] = "";
        if (!ocs_extrude(p.type == 0 ? nullptr : N->body, G.data(), (int)G.size(), &p, mc_systol.tol, mcam_is_metric(F), &out, &nout, &eid, &ecap, err, sizeof err) || nout != 1) {
            for (int i = 0; i < nout; i++) ocs_unref(out[i]); free(out);
            return fail(opn(k) + ": the replay failed (" + (nout > 1 ? "several bodies" : err) + ")"); }
        if (N->body) ocs_unref(N->body);
        N->body = out[0]; free(out);
        }
        N->node = hb ? hid : hc_set(hk, N->body);
        if (ocs_aborted()) return fail("cancelled");
        N->replayed.push_back(k);
        int my = ocs_nops(N->body) - 1; char nw[128];
        if (!ocs_op_named(N->body, my, nw, sizeof nw)) return fail(opn(k) + ": its names are NOT DECODED here (" + nw + ")");
        /* the op's names against the stored ones (contents as multisets; FUN_18026b6b0's matching) */
        for (int l = 0; l < 2; l++) {
            const int *ix; int m = ocs_op_list(N->body, my, l, &ix);
            int sn = l == 0 ? op.n1 : op.n2; const SldEptr *se = l == 0 ? op.e1 : op.e2;
            std::vector<std::string> A, B;
            for (int i = 0; i < m; i++) A.push_back(N->sig_replay(ix[i], 0));
            for (int i = 0; i < sn; i++) B.push_back(N->sig_entry(&se[i], 0));
            std::sort(A.begin(), A.end()); std::sort(B.begin(), B.end());
            if (A != B && getenv("SLDNAMES_DEBUG")) {   /* the multiset difference (a content in both, more often on one side, is listed too) */
                fprintf(stderr, "op %d list %d\n", k, l);
                std::vector<std::string> ra, sb; std::set_difference(A.begin(), A.end(), B.begin(), B.end(), std::back_inserter(ra)); std::set_difference(B.begin(), B.end(), A.begin(), A.end(), std::back_inserter(sb));
                for (auto &x : ra) fprintf(stderr, "  replay only %s\n", x.c_str());
                for (auto &x : sb) fprintf(stderr, "  stored only %s\n", x.c_str());
                if (atoi(getenv("SLDNAMES_DEBUG")) > 1) { for (auto &x : A) fprintf(stderr, "    replay %s\n", x.c_str()); for (auto &x : B) fprintf(stderr, "    stored %s\n", x.c_str()); } }
            if (A != B && strict >= 0) return fail(opn(k) + ": the replayed names differ from the stored ones (list " + (l ? "n2" : "n1") + ")");
        }
        if (strict > 0) {                                    /* op+0x80: the ids of the records the op removed (solid_history.md 3.2.1 n3) */
            const int *ix; int m = ocs_op_list(N->body, my, 2, &ix);
            std::vector<std::string> A, B;
            for (int i = 0; i < m; i++) A.push_back(N->sig_replay(ix[i], 0));
            for (int i = 0; i < op.n3; i++) B.push_back(N->sig_stored(op.p3[i], 0));
            std::sort(A.begin(), A.end()); std::sort(B.begin(), B.end());
            if (A != B) return fail(opn(k) + ": the records it removes differ from the stored ones (list n3)");
        }
    }
    if (!N->body) return fail("no op to replay");
    if (N->bodyonly) return N;                             /* (the caller wants the body and the op lists only) */
    /* faces / edges -> stored records: unique content on both sides */
    for (int kind = 0; kind < 2; kind++) {
        int m = kind ? ocs_nedges(N->body) : ocs_nfaces(N->body);
        std::vector<std::string> s(m); std::map<std::string, int> rc, sc;
        for (int i = 0; i < m; i++) { int r = kind ? ocs_edge_rec(N->body, i) : ocs_face_rec(N->body, i); s[i] = r >= 0 ? N->sig_replay(r, 0) : ""; if (r >= 0) rc[s[i]]++; }
        std::map<std::string, uint64_t> sid;
        for (int k = 0; k < upto; k++) { const SldOp &op = N->ops[k];
            for (int l = 0; l < 2; l++) { int sn = l == 0 ? op.n1 : op.n2; const SldEptr *se = l == 0 ? op.e1 : op.e2;
                for (int i = 0; i < sn; i++) { std::string g = N->sig_entry(&se[i], 0); if (N->byid[se[i].id] != &se[i]) continue; sc[g]++; sid[g] = se[i].id; } } }
        N->fid[kind].assign(m, 0); N->fwhy[kind].assign(m, ""); N->fsig[kind] = s;
        for (int i = 0; i < m; i++) {
            if (s[i].empty()) { N->fwhy[kind][i] = "no name on the replayed entity"; continue; }
            if (rc[s[i]] != 1 || sc[s[i]] != 1) { N->fwhy[kind][i] = "its name is shared (" + std::to_string(rc[s[i]]) + " replayed / " + std::to_string(sc[s[i]]) + " stored): which is which follows Parasolid's order - NOT DECODED"; continue; }
            N->fid[kind][i] = sid[s[i]];
        }
    }
    /* replayed faces <-> the stored XT's faces (ours: geometry) */
    char e[256] = ""; XtSchema *sc = S->xt ? xt_schema_for(S->xt, S->xt_size) : nullptr; int *nodes = nullptr;
    int nx = sc ? xt_faces(sc, S->xt, S->xt_size, &nodes, e) : -1;
    int nf = ocs_nfaces(N->body); N->f2xt.assign(nf, -1);
    if (nx > 0) {
        double scale = mcam_is_metric(F) ? 1000.0 : 1000.0 / 25.4, *xp = nullptr;
        if (xt_props(S->xt, S->xt_size, scale, 0, nodes, nx, nullptr, &xp, e, sizeof e) == nx) {
            N->nxt = nx; N->xt2f.assign(nx, -1);
            std::vector<std::vector<double>> rp(nf, std::vector<double>(5, -1));
            for (int i = 0; i < nf; i++) ocs_face_props(N->body, i, rp[i].data());
            auto same = [](const double *a, const double *q) {
                if (a[0] != q[0]) return false;
                double s = std::sqrt(std::max(std::abs(a[1]), 1e-12)), tol = 1e-6 * std::max(s, 1.0);
                if (std::abs(a[1] - q[1]) > 1e-6 * std::max(std::abs(a[1]), 1.0)) return false;
                return std::hypot(std::hypot(a[2] - q[2], a[3] - q[3]), a[4] - q[4]) <= tol;
            };
            for (int i = 0; i < nf; i++) { int c = -1, cn = 0; for (int x = 0; x < nx; x++) if (same(rp[i].data(), xp + 5 * x)) { c = x; cn++; } if (cn == 1) N->f2xt[i] = c; }
            for (int x = 0; x < nx; x++) { int c = -1, cn = 0; for (int i = 0; i < nf; i++) if (N->f2xt[i] == x) { c = i; cn++; } if (cn == 1) N->xt2f[x] = c; else for (int i = 0; i < nf; i++) if (N->f2xt[i] == x) N->f2xt[i] = -1; }
            /* SLD-EDGE-b (formats/user_decisions.md, 2026-12-09; ours, an undecoded stand-in): a face left unmatched (the replay's geometry off
               the stored body's, e.g. buckle's drafted extrude: area 8e-5 relative, centroid 5e-4 mm) takes the one unmatched XT face of its
               surface type whose area is within 1e-3 relative and whose centroid is within the chaining tolerance (chain_tol, config 1001), when that
               XT face has no other such candidate */
            { double tol = mc_systol_units(mcam_is_metric(F))->chain_tol;
              auto near_ = [&](const double *a, const double *q) { return a[0] == q[0] && std::abs(a[1] - q[1]) <= 1e-3 * std::max(std::abs(a[1]), 1e-12)
                                                                         && std::hypot(std::hypot(a[2] - q[2], a[3] - q[3]), a[4] - q[4]) <= tol; };
              std::vector<int> cand(nf, -1), ncand(nf, 0), xcnt(nx, 0);
              for (int i = 0; i < nf; i++) if (N->f2xt[i] < 0) for (int x = 0; x < nx; x++) if (N->xt2f[x] < 0 && near_(rp[i].data(), xp + 5 * x)) { cand[i] = x; ncand[i]++; xcnt[x]++; }
              for (int i = 0; i < nf; i++) if (ncand[i] == 1 && xcnt[cand[i]] == 1) { N->f2xt[i] = cand[i]; N->xt2f[cand[i]] = i; } }
        }
        free(xp);
    }
    /* SLD-EDGE-a (formats/user_decisions.md, 2026-12-09; ours, an undecoded stand-in): replayed edges <-> the stored XT's EDGE nodes by their
       fingerprints (ocs_edge_props / occt_xt_edge_props): the face map's rule - one exact match both ways (type, length 1e-6 relative,
       centre of mass), then SLD-EDGE-b's tolerance for the edges left */
    { int ne = ocs_nedges(N->body); N->e2xt.assign(ne > 0 ? ne : 0, 0);
      int *en = nullptr; double *ep = nullptr; char e2[256] = "";
      double scale = mcam_is_metric(F) ? 1000.0 : 1000.0 / 25.4, tol = mc_systol_units(mcam_is_metric(F))->chain_tol;
      int nxe = S->xt ? xt_props(S->xt, S->xt_size, scale, 1, nullptr, 0, &en, &ep, e2, sizeof e2) : -1;
      if (nxe > 0 && ne > 0) {
          std::vector<std::vector<double>> rp(ne, std::vector<double>(5, -1));
          for (int i = 0; i < ne; i++) if (!ocs_edge_props(N->body, i, rp[i].data())) rp[i][0] = -2;
          auto exact = [](const double *a, const double *q) {
              if (a[0] < 0 || a[0] != q[0]) return false;
              if (std::abs(a[1] - q[1]) > 1e-6 * std::max(std::abs(a[1]), 1.0)) return false;
              return std::hypot(std::hypot(a[2] - q[2], a[3] - q[3]), a[4] - q[4]) <= 1e-6 * std::max(std::sqrt(std::max(std::abs(a[1]), 1e-12)), 1.0);
          };
          auto near_ = [&](const double *a, const double *q) { return a[0] >= 0 && a[0] == q[0] && std::abs(a[1] - q[1]) <= 1e-3 * std::max(std::abs(a[1]), 1e-12)
                                                                     && std::hypot(std::hypot(a[2] - q[2], a[3] - q[3]), a[4] - q[4]) <= tol; };
          std::vector<int> e2x(ne, -1), x2e(nxe, -1);
          for (int pass = 0; pass < 2; pass++) {
              std::vector<int> cand(ne, -1), ncand(ne, 0), xcnt(nxe, 0);
              for (int i = 0; i < ne; i++) if (e2x[i] < 0) for (int x = 0; x < nxe; x++) if (x2e[x] < 0 && (pass ? near_(rp[i].data(), ep + 5 * x) : exact(rp[i].data(), ep + 5 * x))) { cand[i] = x; ncand[i]++; xcnt[x]++; }
              for (int i = 0; i < ne; i++) if (ncand[i] == 1 && xcnt[cand[i]] == 1) { e2x[i] = cand[i]; x2e[cand[i]] = i; }
          }
          for (int i = 0; i < ne; i++) if (e2x[i] >= 0) N->e2xt[i] = en[e2x[i]];
      }
      free(en); free(ep); }
    /* sld-names2 (formats/surface_selection.md 7.10): a face name shared by several records of one op. FUN_18004a8f0 hands FUN_1802656b0 the op's
       body as PK_BODY_ask_edges + PK_BODY_ask_faces return them, so an op's records follow the body's face list at that op; on a reload
       FUN_1802645c0 pairs the k-th stored record of a content with the k-th new one. The stored XT is the body after the LAST geometry op, so its
       face list (xt_body_order) orders that op's records - measured: the last op's stored face records follow the XT's face list in 154 / 154
       corpus ops (sld_names_test ORDER). An earlier op's order is not kept by the later ops (56 of 279 earlier ops' records are out of the XT's
       order): refused (NOT DECODED - how Parasolid reorders a body's faces). Also refused: a face of the group that matches no XT face, counts
       that differ, records in two lists */
    int lastg = -1;
    for (int k = 0; k < (int)N->ops.size(); k++) if (N->ops[k].type != 0x18 && N->ops[k].type != 0x1b && N->ops[k].type != 0x1c && (S->pos == S->nops || k < S->pos)) lastg = k;
    if (N->nxt > 0 && N->nxt == nx && lastg >= 0 && lastg < upto) {
        int *eo = nullptr, *fo = nullptr, ne = 0, nfo = 0; char e2[128] = "";
        if (xt_body_order(sc, S->xt, S->xt_size, &eo, &ne, &fo, &nfo, e2) && nfo == nx) {
            std::vector<int> pos(nx, -1); for (int i = 0; i < nfo; i++) if (fo[i] >= 0 && fo[i] < nx) pos[fo[i]] = i;
            std::map<std::string, std::vector<std::pair<int, uint64_t>>> sg;   /* content -> (list + 2 x op, id) in stored order */
            for (int k = 0; k < upto; k++) { const SldOp &op = N->ops[k];
                for (int l = 0; l < 2; l++) { int sn = l == 0 ? op.n1 : op.n2; const SldEptr *se = l == 0 ? op.e1 : op.e2;
                    for (int i = 0; i < sn; i++) if (N->byid[se[i].id] == &se[i]) sg[N->sig_entry(&se[i], 0)].push_back({ l + 2 * k, se[i].id }); } }
            std::map<std::string, std::vector<int>> rf;
            for (int i = 0; i < nf; i++) if (!N->fid[0][i] && !N->fsig[0][i].empty()) rf[N->fsig[0][i]].push_back(i);
            for (auto &g : rf) {
                std::vector<int> &fs = g.second; if (fs.size() < 2) continue;
                auto &st = sg[g.first]; const char *w = nullptr;
                if (st.size() != fs.size()) w = "its name is shared and the stored records are not one per face";
                for (size_t q = 1; !w && q < st.size(); q++) if (st[q].first != st[0].first) w = "its name is shared by records of two lists";
                if (!w && st[0].first / 2 != lastg) w = "its name is shared and was given by an op before the last: which record is which face follows Parasolid's face order at that op, NOT DECODED";
                for (int f : fs) if (!w && (N->f2xt[f] < 0 || pos[N->f2xt[f]] < 0)) w = "its name is shared and a face carrying it matches no face of the stored body";
                if (w) { for (int f : fs) N->fwhy[0][f] = w; continue; }
                std::sort(fs.begin(), fs.end(), [&](int x, int y) { return pos[N->f2xt[x]] < pos[N->f2xt[y]]; });
                for (size_t q = 0; q < fs.size(); q++) { N->fid[0][fs[q]] = st[q].second; N->fwhy[0][fs[q]] = ""; N->ford.insert(fs[q]); }
            }
        }
        free(eo); free(fo);
    }
    free(nodes);
    return N;
}
/* SPE-2 (2): the ops block after an edit whose replay changes names, as Mastercam's regen leaves it (formats/solid_history.md 10.2). FUN_18026b6b0
   regenerates each active op (vfunc 200: the op's lists made anew by its own naming, then FUN_180265240 resolves the bit-27 refs) and FUN_1802645c0
   matches the op's STORED records to the new ones: per list (n1 with n1, n2 with n2), each stored record not already gone takes the first new
   record not yet taken whose content equals it (FUN_18002abd0: kind, op id, the refs - entity kinds by eptr, two-ref kinds recursively in either
   order, split pieces by their parent, the cap / unnamed kinds by kind and op only), the two linked through +0x20; a stored record with no match
   is flagged gone (+0x28 |= 2). The op keeps the new lists; the save writes every record with its save-time address as id (FUN_18026c690), so ids
   only have to be unique and consistent with the refs (3.2.1). Here: each replayed op's lists from the replay (ocs_op_list n1 / n2 / n3); a new
   record matched to a stored one keeps the stored id (what references by id - later ops' picks, toolpath face lists - then still name), any
   other new record gets a new id (ours: above every stored id, 0x30 apart as one block); refs to records -> their ids, to entities -> eptrs.
   Refused (NOT DECODED): a toolpath op's face pick (SldToolPOp face list) that names a gone record - Mastercam's SldToolPOp regen then marks the op
   invalid with sld 307 (FUN_18028f030) and how its list is written afterwards is not traced. The ops that are not replayed (toolpath ops) and the
   ops before the first changed one are written as stored. */
extern "C" uint8_t *sld_names_rewrite(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, size_t *outn, int *renamed, int *inval, char *why, size_t wn) {
    *outn = 0; if (renamed) *renamed = 0; if (inval) *inval = 0;
    SldNames *N = sld_names_make_body(F, S, raw, rawn, -1, why, wn);
    if (!N) return nullptr;
    auto fail = [&](const std::string &w) -> uint8_t * { snprintf(why, wn, "%s", w.c_str()); sld_names_free(N); return nullptr; };
    uint64_t top = 0;
    for (auto &op : N->ops) { for (int i = 0; i < op.n1; i++) top = std::max(top, op.e1[i].id); for (int i = 0; i < op.n2; i++) top = std::max(top, op.e2[i].id); }
    for (SldNames *T : N->tools) for (auto &op : T->ops) { for (int i = 0; i < op.n1; i++) top = std::max(top, op.e1[i].id); for (int i = 0; i < op.n2; i++) top = std::max(top, op.e2[i].id); }   /* (a new id must not read as a tool solid's record) */
    int nrec = ocs_nrecs(N->body);
    std::vector<uint64_t> rid(nrec > 0 ? nrec : 1, 0);
    std::vector<char> taken(nrec > 0 ? nrec : 1, 0);
    std::map<uint64_t, int> gone;                        /* stored ids with no match */
    int changed = 0;
    for (size_t j = 0; j < N->replayed.size(); j++) {
        int k = N->replayed[j]; SldOp &op = N->ops[k];
        for (int l = 0; l < 2; l++) {
            const int *ix; int m = ocs_op_list(N->body, (int)j, l, &ix);
            int sn = l == 0 ? op.n1 : op.n2; const SldEptr *se = l == 0 ? op.e1 : op.e2;
            std::unordered_map<std::string, std::vector<int>> by;   /* content -> the new records of it, in list order (ours: the linear search's answer) */
            for (int q = m - 1; q >= 0; q--) by[N->sig_replay(ix[q], 0)].push_back(ix[q]);
            for (int i = 0; i < sn; i++) {               /* FUN_1802645c0: stored record i -> the first untaken new record of equal content */
                std::string g = N->sig_entry(&se[i], 0); int hit = -1;
                auto bi = by.find(g); if (bi != by.end()) while (!bi->second.empty()) { int x = bi->second.back(); bi->second.pop_back(); if (!taken[x]) { hit = x; break; } }
                if (hit >= 0) { taken[hit] = 1; rid[hit] = se[i].id; } else { gone[se[i].id] = k; changed = 1; }
            }
            if (m != sn) changed = 1;
        }
    }
    /* the copies of the Booleans' tool records (OCS_FOREIGN_OP): the ids the tool solids' own histories give them - a 0x3d / 0x3e / 0x43 / 0x44 record's
       ref1 names the tool solid's record (7.15); each tool's records were copied in order, one block per tool */
    { std::vector<std::vector<uint64_t>> tid; for (SldNames *T : N->tools) tid.push_back(T->rec_ids());
      std::vector<int> b0(N->tools.size(), -1);
      for (int r = 0; r < nrec; r++) { const OcsRec *R = ocs_rec(N->body, r); if (!R || R->op > OCS_FOREIGN_OP) continue;
          int ti = (OCS_FOREIGN_OP - R->op) / OCS_FOREIGN_TOOL; if (ti >= (int)tid.size()) continue;
          if (b0[ti] < 0) b0[ti] = r;
          if (r - b0[ti] < (int)tid[ti].size()) rid[r] = tid[ti][(size_t)(r - b0[ti])]; } }
    std::vector<char> inl(nrec > 0 ? nrec : 1, 0);
    for (size_t j = 0; j < N->replayed.size(); j++) for (int l = 0; l < 3; l++) { const int *ix; int m = ocs_op_list(N->body, (int)j, l, &ix); for (int q = 0; q < m; q++) if (ix[q] >= 0 && ix[q] < nrec) inl[ix[q]] = 1; }
    for (int r = 0; r < nrec; r++) if (!rid[r]) { int used = inl[r];
        if (used) { top += 0x30; rid[r] = top; changed = 1; } }
    /* SPE-3 (3): a toolpath op's picks on gone records (formats/solid_history.md 10.6). Before each active op regenerates, the replay redirects its
       picks (McSldEntOp FUN_180275f30 mode 2 -> FUN_18026a010): a gone record (+0x28 & 2) -> NULL, a matched stored one -> its +0x20 link, the new
       record. The SldToolPOp's regenerate (FUN_18028f030) then finds the NULL entry unresolved (FUN_180269310) and shows sld 307 (caption 201) and
       writes u16 op+9 = 1 (op+9 dirty = 1, op+0xa = 0); its writer (FUN_180276400) writes the NULL pick as id 0. Here: in each toolpath op (kept raw)
       the face / edge ids naming gone records are set to 0 and op+9 / +0xa to 1 / 0; *INVAL counts those ops. A matched pick keeps its stored id,
       which the rewrite gave the new record. Chain toolpaths (kinds 1 / 2: the op+0xd0 list) are refused (their entries are not patched here). */
    int ninval = 0;
    for (size_t k = 0; k < N->ops.size(); k++) if (N->ops[k].type == 0x18) {
        SldOp &o = N->ops[k]; if (o.cls != SLD_CLS_RAW || !o.raw) return fail("a toolpath op is not kept raw");
        uint8_t *b = o.raw; size_t n = o.nraw, q = 0; bool bad = false;
        auto i32 = [&](size_t at) -> int32_t { int32_t v = 0; if (at + 4 <= n) memcpy(&v, b + at, 4); else bad = true; return v; };
        for (int l = 0; l < 2 && !bad; l++) { int32_t m = i32(q); q += 4 + (size_t)m * 38; }
        { int32_t m = i32(q); q += 4 + (size_t)m * 8; }
        if (q + 2 > n) bad = true; else { uint16_t L; memcpy(&L, b + q, 2); q += 2 + L; }
        size_t fl = q;                                   /* op+9 / +0xa / +0xb / +0xc */
        q += 4 + 4 + 8 + 4 + 4 + 4 + 2;                  /* +0x10, the solid eptr, id, type, version, +0x40 / +0x41 (ops version >= 0x19) */
        q += 1;                                          /* McSldEntOp +0x90 */
        int hit = 0; size_t lists[2];
        for (int l = 0; l < 2 && !bad; l++) { int32_t m = i32(q); q += 4; lists[l] = q;
            for (int32_t i = 0; i < m && q + 8 <= n; i++) { uint64_t id; memcpy(&id, b + q + 8 * i, 8); if (id && gone.count(id)) { memset(b + q + 8 * i, 0, 8); hit = 1; } }
            q += (size_t)m * 8 + (size_t)m * 24; }
        (void)lists;
        if (bad || fl + 2 > n) return fail("a toolpath op's layout is not read");
        if (hit) {
            SldToolP t; char e[200] = ""; int kind = sldtoolp_at(S, (int)k, &t, e) ? t.kind : -1; if (kind >= 0) sldtoolp_free(&t);
            if (kind != 0) return fail("the edit removes an edge / face a chain toolpath picked (toolpath op " + std::to_string(k + 1) + "): NOT PORTED");
            b[fl] = 1; b[fl + 1] = 0; ninval++;
        }
    }
    if (inval) *inval = ninval;
    /* the new lists of every replayed op whose names changed (an op whose replayed lists equal the stored ones, as multisets of content, keeps
       its stored lists and their order: the matching above gave every one of its records its stored id; the order Parasolid gives within a list
       is NOT DECODED, so ours would only differ by it) */
    for (size_t j = 0; j < N->replayed.size(); j++) {
        SldOp &op = N->ops[N->replayed[j]];
        { int same = 1;
          for (int l = 0; l < 3 && same; l++) {
              const int *ix; int m = ocs_op_list(N->body, (int)j, l, &ix);
              std::vector<std::string> A, B;
              for (int q = 0; q < m; q++) A.push_back(N->sig_replay(ix[q], 0));
              if (l < 2) { int sn = l == 0 ? op.n1 : op.n2; const SldEptr *se = l == 0 ? op.e1 : op.e2; for (int i = 0; i < sn; i++) B.push_back(N->sig_entry(&se[i], 0)); }
              else for (int i = 0; i < op.n3; i++) B.push_back(N->sig_stored(op.p3[i], 0));
              std::sort(A.begin(), A.end()); std::sort(B.begin(), B.end()); if (A != B) same = 0;
          }
          if (same) continue; }
        std::vector<SldEptr> L[2]; std::vector<uint64_t> L3;
        for (int l = 0; l < 3; l++) {
            const int *ix; int m = ocs_op_list(N->body, (int)j, l, &ix);
            for (int q = 0; q < m; q++) {
                int r = ix[q]; if (r < 0 || r >= nrec || !rid[r]) return fail("a record of the replay has no id");
                if (l == 2) { L3.push_back(rid[r]); continue; }
                const OcsRec *R = ocs_rec(N->body, r); SldEptr e; memset(&e, 0, sizeof e);
                e.id = rid[r]; e.kind = (uint32_t)R->kind; e.op = R->op >= 0 && R->op < (int)N->replayed.size() ? N->ops[N->replayed[R->op]].id : 0;
                auto ref = [&](int t, int64_t v) -> uint64_t {
                    if (t == OCS_REF_ENT) return ent_ref(F, v);
                    if (t == OCS_REF_REC) return v >= 0 && v < nrec ? rid[v] : 0;
                    if (t == OCS_REF_VAL) return (uint64_t)v;
                    return 0; };
                e.ref1 = ref(R->r1t, R->r1); e.ref2 = ref(R->r2t, R->r2);
                if ((R->r1t == OCS_REF_REC && !e.ref1) || (R->r2t == OCS_REF_REC && !e.ref2)) return fail("a record's reference has no id");
                L[l].push_back(e);
            }
        }
        free(op.e1); free(op.e2); free(op.p3);
        op.n1 = (int)L[0].size(); op.e1 = (SldEptr *)calloc(op.n1 + 1, sizeof(SldEptr)); if (op.n1) memcpy(op.e1, L[0].data(), sizeof(SldEptr) * op.n1);
        op.n2 = (int)L[1].size(); op.e2 = (SldEptr *)calloc(op.n2 + 1, sizeof(SldEptr)); if (op.n2) memcpy(op.e2, L[1].data(), sizeof(SldEptr) * op.n2);
        op.n3 = (int)L3.size(); op.p3 = (uint64_t *)calloc(op.n3 + 1, 8); if (op.n3) memcpy(op.p3, L3.data(), 8 * op.n3);
    }
    SldOpsHdr h; memset(&h, 0, sizeof h);
    /* the header as stored (FUN_18026dc50: u8 +0xc, u8 +0xe, u32 +0x10, u32 +0x14, u64 +0x20 - the first bytes of the block, solid_history.md 2.1) */
    h.regen = raw[0]; h.expanded = raw[1]; memcpy(&h.solid_id, raw + 2, 4); memcpy(&h.pos, raw + 6, 4); memcpy(&h.solid_eptr, raw + 10, 8);
    uint8_t *out = sld_opsfile_write(&h, N->ops.data(), (int)N->ops.size(), outn);
    if (!out) return fail("the history is not writable");
    if (renamed) *renamed = changed;
    sld_names_free(N);
    return out;
}
extern "C" struct OcsBody *sld_names_body(const SldNames *N) { return N && N->body ? ocs_ref(N->body) : nullptr; }
extern "C" void sld_hist_cache_stats(int *hits, int *miss) { *hits = hc_hits; *miss = hc_miss; }
extern "C" void sld_names_free(SldNames *N) { if (!N) return; for (auto &op : N->ops) sld_op_free(&op); if (N->body) ocs_unref(N->body); for (SldNames *T : N->tools) sld_names_free(T); delete N; }
extern "C" int sld_names_count(const SldNames *N, int kind) { return N ? (int)N->fid[kind ? 1 : 0].size() : 0; }
extern "C" uint64_t sld_names_id(const SldNames *N, int kind, int i, char *why, size_t wn) {
    kind = kind ? 1 : 0; if (!N || i < 0 || i >= (int)N->fid[kind].size()) { if (why) snprintf(why, wn, "no such %s", kind ? "edge" : "face"); return 0; }
    if (!N->fid[kind][i] && why) snprintf(why, wn, "%s", N->fwhy[kind][i].c_str());
    return N->fid[kind][i];
}
extern "C" int sld_names_of_id(const SldNames *N, uint64_t id, int *kind, char *why, size_t wn) {
    if (!N) return -1;
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N->fid[k].size(); i++) if (N->fid[k][i] == id) { if (kind) *kind = k; return (int)i; }
    if (why) {
        auto it = N->byid.find(id);
        if (it == N->byid.end()) snprintf(why, wn, "the id names no record of the history");
        else {   /* named but not resolved: say why (the entity it names, if any, had a shared name) */
            std::string g = const_cast<SldNames *>(N)->sig_stored(id, 0); int shared = 0;
            for (int k = 0; k < 2; k++) for (size_t i = 0; i < N->fid[k].size(); i++) if (!N->fid[k][i] && N->fwhy[k][i].find("shared") != std::string::npos) shared++;
            snprintf(why, wn, "record %s names no face / edge of the replayed body uniquely%s", g.c_str(), shared ? " (names shared: Parasolid's order, NOT DECODED)" : "");
        }
    }
    return -1;
}
/* FUN_180269310 (formats/surface_selection.md 7.4): a stored face / edge id -> the entity. The record's own entity (a unique name); when several
   entities carry the record's name, the one whose box centre (ps_get_bbox_center) is nearest the stored point. NULL pt: names only */
extern "C" int sld_names_of_id_pt(const SldNames *N, uint64_t id, const double *pt, int *kind, char *why, size_t wn) {
    int e = sld_names_of_id(N, id, kind, why, wn);
    if (e >= 0 || !N || !pt) return e;
    auto it = N->byid.find(id); if (it == N->byid.end()) return -1;
    std::string g = const_cast<SldNames *>(N)->sig_stored(id, 0);
    int best = -1, bk = -1, ties = 0; double bd = 1e300;
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N->fsig[k].size(); i++) if (N->fsig[k][i] == g) {
        double c[3]; if (!ocs_sub_center(N->body, k, (int)i, c)) continue;
        double d = std::hypot(std::hypot(c[0] - pt[0], c[1] - pt[1]), c[2] - pt[2]);
        if (d < bd - 1e-12) { bd = d; best = (int)i; bk = k; ties = 0; } else if (std::abs(d - bd) <= 1e-12) ties++;
    }
    if (best < 0) { if (why) snprintf(why, wn, "no face / edge of the replayed body carries the record's name %s", g.c_str()); return -1; }
    if (ties) { if (why) snprintf(why, wn, "two entities carry the name at the same distance from the stored box centre"); return -1; }
    if (kind) *kind = bk; return best;
}
extern "C" int sld_names_xt_of_face(const SldNames *N, int f) { return N && f >= 0 && f < (int)N->f2xt.size() ? N->f2xt[f] : -1; }
extern "C" int sld_names_xt_of_edge(const SldNames *N, int e) { return N && e >= 0 && e < (int)N->e2xt.size() ? N->e2xt[e] : 0; }
/* SLD-EDGE-a: a stored edge pick (record id + its stored box centre) of part solid S -> the XT EDGE node: the record's edge in the replay
   (sld_names_of_id_pt: the name, FUN_180269310's box centre rule) and the stored body's edge matching it (the fingerprint map); 0 + why */
extern "C" int sld_edge_of_pick(const McamFile *F, const Solid *S, uint64_t id, const double pt[3], char *why, size_t wn) {
    char w[300] = "";
    SldNames *N = sld_names_make(F, S, -1, w, sizeof w);
    if (!N) { snprintf(why, wn, "%s", w); return 0; }
    int k = -1, e = sld_names_of_id_pt(N, id, pt, &k, w, sizeof w), x = e >= 0 && k == 1 ? sld_names_xt_of_edge(N, e) : 0;
    if (e >= 0 && k != 1) snprintf(w, sizeof w, "the id names a face, not an edge");
    else if (e >= 0 && !x) snprintf(w, sizeof w, "the replayed edge matches no edge of the stored body (SLD-EDGE-a)");
    sld_names_free(N);
    if (x) return x;
    snprintf(why, wn, "%s", w); return 0;
}
extern "C" int sld_names_face_of_xt(const SldNames *N, int x) { return N && x >= 0 && x < (int)N->xt2f.size() ? N->xt2f[x] : -1; }
extern "C" int sld_names_center(const SldNames *N, int kind, int i, double c[3]) { return N && N->body ? ocs_sub_center(N->body, kind ? 1 : 0, i, c) : 0; }
extern "C" int sld_names_by_order(const SldNames *N, int f) { return N && N->ford.count(f) ? 1 : 0; }
/* sld-names2 (formats/surface_selection.md 7.10): a brick's face records -> the stored body's faces. FUN_18004a8f0 hands FUN_1802656b0 (the
   SldBodyOp's regen, decomp/solid_history/h20_bodyop.c) the op's body copy as PK_BODY_ask_edges + PK_BODY_ask_faces return them, so record i
   of op 0's list = edge i of the body's edge list, then face i - (edge count) of its face list (xt_body_order on the op's own copy, op +0x190
   = sld_N_bo). The copy's faces are the solid's XT faces of the same node_id (two transmits of one body number their nodes apart but keep
   Parasolid's node ids). A brick = op 0 an SldBodyOp with unnamed records (kind 0 edges, then kind 0x34 faces) and only
   toolpath ops after it. Out: per face record its id, the XT face (-1 none) and its box centre. false + why ("" = not a brick) */
static bool brick_faces(const McamFile *F, const Solid *S, std::vector<uint64_t> &rid, std::vector<int> &rx, std::vector<double> &rc, char *why, size_t wn) {
    why[0] = 0;
    if (!S->hist_ok || S->nops < 1 || S->ops[0].type != 0xe || !S->ops_raw || S->ops_n < 30) return false;
    for (int k = 1; k < S->nops; k++) if (S->ops[k].type != 0x18 && S->ops[k].type != 0x1b && S->ops[k].type != 0x1c) return false;
    const uint8_t *b = S->ops_raw; size_t o = 22; int t = (int)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); size_t sz = b[o + 4] | b[o + 5] << 8 | b[o + 6] << 16 | (uint32_t)b[o + 7] << 24; o += 8;
    SldOp op; memset(&op, 0, sizeof op); char err[256];
    if (!sld_op_read(t, b + o, sz, S->ver, &op, err, sizeof err)) { snprintf(why, wn, "the brick's body op does not read: %s", err); return false; }
    int ne = 0; bool ok = true;
    while (ne < op.n1 && (op.e1[ne].kind & 0x7ffffff) == 0) ne++;
    for (int i = 0; i < op.n1; i++) { uint32_t kk = op.e1[i].kind & 0x7ffffff; if (op.e1[i].ref1 || op.e1[i].ref2 || (i < ne ? kk != 0 : kk != 0x34)) ok = false; }
    if (!ok) { snprintf(why, wn, "a body op with named records"); sld_op_free(&op); return false; }
    double scale = mcam_is_metric(F) ? 1000.0 : 1000.0 / 25.4;
    XtSchema *xs = op.bxt ? xt_schema_for(op.bxt, op.nbxt) : nullptr;
    int *eo = nullptr, *fo = nullptr, nE = 0, nF = 0; char e[256] = "";
    if (!xs || !xt_body_order(xs, op.bxt, op.nbxt, &eo, &nE, &fo, &nF, e)) { snprintf(why, wn, "the brick's body copy: %s", xs ? e : "no schema / no copy"); sld_op_free(&op); return false; }
    if (nE != ne || nF != op.n1 - ne) { snprintf(why, wn, "the brick's records (%d edges, %d faces) are not its body copy's (%d / %d)", ne, op.n1 - ne, nE, nF); free(eo); free(fo); sld_op_free(&op); return false; }
    /* the copy's faces on the solid's XT: the same node_id (both are transmits of the op's body) */
    XtSchema *ss = S->xt ? xt_schema_for(S->xt, S->xt_size) : nullptr; int *ib = nullptr, *is = nullptr;
    int nb = xt_face_node_ids(xs, op.bxt, op.nbxt, &ib, e), nc = ss ? xt_face_node_ids(ss, S->xt, S->xt_size, &is, e) : -1;
    if (nb != nF || nc <= 0) { snprintf(why, wn, "the brick's faces: %s", e); free(ib); free(is); free(eo); free(fo); sld_op_free(&op); return false; }
    /* the box centres (ps_get_bbox_center's port) for the saved pick's point: the solid's XT on OpenCASCADE (NaN when not translated) */
    double *cf = nullptr; int ncf = occt_xt_centres(S->xt, S->xt_size, scale, 0, &cf, e, sizeof e);
    for (int q = 0; q < nF; q++) {
        int hit = -1, n = 0;
        for (int x = 0; x < nc; x++) if (is[x] == ib[fo[q]]) { hit = x; n++; }
        rid.push_back(op.e1[ne + q].id); rx.push_back(n == 1 ? hit : -1);
        for (int k = 0; k < 3; k++) rc.push_back(n == 1 && hit < ncf && cf ? cf[3 * hit + k] : NAN);
    }
    free(ib); free(is);
    free(cf); free(eo); free(fo); sld_op_free(&op);
    return true;
}
extern "C" int sld_face_of_pick(const McamFile *F, const Solid *S, uint64_t id, const double pt[3], char *why, size_t wn) {
    /* a brick (op 0 an SldBodyOp, the others toolpath ops): 7.10's list order through Parasolid's node ids - exact, no geometry matching */
    { std::vector<uint64_t> rid; std::vector<int> rx; std::vector<double> rc; char wb[300] = "";
      if (brick_faces(F, S, rid, rx, rc, wb, sizeof wb)) {
          for (size_t q = 0; q < rid.size(); q++) if (rid[q] == id) {
              if (rx[q] < 0) { snprintf(why, wn, "the brick's face record %d matches no face of the stored body", (int)q); return -1; }
              return rx[q];
          }
          snprintf(why, wn, "the id names no face record of the brick"); return -1;
      }
      if (wb[0]) { snprintf(why, wn, "%s", wb); return -1; } }
    char w[300] = "";
    SldNames *N = sld_names_make(F, S, -1, w, sizeof w);
    if (!N) { snprintf(why, wn, "%s", w); return -1; }
    int k = -1, f = sld_names_of_id_pt(N, id, pt, &k, w, sizeof w), x = f >= 0 && k == 0 ? sld_names_xt_of_face(N, f) : -1;
    if (f >= 0 && k != 0) snprintf(w, sizeof w, "the id names an edge, not a face");
    else if (f >= 0 && x < 0) snprintf(w, sizeof w, "the replayed face matches no face of the stored body");
    sld_names_free(N);
    if (x >= 0) return x;
    snprintf(why, wn, "%s", w); return -1;
}
extern "C" uint64_t sld_pick_of_face(const McamFile *F, const Solid *S, int x, double pt[3], char *why, size_t wn) {
    { std::vector<uint64_t> rid; std::vector<int> rx; std::vector<double> rc; char wb[300] = "";
      if (brick_faces(F, S, rid, rx, rc, wb, sizeof wb)) {   /* a brick: 7.10's list order */
          for (size_t q = 0; q < rid.size(); q++) if (rx[q] == x) {
              if (std::isnan(rc[3 * q])) { snprintf(why, wn, "the brick's face %d: no box centre (its XT is not translated to OpenCASCADE)", x); return 0; }
              for (int k = 0; k < 3; k++) pt[k] = rc[3 * q + k];
              return rid[q]; }
          snprintf(why, wn, "XT face %d matches no face record of the brick", x); return 0;
      }
      if (wb[0]) { snprintf(why, wn, "%s", wb); return 0; } }
    char w[300] = "";
    SldNames *N = sld_names_make(F, S, -1, w, sizeof w);
    if (!N) { snprintf(why, wn, "the solid's names: %s", w); return 0; }
    int f = sld_names_face_of_xt(N, x); uint64_t id = 0;
    if (f < 0) snprintf(why, wn, "XT face %d matches no face of the replayed body", x);
    else { id = sld_names_id(N, 0, f, w, sizeof w); if (!id) snprintf(why, wn, "%s", w); else sld_names_center(N, 0, f, pt); }
    sld_names_free(N);
    return id;
}
/* sld-xform-edit (formats/solid_xform.md 2.6): a SldBodyOp's own body copy through a transform - FUN_18026ff00 (slot 33 of SldBodyOp): FUN_18026eab0
   (the x_matrix as a PK_TRANSF), PK_BODY_transform on the op's body copy (op+0x190). Here: the copy read as the replay reads it (ocs_brick_from_xt over
   xt_body_order_nodes), moved by the row-major 3 x 4 matrix M (ocs_moved) and written again as FUN_18026fa70 writes a body copy (ocs_xt_ex with the
   entity info: CNC/mcEntinfoPtr on every edge / face; KEY = the solid's "sld_N" + "_bo"). *NE / *NF: its edges / faces (the op's records, one each). */
extern "C" uint8_t *sld_body_copy_xform(const McamFile *F, const uint8_t *bxt, size_t nb, const double m[12], int pk, const char *key, size_t *on, int *ne, int *nf, char *why, size_t wn) {
    XtSchema *xs = bxt ? xt_schema_for(bxt, nb) : nullptr; int *en = nullptr, *fn = nullptr, n1 = 0, n2 = 0; char e2[256] = "";
    if (!xs || !xt_body_order_nodes(xs, bxt, nb, 1, &en, &n1, &fn, &n2, e2)) { snprintf(why, wn, "the body op's own copy does not read (%s)", xs ? e2 : "no schema / no copy"); free(en); free(fn); return nullptr; }
    double sc = mcam_is_metric(F) ? 1000.0 : 1000.0 / 25.4;
    OcsBody *b = ocs_brick_from_xt(bxt, nb, sc, en, n1, fn, n2, e2, sizeof e2); free(en); free(fn);
    if (!b) { snprintf(why, wn, "the body op's own copy: %s", e2); return nullptr; }
    OcsBody *mv = ocs_moved(b, m); ocs_unref(b);
    if (!mv) { snprintf(why, wn, "the body op's copy could not be moved"); return nullptr; }
    time_t tn = time(nullptr); char date[64]; strftime(date, sizeof date, "%a %b %d %H:%M:%S %Y", localtime(&tn));
    uint8_t *x = ocs_xt_ex(mv, sc, pk, key, date, 1, on, ne, nf, e2, sizeof e2); ocs_unref(mv);
    if (!x) snprintf(why, wn, "the body op's copy is not written: %s", e2);
    return x;
}
#else
extern "C" { int (*sld_slow_hook)(void (*fn)(void *), void *ctx, const char *what); }
extern "C" int sld_slow_run(void (*fn)(void *), void *ctx, const char *) { fn(ctx); return 1; }
extern "C" int sld_slow_cancelled(void) { return 0; }
extern "C" void sld_hist_cache_stats(int *h, int *m) { *h = *m = 0; }
extern "C" uint8_t *sld_body_copy_xform(const McamFile *, const uint8_t *, size_t, const double *, int, const char *, size_t *, int *, int *, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return nullptr; }
extern "C" int sld_face_of_pick(const McamFile *, const Solid *, uint64_t, const double *, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return -1; }
extern "C" int sld_edge_of_pick(const McamFile *, const Solid *, uint64_t, const double *, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return 0; }
extern "C" int sld_names_xt_of_edge(const SldNames *, int) { return 0; }
extern "C" uint64_t sld_pick_of_face(const McamFile *, const Solid *, int, double *, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return 0; }
extern "C" SldNames *sld_names_make(const McamFile *, const Solid *, int, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return nullptr; }
extern "C" SldNames *sld_names_make_body(const McamFile *, const Solid *, const uint8_t *, size_t, int, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return nullptr; }
extern "C" SldNames *sld_names_make_raw(const McamFile *, const Solid *, const uint8_t *, size_t, int, int, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return nullptr; }
extern "C" struct OcsBody *sld_names_body(const SldNames *) { return nullptr; }
extern "C" uint8_t *sld_names_rewrite(const McamFile *, const Solid *, const uint8_t *, size_t, size_t *, int *, int *, char *why, size_t wn) { snprintf(why, wn, "built without OpenCASCADE"); return nullptr; }
extern "C" void sld_names_free(SldNames *) {}
extern "C" int sld_names_count(const SldNames *, int) { return 0; }
extern "C" uint64_t sld_names_id(const SldNames *, int, int, char *, size_t) { return 0; }
extern "C" int sld_names_of_id(const SldNames *, uint64_t, int *, char *, size_t) { return -1; }
extern "C" int sld_names_of_id_pt(const SldNames *, uint64_t, const double *, int *, char *, size_t) { return -1; }
extern "C" int sld_names_xt_of_face(const SldNames *, int) { return -1; }
extern "C" int sld_names_face_of_xt(const SldNames *, int) { return -1; }
extern "C" int sld_names_center(const SldNames *, int, int, double *) { return 0; }
extern "C" int sld_names_by_order(const SldNames *, int) { return 0; }
#endif
