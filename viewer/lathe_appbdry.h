/* lathe_appbdry.h - Mastercam 2017 mclathe.dll CAppBdry (EEBoundary.cpp) for the groove types: GrvOuterBdryCtour 0x180036090 ->
 * CAppBdry::OpOuterBdryCtour 0x180037a50 (InitVars 0x1800366c0, FindOuterBdry, MakeOuterBdryCtour, SetGrvLeadInOutLines 0x180039200) and the
 * consumer CLChainAndCtour::AdjustCtourRec 0x180010bd0 (its bdry* lead lines through AddLineToCtourRec 0x1800106a0). The stock contour a
 * Lathe Groove takes from the op's stock polygon when "Use stock for outer boundary" (op +0xb68) is on.
 * Spec: ../formats/lathe_groove_bdry.md (the groove branches) and ../formats/lathe_rough_rest.md 13 (the shared code). Pure: the polygons
 * come in a lathe_bdry.c class (BOUNDARYCLASS) the caller loaded (GetPrvOpBdrys). */
#ifndef LATHE_APPBDRY_H
#define LATHE_APPBDRY_H
#include <stddef.h>
#include <stdint.h>
#include "lathe_bdry.h"
#include "lathe_toolcomp.h"

typedef struct {
    LbClass *bc;            /* the class with the component polygons (0x1b .. 0x1e = the stocks in world units) */
    uint8_t *op;            /* the op (ent + 0x68), the bnci's working copy: op +0xb58 / +0xb60 are written back as OpOuterBdryCtour does */
    int spindle;            /* OpActiveSpindle(NULL) != 0 */
    int top;                /* is_turret_top(LATHETOOLCLASS::ActiveTurret) */
    int orient;             /* LATHETOOLCLASS::Orient(0, 1, 0) */
    int od_tool;            /* LATHETOOLCLASS::ODTool(1) (InitVars' odOp for the groove types) */
    double org[2];          /* world_to_view(op +0x720, op +0x6d2): the WCS origin in the view (RemoveWCSOriginFromPt / AddWCSOriginToPt) */
    double tol;             /* tol_exref */
} LabIn;

/* the bdry* globals SetGrvLeadInOutLines leaves for AdjustCtourRec (-1 / 0 = none) */
typedef struct { double entry_ang, entry_len, exit_ang, exit_len; } LabLines;

/* GrvOuterBdryCtour(op id, op, op +0x1468, op +0x11e0, NULL, 0, &n, this+0x40c8, this+0x40c9) for the single-chain groove (opcode 0x44,
   op +0x11d8 != 4) on PART (the chain contour as build_lctour makes it, view frame, records 1 .. n).
   1: *OUT = the stock contour (records 1 .. n, view frame), *ENTRY_OK / *EXIT_OK = AngleValid(entryAngle / exitAngle), *LN = the lead lines,
      op +0xb58 / +0xb60 written; 0: NULL (InitVars / FindOuterBdry failed - Mastercam goes on without the stock: op +0xb68 := 0), *LN = none;
   -1: refused (ERR: a branch NOT DECODED / NOT PORTED) */
int lab_grv_outer_bdry(const LabIn *in, const LtcCt *part, LtcCt *out, int *entry_ok, int *exit_ok, LabLines *ln, char *err, size_t errn);
/* OuterBdryCtour 0x1800381a0 for Lathe Rough (opcode 0x3c, op +0xb68, no chained stock): PART = the chain contour with the lead block's extensions
   (InitVars' own build_lctour). Returns as lab_grv_outer_bdry (0 = NULL: Mastercam goes on without a stock contour) */
int lab_rough_outer_bdry(const LabIn *in, const LtcCt *part, LtcCt *out, LabLines *ln, char *err, size_t errn);
/* CLChainAndCtour::AdjustCtourRec 0x180010bd0 with op +0x888's extensions off (the groove's four flags op +0x14b0 / +0x14f8 / +0x1550 /
   +0x1598 clear): the bdry* entry / exit lines added to the part contour (AddLineToCtourRec 0x1800106a0) */
void lab_adjust_ctour_rec(LtcCt *part, const LabLines *ln, double tol);
/* the same with the op's lead block (op + LEAD: lead in, + 0xa0: lead out): the extensions / shortenings (+0x48 / +0x40) and added lines (+0x90 / +0x80 /
   +0x88) of the contour; SIDE = the compensation side 0 / 1; LN = the bdry lines or NULL */
void lab_adjust_ctour_ee(LtcCt *part, const uint8_t *op, uint32_t lead, int side, const LabLines *ln, double tol);
#endif
