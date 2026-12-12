/* cui_eval.c - Mastercam 2017's calculator: EvalToDouble, the evaluator behind Fast Point (mccore Calc) and the function panels'
   EvaluatorBox (formats/ui.md "The calculator (EvalToDouble)").
   Ghidra 2026-12-12 (scratch dumps, not committed):
   - mastercam.dll EvalToDouble 0x18028a360 -> CMastercamApp::EvalToDouble 0x18028a380: the evaluator at app+0x9f0 (InitEvaluator
     0x18028c640: make_shared<MCEval> FUN_1802821d0 / FUN_18027ea60), vtable +0x20 = UIEval::EvalToDouble(CString, double &, bool report).
     CMastercamApp::GetExpressionEvaluator 0x18028b320 hands the same object to the WPF panels: EvaluatorBox.EvaluateValue
     (cncsoftware.controls EvaluatorBox.cs:776-812) -> ExpressionEvaluatorAdapter.EvalToDouble (managedui.interop.dll, ilspycmd) -> its
     vtable slot 0 = UIEval::EvalToDouble(char const *, double &, std::string &err) -> slot 3 (err set: ReportError writes into it, the
     panel ignores it; HasSyntaxError = failed) -> slot 4 with report = 1.
     MCEval::vftable 0x180608df8: every slot UICtrls' UIEval except [8] ExpandParameter = mccore MCEval::ExpandParameter 0x1804dda00.
   - uictrls.dll UIEval::EvalToDouble 0x1800157a0: multi-line = the text has a '\n' (this[0x10]); ExpandExpression (vtable +0x38,
     0x180015cc0); then FUN_180016e40: the engine is **VBScript** (FUN_180017280: CLSIDFromProgID(L"VBScript"), CoCreateInstance,
     IActiveScriptParse); one line = ParseScriptText(text, SCRIPTTEXT_ISEXPRESSION | ISVISIBLE 0x22), several = "Function result\r\n"
     <text> "\r\nEnd Function" (FUN_1800174f0) then "result" evaluated; the VARIANT -> VariantChangeType(VT_R8).
   - ExpandExpression: '#' + one or two digits, or '#' / '@' + a name (alpha then alnum / '_'), or "{...}" (nested braces; the inside
     trimmed; no closing '}' -> false, nothing reported) are replaced by ExpandParameter's text; a failed one -> false. Then
     ConvertUnits(text, UILengthType = m_pIsMetric() ? 3 mm : 6 in, UIAngleType 0 degrees, report).
   - ExpandParameter: MCEval first - a '#' name -> LookUpNumberLetterDrill(name without '#') (the drill size table: NOT DUMPED, so every
     '#' name but the three below is refused here); then UIEval's (0x180016050): "#Pi" -> "3.1415926536", "#RadToDeg" ->
     "57.295779513", "#DegToRad" -> "0.01745329252" (Ordinal_2863: case-sensitivity NOT DECODED - other spellings refused), else empty
     and, report on, ReportError(name, m_EvalParamError).
   - ConvertUnits 0x180014e60 (ported below, the one-line case): tokens = numbers (digits '.' digits, E / e, an optional sign after
     it; a second '.' -> ReportError(m_EvalSyntaxError) always), words (letters), a ' or " right after a token or white space (one
     character), "strings". A word or quote right after a number (only white space between) is a unit: GetUnitCnv 0x1800161d0 (table
     0x180094150: km m cm mm yd f ft in um = lengths 0..7 (f and ft both feet), d ' " r g = degrees / minutes / seconds / radians /
     grads; the word lower-cased, exact length) -> "*" + UIUnitsCnv::Length(unit, 1, base) as "%.*g" 14 (CalcLenConvertStr) or
     Angle(unit, 1, degrees) as "%.*lf" 14 (CalcAngleConvertStr); an unknown word -> report ? ReportError(number + gap + word,
     m_EvalUnitError) and false. A number right after a number (only white space between) gets an operator in between: '-' when the
     last non-blank character before the first number was a lone '-', else '+' ("1 1/2" = 1+ 1/2, "-1 1/2" = -1- 1/2).
   - ReportError 0x1800167d0: "<7200 Expression> error:" (one line), "\n'<text>'", "\n<message>"; the error string set -> into it, else
     AfxMessageBox. The syntax error's text is the rest from the bad character ("... " + Mid(pos), 0x180016960). Strings (opmanres,
     CMastercamApp::LoadUICtrlStrings 0x18028fdc0 -> UIEval::SetUICtrlStrings): 7023 "Syntax error", 7200 "Expression", 7201 "Script",
     7202 "Unknown unit", 7203 "Unknown parameter".
   m_pIsMetric: CMastercamApp FUN_18028c640 (gee.c) UIEval::SetIsMetricFunc(app+0x9f0, IsMetric) - the import MCCORE.DLL::IsMetric
   (0x1805fa070: returns DAT_18142d400, the system units flag; formats/units.md 1: opening a part switches it to the part's units) =
   our mcam_is_metric(&F).
   The VBScript part is ours: only the rules Microsoft's VBScript reference states (cited at vb_primary below); the rest is refused
   with a NOT DECODED note, and so are the run-time errors' messages (the script site's OnScriptError is not dumped: the evaluation
   fails, the text shown is ours). */
#include "core_ui.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>

/* ---- small growable string */
typedef struct { char *s; size_t n, cap; } Str;
static void s_addn(Str *b, const char *p, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2 + 32; b->s = realloc(b->s, b->cap); }
    memcpy(b->s + b->n, p, n); b->n += n; b->s[b->n] = 0;
}
static void s_add(Str *b, const char *p) { s_addn(b, p, strlen(p)); }
static void s_set(Str *b, const char *p, size_t n) { b->n = 0; if (b->s) b->s[0] = 0; s_addn(b, p, n); }
static void s_clear(Str *b) { b->n = 0; if (b->s) b->s[0] = 0; }
static void s_free(Str *b) { free(b->s); b->s = NULL; b->n = b->cap = 0; }

static void msgf(char *m, size_t mn, const char *fmt, ...) {
    if (!m || !mn) return;
    va_list ap; va_start(ap, fmt); vsnprintf(m, mn, fmt, ap); va_end(ap);
}
/* ReportError(line 0, text, message) */
static void report_err(char *box, size_t boxn, const char *text, const char *message) {
    msgf(box, boxn, "Expression error:%s%s%s%s%s", text && *text ? "\n'" : "", text && *text ? text : "", text && *text ? "'" : "",
         message && *message ? "\n" : "", message && *message ? message : "");
}

/* ---- UIUnitsCnv::Length 0x180035030 (from, 1, to) - the switch as it is (in -> um 25000.4 included); its divisions "1.0 / k" are
   written as 1 / k here: the same IEEE division */
static double unit_len(int from, int to) {
    static const double km[8] = { 1, 1000.0, 100000.0, 1000000.0, 1 / 0.0009144, 1 / 0.0003048, 1 / 2.54e-05, 1000000000.0 };
    switch (from) {
    case 0: return km[to];
    case 1: { const double t[8] = { 1 / 1000.0, 1, 100.0, 1000.0, 1 / 0.9144, 1 / 0.3048, 39.37007874016, 1000000.0 }; return t[to]; }
    case 2: { const double t[8] = { 1 / 100000.0, 1 / 100.0, 1, 10.0, 1 / 91.44, 1 / 30.48, 1 / 2.54, 10000.0 }; return t[to]; }
    case 3: { const double t[8] = { 1 / 1000000.0, 1 / 1000.0, 1 / 10.0, 1, 1 / 914.4, 1 / 304.8, 1 / 25.4, 1000.0 }; return t[to]; }
    case 4: { const double t[8] = { 0.0009144, 0.9144, 91.44, 914.4, 1, 3.0, 36.0, 914400.0 }; return t[to]; }
    case 5: { const double t[8] = { 0.0003048, 0.3048, 30.48, 304.8, 1 / 3.0, 1, 12.0, 304800.0 }; return t[to]; }
    case 6: { const double t[8] = { 2.54e-05, 0.0254, 2.54, 25.4, 1 / 36.0, 1 / 12.0, 1, 25000.4 }; return t[to]; }
    case 7: { const double t[8] = { 1 / 1000000000.0, 1 / 1000000.0, 1 / 10000.0, 1 / 1000.0, 1 / 914400.0, 1 / 304800.0, 1 / 25000.4, 1 }; return t[to]; }
    }
    return 0;
}
/* UIUnitsCnv::Angle 0x180034cf0 (from, 1, degrees) */
static double unit_ang_deg(int from) {
    switch (from) { case 0: return 1; case 1: return 1 / 60.0; case 2: return 1 / 3600.0; case 3: return 57.29577951308232; case 4: return 0.9; }
    return 0;
}
/* GetUnitCnv: the word [p, p + n) -> "*<factor>" in CNV, 1 = a unit */
static int unit_cnv(const char *p, int n, int lbase, char *cnv, size_t cn) {
    static const struct { const char *nm; int len; int is_len; int type; } T[14] = {   /* 0x180094150 */
        { "km", 2, 1, 0 }, { "m", 1, 1, 1 }, { "cm", 2, 1, 2 }, { "mm", 2, 1, 3 }, { "yd", 2, 1, 4 }, { "f", 1, 1, 5 }, { "ft", 2, 1, 5 },
        { "in", 2, 1, 6 }, { "um", 2, 1, 7 }, { "d", 1, 0, 0 }, { "'", 1, 0, 1 }, { "\"", 1, 0, 2 }, { "r", 1, 0, 3 }, { "g", 1, 0, 4 } };
    for (int i = 0; i < 14; i++) {
        if (T[i].len != n) continue;
        int k = 0;
        for (; k < n; k++) { int c = (unsigned char)p[k]; if (c < 0x80 && isupper(c)) c = tolower(c); if (c != T[i].nm[k]) break; }
        if (k < n) continue;
        if (T[i].is_len) snprintf(cnv, cn, "*%.*g", 14, unit_len(T[i].type, lbase));
        else snprintf(cnv, cn, "*%.*f", 14, unit_ang_deg(T[i].type));
        return 1;
    }
    return 0;
}
static int only_space(const char *s, int from, int n) {   /* UIEval::CheckSpace */
    for (int i = 0; i < n; i++) if (!isspace((unsigned char)s[from + i])) return 0;
    return 1;
}
static void trim_copy(char *d, size_t dn, const char *s, size_t n) {
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    if (n >= dn) n = dn - 1;
    memcpy(d, s, n); d[n] = 0;
}

/* ConvertUnits, one line (this[0x10] == 0). 1 = ok (OUT), 0 = failed (BOX = the report, if any) */
static int convert_units(const char *s, Str *out, int lbase, int report, char *box, size_t boxn) {
    int n = (int)strlen(s), kind = 0, sub = 0, done = 0, tok = 0, prevEnd = 0, prevKind = 0, copyFrom = n;
    Str p1 = { 0 }, p2 = { 0 }; char lastOp[8] = "";
    s_clear(out);
    for (int i = 0; i <= n; i++) {
        char c = i < n ? s[i] : 0;
        if (c == '\r' && i + 1 < n && s[i + 1] == '\n') { i++; c = '\n'; }
        else if (c == '\\') { if (i + 1 < n) i++; continue; }   /* the escaped character is skipped, a token is not ended */
        int end = 0;
        if (kind) {
            if (kind == 1) { if (sub == 1 || (sub == 2 && !isalpha((unsigned char)c))) { done = 1; end = 1; } }
            else if (kind == 2) {
                if (!isdigit((unsigned char)c)) {
                    int isE = c == 'E' || c == 'e';
                    if (sub == 0 && c == '.') sub = 1;
                    else if (sub <= 1 && isE) { if (i + 1 < n && (s[i + 1] == '+' || s[i + 1] == '-')) i++; sub = 2; }   /* LAB_180015093 */
                    else if (sub == 1 && c == '.') {     /* a second '.': ReportError(line, pos, text, 7023) - always */
                        char rest[120]; snprintf(rest, sizeof rest, "%s", s + i);
                        if ((int)strlen(rest) > 0x50) { rest[0x50] = 0; strcat(rest, " ..."); }
                        char t[140]; snprintf(t, sizeof t, "... %s", rest);
                        report_err(box, boxn, t, "Syntax error");
                        s_free(&p1); s_free(&p2); return 0;
                    } else { done = 2; end = 1; }
                }
            } else if (kind == 4) {
                if (c == '"') { if (i + 1 < n && s[i + 1] == 'c') i++; done = 4; end = 1; }
                else if (!c) { done = 4; end = 1; }
            }
        } else {
            if ((c == '\'' || c == '"') && only_space(s, prevEnd, i - prevEnd)) { kind = 1; sub = 1; tok = i; }
            else if (isdigit((unsigned char)c) || c == '.') { kind = 2; sub = c == '.'; tok = i; }
            else if (isalpha((unsigned char)c)) { kind = 1; sub = 2; tok = i; }
            else if (c == '"') { kind = 4; tok = i; }
        }
        if (!end) continue;
        int ws = only_space(s, prevEnd, tok - prevEnd), conv = 0;
        if (prevKind == 2 && ws && done == 1) {          /* a unit after a number */
            char cnv[64];
            if (!unit_cnv(s + tok, i - tok, lbase, cnv, sizeof cnv)) {
                if (report) { Str t = { 0 }; s_add(&t, p2.s ? p2.s : ""); s_addn(&t, s + prevEnd, (size_t)(i - prevEnd)); report_err(box, boxn, t.s, "Unknown unit"); s_free(&t); }
                s_free(&p1); s_free(&p2); return 0;
            }
            if (p1.s) s_add(out, p1.s); if (p2.s) s_add(out, p2.s); s_add(out, cnv);
            s_clear(&p1); s_clear(&p2); done = 2; conv = 1;
        }
        if (!conv) {
            if (prevKind == 2 && ws && done == 2) {     /* a number after a number */
                if (p1.s) s_add(out, p1.s); if (p2.s) s_add(out, p2.s);
                s_add(out, strcmp(lastOp, "-") == 0 ? "-" : "+");
                s_clear(&p1); s_clear(&p2);
            }
            if (p1.s) s_add(out, p1.s); if (p2.s) s_add(out, p2.s);
            s_set(&p1, s + prevEnd, (size_t)(tok - prevEnd));
            s_set(&p2, s + tok, (size_t)(i - tok));
            char t[600]; trim_copy(t, sizeof t, p1.s, p1.n);
            if (*t) { lastOp[0] = t[strlen(t) - 1]; lastOp[1] = 0; }
        }
        if (c == '\n') { prevKind = 0; if (p1.s) s_add(out, p1.s); if (p2.s) s_add(out, p2.s); s_clear(&p1); s_clear(&p2); }
        else prevKind = done;
        kind = 0; done = 0; prevEnd = i; copyFrom = i;
        i--;                                             /* the character that ended the token is looked at again */
    }
    if (p1.s) s_add(out, p1.s); if (p2.s) s_add(out, p2.s);
    if (copyFrom < n) s_addn(out, s + copyFrom, (size_t)(n - copyFrom));
    if (!out->s) s_add(out, "");
    s_free(&p1); s_free(&p2);
    return 1;
}

/* ExpandParameter (MCEval then UIEval). 1 = expanded into VAL; 0 = failed (BOX); -1 = refused (NOTE) */
static int expand_param(const char *nm, char *val, size_t vn, int report, char *box, size_t boxn, char *note, size_t noten) {
    /* MCEval asks LookUpNumberLetterDrill(name) before UIEval (mccev.c FUN_1804dda60). It never matches "Pi" / "RadToDeg" / "DegToRad":
       mcmill LookUpNumberLetterDrill 0x18010c7b0 -> FUN_18010c6a0 searches the two lists FUN_18010b110 fills from the tool library's
       "Drill" tools whose name is 1-2 digits (FUN_18010b940) or one letter A-Z / a-z (FUN_18010b790) (decomp/mcmill_all.c) */
    if (!strcmp(nm, "#Pi")) { snprintf(val, vn, "3.1415926536"); return 1; }
    if (!strcmp(nm, "#RadToDeg")) { snprintf(val, vn, "57.295779513"); return 1; }
    if (!strcmp(nm, "#DegToRad")) { snprintf(val, vn, "0.01745329252"); return 1; }
    if (nm[0] == '#') {                                  /* MCEval: LookUpNumberLetterDrill first */
        msgf(note, noten, "the drill size \"%s\" (LookUpNumberLetterDrill) and other spellings of #Pi / #RadToDeg / #DegToRad are NOT DECODED", nm);
        return -1;
    }
    if (report) report_err(box, boxn, nm, "Unknown parameter");
    return 0;
}
/* ExpandExpression (one line) */
static int expand_expr(const char *s, Str *out, int report, char *box, size_t boxn, char *note, size_t noten) {
    s_clear(out); s_add(out, "");
    const char *p = s, *from = s;
    while (*p) {
        if (*p == '#' || *p == '@') {
            const char *e = p + 1; int nd = 0;
            if (*p == '#') { while (isdigit((unsigned char)*e)) { e++; nd++; } }
            if (!(*p == '#' && (nd == 1 || nd == 2))) {  /* a name: alpha / '_' first, then alnum / '_' */
                e = p + 1;
                while (*e && (e == p + 1 ? (isalpha((unsigned char)*e) || *e == '_') : (isalnum((unsigned char)*e) || *e == '_'))) e++;
            }
            s_addn(out, from, (size_t)(p - from));
            char nm[256]; size_t L = (size_t)(e - p); if (L >= sizeof nm) L = sizeof nm - 1; memcpy(nm, p, L); nm[L] = 0;
            char val[64]; int r = expand_param(nm, val, sizeof val, report, box, boxn, note, noten);
            if (r <= 0) return r;
            s_add(out, val); p = from = e; continue;
        }
        if (*p == '{') {
            const char *q = p + 1; int depth = 0;
            while (*q) { if (*q == '{') depth++; else if (*q == '}') { if (depth == 0) break; depth--; } q++; }
            if (*q != '}') return 0;                     /* no closing brace: false, nothing reported */
            s_addn(out, from, (size_t)(p - from));
            char nm[256]; trim_copy(nm, sizeof nm, p + 1, (size_t)(q - p - 1));
            char val[64]; int r = expand_param(nm, val, sizeof val, report, box, boxn, note, noten);
            if (r <= 0) return r;
            s_add(out, val); p = from = q + 1; continue;
        }
        p++;
    }
    s_add(out, from);
    return 1;
}

/* ---- the VBScript numeric expression (ours). Only what Microsoft's VBScript language reference states is evaluated; each rule
   cites its page (learn.microsoft.com/en-us/previous-versions/<id>(v=vs.85), read 2026-12-12; formats/ui.md "The calculator"):
   - Operator Precedence (6s7zy3d1): arithmetic order Negation (-), Exponentiation (^), * and /, Integer division (\), Mod, + and -;
     "multiplication and division ... evaluated as it occurs from left to right", addition and subtraction likewise.
   - Exponentiation (ze9sfe5f): "evaluated as it is encountered from left to right"; "Number can be negative only if exponent is an
     integer value" (else: a run-time error here).
   - Subtraction (3sezkcfw): binary - and unary negation. Division (dfhkc2hz): "a floating-point result".
   - Integer division (bzydt0tx): "the integer quotient ... discards any remainder and retains only the integer portion"; the
     operands are "rounded to Byte, Integer, or Long" - the rounding rule is not stated, so only whole operands in the Long range are
     taken. Mod (basszbdt): "returns the integer remainder" ("19 Mod 7" = 5), floating operands "first rounded" (rule not stated: only
     whole operands) - the sign with negative operands is not stated: refused.
   - Functions (3ca8tfek): Abs (307330xe), Atn (kx6we9k6, radians), Cos / Sin / Tan (66bkzah2 / xh58wyhe / h35a1dxa, "an angle in
     radians"), Exp (aw8fzd30, "exceeds 709.782712893, an error occurs"), Int / Fix (t4dseb50: Int(-8.4) = -9, Fix = Sgn * Int(Abs)),
     Log (5xkbf3yw, "greater than 0"), Sgn (6tzwaedx), Sqr (h2h9y284, ">= 0", "Sqr(-4) generates a run-time error").
   - Numbers: plain decimals (digits, an optional fraction) as in the pages' examples (Abs(50.3), Sqr(23), 1.3); the E form is not
     in the cited pages: refused.
   Not stated there and refused (NOT DECODED): unary +, a second \ or Mod in a row (their order is not stated), division / \ / Mod by
   zero, 0 to a negative power, results out of range, every other operator, name and literal. The run-time errors' messages come
   from the script site's OnScriptError (not dumped): the evaluation fails and the note is ours. */
typedef struct { const char *p; int err; char msg[200]; } Vb;
static void vb_ws(Vb *v) { while (*v->p == ' ' || *v->p == '\t') v->p++; }
static void vb_fail(Vb *v, int kind, const char *fmt, ...) {
    if (v->err) return;
    v->err = kind;                                       /* 1 = a run-time / syntax error the reference states (the evaluation fails), 2 = not stated: refused */
    va_list ap; va_start(ap, fmt); vsnprintf(v->msg, sizeof v->msg, fmt, ap); va_end(ap);
}
static double vb_expr(Vb *v);
static int vb_word(Vb *v, const char *w) {               /* a keyword (case-insensitive, not followed by a name character) */
    size_t n = strlen(w);
    if (strncasecmp(v->p, w, n) || isalnum((unsigned char)v->p[n]) || v->p[n] == '_') return 0;
    v->p += n; return 1;
}
static int vb_whole(Vb *v, double x, const char *op) {   /* \ and Mod operands: whole numbers in the Long range only */
    if (x != floor(x)) { vb_fail(v, 2, "%s of a fractional number (the reference does not state how it is rounded)", op); return 0; }
    if (x > 2147483647.0 || x < -2147483648.0) { vb_fail(v, 2, "%s of a number outside the Long range", op); return 0; }
    return 1;
}
static double vb_fin(Vb *v, double x) { if (!isfinite(x)) vb_fail(v, 2, "a result out of range (the error is not stated)"); return x; }
static double vb_primary(Vb *v) {
    vb_ws(v);
    if (v->err) return 0;
    const char *s = v->p;
    if (*s == '(') { v->p++; double x = vb_expr(v); vb_ws(v); if (v->err) return 0; if (*v->p != ')') { vb_fail(v, 2, "a missing ')' (the script error is not decoded)"); return 0; } v->p++; return x; }
    if (isdigit((unsigned char)*s) || (*s == '.' && isdigit((unsigned char)s[1]))) {
        const char *e = s; while (isdigit((unsigned char)*e)) e++;
        if (*e == '.') { e++; while (isdigit((unsigned char)*e)) e++; }
        if (isalpha((unsigned char)*e) || *e == '_' || *e == '#' || *e == '!' || *e == '@' || *e == '%' || *e == '&' || *e == '.') {
            vb_fail(v, 2, "the literal \"%.*s\" is not in the cited reference", (int)(e - s + 1), s); return 0; }
        char b[128]; size_t L = (size_t)(e - s); if (L >= sizeof b) { vb_fail(v, 2, "a literal longer than 127 characters"); return 0; }
        memcpy(b, s, L); b[L] = 0; v->p = e;
        return vb_fin(v, strtod(b, NULL));
    }
    if (isalpha((unsigned char)*s)) {
        static const char *F[] = { "Abs", "Atn", "Cos", "Exp", "Fix", "Int", "Log", "Sgn", "Sin", "Sqr", "Tan" };
        const char *e = s; while (isalnum((unsigned char)*e) || *e == '_') e++;
        int f = -1;
        for (int i = 0; i < 11; i++) if ((size_t)(e - s) == strlen(F[i]) && !strncasecmp(s, F[i], (size_t)(e - s))) f = i;
        if (f < 0) { vb_fail(v, 2, "\"%.*s\" (a name other than Abs Atn Cos Exp Fix Int Log Sgn Sin Sqr Tan) is not ported", (int)(e - s), s); return 0; }
        v->p = e; vb_ws(v);
        if (*v->p != '(') { vb_fail(v, 2, "%s without parentheses is not ported", F[f]); return 0; }
        v->p++; double x = vb_expr(v); vb_ws(v);
        if (v->err) return 0;
        if (*v->p != ')') { vb_fail(v, 2, "%s: something other than one argument and ')' is not ported", F[f]); return 0; }
        v->p++;
        switch (f) {
        case 0: return fabs(x);                                                     /* Abs 307330xe */
        case 1: return atan(x);                                                     /* Atn kx6we9k6: radians, -pi/2 .. pi/2 */
        case 2: return cos(x);                                                      /* Cos 66bkzah2: radians */
        case 3: if (x > 709.782712893) { vb_fail(v, 1, "Exp of a number over 709.782712893 (Exp Function: an error occurs)"); return 0; }
                return exp(x);                                                      /* Exp aw8fzd30 */
        case 4: return trunc(x);                                                    /* Fix t4dseb50 = Sgn(x) * Int(Abs(x)) */
        case 5: return floor(x);                                                    /* Int t4dseb50: Int(-8.4) = -9 */
        case 6: if (x <= 0) { vb_fail(v, 1, "Log of a number not greater than 0 (Log Function)"); return 0; } return log(x);   /* Log 5xkbf3yw */
        case 7: return x > 0 ? 1 : x < 0 ? -1 : 0;                                  /* Sgn 6tzwaedx */
        case 8: return sin(x);                                                      /* Sin xh58wyhe: radians */
        case 9: if (x < 0) { vb_fail(v, 1, "Sqr of a negative number (Sqr Function: a run-time error)"); return 0; } return sqrt(x);   /* Sqr h2h9y284 */
        case 10: return tan(x);                                                     /* Tan h35a1dxa: radians */
        }
    }
    if (!*s) vb_fail(v, 2, "an empty expression (the script engine's answer to it is not known)");
    else if (*s == '+') vb_fail(v, 2, "unary + (not in the cited reference)");
    else vb_fail(v, 2, "\"%c\" is not ported (strings, &, comparisons, hex / octal literals ...)", *s);
    return 0;
}
static double vb_neg(Vb *v) {                            /* Negation: above ^ in the precedence table (-2^2 = 4) */
    vb_ws(v);
    if (*v->p == '-') { v->p++; return -vb_neg(v); }
    return vb_primary(v);
}
static double vb_power(Vb *v) {                          /* ^ : left to right (ze9sfe5f) */
    double x = vb_neg(v);
    for (;;) {
        vb_ws(v);
        if (v->err || *v->p != '^') return x;
        v->p++;
        double y = vb_neg(v);
        if (v->err) return 0;
        if (x < 0 && y != floor(y)) { vb_fail(v, 1, "a negative number to a non-integer power (Exponentiation Operator)"); return 0; }
        if (x == 0 && y < 0) { vb_fail(v, 2, "0 to a negative power (the error is not stated)"); return 0; }
        x = vb_fin(v, pow(x, y));
    }
}
static double vb_muldiv(Vb *v) {                         /* * and / : left to right (6s7zy3d1) */
    double x = vb_power(v);
    for (;;) {
        vb_ws(v); char o = *v->p;
        if (v->err || (o != '*' && o != '/')) return x;
        v->p++; double y = vb_power(v);
        if (v->err) return 0;
        if (o == '/' && y == 0) { vb_fail(v, 2, "division by zero (the error is not stated)"); return 0; }
        x = vb_fin(v, o == '*' ? x * y : x / y);
    }
}
static double vb_intdiv(Vb *v) {                         /* \ (bzydt0tx): one, the integer portion of the quotient */
    double x = vb_muldiv(v);
    vb_ws(v);
    if (v->err || *v->p != '\\') return x;
    v->p++; double y = vb_muldiv(v);
    if (v->err || !vb_whole(v, x, "\\") || !vb_whole(v, y, "\\")) return 0;
    if (y == 0) { vb_fail(v, 2, "\\ by zero (the error is not stated)"); return 0; }
    vb_ws(v);
    if (*v->p == '\\') { vb_fail(v, 2, "a second \\ (the order is not stated)"); return 0; }
    return trunc(x / y);
}
static double vb_mod(Vb *v) {                            /* Mod (basszbdt): one, the integer remainder of whole non-negative operands */
    double x = vb_intdiv(v);
    vb_ws(v);
    if (v->err || !vb_word(v, "Mod")) return x;
    double y = vb_intdiv(v);
    if (v->err || !vb_whole(v, x, "Mod") || !vb_whole(v, y, "Mod")) return 0;
    if (x < 0 || y < 0) { vb_fail(v, 2, "Mod of a negative number (the sign of the result is not stated)"); return 0; }
    if (y == 0) { vb_fail(v, 2, "Mod by zero (the error is not stated)"); return 0; }
    vb_ws(v);
    if (vb_word(v, "Mod")) { vb_fail(v, 2, "a second Mod (the order is not stated)"); return 0; }
    return fmod(x, y);
}
static double vb_expr(Vb *v) {                           /* + and - : left to right (6s7zy3d1) */
    double x = vb_mod(v);
    for (;;) {
        vb_ws(v); char o = *v->p;
        if (v->err || (o != '+' && o != '-')) return x;
        v->p++; double y = vb_mod(v);
        if (v->err) return 0;
        x = vb_fin(v, o == '+' ? x + y : x - y);
    }
}

int eval_metric_base = -1;   /* tests: -1 = IsMetric() (mcam_is_metric: m_pIsMetric = mccore IsMetric, see the header), 0 inch, 1 mm */
int mc_eval(const char *text, double *out, int report, char *box, size_t boxn, char *note, size_t noten) {
    if (box && boxn) box[0] = 0;
    if (note && noten) note[0] = 0;
    *out = 0;                                            /* CMastercamApp::EvalToDouble / FUN_180016e40: *out = 0 first */
    if (strchr(text, '\n')) { msgf(note, noten, "several lines (the VBScript Function form) are NOT DECODED here"); return -1; }
    Str ex = { 0 }, cu = { 0 };
    int r = expand_expr(text, &ex, report, box, boxn, note, noten);
    if (r <= 0) { s_free(&ex); return r; }
    int metric = eval_metric_base >= 0 ? eval_metric_base : mcam_is_metric(&F);
    if (!convert_units(ex.s, &cu, metric ? 3 : 6, report, box, boxn)) { s_free(&ex); s_free(&cu); return 0; }
    Vb v = { cu.s, 0, "" };
    double x = vb_expr(&v);
    vb_ws(&v);
    if (!v.err && *v.p) {
        if (isalpha((unsigned char)*v.p) || *v.p == '&' || *v.p == '=' || *v.p == '<' || *v.p == '>' || *v.p == '"')
            vb_fail(&v, 2, "\"%s\" is not ported (VBScript operators other than ^ * / \\ Mod + -)", v.p);
        else vb_fail(&v, 2, "\"%s\" after the expression (the script error is not decoded)", v.p);
    }
    int ret;
    if (v.err == 2) { msgf(note, noten, "VBScript: %s - NOT DECODED (\"%s\")", v.msg, cu.s); ret = -1; }
    else if (v.err == 1) { msgf(note, noten, "VBScript run-time error: %s (\"%s\") - the script site's message is NOT DECODED", v.msg, cu.s); ret = 0; }
    else { *out = x; ret = 1; }
    s_free(&ex); s_free(&cu);
    return ret;
}
/* the text as the script engine gets it (tests) */
int mc_eval_expanded(const char *text, char *buf, size_t bn) {
    Str ex = { 0 }, cu = { 0 }; char box[300] = "", note[300] = ""; int ok = 0;
    if (expand_expr(text, &ex, 1, box, sizeof box, note, sizeof note) > 0) {
        int metric = eval_metric_base >= 0 ? eval_metric_base : mcam_is_metric(&F);
        ok = convert_units(ex.s, &cu, metric ? 3 : 6, 1, box, sizeof box);
    }
    snprintf(buf, bn, "%s", ok ? cu.s : box[0] ? box : note);
    s_free(&ex); s_free(&cu);
    return ok;
}
