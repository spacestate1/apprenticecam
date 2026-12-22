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

/* ---- the questions Mastercam asks while a lathe toolpath is made (formats/lathe_nci_records.md 4.10)
 * LATHE_ASK_COLLISION: TOOLPATHOPCLASS::PostToolCrashPrompt 0x1801ddd60 -> FUN_18000b8e0, dialog 2450 "Tool Collision": a move runs the tool into a
 *   component. OK (1) goes on, Cancel / Esc (0) stops the toolpath. Asked for every such move.
 * LATHE_ASK_WARNING: PostToolCrashWarning 0x1801ddee0 (post_warning): the stock of the other spindle - only told, the toolpath stops
 * LATHE_ASK_CLEARANCE: FUN_18000b3c0, dialog 2449 "Tool Clearance Violation": no rapid from FROM to TO clears the parts. Select New Point
 *   (LATHE_ASK_SELECT, PICK = the point picked with the prompt 705 "Select new rapid position"), Ignore Warning, Quit Toolpath / Esc. A pick given
 *   up (LATHE_ASK_SELECT_NONE) ends the question
 * LATHE_ASK_NOTE: post_warning 4735 (SendLToolHome after Ignore Warning): only told
 * Without a front end (NULL) the answers are the ones Mastercam's own testing system gives: a collision goes on (FUN_18000b8e0's "ToolCollision"
 * switch returns 1), a clearance violation quits (FUN_18000b3c0 logs "Tool Clearance Violation Encountered." and returns 0x52c). */
enum { LATHE_ASK_COLLISION = 1, LATHE_ASK_WARNING, LATHE_ASK_CLEARANCE, LATHE_ASK_NOTE };
enum { LATHE_ASK_SELECT = 0x464, LATHE_ASK_IGNORE = 0x4c8, LATHE_ASK_QUIT = 0x52c, LATHE_ASK_SELECT_NONE = -0x464 };
typedef struct LatheAsk {
    int kind;
    const char *caption, *text;
    double from[2], to[2];              /* the move, world X / Y (x = lathe Z, y = lathe X) */
    double pick[2];                     /* LATHE_ASK_SELECT's answer */
    const double (*seg)[4]; int nseg;   /* the tool's outline at both points and what it sweeps (a collision), world lines */
} LatheAsk;
extern int (*lathe_ask_fn)(LatheAsk *q);
/* mclathe's quitLToolpath: the last generation on this thread was stopped by such an answer (0 = no); cam_generate clears it */
extern __thread int lathe_quit;

/* the start / end moves of the stored lathe op FO (record REC = its entity, N bytes) around the cut moves *M / *NM the op's
   generator made (contour frame x = Z, y = X): the moves add_rapid_from_prev_pt writes before the first move and SendLToolHome
   after the last. On success *M / *NM are replaced (the leading / trailing rapids added) and 1 is returned, ERR = "" or why the
   end-of-operation moves were left out (the start ones made); 0 = refused (ERR: what is NOT DECODED / NOT PORTED), the moves are
   left as they were. */
int lathe_rapid_apply(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn);
/* FixClearanceCFlags 0x180209bf0 on a just-made lathe op's moves (lathe_rapid_apply runs it before its clearance pass; the callers when it
   fails, so every made lathe op has it once) */
void lathe_fix_clearance_cflags(LfinMove *m, int nm, int opcode);
/* the home position as the lathe 1002 carries it (+0x70): CLNciFmt::get_lhome_pos_nci 0x1800bf4d0 of op OP (the entity record + 0x68) in machine group
   GRP; 0 = refused (ERR: op +0x868 = 2, the tool's home, is not ported) */
int lr_home_nci(const McamFile *f, int32_t grp, const uint8_t *op, double out[3], char *err, size_t errn);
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
/* CLNciFmt::add_rapid_pts whole, with its question: the G0 points O (up to 3, all flag 0x200) -> their count; *PICKED = 1 when the last one is a
   point the user picked (+0x293e = 1: enter_contour goes on with a feed move); *TX / *TY may be replaced (FUN_1801147c0 writes the failing corner there
   after a pick that does not clear either); -3 = refused (ERR), -4 = Quit Toolpath (lathe_quit set) */
int lathe_touch_rapid_pts(LrTouch *T, double fx, double fy, double *tx, double *ty, double o[3][2], int *picked, char *err, size_t errn);
int lathe_touch_test(LrTouch *T, double x, double y);
void lathe_touch_cut(void *T, const LfinMove *mv, int have_prev, double px, double py);   /* W.cut / LgrIn.cut / LroIn.cut */
/* the moves *M (NCI frame, NM) cut from the components T holds, as the NCI writer does record by record: 1, 0 = a polygon routine or the tool plane NOT PORTED (ERR) */
int lathe_touch_replay(LrTouch *T, const uint8_t *rec, const LfinMove *m, int nm, char *err, size_t errn);
void lathe_touch_close(LrTouch *T);

/* set by lathe_rapid_apply: the start question of a Finish with entry points was answered with another point for the first one (lathe_rapid.c
   first_after_question); the caller clears it */
extern __thread int lathe_entry_moved; extern __thread double lathe_entry_pt[2];

/* AdjustLatheClearanceMoves 0x180208b90 (Backplot, the post; not Verify): the approach / retract rapids of the ops SEL (per F->ops entry: selected; unposted ones are
   left out here) made again for the tool changes of that selection, in the ops' own NCI. DIRTY (op +0x94): left alone and not looked at. In op order:
   GET 1 = an op computed here, its moves (NCI frame, malloc'd) in *M; 0 = its stored section is read; -1 = refused (ERR). PUT: the new moves (LfinMove.src = the
   old one's number, 0 = added) or, for a stored op, its new section NS (malloc'd, the taker's; NULL = unchanged) - both must be visible in F for the ops after
   it. FAILED: why the op was left as it was. Returns the count done */
typedef struct LatheClrIo {
    void *ctx;
    int (*get)(struct LatheClrIo *io, int index, LfinMove **m, int *nm, char *err, size_t errn);
    void (*put)(struct LatheClrIo *io, int index, const LfinMove *m, int nm, uint8_t *ns, size_t nsn);
    void (*failed)(struct LatheClrIo *io, int index, const char *why);
} LatheClrIo;
int lathe_clearance_ops(const McamFile *f, const unsigned char *sel, const unsigned char *dirty, LatheClrIo *io);
extern int lathe_clearance_at_gen;      /* 1 (cam_cli): the pass also after a generation, on the ops the part stores as selected; the app: 0 */

#endif
