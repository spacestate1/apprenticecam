/* probe_expr.h - what one statement of a Probe op's Renishaw program may name in another (formats/probe_statements.md 6 - 8):
 *   - prb_selection: the lists behind an If / ElseIf's condition builder, an Update's Feature and Value lists and a Goto's Label list
 *     (IprgProgram's selection enumeration, PP_prgProgram), with the nominal values;
 *   - the condition grammar: PP_prsParser's expression parser and PP_prgProgram's accessor rules, with Renishaw's messages;
 *   - prb_validate: the errors and warnings of the statements (the red / yellow marks of the Probing dialog).
 * Messages and names are Renishaw's resource strings, read at run time (prb_names_load); without them the resource id is shown. */
#ifndef PROBE_EXPR_H
#define PROBE_EXPR_H
#include "probe_data.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The program: every Probe op of the part; OP_ID's statements are TOP / NTOP (the edited list; the archive's copy of OP_ID is not
   used, OP_ID need not be in A yet: it is then the last op). A may be NULL. */
typedef struct { const PrbArchive *a; int32_t op_id; PrbStatement *top; int ntop; } PrbProg;

#define PRB_WHOLE 0x80                      /* PrbSel.prop of an entry that is the statement itself */
typedef struct {
    PrbStatement *st; uint32_t stmt_id;     /* the statement named */
    uint32_t prop;                          /* its measured property, PRB_WHOLE = the statement */
    int comp;                               /* 0 none, 1 X, 2 Y, 3 Z */
    int has_nominal;                        /* 0 = not shown (PRB_WHOLE), or the nominal's computation is NOT DECODED */
    int is_long; double nominal;            /* in the statement's unit mode; degrees */
} PrbSel;
/* the list for property PROP of statement STMT_ID: If / ElseIf 1, Update 2 (Value) and 5 (Feature), Goto 1 (Label).
   *LIST malloc'd, Renishaw's order. Number of entries, -1 = the property has no list */
int prb_selection(const PrbProg *p, uint32_t stmt_id, uint32_t prop, PrbSel **list);
/* the text that names the entry: "Circle1", "Circle1.Diameter", "Circle1.Centre.X". Returns BUF */
const char *prb_sel_text(const PrbSel *s, char *buf, size_t n);
/* the nominal as the condition builder shows it: "%g" (0 below the tolerance), "%d" for integers, "" without one */
const char *prb_sel_nominal(const PrbSel *s, char *buf, size_t n);
/* a property's name in an accessor ("Centre", "VectorNormtoPlane"): FUN_1800442e0's macro name. NULL without names */
const char *prb_macro_name(uint32_t stype, uint32_t pid, char *buf, size_t n);

/* the condition builder's operators (EprgConditionOperator): 1 GT, 2 GE, 3 LT, 4 LE, 5 EQ, 6 NE */
const char *prb_cond_op(int code);          /* "GT" ..., NULL */
/* "left OP right" -> its parts: the first operator found in the builder's order LT, LE, GT, GE, EQ, NE. Operator code, 0 = none
   (LEFT = the whole text) */
int prb_cond_split(const char *text, char *left, size_t ln, char *right, size_t rn);

/* the condition text of an If / ElseIf (STMT_ID) as Renishaw's validator evaluates it: 0 ok (*VALUE = its value: not 0 = true, NaN
   when it needs a value that is NOT DECODED), 1 = an error, its message in MSG, -1 = NOT DECODED (a tolerance test .InTol) */
int prb_condition_check(const PrbProg *p, uint32_t stmt_id, const char *text, double *value, char *msg, size_t n);

/* ---- validation ---- */
typedef struct {
    uint32_t stmt_id;
    uint32_t prop;                          /* the property marked; 0 = the statement itself */
    int warning;                            /* 0 error (red), 1 warning (yellow) */
    char *text;                             /* Renishaw's message, without the "Name : " prefix of the tooltip */
} PrbIssue;
/* the issues of every statement of the edited list in program order, a statement's in property order; as Renishaw's, only those of
   VISIBLE properties. *LIST malloc'd, free with prb_issues_free. The number of issues. *UNDECODED (may be NULL) = statements of a
   type whose validator is NOT DECODED: they get no mark. */
int prb_validate(const PrbProg *p, PrbIssue **list, int *undecoded);
void prb_issues_free(PrbIssue *list, int n);

#ifdef __cplusplus
}
#endif
#endif
