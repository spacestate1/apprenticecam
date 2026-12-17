/* probe_moves.h - the Probe op's moves: Renishaw Productivity+ statement toolpaths (IprgStatement::GenerateToolPath, PP_prgProgram)
 * and mcprobe's conversion of them to NCI points (CProbeInterface::make_path / AddToolpathToMastercam). formats/probe_moves.md.
 *
 * Input: an op's statement tree with the property values the generation reads (statement types / property ids as stored,
 * formats/probe.md 3.1.1 - 3.1.2), the probe database tip radii and the op's home point. Output: the NCI moves exactly as mcprobe
 * writes them (G0 / G1, x y z, the "feed" field = mcprobe's move code -2 / 10 / 11 / 12, formats/probe_moves.md 1).
 * Independent of the part reader: viewer/probe_data.h (branch probe-props) fills these structs once it lands. */
#ifndef PROBE_MOVES_H
#define PROBE_MOVES_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* one stored property value (EprpPropDataType dtype: 1 ANGLE, 2 LINEAR, 3 LONG, 4 DOUBLE, 8 POSITION, 9 VECTOR, 10 ENUM, ...) */
typedef struct PmvProp {
    uint32_t id;
    int dtype;
    double num;           /* ANGLE / LINEAR / DOUBLE / FORM / FULL_PRECISION */
    double v[3];          /* POSITION / VECTOR */
    long long ival;       /* LONG / ENUM / DWORD / CATEGORY */
    int hidden;           /* IrenProperty::IsVisible false (stored bit 1 clear; probe.md 3.1.1) - the range checks skip hidden ones */
} PmvProp;

typedef struct PmvStmt {
    uint32_t type;        /* (T + 0x1000) << 16: 0x10010000 Point, 0x12010000 Cycle, ... (formats/probe.md 3.1.1) */
    uint32_t id;          /* statement id (+0x40) */
    PmvProp *props; int nprops;
    struct PmvStmt *kids; int nkids;
} PmvStmt;

typedef struct PmvTip { int id; double radius; } PmvTip;   /* probe database tip: id, IpdbTip::NominalRadius */

typedef struct PmvConfig {
    const PmvTip *tips; int ntips;
    int inch;             /* statement unit mode 2 (EprpUnitMode imperial): FUN_180136b20's overtravel -0.1 / 25.4 */
    int probe_type;       /* the Cycle's probe: IpdbProbe::ProbeType (EpdbProbeType: 1 SCANNING, 2 TOUCH_TRIGGER, 3 STRAIN_GAUGE) =
                             probe DB property 2 (pdb FUN_18002d230 -> FUN_180024830; the samples' "~2n1|k2" = 2); negative =
                             -(number of probes) when the database has several (the Cycle's probe is not resolved: probe_regen.c) */
    const struct PmvSink *sink;   /* NULL = the moves only */
} PmvConfig;

/* what a statement's property reader / GenerateToolPath also does: marks its properties with errors and warnings and writes its computed
   properties (formats/probe_statements.md 8) */
typedef struct PmvSink {
    void *u;
    /* property PROP of statement SID in error (WARNING 1: a warning); MSG = the PP_resResources string id, FMT = its arguments' kinds:
       p property id (int, its name), l length, a angle (double), d int, s text, q property id + " / 2",
       P two property ids ("A + B"), N property id + length ("name (value)"), n int = a resource string's id, S the same appended to the
       finished message after a blank */
    void (*issue)(void *u, uint32_t sid, uint32_t prop, int warning, int32_t msg, const char *fmt, va_list ap);
    void (*value)(void *u, uint32_t sid, uint32_t prop, const double *v, int n);    /* n 1 a number, 3 a position / vector */
} PmvSink;
/* pseudo property ids of PmvSink.value: the Line's +0x98 (probing vector) and [0x71] (depth direction), no properties in Renishaw's */
#define PMV_LINE_VECTOR 0x10098u
#define PMV_LINE_NORMAL 0x10071u

/* toolpath element kinds (the 0x198-byte record +0x104; the ones mcprobe AddToolpathToMastercam turns into NCI) */
enum {
    PMV_POSITION = 1,     /* positioning move (premove in the safety plane)            -> G1 "10" (G0 first when it rises) */
    PMV_SAFETY = 2,       /* rapid to the safety plane: only z                          -> G0 */
    PMV_RETRACT = 3,      /* positioning move to a retract point                        -> like 1 */
    PMV_PROTECTED = 4,    /* protected positioning move                                 -> G1 "11" */
    PMV_KIND5 = 5,        /* NOT DECODED (no statement of the sample ops writes it)     -> G1 "12" */
    PMV_MEASURE = 6,      /* measure move (+0x110 start, +0x128 end, +0x140 touch)      -> G1 "11" */
    PMV_PROTECTED7 = 7,   /* protected move when the statement's +0x2b0 == 1           -> G1 "11" */
    PMV_BACKOFF = 8       /* backoff after a measure move                               -> G1 "11" */
};

typedef struct PmvRec { int kind; uint32_t sid; double xyz[3]; } PmvRec;
typedef struct PmvRecs { PmvRec *r; int n, cap; } PmvRecs;

typedef struct PmvMove { int g; double xyz[3]; double feed; } PmvMove;   /* g 0 / 1; feed = mcprobe's code -2 / 10 / 11 / 12 */

/* IprgStatement::GenerateToolPath (ToolpathUsage = usage; mcprobe passes 2) of ONE statement, without its children: appends its
   move records to out. cycle = the statement's parent Cycle (GetParentStatement), parent = its parent statement (Side / End:
   their Web / Pocket). Returns 0 ok (also: the type writes no moves), -1 NOT DECODED (message in err). */
int pmv_statement_path(const PmvStmt *st, const PmvStmt *parent, const PmvStmt *cycle, const PmvConfig *cfg, int usage,
                       PmvRecs *out, char *err, size_t errn);

/* the class's validator (vtable slot +0x198 family: Point 131ab0, Line 120090, Arc 118590, Plane 12a960, 2D Corner 1051a0, 3D Corner 10d870,
   Web / Pocket 13a660, PCD 125a30): GenerateToolPath's checks, then the safety plane checks FUN_1800517c0, all into cfg->sink.
   Side / End report nothing of their own. 0 ok, -1 NOT DECODED (err) */
int pmv_validate(const PmvStmt *st, const PmvStmt *parent, const PmvStmt *cycle, const PmvConfig *cfg, char *err, size_t errn);

/* make_path (mcprobe 0x18001c400) for one op: the top-level statements, each with GenerateStatementToolpathRecursive (preorder),
   converted by AddToolpathToMastercam; the no-path rapid to home when nothing was written. *mv malloc'd. 0 ok, -1 NOT DECODED. */
int pmv_op_moves(const PmvStmt *top, int ntop, const PmvConfig *cfg, const double home[3], PmvMove **mv, int *nmv,
                 char *err, size_t errn);

/* the same; *nopath (may be NULL) = 1 when nothing was written and the one move is make_path's no-path rapid (1040 / 1041) */
int pmv_op_moves2(const PmvStmt *top, int ntop, const PmvConfig *cfg, const double home[3], PmvMove **mv, int *nmv,
                  int *nopath, char *err, size_t errn);

/* a Plane's normal (+0x428 = prop 0x10) and centre (prop 0x11) as its GenerateToolPath FUN_1801306f0 computes them: 1 set, 0 the Plane
   has an error (no toolpath: Renishaw leaves both as they were), -1 NOT DECODED (err) */
int pmv_plane_geo(const PmvStmt *st, int inch, double n[3], double c[3], char *err, size_t errn);

const PmvProp *pmv_prop(const PmvStmt *st, uint32_t id);

#ifdef __cplusplus
}
#endif
#endif
