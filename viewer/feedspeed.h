/* feedspeed - Mastercam's feed / speed calculation (mccore calc_op_fs, class CFeedCalc) and its material libraries
 * (*.mcam-materials). Every rule and offset: ../formats/feeds_speeds.md. */
#ifndef FEEDSPEED_H
#define FEEDSPEED_H
#include <stddef.h>
#include "mcam_load.h"

typedef struct {                /* struct material (0x3a0 bytes, record body) */
    char name[0xc8];
    int units;                  /* +0xc8: 0 inch (ft/min, in/tooth), 1 / 2 metric (m/min, mm/tooth) */
    double sfm;                 /* +0xd0 base cutting speed */
    double sfm_pct[4];          /* +0xd8 per operation class (GetSFMIndex) */
    double fpt;                 /* +0xf8 base feed per tooth */
    double fpt_pct[26];         /* +0x100 per tool type */
    unsigned char tm_on[6];     /* +0x1d0 cutter materials 1..6 */
    double tm_sfm[6], tm_fpt[6];/* +0x1d8 / +0x208 */
} Material;

typedef struct { char path[1024]; Material *m; int n; } MatLib;
void mat_from_body(Material *m, const uint8_t *body);   /* a material record body (0x3a0 bytes) -> Material */

int matlib_load(const char *path, MatLib *L, char *err, size_t errn);   /* 1 = ok */
void matlib_free(MatLib *L);
const Material *matlib_find(const MatLib *L, const char *name);        /* exact name, NULL if absent */
/* the part's machine material library path ("\Materials\Default.materials-9") -> a file this OS opens: old
   extensions -> .mcam-materials (GetCurVerExtFromPrvVerExt), a leading separator = the shared data folder */
char *matlib_resolve(const char *machine_path, char *out, size_t n);

enum { FS_TOOL = 0, FS_MATERIAL = 1, FS_DEFAULTS = 2, FS_USER = 3 };   /* machine group Feed Calculation */
typedef struct {
    int mode;
    double user_rpm, user_feed, user_plunge, user_retract;              /* FS_USER */
} FsGroup;
typedef struct { int ok; int rpm; double feed, plunge, retract; int wr_rpm, wr_feed, wr_plunge, wr_retract; } FsResult;   /* ok = calc_op_fs's "changed" flag (the part's operation is updated); wr_* = the fields it wrote (0 on a failed step) */
int fs_default_flutes(int tool_type);          /* CheckNumberOfFlutes's default for a tool with no flutes */

int fs_sfm_index(int opcode);                  /* GetSFMIndex: 0 drill, 1 contour, 2 pocket, 3 surface, -1 none */
int fs_op_skipped(int opcode);                 /* calc_op_fs leaves it alone (lathe / old NCI / no tool) */
/* calc_op_fs for one operation. op_rpm / op_feed: the operation's current values (mode From tool keeps them),
   t = its tool (plunge / retract in that mode, geometry otherwise), m = the group's material (FS_MATERIAL), feed_pct /
   speed_pct = the op's material adjustments (0 = none), ccw = counter-clockwise spindle, max_rpm <= 0 = no clamp.
   ok = 1: the calculation went through (apply all four); ok = 0: nothing to update (the steps that ran wrote their fields only in Mastercam's in-memory
   copy, not the part: wr_*). */
FsResult fs_calc(int opcode, int op_rpm, double op_feed, const Tool *t, const FsGroup *g, const Material *m,
                 double feed_pct, double speed_pct, int ccw, long max_rpm);

/* ---- ISCAR HEM (formats/iscar_hem.md; mccore ToolPageHEM, CalcHemFeedSpeed, prm_hem) ---- */
int hem_rec_off(int opcode, uint32_t recn);   /* the record offset of an op's prm_hem (Pocket 0x1480, Facing 0x12c8, Slot 0x12e8, Circle 0x1340,
                                                 2D HST 0x1700; +8 in a 0x2940-byte record), 0 = the op type has none */
int hem_read(const uint8_t *rec, uint32_t n, HemPrm *h);    /* the record's block (opcode at record 0x6c); 0 = none */
void hem_store(uint8_t *blk, const HemPrm *h);              /* the 0x38 bytes (padding +4..+7 zero) */
int hem_override(const HemPrm *h);            /* prm_hem::OverrideFeedsAndSpeeds 0x1806c85b0: ([3] && [2]) || ([0] && [1]) */
int hem_is_blank(const HemPrm *h);            /* InitHemVars' test: all flags 0 and every double |v| < FLT_EPSILON */
void hem_init_vars(HemPrm *h, int metric);    /* ToolPageHEM::InitHemVars 0x18087fee0 (only a blank block) */
/* CalcHemFeedSpeed 0x18087eb40 (export ?CalcHemFeedSpeed@@YAXDNHNNNDNNNAEAN00@Z), exactly */
void hem_calc(int metric, double D, int z, double so, double max_feed, double max_rpm, int rct, double fz, double sfm, double hem_so,
              double *factor, double *feed, double *rpm);
int hem_rpm_int(double rpm);                  /* the engines' (int)(v +- 0.5) of prm +0x28 */
extern const unsigned char HEM_ISCAR_ID[16];  /* tlcore TlManufacturer::s_Iscar (0x1801e5ba0) */
int hem_tool_iscar(const Tool *t);            /* IsHemAvail's tool test: TlToolMill +0x86a && HasManufacturer && ID == s_Iscar */
int hem_tool_rct(const Tool *t);              /* IsRctAvail 0x180880320's tool test */
/* the engines' swap (bnci_pock / bnci_face / bnci_slotmill / bnci_circmill / the 2D HST work items, iscar_hem.md 5): when
   OverrideFeedsAndSpeeds, the op's feed (record 0x378 = op +0x310) := prm +0x20 and its spindle speed (record 0x390 = op +0x328) :=
   (int) round(prm +0x28) while the toolpath and its NCI are made. 1 = swapped */
int hem_swap_record(uint8_t *rec, uint32_t n);
#endif
