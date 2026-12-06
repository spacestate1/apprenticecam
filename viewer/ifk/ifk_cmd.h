/* ifk_cmd.h - mcmsurf mucbMakeIffSiluetBndy (180231800) end to end on the ports of viewer/ifk: the run behind Wireframe > Turn
 * Profile and Silhouette Boundary (formats/interfacial.md 3b, 10, 14; the commands' panels and the part side: core_ui cui_ifk.c).
 * Steps (temp directory files as Mastercam names them): wr_stl -> SILBNDRY.STL (ifk_surfpoly.c), FUN_18022feb0 box,
 * ConvertStlFileToBinIFF -> IFFSILTRIANGLS.TMP, (Turn Profile with dat[0x55]: FUN_1802339f0 -> IFFSILTRISRX.TMP), the kernel through
 * ComputeMC's transform (ifk_mc_transform; ifk_spinsil_run / ifk_silhouette_run) -> IFFSILBNDYS.TMP, CMutlCvrtIffToHbeFile
 * (FUN_18020c4f0: ifk_hbe_records, FUN_18021ff80 ifk_offchk, FUN_18020de20 hbe_filter + CSpinBdryArcFitter) -> HBESILBNDYS.TMP,
 * (dat[0x55]: FUN_1802340e0 -> HBESILBNDYSRX.TMP), FUN_180232540 ifk_hbe_to_chains. */
#ifndef IFK_CMD_H
#define IFK_CMD_H
#include <stdint.h>
#include "../mcam_load.h"
#include "ifk_hbechain.h"
#include "ifk_offchk.h"
#include "ifk_arcfit.h"
#ifdef __cplusplus
extern "C" {
#endif

/* hmmSiluetBndyDat (0x78 bytes; filled by mccad FUN_180072f00 Turn Profile / FUN_1800712f0 Silhouette Boundary) */
typedef struct {
    double filt_tol;     /* +0x00 the HBE filter tolerance */
    double maxang;       /* +0x08 the spline break angle (radians; -1.0 = every line record a curve of its own) */
    double tess_tol;     /* +0x10 wr_stl's tolerance (the kernel gets x 0.5, the converter +0xa0 x 10) */
    double axis[6];      /* +0x18 / +0x30 the two axis points (view coordinates; CSpinBdryArcFitter rewrites them) */
    int lookahead;       /* +0x48 the filter window (short +0x17c) */
    uint8_t profile;     /* +0x4c 0 upper, 1 lower, 2 full */
    uint8_t spin;        /* +0x4d 0 Silhouette, 1 Turn Profile's Interfacial path (2 / 3 / 4: other callers) */
    uint8_t slice;       /* +0x4e */
    uint8_t f4f;         /* +0x4f depth by FUN_18021ef60 (else mucbConstrDepthWcsOrigin) */
    uint8_t arcs;        /* +0x50 the filter's Top-plane arc flag */
    uint8_t f51, f52;
    uint8_t f53;         /* +0x53 Spline fit (Silhouette) / no arc fitter (Turn Profile) */
    uint8_t is3d;        /* +0x54 constr_view_is_3d */
    uint8_t f55;         /* +0x55 the axis transform (FUN_1802339f0 / FUN_1802340e0) */
    uint8_t f56;         /* +0x56 */
    double origin[3];    /* +0x58 the active origin (world) */
    short view;          /* +0x70 GetActiveViewNo(0) */
    uint8_t origin_on;   /* +0x72 ActiveOriginIsOn */
} IfkSilDat;

/* what mucbMakeIffSiluetBndy reads from Mastercam besides dat */
typedef struct {
    const McamFile *F;
    const Surf *const *sel; int nsel;  /* the entities wr_stl walks: selected, not blanked, visible level, in database order */
    int metric;          /* IsMetric (the converter's +0xa0 default, ComputeMC's flag) */
    double systol;       /* mccore ?tol@@3NA */
    double nc_tol;       /* mccore ?nc_tol@@3NA */
    double chord_dev;    /* Mastercam.dll ?curve_chord_dev@@3NA */
    int chain_ignore_depths;
    double depth;        /* FUN_18021ef60(dat) when dat[0x4f], else mucbConstrDepthWcsOrigin() - the caller's */
    uint8_t stock_color; /* mccore ?lathe_cfg_stock_color@@3EA (FUN_18020c830's tp_ent +4) */
    const IfkAfEnv *af;  /* CSpinBdryArcFitter's planes / tolerances (Turn Profile) */
    const char *tmpdir;  /* GetTempDirectory (with the trailing '/') */
    /* FUN_18021ff80's MCCECalcOffset answer (decision N13-1 / IF-2 (b): a substitute); NULL = refused */
    int (*offset_ok)(const IfkPockBound *, void *); void *offset_ctx;
    /* Mastercam.dll's MastercamPlanes as Turn Profile's CSpinBdryArcFitter (DefineNamedView 1800e1fb0) and FUN_18020de20 use
       them (formats/interfacial.md 14.5.2, 14.10); NULL = no plane other than the active WCS / C-plane (the old refusal) */
    int (*planes_list)(void *ctx, IfkAfPlane *out, int max);   /* GetPlanes 1802b7530: the named, shown planes in map order */
    int (*plane_get)(void *ctx, int id, IfkAfPlane *p, double m[9]);   /* GetPlanePtrByID + GetShortViewNo(true) 1803e0b30 (FindView
                                                                     may add a view: AddMCView) and the matrix rows; 0 = no such plane */
    int (*plane_add)(void *ctx, const double m[9], const double o[3]);   /* SearchPlanePtr(Matrix33, P3D) 1803fd370, else
                                                                     Plane(M, P, 0) + MastercamPlanes::Add(plane, false, true): the id, 0 none */
    void (*set_cplane)(void *ctx, int id);                     /* MastercamPlanes::SetActivePlane(0, plane) (origin too) */
    void *plane_ctx;
} IfkCmdEnv;

typedef struct {
    IfkHbeChains ch;     /* every entity FUN_180232540 stored (ch.ents) and the chains it returned */
    int nrec;            /* HBE records written */
    int ncurves;         /* curves in the kernel's file */
    int ndropped;        /* curves FUN_18021ff80 dropped */
    int af_new_plane;    /* planes CSpinBdryArcFitter added (MastercamPlanes::Add) */
    int cplane_set;      /* the active C-plane the run ended with (SetActivePlane(0, ProfileView)); 0 = unchanged. The caller
                            restores the C-plane it had (mucbMakeIffSiluetBndy's ActivePlaneSaveRestore destructor -> Restore) */
} IfkCmdResult;

/* 1 = ran (res->ch may hold nothing), 0 = nothing to run (no facets), < 0 = refused (msg: what is not ported). */
int ifk_silbndy_run(IfkSilDat *dat, const IfkCmdEnv *env, IfkCmdResult *res, char *msg, size_t msgn);
void ifk_cmd_result_free(IfkCmdResult *r);

#ifdef __cplusplus
}
#endif
#endif
