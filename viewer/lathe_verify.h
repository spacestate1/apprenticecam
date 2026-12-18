/* lathe_verify.h - the turning half of the Simulator's Verify: the part of a lathe / mill-turn machine group, its turning operations cut with
 * turnsim.h. No window here (core_ui/cui_verify.c and tools/tests/lathe_verify_cli.c use it). formats/simulator.md 14.
 *
 * Decoded (Mastercam's mcverify.dll): which stock and fixtures there are and what they start from (lathe_simtool.h lst_component, FUN_18000f460),
 * what the part handling records 922 / 923 do to them (FUN_180010900 / FUN_180010af0), when a cut off part goes (FUN_180024f00 and
 * VerificationHelper.cs). The material removal and its tolerances are OURS. */
#ifndef LATHE_VERIFY_H
#define LATHE_VERIFY_H
#include "lathe_simtool.h"
#include "nc_post.h"
#include "turnsim.h"

typedef struct { int op_index; LstTool t; TsPoly *ins, *hold; int nins, nhold; int cutoff; /* a Cutoff op's +0xb80, else -1 */ } LvTool;
typedef struct {                      /* what a cut or a part handling record changes (a snapshot holds one) */
    TurnSim s[2];                     /* the stock of the left / right spindle, at its own place (shifted by pos) */
    double pos[6];                    /* each component's shift along the axis (+0x20 of mcverify's component) */
    int held[2], clamped[2], gone[2]; /* left / right chuck: the stock it holds (+0xc; -1 none), closed (+0x18); a stock thrown out (+0x10) */
    int nwarn;                        /* rapids through material */
    double removed, dropped;          /* the volume cut away / of the parts cut off and gone */
    int kept_loose;                   /* cutoffs whose part stays because no fixture is there to tell which piece goes */
} LvState;
typedef struct {
    const McamFile *f;
    int metric, has[6];
    double M[9], o[3];                /* the frame everything is cut in (the machine group's stock plane): rows = its axes, origin in the world */
    double tol, eps;                  /* chords; a cut thinner than this is no cut (ours) */
    LstPoly poly[6];                  /* the components' outlines: 0 / 1 stock, 2 / 3 chuck, 4 tailstock, 5 steady rest */
    TurnSim fix[4];                   /* 2..5 as solids of revolution (drawing) */
    double vol0; LvState st, start;
    LvTool *tl; int ntl;
    int box_stock;                    /* 1 = no stock in the machine group: a cylinder around the toolpaths */
    char comp_err[400];               /* components that are defined but cannot be read */
} LVf;

int lv_is_lathe(int opcode);          /* mccore op_is_lathe 0x1800c6060 */
int lv_part_op(int opcode);           /* 232 .. 236: the mill-turn part handling ops (records 922 .. 926): steps without a cut */
/* why op I's motions cannot be turned here (NULL = they can); M / N / FR the motions (nc_motions_fr) */
const char *lv_unsup(const McamFile *f, const NcMotion *m, int n, const NcFrame *fr, int i);
/* the simulation of motions M (those of turning ops are cut), started from what op FIRST sees; GID = its machine group (0 = from its record).
   NULL = no memory */
LVf *lv_open(const McamFile *f, int first, int gid, const NcMotion *m, int n, const NcFrame *fr);
void lv_free(LVf *v);
enum { LV_RAPID = 1, LV_HOLDER = 8 }; /* = VFE_FLUTE / VFE_HOLDER */
/* motion M[I] of N. CHECK: the LV_* to look at; KEY the cut's colour key, HITKEY the one of what a colliding holder takes away. Returns the LV_* found */
int lv_apply(LVf *v, const NcMotion *m, int n, const NcFrame *fr, int i, int check, int key, int hitkey);
void lv_state_copy(LvState *to, const LvState *from);   /* TO is overwritten, not freed */
void lv_state_free(LvState *s);
void lv_state_set(LVf *v, const LvState *s);
double lv_removed(const LVf *v);
int lv_box(const LVf *v, double box[6]);                /* the stock's world box at the start; 0 = none */
/* drawing: 9 floats per vertex appended to OUT (as tsim_mesh). FIXRGB: chuck, tailstock, steady rest */
void lv_mesh(const LVf *v, const float *keyrgb, int nkey, const float stockrgb[3], float **out, int *nv, size_t *cap);
void lv_mesh_fix(const LVf *v, const float fixrgb[3][3], float **out, int *nv, size_t *cap);
void lv_mesh_tool(const LVf *v, const NcMotion *m, const NcFrame *fr, const float insrgb[3], const float holdrgb[3], float **out, int *nv, size_t *cap);
void lv_tris(const LVf *v, double **out, int *nt, size_t *cap);   /* the stock as it is now, as closed triangle meshes */
int lv_key_at(const LVf *v, const double p[3]);   /* the cut key of the stock's face nearest to the world point P (-1 = the stock's own) */
int lv_lathe_group(const McamFile *f, int gid);   /* machine group GID is a lathe (1) or mill-turn (6) one */
const LvTool *lv_tool_at(const LVf *v, int op_index);
#endif
