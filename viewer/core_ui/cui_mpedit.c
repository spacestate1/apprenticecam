/* Solids > Model Prep commands added 2026-12-05 (branch mp-next; formats/model_prep.md 8). They run in cui_modelprep.c's command frame
   (mp_start / the face picks / dialog 1428 / mp_ok's commit through mp_replace = FUN_1801ec0a0) and add their own state, prompts, picks
   and kernel calls here (viewer/sld_mpedit.cpp), so the first Model Prep module changes only by a few hook lines.
   Ours (MP-1): no WPF panels - the values come from script steps (mpset:...) with Mastercam's defaults. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../sld_mpedit.h"
#include "../sld_modelprep.h"
#include "../occt_solid_ent.h"
#include "../cam2d.h"

/* ---- Split Solid Faces (sldSplitFace 0x1801a4460: SolidsSplitFaceApp ctor FUN_1801f3d90, run loop FUN_1801f4460; panel ISolidsSplitManager =
   solidssplitmanagerview.baml, title sld 961 "Split Solid Face" (FUN_1801f50c0: 0x3c1)). The panel's values (app+0x2e0..0x2ec) start from
   DAT_1803e9320 / DAT_1803e9328 - .bss, never written (RefsTo 2026-12-05: two reads, the ctor and the static copy FUN_180004570+0x330) - so
   every run starts at 0: Type Wireframe (+0x2e0 0; 1 Flowlines), Project using construction plane off (+0x2e4), Extend to edge off (+0x2e5),
   Flowlines U (+0x2e8: 0 U, 1 V, 2 Both; key N cycles it, FUN_1801f5a40) */
int mpe_sp_type, mpe_sp_cplane, mpe_sp_extend, mpe_sp_flow;
static int sp_curve[256], sp_ncurve;                     /* app+0x218: the selected wireframe curves (FUN_1801f4110 toggles) */
static int sp_havepos; static double sp_pos[3];          /* app+0x2fa: a position picked (FUN_1801f5b10), its point */

/* ---- Modify Fillet (sld_modify_blend 0x1800fe090, r_blend.c 2742-3100; panel SolidsModifySolidFilletsManagerDialog FUN_1801addb0, title sld
   889 "Modify Solid Fillets"): Radius + Automatically preview results; the session values DAT_1803e9428 come from 0x1803bab38 (radius 0.5,
   preview on; OK stores them back), but while the list is empty the loop sets the radius to 0 and greys it (`if (n < 1) radius = 0`), and the
   first pick sets it to the picked fillet's radius (FUN_1801f2ca0's radius x 1000 / 39.37 in part units, FUN_1801ae660) */
double mpe_mf_radius;
/* ---- Modify Feature (sld_modify_feature 0x180100350, r_blend.c 4128-4400; panel SolidsModifySolidFeatureManagerDialog FUN_1801ac530):
   Operation (FeatureOption) 0 Create body / 1 Remove / 2 Remove and create body, from DAT_1803e9408 (.bss 0 = Create body; FUN_1801acad0 stores
   the panel's value back at OK: session-sticky, so it is not reset per run) */
int mpe_mfeat_opt;

/* FUN_1801f60e0 / FUN_1801f2ca0 (p7 = 1) / FUN_1801eb0e0 (check = 1): FUN_1801ec350 on the first picked face's body */
int mpe_needs_brick(int c) { return c == MP_SPLIT || c == MP_MODFIL || c == MP_MODFEAT; }
const char *mpe_name(int c) {                           /* the message captions: sld 961; 889; Modify Feature's Remove failure 811 (else 906) */
    return c == MP_SPLIT ? "Split Solid Face" : c == MP_MODFIL ? "Modify Solid Fillets" : c == MP_MODFEAT ? (mpe_mfeat_opt == 1 ? "Remove Feature" : "Modify feature") : "";
}
/* FUN_1801f6270: the prompt - Wireframe 0x3c2; Flowlines: no face 0x3c4, a face 0x3c3, a face and a position 0x3c5 */
const char *mpe_prompt(int c, int nface) {
    if (c == MP_MODFIL) return "Select fillets to modify: \n- Click or Shift-click to select tangent fillet faces\n- Ctrl-click to select all fillet faces with a matching radius";   /* sld 824 */
    if (c == MP_MODFEAT) return "Select feature to be modified or removed: \n- Click to select a single face\n- Double-click to select a feature\n- Ctrl-click to select all holes with a matching diameter";   /* sld 813 */
    if (c != MP_SPLIT) return "";
    if (mpe_sp_type == 0) return "Select geometry and face to split\nUse dialog to modify split face settings";   /* sld 962 */
    if (!nface) return "Select face to be split";                                                                 /* sld 964 */
    return sp_havepos ? "Use dialog to modify split face settings" : "Select position on face where split is to occur";   /* sld 965 / 963 */
}
void mpe_start(int c) {                                  /* the ctor: app+0x2e0.. = DAT_1803e9320 / 9328 (0) on every run; no curve, no position */
    if (c == MP_MODFIL) { mpe_mf_radius = 0; return; }  /* the list is empty: radius 0 (greyed) */
    if (c != MP_SPLIT) return;
    sp_ncurve = 0; sp_havepos = 0;
    mpe_sp_type = mpe_sp_cplane = mpe_sp_extend = mpe_sp_flow = 0;
}
static void sp_toggle_curve(int e) {                     /* FUN_1801f4110: a selected curve again = unselected */
    for (int i = 0; i < sp_ncurve; i++) if (sp_curve[i] == e) { memmove(sp_curve + i, sp_curve + i + 1, sizeof(int) * (size_t)(sp_ncurve - i - 1)); sp_ncurve--; return; }
    if (sp_ncurve < 256) sp_curve[sp_ncurve++] = e;
}
/* a click in the graphics before the face pick: Wireframe takes curves (get_event mask 0xe21a / 0x8e, FUN_1801f60b0). 1 = taken */
int mpe_click(int c, float mx, float my) {
    if (c != MP_SPLIT || mpe_sp_type != 0) return 0;
    int e = pick_entity(mx, my); if (e < 0 || e >= F.nents) return 0;
    int t = F.ents[e].type; if (t != E_LINE && t != E_ARC && t != E_SPLINE) return 0;
    sp_toggle_curve(e); overlay_dirty = 1;
    ex_log("modelprep: split curve %d -> %d curves", e, sp_ncurve);
    return 1;
}
/* a face pick (face f, the hit point): 0 = the frame's default (the face toggled), 1 = taken here, 2 = the face list emptied first (the
   new face replaces the old: FUN_1801f60e0 sets app+0x208). Flowlines: a click on the selected face = the position (FUN_1801f5b10 ->
   FUN_1801f6340: a hit on that face or on an edge of it) */
int mpe_pick(int c, int nface, int cur, int f, const double hit[3], const uint8_t *br, size_t n) {
    if (c == MP_MODFIL) {                                /* FUN_1801f2ca0: the picked fillet toggled [MP-6: its tangent chain (PK_FACE_identify_blends 0x56cc) NOT
                                                            PORTED - the face itself]; a radius of 0 becomes the picked fillet's radius */
        if (mpe_mf_radius <= 1e-8 * (mcam_is_metric(&F) ? 1000 : 39.37007874015748)) mpe_mf_radius = mpe_blend_radius(br, n, f);
        return 0;
    }
    if (c != MP_SPLIT) return 0;
    if (!nface) { sp_havepos = 0; return 0; }
    if (f == cur) {
        if (mpe_sp_type != 1) return 1;                  /* Wireframe: the face again keeps it */
        memcpy(sp_pos, hit, sizeof sp_pos); sp_havepos = 1; return 1;
    }
    sp_havepos = 0; return 2;
}
/* ---- Modify Feature, Create body (FUN_1800ff070) / Remove and create body (FUN_1800ff720), formats/model_prep.md 9.2 (decoded 2026-12-07,
   branch mf-remove-create). Both: status text sld 838 / 841, the brick's ops file must have op 0 (sld_get_opfile + FUN_18026a1c0(.., 0)), the
   PK call with heal 0x46a3 and on an error a roll back (FUN_18004f660) and again with 0x46a1, FUN_18004f490(1, err, 0xc9) = sld 201 "Error
   Processing Solid" on a PK error. Each new body -> PK_ENTITY_copy -> sld_convert_tags_to_mc_ents(1, &copy, 1.0, 1, 0, 0): a new import-style
   solid (one SldBodyOp = a brick, sld_convert_CArray_tags_to_mc_ents: main level, solidColor - no attribute of the original is copied).
   - Create body: one list; bodies equal to the original, with check 0x46b7 or sheets are skipped; success = the original still a body
     (ps_is_body) AND a solid added; else roll back + sld 840 "Could not complete body creation" (caption 839 "Create body from feature").
     No commit (FUN_1800ff360 calls no FUN_1801ec0a0 for option 0): the original is not touched.
   - Remove and create body: list A (the original's side: entries == the original skipped, check 0x46b7 / sheets dropped, others new solids),
     list B (the bodies of the removed faces: a check 0x46b7 / sheet fails the command); success = the original still a body (no new-solid
     count needed) -> sld_dirty, then FUN_1800ff360's toolpath tracker (FUN_1801fd1e0 / FUN_1801fe5a0 / FUN_1801fc1a0) and the commit
     FUN_1801ec0a0 exactly as for Remove; failure: roll back + sld 843 "Could not complete body creation or feature removal" (caption 842
     "Create body from feature and Remove feature").
   Kernel: sld_mpedit.cpp mpe_feature_bodies (MP-12 b). List A (MF-1, decoded 2026-12-07, model_prep.md 9.2.4): when the healed original falls
   into several solids, one stays the original and the others become new solids, made before the feature bodies (which one stays: MF-5). */
static uint8_t *mf_new[64]; static size_t mf_newn[64]; static int mf_nnew;
static void mf_drop(void) { for (int i = 0; i < mf_nnew; i++) free(mf_new[i]); mf_nnew = 0; }
int mpe_take_bodies(uint8_t **b, size_t *bn, int cap) {
    int k = 0; for (int i = 0; i < mf_nnew; i++) { if (k < cap) { b[k] = mf_new[i]; bn[k] = mf_newn[i]; k++; } else free(mf_new[i]); }
    mf_nnew = 0; return k;
}
static uint8_t *mf_bodies(const uint8_t *br, size_t n, const int *faces, int nf, size_t *outn, int *quiet, char *err, size_t errn) {
    int rm = mpe_mfeat_opt == 2;
    const char *cap = rm ? "Create body from feature and Remove feature" : "Create body from feature";   /* sld 842 / 839 */
    const char *fail = rm ? "Could not complete body creation or feature removal" : "Could not complete body creation";   /* sld 843 / 840 */
    printf("    mp modify feature: %s\n", rm ? "Creating solid body from solid feature and removing feature" : "Creating solid body from solid feature");   /* sld 841 / 838 */
    mf_drop();
    uint8_t *orig = NULL; size_t on = 0; char e[200] = "";
    int na = 0, k = mpe_feature_bodies(br, n, faces, nf, rm ? &orig : NULL, &on, mf_new, mf_newn, 64, &na, e, sizeof e);
    if (k == -1) cui_message("Error Processing Solid", "Error Processing Solid");   /* FUN_18004f490: the PK call failed (sld 201) */
    if (k < 0 || (!rm && k == 0)) {                      /* roll back + the box; nothing made */
        printf("    mp modify feature: %s %d face(s) -> failed (%s)\n", rm ? "remove and create body" : "create body", nf, e[0] ? e : "no solid body");
        free(orig); mf_drop(); cui_message(cap, "%s", fail); *quiet = 1; *outn = 0; return NULL;
    }
    mf_nnew = k;
    printf("    mp modify feature: %s %d face(s) -> %d new bod%s", rm ? "remove and create body" : "create body", nf, k, k == 1 ? "y" : "ies");
    if (na) printf(" (the first %d: pieces of the original, list A)", na);
    for (int i = 0; i < k; i++) { int a, b2; mpk_counts(mf_new[i], mf_newn[i], &a, &b2); printf(" [volume %.6f faces %d edges %d]", mpk_volume(mf_new[i], mf_newn[i]), a, b2); }
    printf("\n");
    if (!rm) { *quiet = 1; *outn = 0; return NULL; }   /* Create body: the original untouched (mp_ok adds the bodies only) */
    *outn = on; return orig;
}
/* OK / Enter (FUN_1801f5360 with app+0x302): the commit needs (Flowlines) a face and a position, (Wireframe) a face and curves; else nothing
   is done (*quiet). The kernel result (BRep text) or NULL */
uint8_t *mpe_apply(int c, const uint8_t *br, size_t n, const int *faces, int nf, size_t *outn, int *quiet, char *err, size_t errn) {
    *outn = 0; *quiet = 0;
    if (c == MP_MODFIL) {
        if (nf < 1) { *quiet = 1; return NULL; }
        /* FUN_1800fc8c0: radius >= tol_exref -> PK_FACE_change 0x5631; else the fillets removed (FUN_1800fdf00 PK_FACE_delete_blends, no cap) */
        uint8_t *r = mpe_mf_radius >= cfg_sys_tol ? mpe_fillet_radius(br, n, faces, nf, mpe_mf_radius, outn, err, errn) : mpk_delete_faces_heal(br, n, faces, nf, outn, err, errn);
        if (!r && mpe_mf_radius < cfg_sys_tol) snprintf(err, errn, "Error Processing Solid");   /* sld 201 (rollback) */
        printf("    mp modify fillet: %d face(s) radius %.6f -> %s\n", nf, mpe_mf_radius, r ? "done" : err);
        mpe_mf_radius = 0;                               /* the list cleared: radius 0 */
        return r;
    }
    if (c == MP_MODFEAT) {
        if (nf < 1) { *quiet = 1; return NULL; }
        if (mpe_mfeat_opt != 1) return mf_bodies(br, n, faces, nf, outn, quiet, err, errn);
        /* 1 Remove FUN_1800ffb70: PK_FACE_delete_2(faces, heal 0x46a4, retried with 0x46a1), solid pieces united back, other pieces deleted;
           failure -> sld 812 "Could not complete removal" (caption 811 "Remove Feature") */
        uint8_t *r = mpk_delete_faces_heal(br, n, faces, nf, outn, err, errn);
        if (!r) { cui_message("Error Processing Solid", "Error Processing Solid");   /* FUN_18004f490(1, err, 0xc9): sld 201 for the PK error (MF-4) */
                  snprintf(err, errn, "Could not complete removal"); }      /* then message_box_ok(sld 812, caption 811) - mpe_name */
        printf("    mp modify feature: remove %d face(s) -> %s\n", nf, r ? "done" : err);
        return r;
    }
    if (c != MP_SPLIT) return NULL;
    if (nf < 1 || (mpe_sp_type == 1 && !sp_havepos) || (mpe_sp_type == 0 && !sp_ncurve)) { *quiet = 1; return NULL; }
    int nfaces = 0; uint8_t *r = NULL;
    if (mpe_sp_type == 1) {
        double uv[2]; r = mpe_split_param(br, n, faces[0], sp_pos, mpe_sp_flow, uv, &nfaces, outn, err, errn);
        printf("    mp split: flowlines %s at u %.6f v %.6f -> faces %d\n", mpe_sp_flow == 0 ? "U" : mpe_sp_flow == 1 ? "V" : "both", uv[0], uv[1], nfaces);
    } else {
        if (mpe_sp_extend) { snprintf(err, errn, "NOT PORTED: Extend to edge (PK_CURVE_project token 0x62fd)"); return NULL; }
        OcsSeg *sg = calloc((size_t)sp_ncurve, sizeof *sg); int ns = 0;
        for (int i = 0; i < sp_ncurve; i++) {
            int e = sp_curve[i]; if (e < 0 || e >= F.nents || !F.ents[e].type) continue;   /* deleted = type 0 */
            if (!ocs_seg_of_ent(&F.ents[e], 0, e, &sg[ns])) { free(sg); snprintf(err, errn, "NOT PORTED: a curve other than a line / arc (ps_curve_to_ps_curve of a spline)"); return NULL; }
            ns++;
        }
        double dir[3];                                   /* FUN_1801f5fa0: the active plane's (GetActiveViewNo(Planes, 0)) Z row, unit */
        if (mpe_sp_cplane) { int cp = plane_active[0] > 0 ? plane_active[0] : 1; const double *M = cam_plane_matrix(cp); double l = sqrt(M[6] * M[6] + M[7] * M[7] + M[8] * M[8]);
                             for (int k = 0; k < 3; k++) dir[k] = l > 0 ? M[6 + k] / l : 0; }
        r = mpe_split_curves(br, n, faces[0], sg, ns, mpe_sp_cplane ? dir : NULL, &nfaces, outn, err, errn);
        printf("    mp split: wireframe %d curve(s)%s -> faces %d\n", ns, mpe_sp_cplane ? " along the cplane Z" : " normal", nfaces);
        free(sg);
    }
    return r;
}
void mpe_dump(int c) {
    if (c == MP_MODFIL) { printf("    mp modify fillet radius %.6f\n", mpe_mf_radius); return; }
    if (c == MP_MODFEAT) { printf("    mp modify feature option %d\n", mpe_mfeat_opt); return; }
    if (c != MP_SPLIT) return;
    printf("    mp split type %d cplane %d extend %d flow %d curves %d", mpe_sp_type, mpe_sp_cplane, mpe_sp_extend, mpe_sp_flow, sp_ncurve);
    for (int i = 0; i < sp_ncurve; i++) printf(" %d", sp_curve[i]);
    if (sp_havepos) printf(" pos %g %g %g", sp_pos[0], sp_pos[1], sp_pos[2]);
    printf("\n");
}
/* MCAMUI_SCRIPT steps (ours, MP-1): mpset:sptype=0/1 | spcplane=0/1 | spextend=0/1 | spflow=0/1/2 | spcurve=ENT (toggle) | sppos=x,y,z
   (the Flowlines position, as a click on the selected face) | mfrad=R (Modify Fillet) | mfopt=0/1/2 (Modify Feature) */
int cui_mpedit_script(const char *st, const char *arg) {
    if (strcmp(st, "mpset") || !arg) return 0;
    if (!strncmp(arg, "sptype=", 7)) mpe_sp_type = atoi(arg + 7) ? 1 : 0;
    else if (!strncmp(arg, "spcplane=", 9)) mpe_sp_cplane = atoi(arg + 9) != 0;
    else if (!strncmp(arg, "spextend=", 9)) mpe_sp_extend = atoi(arg + 9) != 0;
    else if (!strncmp(arg, "spflow=", 7)) { int v = atoi(arg + 7); mpe_sp_flow = v < 0 || v > 2 ? 0 : v; }
    else if (!strncmp(arg, "spcurve=", 8)) { int e = atoi(arg + 8); if (e >= 0 && e < F.nents) sp_toggle_curve(e); }
    else if (!strncmp(arg, "sppos=", 6)) { if (sscanf(arg + 6, "%lf,%lf,%lf", &sp_pos[0], &sp_pos[1], &sp_pos[2]) == 3) sp_havepos = 1; }
    else if (!strncmp(arg, "mfrad=", 6)) mpe_mf_radius = atof(arg + 6);                  /* Modify Fillet's Radius */
    else if (!strncmp(arg, "mfopt=", 6)) { int v = atoi(arg + 6); mpe_mfeat_opt = v < 0 || v > 2 ? 0 : v; }   /* Modify Feature's Operation */
    else return 0;
    if (mp_mode) snprintf(cam_msg, sizeof cam_msg, "%s", mpe_prompt(mp_mode, 1));
    return 1;
}
