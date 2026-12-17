/* probe_data.h - the Probe op's stored Renishaw Productivity+ program (opcode 150; formats/probe.md 3.1 - 3.1.2, 14).
 *
 * A part keeps every Probe op's program in ONE record, PROBE_DATA_ID = ASSOC (0x4000) subtype 34, body at ent +0x68: the archive of
 * CProbeInterface::Serialize (mcprobe.dll 0x180017fe0, SaveOpToArchive 0x180017bc0):
 *   u32 count; count x { u32 op_id; u32 byte_len; byte_len bytes = the op's text, UTF-16LE, CRLF lines (IprgProgram::SaveOperation,
 *   PP_prgProgram FUN_1800b2430 -> FUN_1800b0100) }; u32 db_len; db_len bytes = the probe database text (.RenPD); the rest (none stored).
 * The op text: "v%d %X %X %X %X" (FUN_1800b0100), "0", "", then "RENCDS;1;<n>;..." lines = the statements, zlib-compressed and written
 * in 5-bit symbols A-Z0-5 (CppuCompressor, FUN_180214470 / FUN_180214780 read, FUN_180234490 / FUN_1802141d0 write), plus clear-text
 * lines (G-Code Block text between RENGCODE_START<id> / RENGCODE_END).
 * The statement text (UTF-16LE inside RENCDS): per statement a header line (FUN_18004b890 writes, FUN_180052f50 reads) and its
 * property line (IrenPropertyCollection::SaveToStream, PP_prpPropCollection FUN_18004e810), then its children, depth first.
 *
 * Strings in this API are UTF-8 (converted from / back to UTF-16LE losslessly). Every parse keeps what the writer needs to rebuild
 * the stored bytes exactly; prb_archive_build() rebuilds the record body from the tree.
 *
 * Names: the statement type names and property names are Renishaw's PP_resResources_EN strings; they are not compiled in (the
 * property table here holds ids / data types / name resource ids only). prb_names_load() reads them at run time from a local
 * "id<TAB>text" file (tools/pe_strings.py of the user's own PP_resResources_EN.dll; default $PROBE_STRINGS, then
 * ~/mastercam-re/work/probe/res/ppres_en_strings.tsv); without it names are NULL and callers show the ids. */
#ifndef PROBE_DATA_H
#define PROBE_DATA_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* EprpPropDataType (PP_prpPropCollection type library) */
enum {
    PRB_DT_NONE = 0, PRB_DT_ANGLE = 1, PRB_DT_LINEAR = 2, PRB_DT_LONG = 3, PRB_DT_DOUBLE = 4, PRB_DT_STRING_ANSI = 5,
    PRB_DT_MULTI_STRING_UNICODE = 6, PRB_DT_TOLERANCE = 7, PRB_DT_POSITION = 8, PRB_DT_VECTOR = 9, PRB_DT_ENUM = 10, PRB_DT_DATE = 11,
    PRB_DT_FORM = 12, PRB_DT_STATEMENT = 13, PRB_DT_FULL_PRECISION = 14, PRB_DT_STRING_UNICODE = 15, PRB_DT_DWORD = 16,
    PRB_DT_SCAN_PATH_LIST = 17, PRB_DT_CATEGORY = 18, PRB_DT_POINTS_LIST = 19
};
/* EprpUnitMode (typelib): a statement's property collection unit mode = the header's leading %X (GetUnitMode, slot 31) */
enum { PRB_UNITMODE_NONE = 0, PRB_UNITMODE_METRIC = 1, PRB_UNITMODE_IMPERIAL = 2 };
/* the unit of a property value (prb_prop_unit; formats/probe.md 3.1.2): LENGTH = mm when the statement's unit mode is METRIC,
   inch when IMPERIAL (PP_prpPropCollection FUN_18004be20 converts these by 25.4); ANGLE_DEG = not converted, degrees (measured:
   a stored Circle End Angle 180) */
enum { PRB_UNIT_NONE = 0, PRB_UNIT_LENGTH = 1, PRB_UNIT_ANGLE_DEG = 2, PRB_UNIT_NOT_DECODED = 3 };
/* EprpToleranceType (typelib) = a TOLERANCE value's kind */
enum { PRB_TOL_NONE = 0, PRB_TOL_LINEAR = 1, PRB_TOL_ANGULAR = 2, PRB_TOL_RECTANGULAR = 3, PRB_TOL_GDT_LINEAR = 4,
       PRB_TOL_GDT_RECTANGULAR = 5 };

/* one tolerance element. Kinds 1 / 2 / 3 hold SprpLinearTolInfo elements (FUN_18003e280 "%X¬%X¬%lg¬%lg¬%lg"), kinds 4 / 5
   SprpGDTInfo elements (FUN_18003de70 "%X¬%g" + up to three "¬" datum strings); kind 3 / 5 = X, Y, Z */
typedef struct PrbTolElem {
    int gdt;                    /* 0 linear (SprpLinearTolInfo), 1 GD&T (SprpGDTInfo) */
    /* linear */
    int active;                 /* flag 1 (bActive; GD&T: gflags & 1) */
    int absolute_bounds;        /* flag 2 (bAbsoluteBounds) */
    uint32_t edit;              /* nEditFlags: EprpLTVEditOptions (1 nominal, 2 upper, 4 lower) / EprpGDTEditOptions (GD&T) */
    double nominal, upper, lower;
    /* GD&T: word = mat_mod << 24 | edit << 16 | gdt_type << 8 | gflags */
    uint32_t gflags;            /* 1 bActive, 2 bRadial, 4 / 8 / 0x10 bDatum1..3Active, 0x20 / 0x40 / 0x80 datum string 1..3 present */
    int gdt_type;               /* EprpGDTType (1 true position .. 13 cylindricity) */
    int mat_mod;                /* EprpGDTMatMod (0 none, 1 MMC, 2 LMC, 3 RFS) */
    double value;               /* dbToleranceValue */
    char *datum[3];             /* bstrDatumPlane1..3 or NULL */
    char *raw;                  /* the element as stored */
} PrbTolElem;

typedef struct PrbTolerance {
    uint32_t hdr;               /* "%X": kind | 0x100 (bMarkAsDefault) | 0x200 (bMarkAsNone) */
    int kind;                   /* PRB_TOL_* */
    int nelem;                  /* 0, 1 or 3 */
    PrbTolElem elem[3];
    char *rest;                 /* '#'-separated text after the elements as stored ("" when none), NULL = nothing */
} PrbTolerance;

/* one property token "~" %x id, chr('g' + bits), ["%X|" edit flags], type char, value (FUN_18004e810) */
typedef struct PrbProp {
    uint32_t id;
    int bits;                   /* 1 IsVisible, 2 IsReadOnly (saved read-only state), 4 edit flags saved */
    uint32_t edit;              /* GetEditFlags when bits & 4 */
    int type;                   /* PRB_DT_* (stored type char) */
    char *raw;                  /* the value as stored (escapes kept) */
    /* decoded value (by type) */
    double num;                 /* ANGLE / LINEAR / DOUBLE / FORM / FULL_PRECISION */
    double v[3];                /* POSITION / VECTOR */
    int64_t ival;               /* LONG (decimal), ENUM / CATEGORY / DWORD (as stored: ENUM hex) - see prb_prop_value */
    char *str;                  /* string types, escapes undone; NULL otherwise */
    PrbTolerance *tol;          /* TOLERANCE */
    /* from the statement class's registration (PP_prgProgram vtable slot 16; probe_props table) */
    int registered;             /* 1 = the class registers this id (parent / name_id / reg_type valid) */
    uint32_t parent;            /* parent property id (0xfffffffe = top level, E_PROP_ID_TOP_LEVEL) */
    int32_t name_id;            /* PP_resResources_EN string id of the name, -1 unknown */
    int reg_type;               /* data type the class registers (== type in all stored ops) */
} PrbProp;

typedef struct PrbStatement {
    uint32_t unit_mode;         /* header leading %X = the property collection's GetUnitMode (PRB_UNITMODE_*) */
    uint32_t type;              /* (T + 0x1000) << 16, T = the header's 3 hex digits */
    uint32_t id;                /* +0x40 statement id */
    int has_x48;                /* header form "F%03X%05X%X" (+0x48 set) */
    uint32_t x48;               /* +0x48 (meaning NOT DECODED) */
    char *name;                 /* +0x1b8 (empty for If / Then / Else / ElseIf / For / Goto and types 0x120c0000 / 0x120d0000) */
    uint32_t *extra; int nextra;/* " %X" values of +0x70 (none stored) */
    char *props_line;           /* the property line as stored */
    PrbProp *props; int nprops;
    struct PrbStatement *kids; int nkids;   /* children (the header's %d = child list count, FUN_1800d0480(+0xf8)) */
    int gcode;                  /* a G-Code Block (0x12050000, CprgGCodeBlock FUN_1801deaa0): header only, its text in the op's clear lines */
    char *gcode_text;           /* ... that text (lines joined with CRLF), NULL = none / not read */
} PrbStatement;

typedef struct PrbLine {
    char *text;                 /* the line as stored (a RENCDS line: the encoded line) */
    int rencds;                 /* 1 = "RENCDS;1;" line */
    char *plain;                /* RENCDS: the decoded statement text (UTF-8, CRLF kept) */
    PrbStatement *top; int ntop;/* RENCDS: its top-level statements */
    char *tail;                 /* RENCDS: decoded text after the last statement (kept for the rebuild; "" in all stored ops) */
} PrbLine;

typedef struct PrbOp {
    int32_t op_id;              /* the Mastercam op id (SProbeOpHeader) */
    uint8_t *bytes; uint32_t nbytes;   /* the op text as stored (UTF-16LE) */
    int version;                /* "v%d": 25 in the stored X9 parts (this PP_prgProgram writes 26) */
    uint32_t vfield[4];         /* the 4 "%X" after it: [0] = number of top-level statements of the op (SaveOperation FUN_1800b2430),
                                   [1] 0, [2] = program +0x22c, [3] 2 (FUN_1800b0100) */
    int nvfield;
    PrbLine *lines; int nlines; /* CRLF-separated; a trailing CRLF gives a last empty line */
} PrbOp;

typedef struct PrbArchive {
    PrbOp *ops; int nops;
    uint8_t *db; uint32_t ndb;  /* the probe database text (8-bit, as stored) */
    uint8_t *rest; uint32_t nrest;
} PrbArchive;

/* ---- archive ---- */
/* parse a PROBE_DATA record body (ent + 0x68 .. end). 0 = ok, else -1 with a message in err */
int prb_archive_parse(const uint8_t *body, size_t n, PrbArchive *out, char *err, size_t errn);
/* rebuild the body from the tree: op texts from their lines (RENCDS lines re-encoded from the statements), then db / rest.
   Returns a malloc'd buffer (length in *n) */
uint8_t *prb_archive_build(const PrbArchive *a, size_t *n);
void prb_archive_free(PrbArchive *a);
const PrbOp *prb_archive_op(const PrbArchive *a, int32_t op_id);

/* ---- RENCDS ---- */
/* the line's bytes (FiveBitUnEncode, FUN_180214470) inflated (FUN_180234090); malloc'd UTF-16LE bytes, NULL when refused */
uint8_t *prb_rencds_decode(const char *line, size_t *n);
/* bytes -> "RENCDS;1;<n>;..." (deflate level -1 / window 15 / memLevel 8 / strategy 0 = FUN_180234490, then FUN_1802141d0) */
char *prb_rencds_encode(const uint8_t *bytes, size_t n);

/* ---- statement text (UTF-8, CRLF lines) ---- */
int prb_statements_parse(const char *text, PrbStatement **top, int *ntop, char *err, size_t errn);
char *prb_statements_build(const PrbStatement *top, int ntop);   /* malloc'd */
void prb_statements_free(PrbStatement *top, int ntop);
/* first statement of an op line list / tree walk helpers */
int prb_statement_count(const PrbStatement *top, int ntop);         /* all, children included */

/* ---- property lines ---- */
int prb_props_parse(const char *line, PrbProp **props, int *nprops, char *err, size_t errn);
char *prb_props_build(const PrbProp *props, int nprops);            /* malloc'd */
void prb_props_free(PrbProp *props, int nprops);
/* FUN_18001ad20: "%.*f", trailing '0's and a bare '.' removed */
void prb_number(char *buf, size_t n, double v, int prec);

/* ---- TOLERANCE values ---- */
int prb_tolerance_parse(const char *value, PrbTolerance *t);        /* 0 ok */
char *prb_tolerance_build(const PrbTolerance *t);                   /* malloc'd */
void prb_tolerance_free(PrbTolerance *t);

/* ---- names / table ---- */
const char *prb_dtype_name(int dtype);                  /* "LINEAR" ... (typelib enum names without E_PROP_DT_) */
const char *prb_type_key(uint32_t type);                /* the statement type's base name ("Cycle", "Point", ...; FUN_1800bf210), NULL unknown */
const char *prb_type_class(uint32_t type);              /* RTTI class of the type's statement object ("CprgMeasuredPoint"), NULL unknown */
/* the class's registration of property pid: 1 found (parent / name id / data type set), 0 not registered by the class */
int prb_prop_reg(uint32_t stype, uint32_t pid, uint32_t *parent, int32_t *name_id, int *dtype);
/* the class's K-th registered property in registration order (= IrenPropertyCollection's child order, the order the property grid
   lists: PP_prpPropCollection FUN_180007250 walks GetNextChildProperty). 1 found */
int prb_prop_reg_item(uint32_t stype, int k, uint32_t *pid, uint32_t *parent, int32_t *name_id, int *dtype);
/* the unit of a property value (PRB_UNIT_*): LINEAR / POSITION and linear tolerances = length in the statement's unit mode
   (mm when METRIC), ANGLE = degrees; formats/probe.md 3.1.2 */
int prb_prop_unit(const PrbProp *p);
int prb_type_prop_unit(uint32_t stype, const PrbProp *p);           /* the same with the statement type (some properties never convert) */
/* the enum items a class gives property pid (AddEnumItem, slot 51, through the enum-item helpers; formats/probe.md 3.1.2):
   count, the k-th (value, name resource id), the name id of a value (-1 not found) */
int prb_enum_count(uint32_t stype, uint32_t pid);
int prb_enum_item(uint32_t stype, uint32_t pid, int k, int32_t *value, int32_t *name_id);
int32_t prb_enum_name_id(uint32_t stype, uint32_t pid, int32_t value);
int prb_names_load(const char *path);                   /* NULL = default path; returns the number of strings, -1 none */
const char *prb_res_string(int32_t id);                 /* a loaded PP_resResources_EN string, NULL without */
const char *prb_prop_name(uint32_t stype, uint32_t pid);/* the property's name string (loaded), NULL without */

/* ---- editing (formats/probe.md 15) ---- */
/* 1 = the Probing dialog port lets the value be edited: visible, not saved read-only, a decoded value format (PRB-12) */
int prb_prop_editable(const PrbProp *p);
/* TEXT (number / decimal enum value / "x;y;z") written into p->raw as PP_prpPropCollection writes it; 0 ok, -1 refused (err) */
int prb_prop_set(PrbProp *p, uint32_t stype, const char *text, char *err, size_t errn);
int prb_prop_set_unit(PrbProp *p, uint32_t stype, int unit_mode, const char *text, char *err, size_t errn);   /* UNIT_MODE = the
                                                       statement's: an inch length keeps 5 decimals */
/* SetPropertyString (+0xa0) on a string property whatever its edit flags: for values chosen in a list or a builder (an Update's Feature,
   a Goto's Label, an If's condition), not typed */
void prb_prop_set_string(PrbProp *p, const char *text);
/* the first statement named NAME of op OP_ID (program order), NULL none */
PrbStatement *prb_find_statement(PrbArchive *a, int32_t op_id, const char *name);

/* ---- dumps ---- */
/* the op's statement tree, one statement per line, properties indented (with_props) */
void prb_dump_op(FILE *f, const PrbOp *op, int with_props);
/* Renishaw's load step on an op's statements: the slot-55 handlers on (0x80, load) + the visibility rules at EndTransaction
   (formats/probe.md 15.6). 0 ok, -1 NOT DECODED (err) */
int prb_op_renishaw_load(PrbOp *op, char *err, size_t errn);
/* the same with the whole program A (OP's other ops: an Update may name a feature of another Probe op); use this one */
int prb_op_renishaw_load2(const PrbArchive *a, PrbOp *op, char *err, size_t errn);
/* a Plane's normal and centre from its stored values (defined in probe_regen.c, probe_moves.c pmv_plane_geo) */
int prb_plane_geo(const PrbStatement *s, double n[3], double c[3], char *err, size_t errn);
/* the PROBE_DATA record body as Mastercam 2017's CProbeInterface::Serialize writes it: OPS = the opcode-150 op ids in the main op
   list's order; every op's text as SaveOperation writes it ("v26"); the database as read (formats/probe.md 15.7). NULL + err */
uint8_t *prb_record_body(const PrbArchive *a, const int32_t *ops, int nops, size_t *n, char *err, size_t errn);

/* ---- new statements (formats/probe.md 15.8) ---- */
/* the property line of a new statement of TYPE (prb_new_statement_known; NULL otherwise) as the class's
   init + visibility rules make it, unit mode 1 metric / 2 inch; PROBE / PLANE = the program's probe list item 0 name and current plane
   name (Cycle props 9 / 0x28). malloc'd */
char *prb_default_props_line(uint32_t type, int unit_mode, const char *probe, const char *plane);
/* the default name of a new statement of TYPE in the program A: base name + (1 + the largest N of the names "<base>N", any case;
   FUN_18007c480 / FUN_1800d2c20). malloc'd, NULL for an unknown type */
char *prb_new_name(const PrbArchive *a, uint32_t type);
/* fill S as a new statement (header: unit mode, type, ID, NAME; the default properties). ID: prb_new_id. 0 ok, -1 with err */
int prb_new_statement(PrbStatement *s, uint32_t type, uint32_t id, const char *name, int unit_mode, const char *probe,
                      const char *plane, char *err, size_t errn);
/* the next statement id of the program (FUN_1800d3ba0: largest id + 1, 1 when none) */
uint32_t prb_new_id(const PrbArchive *a);
/* 1 = prb_new_statement builds TYPE with its defaults: every type of the insert menu but Tool Setting / Custom Macro, and the children */
int prb_new_statement_known(uint32_t type);
/* the children Renishaw creates with a statement (Web-Pocket: 2 Side + 2 End; If: Then; Calibration: 8), ids FIRST_ID.. in creation
   order; nothing for the other types. A Goto's new Label is its neighbour: use prb_insert_statement. 0 ok */
int prb_new_children(PrbStatement *s, uint32_t first_id, int unit_mode, const char *plane, char *err, size_t errn);
int prb_new_webpocket_children(PrbStatement *s, uint32_t first_id, int unit_mode, char *err, size_t errn);

/* ---- inserting and renaming (formats/probe_statements.md 4, 5) ----
   TOP / NTOP = the op's statement list (malloc'd array, may be NULL / 0; pointers into it are invalid afterwards: keep ids). */
enum { PRB_INSERT_BEFORE = 1, PRB_INSERT_AFTER = 2, PRB_INSERT_CHILD_FIRST = 3, PRB_INSERT_CHILD_LAST = 4 };   /* EprgInsertionLocation */
typedef struct {
    const PrbArchive *a;        /* every Probe op of the part (names and ids are program wide); may hold the edited op too, NULL none */
    int unit_mode;              /* PRB_UNITMODE_* */
    const char *probe, *plane;  /* the probe list's item 0 name; the current plane's name */
    double safety;              /* a new Cycle's prop 8, in the unit mode, and */
    const char *cycle_probe;    /* prop 9 (NULL = probe): what mcprobe FUN_1800115a0 sets */
} PrbNewCtx;
/* the Probing dialog's insert command with SEL_ID selected (0 = nothing): mcprobe FUN_1800080a0. Creates the Cycle / If it needs, the
   fixed children, a Goto's Label. *NEW_ID = the new statement. 0 ok; -1 refused (err) - the list may then hold a new empty parent,
   as Renishaw's does (an ElseIf refused under a selected If): work on a copy to undo it */
int prb_insert_statement(PrbStatement **top, int *ntop, const PrbNewCtx *c, uint32_t type, uint32_t sel_id, uint32_t *new_id, char *err, size_t errn);
/* IprgProgram::CreateStatement: TYPE at REF_ID (0 = the program) / WHERE (PRB_INSERT_*), climbing to a place that takes it */
int prb_create_statement(PrbStatement **top, int *ntop, const PrbNewCtx *c, uint32_t type, uint32_t ref_id, int where, uint32_t *new_id,
                         char *err, size_t errn);
/* CanCreate (class vtable +0x58) of the statement H (NULL = the program) for TYPE at REF_ID / WHERE: the paste / drop rules' test */
int prb_accepts(const PrbStatement *h, uint32_t type, uint32_t ref_id, int where);
uint32_t prb_default_parent_type(uint32_t type);        /* IprgProgram::GetDefaultParentType; 0x12000000 = the program */
/* IprgStatement::SetName: the name rules (1..64 letters / digits / _, no leading digit, accents dropped, "name[index]"), unique in the
   program (any case); a Web-Pocket's / Calibration's children are renamed with it; for an If / ElseIf NAME = the condition, for a Goto
   its Label. The statements that name this one keep the old name, as in Renishaw's 2017 code. 0 ok, -1 + Renishaw's message */
int prb_rename_statement(PrbStatement **top, int *ntop, const PrbArchive *a, uint32_t id, const char *name, char *err, size_t errn);
/* the whole op text of a new op holding TOP (SaveOperation FUN_1800b0100: header line, "0", "", the RENCDS line), CRLF lines */
char *prb_new_op_text(const PrbStatement *top, int ntop);
/* replace the program of OP by TOP / NTOP (taken over; its gcode_text included): the header's statement count, the RENCDS line and the
   RENGCODE_START sections are written anew, the header's other fields and lines 2 and 3 stay. For an op whose statements were inserted
   or removed. 0 ok, -1 (err; TOP stays the caller's) */
int prb_op_set_statements(PrbOp *op, PrbStatement *top, int ntop, char *err, size_t errn);

#ifdef __cplusplus
}
#endif
#endif
