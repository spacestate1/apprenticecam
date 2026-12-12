/* sld_names - SS-5: the McEptr records naming the faces / edges of a part solid, through an OpenCASCADE replay of its stored history
 * (sld_names.cpp; formats/surface_selection.md 7.9). Faces / edges are numbered as the replayed body's (TopExp order); XT faces by their ordinal
 * among the XT's FACE nodes (xt_faces). */
#ifndef SLD_NAMES_H
#define SLD_NAMES_H
#include <stdint.h>
#include <stddef.h>
#include "mcam_load.h"
typedef struct SldNames SldNames;
/* replay solid S's ops [0, upto) (upto < 0: all, at most its history position); NULL + why when a part of it is not decoded / fails */
SldNames *sld_names_make(const McamFile *F, const Solid *S, int upto, char *why, size_t wn);
/* the same over ops block RAW (an edited copy of S's: viewer sld_pedit.c); STRICT also checks each op's removed-records list (n3) */
SldNames *sld_names_make_raw(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int upto, int strict, char *why, size_t wn);
/* ours: how the app runs a long replay (a worker thread with a progress window, viewer-qt mainwindow.cpp): FN(CTX) run to its end, 1; 0 = not run */
extern int (*sld_slow_hook)(void (*fn)(void *), void *ctx, const char *what);
int sld_slow_run(void (*fn)(void *), void *ctx, const char *what);   /* through the hook, else directly (0: cancelled) */
int sld_slow_cancelled(void);                         /* the last run was cancelled */
void sld_hist_cache_stats(int *hits, int *miss);
SldNames *sld_names_make_body(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, int strict, char *why, size_t wn);   /* for sld_names_body only: no names asked of it */
struct OcsBody; struct OcsBody *sld_names_body(const SldNames *N);
/* SPE-2: ops block RAW (an edited copy of S's) replayed without the name check and written with each replayed op's records as the replay made them
   (FUN_1802645c0's matching keeps a stored record's id; new records get new ids); *RENAMED = 1 when any record changed. NULL + why */
uint8_t *sld_names_rewrite(const McamFile *F, const Solid *S, const uint8_t *raw, size_t rawn, size_t *outn, int *renamed, int *inval, char *why, size_t wn);   /* *INVAL: toolpath ops whose picks lost their face (sld 307) */           /* the replayed body (a new reference: ocs_unref it) */
void sld_names_free(SldNames *N);
int sld_names_count(const SldNames *N, int kind);                              /* kind 0 faces, 1 edges of the replayed body */
uint64_t sld_names_id(const SldNames *N, int kind, int i, char *why, size_t wn); /* the stored record id naming it, 0 (why) when not unique */
int sld_names_of_id(const SldNames *N, uint64_t id, int *kind, char *why, size_t wn);   /* the face / edge a stored id names, -1 (why) */
int sld_names_of_id_pt(const SldNames *N, uint64_t id, const double *pt, int *kind, char *why, size_t wn);   /* + FUN_180269310's nearest box centre */
int sld_names_xt_of_face(const SldNames *N, int f);
int sld_names_xt_of_edge(const SldNames *N, int e);   /* SLD-EDGE-a: replayed edge -> the stored XT's EDGE node index, 0 none */
/* SLD-EDGE-a: a stored edge pick (record id + box centre) of part solid S -> the XT EDGE node index, 0 + why */
int sld_edge_of_pick(const McamFile *F, const Solid *S, uint64_t id, const double pt[3], char *why, size_t wn);
/* SS-5: a stored face pick (record id + its stored box centre) of part solid S at its toolpath op -> the XT face ordinal (xt_faces), -1 + why.
   A replayable history: the record's face (sld_names_of_id_pt) and its XT face; a brick (one SldBodyOp, then only toolpath ops) whose records
   are all unnamed (FUN_1802656b0: kind 0x34, no refs): FUN_180269310's rule over every face of the XT - the face whose box centre is nearest */
int sld_face_of_pick(const McamFile *F, const Solid *S, uint64_t id, const double pt[3], char *why, size_t wn);
/* SS-5: the record id naming XT face X of part solid S for a new face pick (a unique name; 0 + why otherwise) and the face's box centre */
uint64_t sld_pick_of_face(const McamFile *F, const Solid *S, int x, double pt[3], char *why, size_t wn);                            /* replayed face -> XT face ordinal, -1 */
int sld_names_face_of_xt(const SldNames *N, int x);
/* sld-xform-edit: a SldBodyOp's body copy (its XT BXT) moved by the row-major 3 x 4 matrix M and written again (FUN_18026ff00); NULL + why */
uint8_t *sld_body_copy_xform(const McamFile *F, const uint8_t *bxt, size_t nb, const double m[12], int pk, const char *key, size_t *on, int *ne, int *nf, char *why, size_t wn);                            /* XT face ordinal -> replayed face, -1 */
int sld_names_center(const SldNames *N, int kind, int i, double c[3]);         /* ps_get_bbox_center's port (ocs_sub_center) */
int sld_names_by_order(const SldNames *N, int f);                               /* 1 when face f's id came from the face list order (a shared name, 7.10) */
#endif
