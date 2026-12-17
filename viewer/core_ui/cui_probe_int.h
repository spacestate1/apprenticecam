/* cui_probe_int.h - the Probing dialog's model shared by cui_probe.c (open / OK, tree rows, property grid) and cui_probeedit.c (the
   statement commands: insert, delete, rename, clipboard, undo). Not a public interface: the Qt side uses core_ui.h's pd_* only. */
#ifndef CUI_PROBE_INT_H
#define CUI_PROBE_INT_H
#include "core_ui.h"
#include "../probe_data.h"

typedef struct { PrbStatement *s; int depth, sel; } PdRow;      /* sel: the row belongs to the tree's selection */
extern PrbArchive pd_a;                  /* the part's whole probe record (all ops: names and ids are unique over it) */
extern PrbOp *pd_o;                      /* the edited op's program in pd_a */
extern PdRow *pd_rows; extern int pd_nrows;

PrbLine *pdi_line(void);                 /* the op's statement line (its RENCDS line), NULL none */
void pdi_rows_rebuild(void); void pdi_rows_keep(void);             /* after a change of the tree: rows, with the selection kept by statement id */
void pdi_select_id(uint32_t id);         /* only this statement selected */
int pdi_row_of(uint32_t id);             /* tree row of a statement id, -1 */
int pdi_load(uint8_t *body, size_t n, char *err, size_t errn);   /* pd_a / pd_o / rows from a record body (undo) */
int pdi_load_step(void);                 /* prb_op_renishaw_load on the op (handlers, visibility) */

void pdi_prop_name(uint32_t stype, uint32_t pid, char *t, size_t n);   /* the display name; the id without the string table */

/* cui_probesel.c */
void pdi_marks_stale(void);              /* the program changed: the errors / warnings are made again when asked */
void pdi_sel_reset(void); int pdi_sel_step(const char *s, const char *arg);

/* cui_probeedit.c */
unsigned pde_undo_pos(void); void pde_undo_back(unsigned pos);     /* a mark in the undo stack; back to it, without a redo of what was undone */
void pde_reset(void);                    /* dialog opened / closed: undo stack, G-code texts */
void pde_undo_mark(int name_id);         /* before a change: a snapshot on the undo stack (one undo group); NAME_ID: its PP_resResources_EN string */
void pde_undo_drop(void);                /* the change was refused: the last mark removed, its state restored */
int pde_commit(void);                    /* after the statement list changed: the op text's header / G-code sections written anew, rows rebuilt */
void pde_undo_done(void);                /* the change went through: the redo stack emptied */
int pdi_set_position(uint32_t pid, const double w[3]);   /* a world point into position PID of every selected statement ("CAM Position Edit") */
int pdi_set_origin_z(uint32_t pid, const double w[3]);   /* the z of the world point W in each selected statement's coordinate system */
int pdi_set_arc(const double c[3], double r);            /* 0x23 = 2 r, 2 = the centre ("CAM Scalar Edit") */
int pdi_from_selection(void);            /* cui_probepick.c: statements of the drawing's selected points / lines / arcs */
int pde_type_res(uint32_t type);         /* GetNameOfStatementType's string id */
#endif
