/* tp_pick.h - the associative point pick of the toolpath commands: point_proc_assoc (mcmill 0x1800722f0) on point_proc_ap (mccore 0x1804eabc0).
 * Shared by the Lathe Cutoff cut point (get_cutoff_boundary 0x180021180) and, later, the Lathe Drill "Drill Point..." pick (FUN_1800295b0, Q-LND4).
 * Spec: ../formats/lathe.md 15.8. */
#ifndef TP_PICK_H
#define TP_PICK_H

/* the AutoCursor snap as the app has it (core_ui geo_snap: its kind, the snapped entity's type / feature) */
typedef struct {
    int gk;            /* core_ui GK_* (GK_POINT, GK_END, GK_INT, GK_ORIGIN, ...) */
    int ent;           /* the snapped entity's index (-1: none) */
    int ent_type;      /* its Ent type (E_POINT, E_LINE, ...) */
    int feat;          /* its feature (a line: 0 = start, 1 = end) */
    double p[3];       /* the snapped position (world) */
} TppSnap;

/* the result: the TP record init_tp_ent writes (kind 1) */
typedef struct {
    char type;         /* TP +0xb0: 'P' a new point entity (create_point_ent), else the aPoint kind ('1' / '2' a line's start / end) */
    int new_point;     /* 1: create_point_ent at p (the TP's source is that new point) */
    int ent;           /* 0: the source entity kept (the snapped one) */
    double t[2];       /* TP +0xb8 / +0xc0: the aPoint's first entity slot t (aPoint +0x30 / +0x38) */
    double p[3];
} TppResult;

/* tp_pt_undefined (mcmill 0x18007ae20, its warning flag 0): kinds I K L O R V (or none) have no TP point of their own */
int tpp_pt_undefined(char kind);
/* the aPoint kind the snap gives (FUN_1804e1bb0, decomp/mccore_autocursor2.c:651-791; dl_search_fast decomp/mastercam_dlsearch.c:826-886) and its
   slot-0 t; 0 = this snap's kind / t are NOT DECODED */
char tpp_ap_kind(const TppSnap *s, double *t);
/* point_proc_assoc with create 1 (param_3) and solids off (param_6 0): 1 = taken (R), 0 = refused (ERR) */
int tpp_assoc(const TppSnap *s, TppResult *r, char *err, int errn);

#endif
