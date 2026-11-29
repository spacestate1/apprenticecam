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
LrTouch *lathe_touch_open(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, char *err, size_t errn);
int lathe_touch_comps(const LrTouch *T);
int lathe_touch_test(LrTouch *T, double x, double y);
void lathe_touch_close(LrTouch *T);

#endif
