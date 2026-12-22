/* lathe_simtool.h - what the Simulator's Verify needs of a lathe op: its tool's outline as polygons and the lathe components (stock, chucks,
 * tailstock, steady rest) it starts from. The shapes are Mastercam's (lathe_toolgeo.h ltg_make, LtgIn.more; ls_from_lbdry); cutting the
 * arcs into chords and joining the entities to closed polygons is ours. */
#ifndef LATHE_SIMTOOL_H
#define LATHE_SIMTOOL_H
#include "mcam_load.h"
#include "lathe_stock.h"

typedef struct { double (*p)[2]; int n; } LstPoly;        /* closed, about the programmed point, x = lathe Z, y = lathe X, part units */
typedef struct {
    LstPoly insert, holder;                 /* holder.n 0 = none */
    int type;                               /* LATHETOOLCLASS::ToolType: 0 turning, 1 threading, 2 grooving, 3 boring, 4 drilling */
    int slot, num; char name[124];
    char err[256], holder_err[256];         /* why there is no insert outline / no holder outline */
    int have_cls; uint8_t hld_trim; uint8_t cls[0xa48];   /* the tool classes after MakeGeo as a body (lathe_toolgeo.h LtgTool.cls) */
} LstTool;
/* the outline of the op's tool (REC = the OP_ID record, N bytes; its tool slot op +0x544). 1 = there is an insert outline */
int lst_tool(const McamFile *f, const uint8_t *rec, uint32_t n, LstTool *t);
/* the same for a LATHETOOL body instead of the op's own (tests) */
int lst_tool_body(const McamFile *f, const uint8_t *rec, uint32_t n, const uint8_t *body, uint32_t body_n, LstTool *t);
void lst_free(LstTool *t);

/* LATHEPROJECTCLASS::GetPrvOpBdrys(op) 0x18010dc40 -> GetPrvOpBdrysOpIdn 0x18010deb0 -> GetComponentsFromDb 0x18010d120 for the op's own
   machine group: component COMP (0 left stock, 1 right stock, 2 left chuck, 3 right chuck, 4 tailstock, 5 steady rest) as the op sees it.
   *SRC = the op id it comes from (0x7fffffff the machine group). 1 = B set (free with ls_free); 0 = not defined (ERR empty) or refused */
int lst_component(const McamFile *f, int op_id, int comp, double tol, LsBdry *b, int *src, char *err, size_t errn);
/* the same for the op f->ops[AT]; GID = its machine group (0 = from its record; a milling op made in the session has none) */
int lst_component_at(const McamFile *f, int at, int32_t gid, int comp, double tol, LsBdry *b, int *src, char *err, size_t errn);
/* a boundary / entity list as a closed polygon, arcs in chords of at most TOL */
int lst_bdry_poly(const LsBdry *b, double tol, LstPoly *o);
#endif
