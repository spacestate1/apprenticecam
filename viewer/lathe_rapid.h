/* lathe_rapid.h - Mastercam 2017 lathe start / end-of-operation rapids with components (chuck / stock) defined: mclathe.dll
 * TOOLPATHOPCLASS (TpOpClass.cpp: CalcRapidPts, CalcRapidPtsOdId, QuickTestRapidMoveOdId, CheckRapidMove, CheckMoveNoCut, GetYCoord,
 * BreakRapidMove, CalcHomePosPts, WriteHomePosPts, GetClearInitPoint, ...), CLNciFmt (LatheNci.cpp: init_prev_lathe_prms, lwr_tc,
 * add_rapid_from_prev_pt, add_rapid_pts, GetPlungeDirection), SendLToolHome (RapidPt.cpp) and the component boundaries
 * (LATHEPROJECTCLASS::GetPrvOpBdrys / GetComponentsFromDb). The polygons are lathe_bdry.c's (BOUNDARYCLASS), the tool's outline
 * lathe_toolgeo.c's (LATHETOOLCLASS::MakeGeo / DefineToolBoundary).
 * Spec: ../formats/lathe_nci_records.md 4.7 / 4.8 (every rule cites its function + address). */
#ifndef LATHE_RAPID_H
#define LATHE_RAPID_H
#include <stddef.h>
#include "mcam_load.h"
#include "lathe_finish.h"

/* the start / end moves of the stored lathe op FO (record REC = its entity, N bytes) around the cut moves *M / *NM the op's
   generator made (contour frame x = Z, y = X): the moves add_rapid_from_prev_pt writes before the first move and SendLToolHome
   after the last. On success *M / *NM are replaced (the leading / trailing rapids added) and 1 is returned, ERR = "" or why the
   end-of-operation moves were left out (the start ones made); 0 = refused (ERR: what is NOT DECODED / NOT PORTED), the moves are
   left as they were. */
int lathe_rapid_apply(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn);
/* ToolTouchesComponent for the groove (lathe_groove.c): open (NULL = err), comps = ComponentsDefined, test(x, y) = -2 none / the component
   polygon the tool touches at the view point (x, y) / -3 refused (a polygon routine NOT PORTED) */
typedef struct LrTouch LrTouch;
/* FO NULL: a new op, after every stored op; WANT_TOOL 0: the component polygons only (no tool outline: lathe_touch_test not usable) */
LrTouch *lathe_touch_open(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, int want_tool, char *err, size_t errn);
int lathe_touch_comps(const LrTouch *T);
/* the BOUNDARYCLASS holding the components the op sees (GetPrvOpBdrys: polygons 0 .. 11 raw, 0x1b .. 0x26 in world units) / the active group */
struct LbClass;
struct LbClass *lathe_touch_bdry(LrTouch *T);
int32_t lathe_touch_group(const LrTouch *T);
/* add_rapid_pts' CalcRapidPts (view points, WCS origin handled): the count 0 / 1 / 2 of O, -1 = none clear (FUN_1801147c0), -3 = refused (ERR) */
/* check_backoff_collision 0x1801ce1e0's component test (P groove frame, ANG the groove angle in degrees, D the backoff): 1 = clear;
   CheckGrooveBackoffMove 0x1801cbde0 (view point): 1 = clear */
int lathe_touch_backoff_clear(LrTouch *T, double px, double py, double ang, double d);
int lathe_touch_backoff_move_clear(LrTouch *T, double x, double y);
int lathe_touch_rapid_pts(LrTouch *T, double fx, double fy, double tx, double ty, double o[2][2], char *err, size_t errn);
int lathe_touch_test(LrTouch *T, double x, double y);
void lathe_touch_close(LrTouch *T);

#endif
