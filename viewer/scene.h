/* scene.h - shared 3D view state and functions */
#ifndef SCENE_H
#define SCENE_H
#include "mcam_load.h"
extern McamFile F; extern int loaded;
extern float ctrx, ctry, ctrz, ext;
extern double vmat[9], vcx, vcy, vht;   /* Mastercam view: matrix rows (screen right, up, to viewer), screen centre (view), height */
typedef struct { double m[9], cx, cy, h; } ViewState;
extern int view_w, view_h, fit_anim, anim_delay; extern double cfg_zoom_fac;
void view_get(ViewState *v); void view_put(const ViewState *v);
void view_set_matrix(const double m[9]);                       /* SetGrView */
void view_std(int n);
void view_std_animated(int n);
void view_rotate_keys(int h, int v, double rot_deg);
double view_mean_depth(void);
void view_axis_rotate_begin(const double pivot[3]);
int view_axis_rotate(int mode, double mx, double my_up, const double pivot[3]);           /* Alt+arrows, FUN_1803278f0 */                                 /* FUN_1801ccd70 transition (config 33006) */
int view_number(const double m[9]); extern int view_anim;                                          /* reserved view 1 Top .. 7 Iso, 8 Axonometric */
void view_px_to_view(float px, float py, double *x, double *y);
void view_to_world3(double vx, double vy, double vz, double out[3]);
void world_to_view3(const double p[3], double out[3]);
void view_fit(int animate);
void view_zoom_push(void); void view_unzoom_previous(void); void view_unzoom(double f);
void view_zoom_steps(int n, double px, double py, int wheel);
void view_wheel_run_end(void);                                 /* a left click ends a run of wheel zooms (+0x38d8) */
void view_rotate_free(double dx, double dy_up, const double pivot[3]);
void view_rotate_begin(void); void view_rotate_turntable(double dx, double dy_up, const double pivot[3]);
void view_pan_px(double dx, double dy_up);
void view_pan_steps(int sx, int sy, double pan_fac);
extern int ortho, show_geom, show_tp, show_rapid, show_grid, show_tool, solid_mode;
extern int shade_cfg, shade_transl;   /* render_cfg of the shaded display (3 Shaded / 4 Outline Shaded) = LastShadedMode; gl_fulltime_translucent */
int scene_render_cfg(void);           /* 1 wireframe, 3 Shaded, 4 Outline Shaded */
void scene_shade(int cfg);            /* OnShadeWire (1) / OnShadeShaded (3) / OnShadeShadedOutline (4) */
void scene_shade_toggle(void);        /* OnShadeToggle (Alt+S) */
void scene_shade_wire2(int dimmed);   /* DoShadeWireDimmed (1) / DoShadeWireHidden (0): render_cfg 2 */
int scene_wire_hidden(void);          /* the GAF draw mode of the wireframe display: 0 Wireframe / shaded, 2 Dimmed, 4 No Hidden */
int scene_wire_dimmed_checked(void), scene_wire_hidden_checked(void);   /* OnUpdateDisplayWireDimmed / OnUpdateDisplayWireHidden */
extern int wire_flags;                /* RENDER_CFG +8 = LastWireFlags */
void scene_translucent_toggle(void);  /* OnShadeTranslucentToggle */
extern int scene_force_mesh;   /* draw the solid mesh even in Wireframe display (extrude preview, formats/extrude.md sec. 3) */
extern int solid_ntri, solid_faces, solid_meshed, solids_ok; extern double solid_scale; extern char solid_msg[160];
extern int sel; extern long sim; extern int playing; extern float sim_speed;
extern int bp_tool_on, bp_tool_num; extern double bp_tool_pos[3];
/* ours (formats/simulator.md 6): the Simulator window shares this scene. scene_sim_pass = its viewport's image is being drawn
   (simwin.cpp SimViewport::grabView): the verify stock mesh and its edge lines are drawn then only. scene_tool_sim = the bp_tool_*
   globals hold the Simulator's tool (set by cui_verify.c vf_sync_tool, cleared by cui_backplot.c bp_sync_tool): drawn in its pass
   only, Backplot's in the main view only. scene_drawn[0] main view / [1] Simulator: what the last draw_scene of that view drew
   (SCENE_DRAWN_*; SOLID = solid_mode, -1 = the part's bodies not drawn; GEOM = wireframe polylines drawn, dashed ones
   included; DASH = baked dash vertices drawn; tests) */
extern int scene_sim_pass, scene_tool_sim;
enum { SCENE_DRAWN_VF_TRIS, SCENE_DRAWN_VF_LINES, SCENE_DRAWN_TOOL, SCENE_DRAWN_TOOLPATHS, SCENE_DRAWN_WIRE, SCENE_DRAWN_AXES, SCENE_DRAWN_SOLID, SCENE_DRAWN_GEOM, SCENE_DRAWN_DASH, SCENE_DRAWN_N };
extern int scene_drawn[2][SCENE_DRAWN_N];
extern double bp_tool_m[9];   /* the tool's axes in the world (rows; the last = tip -> spindle): identity for Backplot, Verify's tool plane (ours) */
extern Tool bp_tool_op;   /* the op's own tool data when the part has no such tool (dia 0 = none) */
/* Backplot tool look (formats/backplot.md 13.4): display flag 7 tool / 8 holder; shaded = lit, blended, two culling
   passes; otherwise the same polygons as lines (Plain / Fluted); RGBA 0..1 (alpha = opacity); spin angle in degrees */
extern int bp_draw_cutter, bp_draw_holder, bp_tool_shaded; extern float bp_tool_rgba[4], bp_holder_rgba[4]; extern double bp_spin_deg;
extern const float *bp_ep; extern int bp_nep;   /* Backplot endpoints (13.3): N points x y z (world), white GL points of size 2 */
void mc_col(int idx, float *c);                       /* Mastercam palette colour index -> RGB */
extern int bp_lines_on; extern const float *bp_lv[2]; extern int bp_ln[2];   /* Backplot: the motions drawn instead of the toolpaths (x y z r g b, world) */   /* Backplot: tool drawn here (display flag 7) */
extern char path_buf[1024]; extern char status[256];
extern int theme;
extern int show_axes;
extern float bg_top[3], bg_bot[3], origin_col[3];             /* viewport gradient, origin line colour (0..1) */
extern int show_info_axes;
extern const unsigned char MC_PALETTE[256][3];
extern int cfg_feed_color, cfg_rapid_color, cfg_solid_color, cfg_geom_color, cfg_outline_color, cfg_srf_edge_color;   /* config 5045 / 5046 / 5052 / 5027 / 8027 / 5054 */                                   /* F9: axis lines through the origin */                                        /* origin axes + corner view indicator (Alt+F9) */
void scene_set_center(double x, double y, double z);        /* rotation centre (Alt+F12) */
void scene_pixel_to_world(int w, int h, float mx, float my, double out[3]);   /* on the grid plane */
/* the grid, as Mastercam's sel_grid (mastercam.dll, see ../formats/ui.md): spacing, origin (in the construction plane,
   at the construction depth), total size, snap mode 1 Near / 2 Always, colour index. show = show_grid. */
typedef struct { double dx, dy, ox, oy, size; int snap, snap_mode, color, style, at_floor; } GridSet;   /* style 0 infinite lines, 1 Mastercam dots; at_floor: under the part instead of Z 0 */
double grid_z(void);                                         /* Z of the grid plane (cursor / snap plane too) */
extern GridSet grid;
void grid_defaults(int metric);
/* snap a construction-plane point to the grid (rounds to the nearest multiple of the spacing from the origin) */
void grid_round(double *x, double *y);
extern double stock_lo[3], stock_hi[3]; extern int have_stock;
void gl_setup(void);
extern char draft_msg[400];   /* what the drafting layer drew for the current part (scene.c draft_build) */
void scene_draft_session(const unsigned char *recs, int n, unsigned len);   /* the session's drafting records (core_ui cui_draft.c) */
void scene_draft_rebuild(void);
void scene_notes_rebuild(void);                              /* ours: the notes (McamFile.notes, E_NOTE) drawn again */                             /* ours: the part's drafting rebuilt (records the session replaced: draft_set_skip) */
int load_file(const char *p);                                 /* 1 = ok; on failure the current part stays, status = reason */
void unload_file(void);
extern int part_file_units;                                  /* the open part's units as read (load_file: F.metric; new_file: -1) */
void new_file(void);                                         /* empty part: File > New */                                      /* close the part: empty scene */
long tp_total(void);
void scene_tp_dump(void);                                   /* tests: tpshown line (the drawn toolpath polylines per op) */
void draw_scene(int x, int y, int w, int h);
void view_anim_step(double now_ms);
extern float view_anim_ms;                                   /* 0 = no animation (headless shots) */
float scene_view_height(void);                              /* model units across the view height (for panning) */
int op_index(int id);
int scene_pick(int x, int y, int w, int h, float mx, float my, double out[3]);   /* cursor -> world (on Z = part bottom/0) */
void scene_reupload(void);
void scene_remesh_solids(void);
const char *scene_solid_msg(void);                  /* the mesher's status line: "solids: 1/1 meshed, ..." or why not */
extern int (*scene_ent_hl)(int e);               /* the shaded face highlight (core_ui): bit 0 auto-highlighted, bit 1 selected */
extern int scene_hl_colors[2], scene_hl_stipple; /* config 5000 / 5033 colours, config 4053 StippleHighlight */
extern int (*scene_face_opcol)(int si, int nf, int *col);   /* mp-colors (core_ui cui_mpcolor.c): SldGetFaceColor's tier 2 - part solid si's faces
                                                   without their own colour (col[f] -1, the mesh's face order) given their op's colour */
extern int (*scene_sld_hl)(int kind, int i, int f);   /* a solid face's GAF highlight flags (core_ui): kind 0 = part solid i, face f of its
                                                   topology (the face order of cui_sldchain.c topo / sld_pick_part_face); kind 1 = body i of
                                                   the solids made here (f -1); bit 0 AutoHighlighted, bit 1 Selected */
void scene_set_user_bodies(const int *ntri, int nb);
void scene_set_user_body_faces(const int *fn, const int *nf, int nb);   /* their faces' triangle counts (topology order), after scene_set_user_bodies */   /* the solids made here: each body's triangle count in scene_set_user_solids' mesh */
int scene_srf_look(int i);                       /* surface i's face highlight: bit 0 AutoHighlighted, bit 1 Selected, bit 2 StippleHighlight; 0 none */
extern int scene_tp_hide_id;                     /* Q20 (core_ui cui_preview.c): this op's toolpath is left out; 0 = none */
void scene_set_user_edges(const float *seg, int nseg);   /* their edges: x y z x y z per segment (sld_draw_solid_wire) */
int scene_part_tris(const float **tri);
int scene_user_tris(const float **tri);   /* the solids made here (Solids > Extrude ...), same format */
   /* the part file's solids as triangles (x y z nx ny nz per vertex, model units) */
int scene_part_surf_tris(int i, const float **tri);    /* F.surfs[i]'s display triangles (count; 18 floats each; 0 = not drawn) */
void scene_surfs_update(int full);                     /* the session's surfaces changed (new / deleted / hidden; full = an edited record) - GL context */
int scene_surf_wire(int i, const float **seg);         /* F.surfs[i]'s drawn wireframe: segments (12 floats: x y z r g b x2), model units */
int scene_mesh_tris(int i, const float **tri);          /* F.meshes[i]'s drawn triangles (count; 18 floats each; 0 = not drawn) */
int scene_mesh_wire(int i, const float **seg);          /* F.meshes[i]'s triangle outlines (segments, 12 floats each) */
void scene_meshes_changed(void);                        /* a mesh was added / deleted / changed: rebuilt at the next use */
void scene_surf_wire_build(void);                      /* (re)build the surfaces' wireframe for the current view if needed */
int scene_surf_skipped(void);                          /* surfaces not drawn (kinds other than NURBS) */
int scene_part_solid_tris(int i, const float **tri);   /* F.solids[i]'s triangles (count; 18 floats each) */
int scene_part_tri_blanked(int t);                     /* triangle t of scene_part_tris belongs to a blanked solid */
int scene_part_face_tris(int i, int f, const float **tri);   /* solid-mesh: its face F as shaded (count, -1 = no such face range) */
int scene_part_face_count(int i);
void scene_take_stock_mesh(float *v, int n, const float rgba[4]);   /* the shaded stock model (x y z nx ny nz, n vertices; the buffer becomes the scene's) */
extern void (*scene_part_closing)(void);   /* before load_file / new_file / unload_file free the current part (cui_geo.c: the running
                                              command ends on the document it was started on) */
extern void (*scene_part_changed)(void);   /* after load_file / new_file / unload_file (the machine group's tree name, cui_grpprops.c) */
extern void (*scene_upload_hook)(void);   /* at the start of every upload (before a load's fit): the surfaces' display-list nodes as
                                             store_ent_dl / FUN_18032d870 make them at the current view (core_ui cui_srfdl.c) */
extern int (*scene_srfdl_pts)(int i, const void **rec);   /* cui_srfdl.c: surface i's built display-list node: its SdlRec records (mcsrfdl.h), count; 0 = none */
extern int scene_srfdl_gen;                                 /* bumped by cui_srfdl.c whenever a node is (re)built */
extern void (*scene_draw_hook)(void);     /* at the start of every draw_scene: the repaint's display-list check (FUN_1801dadd0, cui_srfdl.c) */
extern int scene_part_gen;                /* +1 at every load_file / new_file / unload_file */
extern void (*scene_fit_extra)(void (*acc)(void *u, double x, double y, double z), void *u);  /* extra fit points (the stock, cui_stock.c) */
void scene_set_user_solids(const float *tri, int ntri);   /* x y z nx ny nz per vertex, model units; then scene_reupload */                                   /* after ops were added; keeps the view */
void scene_set_hpv(const float *tri, int nt, const float *lin, int nl, float lw);   /* the 2D HST chain preview: vertices x y z r g b a s w (scene.c) */
void scene_set_bdry_fill(const float *v, int n);             /* the shaded lathe setup boundaries: n vertices (x y z r g b), GL_TRIANGLES, unlit */
void scene_set_overlay(const float *v, int n);                /* n vertices (x y z r g b) drawn as GL_LINES */
void scene_set_gnomon(const float *tri, int nt, const float *lin, int nl);   /* Transform > Dynamic's gnomon: nt vertices x y z nx ny nz r g b a (lit
                                                               triangles, blended), nl x y z r g b (lines); drawn last, over everything */
void scene_set_dash(const float *v, int n);
void scene_take_dash(float *v, int n);
extern int scene_gl_skipped;                                  /* a GL upload was skipped for lack of memory (ours) */                        /* the same, the buffer becomes the scene's (no copy) */                   /* dashed line-style geometry (x y z r g b, GL_LINES), depth-tested */
void scene_set_verify(const float *v, int n, const float rgb[3], double z0, double z1);   /* the verify stock mesh (x y z nx ny nz); n = 0 hides */
int scene_verify_translucent(int i, int *first, float *alpha);   /* translucent range I of the verify mesh: its vertex count (0: none; tests) */
void scene_set_verify_line_width(float w);         /* their glLineWidth (RenderingSettings LineWidthScale, 1) */
void scene_set_verify_lines(const float *v, int n);   /* the verify stock mesh's edge lines (ShowEdges: x y z r g b, 2 per line); n = 0 hides */
void scene_set_verify_alpha(int first, int n, float alpha);   /* after scene_set_verify: vertices FIRST..+N drawn translucent at ALPHA (blended, after the opaque ones; ascending ranges, at most 4) */
int scene_to_screen(int w, int h, double x, double y, double z, float *sx, float *sy);
int view_std_matrix(int n, double m[9]);
unsigned scene_view_serial(int w, int h);                  /* changes whenever the projection of a w x h view changes (ours) */                   /* standard view n (1 Top .. 8) rows: x, y, z axes */
#endif
