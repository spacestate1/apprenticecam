/* cui_ltoollib.inc (in cui_lface.c) - the tool page of the new lathe ops: its tool list with the part's and the library's tools ("Show
 * library tools" 2229), the list's tool type filter (276), "Select library tool..." (1755, mclathe CLatheToolSelectDlg 2542) and the tool an op
 * takes into the part. Spec + addresses: ../../formats/lathe_tool_library.md 2 / 3.
 *
 * While a sheet is open the library's tools stand behind the part's in F.ltl (McLtl.lib = 1): they are the tool system's tools of CLtlPgCmn::InitToolList
 * 0x1801ac400. OK keeps the picked one (McLtl.made, written as an LTL_ID record), Cancel none. */
#include "../lathe_lib.h"
#include "paths.h"
#include "../mcam_saveops.h"   /* mcam_config_value */
#include <sys/stat.h>

static int llb_show = -1;                    /* "Show library tools" (page +0x2b554): -1 = the setting not read yet */
static int llb_filter;                       /* check 276: CLToolFilter::Enabled */
static unsigned llb_types;                   /* CLToolFilter's tool type bits (SetType): 1 general, 2 thread, 4 groove, 8 boring, 0x10 drill, 0x20 custom */
static char llb_path[1200]; static int llb_path_grp;   /* SetToolLibrary: the library chosen in this session for the machine group (0 = the machine's) */
static LatheLib llb; static char llb_key[1300];        /* the library read last: path + time + size */
int lts_show, lts_row = -1;                  /* the Tool Selection dialog (2542) is up; its selected row */
static char lts_path[1200]; static int *lts_idx, lts_n;

/* ReadToolPageDisplayInfo 0x180177900 / its writer 0x180178630 (sheet OK and Cancel): registry "GUI\Lathe Tool Page Display", "Show Library", default
   1. Ours: lathetoolpage.conf (never Mastercam's registry) */
static void llb_setting(int write) {
    char p[1200];
    static int was = -1;
    if (write) { if (llb_show == was) return; was = llb_show; config_dir_make(p, sizeof p); config_file(p, sizeof p, "lathetoolpage.conf"); FILE *f = fopen(p, "w"); if (f) { fprintf(f, "Show Library=%d\n", llb_show); fclose(f); } return; }
    llb_show = 1; FILE *f = fopen(config_file(p, sizeof p, "lathetoolpage.conf"), "r"); char l[200]; int v;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "Show Library=%d", &v) == 1) llb_show = v != 0;
    if (f) fclose(f);
    was = llb_show;
}
static int32_t llb_group(void) { const struct McGrpLathe *g = lfn_lathe_group(&F, NULL, 0); return g ? g->id : 0; }
/* ToolLibrary(NULL): the library in use - the one picked in Tool Selection, else the machine's (cui_toolpage.c tl6410_machine_lib) */
static const char *llb_library(char *out, size_t n) {
    if (llb_path[0] && llb_path_grp == llb_group()) snprintf(out, n, "%s", llb_path); else tl6410_machine_lib(out, n);
    return out;
}
static int llb_read(const char *path, char *err, size_t errn) {
    struct stat st; char key[1300];
    if (!path[0]) { snprintf(err, errn, "the machine definition names no tool library"); return 0; }
    if (stat(path, &st)) { snprintf(err, errn, "the lathe tool library is not there: %s", path); return 0; }
    snprintf(key, sizeof key, "%s|%lld|%lld", path, (long long)st.st_mtime, (long long)st.st_size);
    if (!strcmp(key, llb_key)) return 1;
    LatheLib L; memset(&L, 0, sizeof L);
    if (!ll_load(path, &L, err, errn)) return 0;
    ll_free(&llb); llb = L; snprintf(llb_key, sizeof llb_key, "%s", key);
    return 1;
}

/* ---- TlToolLathe::DoIsSimilar 0x18079ec00 in mode 6 (TlMgr::FindId 0x18073f9b0 with list_ltl_exists' flag 1): the same class, the candidate's machine
   group = the op's, the same name (_mbsicmp) and op_tool_info +0x1e0 / +0x1e8 / +0x1f0 / +0x1f8 / +0x200 within the system tolerance, (+0x208, +0x210)
   within it as a distance; both through Make_op_tool without an op's angles */
static int llb_info(const uint8_t *body, uint32_t n, uint8_t *o) {
    LtCtx cx; char e[200]; memset(&cx, 0, sizeof cx); cx.metric = mcam_is_metric(&F); cx.tol = mc_systol_units(cx.metric)->tol;
    return lt_make_op_tool(body, n, &cx, o, e, sizeof e);
}
static int llb_similar(const uint8_t *qb, const uint8_t *q, const uint8_t *cb, const uint8_t *c, int32_t group) {
    if ((qb[0x758] != 0) != (cb[0x758] != 0)) return 0;                     /* TlToolLathe / its custom class: another typeid */
    if (group && r32(cb + 0x9dc) != group) return 0;
    if (strncasecmp((const char *)q + 0x56, (const char *)c + 0x56, 0x78)) return 0;
    double tol = mc_systol_units(mcam_is_metric(&F))->tol, d[7];
    for (int k = 0; k < 7; k++) d[k] = fabs(rdd(q + 0x1e0 + 8 * k) - rdd(c + 0x1e0 + 8 * k));
    for (int k = 0; k < 5; k++) if (!(d[k] < tol)) return 0;
    return hypot(d[5], d[6]) <= tol;
}
/* list_ltl_exists(tool, .., 1, group) over F.ltl: the index of a similar tool, -1 none */
static int llb_exists(const uint8_t *body, int32_t group) {
    uint8_t q[LT_OPTOOL_SIZE], c[LT_OPTOOL_SIZE];
    if (!llb_info(body, LT_BODY_SIZE, q)) return -1;                        /* a tool Make_op_tool refuses (NOT DECODED there): not compared */
    for (int i = 0; i < F.nltl; i++)
        if (F.ltl[i].n >= LT_BODY_SIZE && llb_info(F.ltl[i].body, F.ltl[i].n, c) && llb_similar(body, q, F.ltl[i].body, c, group)) return i;
    return -1;
}
/* PartToolMgr::OpenSlot (FUN_180ab35c0): the smallest free lathe slot >= max(start, 1) */
static int32_t llb_open_slot(int32_t s) { if (s < 1) s = 1; while (lfn_ltl_of_slot(&F, s) >= 0) s++; return s; }
static int llb_append(const uint8_t *body, int32_t slot, int32_t group) {
    struct McLtl *L = realloc(F.ltl, sizeof *L * (size_t)(F.nltl + 1)); if (!L) return -1;
    F.ltl = L; struct McLtl *t = &F.ltl[F.nltl]; memset(t, 0, sizeof *t);
    if (!(t->body = malloc(LT_BODY_SIZE))) return -1;
    t->n = LT_BODY_SIZE; memcpy(t->body, body, LT_BODY_SIZE); w32(t->body, slot); w32(t->body + 0x9dc, group);
    return F.nltl++;
}
static void llb_drop(void) { int n = 0; for (int i = 0; i < F.nltl; i++) if (F.ltl[i].lib) free(F.ltl[i].body); else F.ltl[n++] = F.ltl[i]; F.nltl = n; }
/* InitToolList: the library tools behind the part's. list_ltl_add (mccore 0x1803cd480): slot = the counter when >= 1 and free, else OpenSlot from it; a tool
   similar to one in the tool system - the part's or a library tool added before it - is left out */
static void llb_init(void) {
    llb_drop();
    if (llb_show != 1) return;
    char p[1200], e[300]; int32_t g = llb_group(), next = 0;
    if (!llb_read(llb_library(p, sizeof p), e, sizeof e)) { snprintf(cam_msg, sizeof cam_msg, "%s", e); return; }
    uint8_t (*q)[LT_OPTOOL_SIZE] = malloc((size_t)(F.nltl + llb.n + 1) * LT_OPTOOL_SIZE); uint8_t *ok = calloc((size_t)(F.nltl + llb.n + 1), 1);
    if (!q || !ok) { free(q); free(ok); return; }
    for (int i = 0; i < F.nltl; i++) ok[i] = F.ltl[i].n >= LT_BODY_SIZE && llb_info(F.ltl[i].body, F.ltl[i].n, q[i]);
    for (int k = 0; k < llb.n; k++) {
        uint8_t b[LT_BODY_SIZE]; memcpy(b, llb.t[k].body, sizeof b); w32(b + 0x9dc, g); b[0x298] = 0;   /* group 0 and the selection flag 0, then the op's group */
        int at = F.nltl, dup = 0; ok[at] = (uint8_t)llb_info(b, sizeof b, q[at]);
        for (int i = 0; ok[at] && i < at && !dup; i++) dup = ok[i] && llb_similar(b, q[at], F.ltl[i].body, q[i], g);
        if (dup) continue;
        int32_t slot = llb_open_slot(next);
        if (llb_append(b, slot, g) < 0) break;
        F.ltl[at].lib = 1; next = slot + 1;
    }
    free(q); free(ok);
}

/* ---- the filter: SetToolFilter 0x1801afd60 at every opening of the page */
static void llb_filter_init(int prev_ltl) {
    unsigned t = 0;
    if (prev_ltl >= 0) switch (lt_tool_type(F.ltl[prev_ltl].body, F.ltl[prev_ltl].n)) { case 0: t |= 1; break; case 1: t |= 2; break; case 2: t |= 4; break; case 3: t |= 8; break; case 4: t |= 0x10; break; default: break; }
    switch (lface_opcode) {
    case 0x3e: case 0x43: case 0x44: case 0xd0: case 0xd4: case 0xe0: case 0xe1: t |= 4; break;
    case 0x3f: t |= 2; break;
    case 0x40: t |= 0x10; break;
    case 0x41: case 0xd5: t |= 0x1f; break;
    case 0x42: t |= 1; break;
    case 0x47: case 0xe7: t |= 5; break;
    default: t |= 9; break;
    }
    llb_types = t | 0x20; llb_filter = 1;                                   /* SetType: custom always; Enable */
}
/* CLToolFilter's turret bits: 1 the upper turret's tools, 2 the lower's (ShowUpperOnly 0x18016d2b0, ShowLowerOnly 0x18016d290, ShowUpperAndLower 0x18016d2a0), set by the
   tool page of a Mill-Turn group alone (CLToolPropMt::OnInitDialog 0x1802678b0): the turret of the op's combination; both when an op that exists has a tool of
   the other turret */
static int llb_turret = 3;
static void llb_turret_init(void) {
    const struct McGrpLathe *g = lfn_lathe_group(&F, NULL, 0); int t; char e[200]; llb_turret = 3;
    if (!ls.on || !lf_rec || !g || g->gtype != 6 || !la_combo_turret(&F, g->id, r32(OPB(0x11bc)), &t, e, sizeof e) || t < 0) return;
    int i = lfn_ltl_of_slot(&F, r32(OPB(0x544)));
    if (i >= 0 && F.ltl[i].body[0x759] != t) return;
    llb_turret = t == 1 ? 1 : 2;
}
/* CLToolFilter::MatchFilter 0x18016c7e0: a custom tool of type 6 never; the filter off - all; the type bit, the turret. Its other criteria (hand, OD / ID,
   used, units, insert material) pass with the flag word SetToolFilter leaves */
static int llb_match(const uint8_t *b) {
    int cust = b[0x758] != 0;
    if (cust && b[0x6ca] == 6) return 0;
    if (!llb_filter) return 1;
    if (!(llb_turret & (b[0x759] == 1 || b[0x759] == 3 || b[0x759] == 4 ? 1 : 2))) return 0;   /* MatchTopTurret 0x18016cf80 / MatchBottomTurret 0x18016c790 */
    if (cust) return llb_types == 0x20 || (b[0x6ca] < 5 && ((llb_types >> b[0x6ca]) & 1));
    return b[0x1f0] < 5 && ((llb_types >> b[0x1f0]) & 1);
}

/* ---- the numbers */
static int llb_lathe_op(int oc) { return (unsigned)(oc - 0x3c) <= 0xc || (unsigned)(oc - 0xc9) <= 0x23; }   /* op_is_lathe */
/* TpPartOpList::FirstOpUsingLatheTool(slot, but the op being made) */
static int llb_used(int32_t slot) {
    for (int i = 0; i < F.nops; i++) if (F.ops[i].raw && F.ops[i].raw_n >= LFN_OP + 0x548 && llb_lathe_op(F.ops[i].opcode) && r32(F.ops[i].raw + LFN_OP + 0x544) == slot) return 1;
    for (int j = 0; j < ncamops; j++) if (camops[j]->p.type == CAM_LFACE && camops[j]->p.lf_new && camops[j]->p.lf_slot == slot) return 1;
    return 0;
}
/* CAxisCombination::ActiveTurret of an op's combination (op +0x11bc) is TURRET (no lathe machine: every op counts, FUN_180a9c610) */
static int llb_on_turret(int32_t combo, int32_t group, int turret) {
    int t; char e[200];
    if (turret < 0) return 1;
    return la_combo_turret(&F, group, combo, &t, e, sizeof e) && t == turret;
}
static int llb_num_used(int32_t num, int32_t group, int turret) {
    for (int i = 0; i < F.nltl; i++) {                                       /* the lathe tools: group body +0x9dc, number +0x76c; their first op */
        const uint8_t *b = F.ltl[i].body; if (F.ltl[i].lib || F.ltl[i].n < LT_BODY_SIZE || r32(b + 0x76c) != num || (group > 0 && r32(b + 0x9dc) != group)) continue;
        for (int k = 0; k < F.nops; k++) if (F.ops[k].raw && F.ops[k].raw_n >= LFN_OP + 0x11c0 && llb_lathe_op(F.ops[k].opcode) && r32(F.ops[k].raw + LFN_OP + 0x544) == r32(b)) {
            if (llb_on_turret(r32(F.ops[k].raw + LFN_OP + 0x11bc), group, turret)) return 1;
            goto next;                                                       /* FirstOpUsingLatheTool: only the first op is looked at */
        }
        for (int j = 0; j < ncamops; j++) if (camops[j]->p.type == CAM_LFACE && camops[j]->p.lf_new && camops[j]->p.lf_slot == r32(b)) {
            LaCombo c; char e[200];                                          /* an op made here: its combination is its tool's (SetAxisComboInfo) */
            if (turret < 0 || (la_axis_combo_for_tool(&F, group, b, F.ltl[i].n, &c, e, sizeof e) && c.turret == turret)) return 1;
            break;
        }
        next:;
    }
    for (int k = 0; k < F.ntools; k++) {                                     /* the mill assemblies an op uses */
        if (F.tools[k].num != num || F.tools[k].asm_mgroup == 9999 || (group > 0 && F.tools[k].asm_mgroup != group)) continue;
        for (int i = 0; i < F.nops; i++) if (F.ops[i].raw && F.ops[i].raw_n >= LFN_OP + 0x11c0 && !llb_lathe_op(F.ops[i].opcode) && F.ops[i].slot >= 0 && F.ops[i].slot == F.tools[k].slot) {
            if (llb_on_turret(r32(F.ops[i].raw + LFN_OP + 0x11bc), group, turret)) return 1;
            break;
        }
        for (int j = 0; j < ncamops; j++) if (camops[j]->p.type != CAM_LFACE && camops[j]->p.tool_num == num) return 1;
    }
    return 0;
}
/* FUN_180170380 on a tool picked in Tool Selection: LATHETOOLCLASS::CalcToolNum 0x18014d650 (group 0 or the machine group's "Assign tool numbers
   sequentially" +0x11b8): the number := 1, then (edit_lathe_operation sets in_operation_mgr, so always slot +0x260 0x180a9c9e0 with the current op and
   its turret op +0x540) FUN_180a9c610: the first number no tool has that another op of the same turret uses; CalcToolOfs 0x18014d870 (control
   AddToToolRegister(0) == 0: offset = TlOfsAmt(0) + number, back offset = BOfsAmt(0) + number), CalcToolStation 0x18014d8e0 (UseHeadForTool(1): the number).
   0 = refused (ERR) */
static int llb_number(uint8_t *b, int32_t group, char *err, size_t errn) {
    if (group && !(F.grp_rec && F.grp_id == group)) { snprintf(err, errn, "the machine group's tool numbering settings are not in the part (group %d)", group); return 0; }
    if (group == 0 || F.grp_tcfg[0]) {
        int lathe = group && F.mach_ok && F.mach_type == 2;
        int32_t v = 1; while (llb_num_used(v, group, lathe && lf_rec ? *OPB(0x540) : -1)) v++;
        w32(b + 0x76c, v);
    }
    if (F.ctl0_found && F.ctl0_addreg == 0) { w32(b + 0x770, F.ctl0_lofs + r32(b + 0x76c)); w32(b + 0x774, F.ctl0_bofs + r32(b + 0x76c)); }
    if (F.ctl_found && F.ctl_head) w32(b + 0x9d8, r32(b + 0x76c));
    return 1;
}
/* CLtlPgCmn::SetToolOffsetsFromToolNum 0x1801b0690 (InitToolList's end): a tool an op uses shows and gives the offset TlOfsAmt(0) + number when the
   control has AddToToolRegister(0) == 0 (the tool system's copy; the part's record stays) */
static int32_t llb_offset(int i) {
    const uint8_t *b = F.ltl[i].body;
    return F.ctl0_found && F.ctl0_addreg == 0 && llb_used(r32(b)) ? F.ctl0_lofs + r32(b + 0x76c) : r32(b + 0x770);
}

/* ---- the texts */
/* Real2Str (mccore 0x18036bb20): "%*.*f", then every trailing '0' removed (the CRT of 2017 rounds a half away from zero: 0.03125 -> 0.0313) */
static const char *llb_real(char *t, size_t n, double v, int places) {
    double p = pow(10, places); v = (v < 0 ? -floor(-v * p + 0.5) : floor(v * p + 0.5)) / p;
    snprintf(t, n, "%.*f", places, v); for (size_t L = strlen(t); L && t[L - 1] == '0'; ) t[--L] = 0;
    return t;
}
/* Insert Info: the page's SetToolItemText 0x1801aff90 and Tool Selection's FUN_1801bae90 (mclatheres 4701 "R%s" / 4702 "R%s W%s" / 4703 "%s Dia.") */
static void llb_insert_info(const uint8_t *b, char *t, size_t n) {
    int pl = r32(b + 0x808) ? 3 : 4, ty = b[0x758] ? b[0x6ca] : b[0x1f0]; double u = mcam_is_metric(&F) ? 25.4 : 1; char a[40], w[40];
    if (ty == 4) { snprintf(t, n, "%s Dia.", llb_real(a, sizeof a, rdd(b + 0x200) * u, pl)); return; }          /* LDRILLTOOLCLASS::Diameter */
    llb_real(a, sizeof a, rdd(b + 0x128) * u, pl);
    if (ty != 2) { snprintf(t, n, "R%s", a); return; }
    int ix = r32(b + 0xf8), len = (int)strnlen((const char *)b + 0xa8, 0x50); char sh = ix >= 0 && ix < len ? (char)b[0xa8 + ix] : 'Z';   /* INSERTCLASS::Shape 0x18015c8c0 */
    double wd = strchr("nr", sh) ? rdd(b + 0x118) : strchr("pu", sh) ? rdd(b + 0x128) * 2 : rdd(b + 0x200);      /* Width / 2 x CornerRad / GRVINSERTCLASS::ShankWd */
    snprintf(t, n, "R%s W%s", a, llb_real(w, sizeof w, wd * u, pl));
}
static void llb_name(const uint8_t *b, char *t, size_t n) {                  /* LATHETOOLCLASS::Name 0x180153400: the outer spaces off */
    const char *s = (const char *)b + 4; int L = (int)strnlen(s, 0x50); while (L && *s == ' ') s++, L--; while (L && s[L - 1] == ' ') L--;
    snprintf(t, n, "%.*s", L, s);
}
static int llb_top(const uint8_t *b) { return b[0x759] == 1 || b[0x759] == 3 || b[0x759] == 4; }    /* is_turret_top (mccore 0x1800344b0) */

/* ---- the list (InitToolList + FillListCtrl 0x1801ab1a0: the tools of group 0 or the op's that pass the filter; SortLItems 0x1801b0d20: number *
   10000 + offset; ties: as they stand - the part's tools in file order, then the library's in GUID order) */
static long llb_key_of(int i) { return (long)r32(F.ltl[i].body + 0x76c) * 10000 + llb_offset(i); }
static void fill_tools(void) {
    llb_init();
    int32_t g = llb_group(); int *p = realloc(lf_ltl, sizeof *p * (size_t)(F.nltl + 1));
    lf_nltl = 0; if (!p) return;
    lf_ltl = p;
    for (int i = 0; i < F.nltl; i++) {
        if (F.ltl[i].n < LT_BODY_SIZE) continue;
        int32_t tg = r32(F.ltl[i].body + 0x9dc); if (tg != 0 && g && tg != g) continue;
        if (!llb_match(F.ltl[i].body)) continue;
        int k = lf_nltl++; long key = llb_key_of(i);
        while (k > 0 && llb_key_of(lf_ltl[k - 1]) > key) { lf_ltl[k] = lf_ltl[k - 1]; k--; }
        lf_ltl[k] = i;
    }
}
static int llb_row_of_slot(int32_t slot) { for (int r = 0; r < lf_nltl; r++) if (r32(F.ltl[lf_ltl[r]].body) == slot) return r; return -1; }
static int pick_row(int row, int keep_edits);
/* a row becomes the current tool: GetToolProperty; none: fLToolDefined = 0, the op's tool fields stay as they are */
static void llb_select(int row) { lf_row = -1; if (ls.on) return;   /* (an op that exists keeps its tool until a row is picked; SelectValidTool for newOp 0 NOT TRACED) */ if (row >= 0) pick_row(row, 1); }

/* ShowLibraryTools 0x180266220 (after the check 2229 and an empty Tool Selection): the list again; the current tool stays when it or a similar one is
   still listed, else SelectValidTool 0x1801af620: the first row */
static void llb_show_lib(void) {
    uint8_t cur[LT_BODY_SIZE]; int had = lf_row >= 0, row = -1;
    if (had) memcpy(cur, F.ltl[lf_ltl[lf_row]].body, sizeof cur);
    fill_tools();
    if (had) { int i = lfn_ltl_of_slot(&F, r32(cur)); char a[90], b[90];
               if (i >= 0) { llb_name(cur, a, sizeof a); llb_name(F.ltl[i].body, b, sizeof b); if (strcmp(a, b)) i = -1; }   /* the slot now another library tool's */
               if (i < 0) i = llb_exists(cur, llb_group());
               if (i >= 0) row = llb_row_of_slot(r32(F.ltl[i].body)); }
    if (row >= 0) { lf_row = row; return; }
    llb_select(lf_nltl > 0 ? 0 : -1);
}
/* UpdateFilteredTools 0x1802662f0 (check 276): the list again; the current row kept if still listed, else the first */
static void llb_refilter(void) {
    int32_t slot = lf_row >= 0 ? r32(F.ltl[lf_ltl[lf_row]].body) : -1;
    fill_tools();
    int row = slot >= 0 ? llb_row_of_slot(slot) : -1;
    if (row >= 0) lf_row = row; else llb_select(lf_nltl > 0 ? 0 : -1);
}
/* the same after another turret (UpdateFilteredTools's end, an op that exists as well): the first row is picked when the tool left the list, none -> fLToolDefined = 0 */
static void llb_refilter_pick(void) {
    int32_t slot = r32(OPB(0x544)); fill_tools();
    int row = llb_row_of_slot(slot); if (row >= 0) { lf_row = row; return; }
    lf_row = -1; if (lf_nltl > 0) { if (pick_row(0, 1)) return; lf_row = -1; return; }
    ls.notool = 1;
}
/* the page opens (OnInitDialog 0x180263a50): the previous op's tool, the filter, the list */
static void llb_open(int32_t prev_slot) {
    if (llb_show < 0) llb_setting(0);
    llb_drop(); llb_filter_init(prev_slot >= 0 ? lfn_ltl_of_slot(&F, prev_slot) : -1); lts_show = 0;
    llb_turret_init(); fill_tools();
}
static void llb_close(void) { if (show_lface && llb_show >= 0) llb_setting(1); llb_drop(); lf_nltl = 0; lts_show = 0; }
/* the page's OnOK 0x1801ad840: the op's tool becomes a part tool (an LTL_ID record of the op's group), the other library tools go; when no other op uses
   it the tool takes the op's tool number (+0x76c), station (+0x9d8) and offset (+0x770). Called before the op joins the part's ops */
static void llb_take(void) {
    int i = lf_ltl[lf_row], j = i; struct McLtl t = F.ltl[i];
    if (t.lib) { for (j = 0; !F.ltl[j].lib; j++) ; F.ltl[i] = F.ltl[j]; t.lib = 0; t.made = 1; F.ltl[j] = t; }
    if (!llb_used(r32(t.body))) {
        static const int AT[3][2] = { { 0x76c, 0x2e0 }, { 0x9d8, 0x53c }, { 0x770, 0x30c } };
        for (int k = 0; k < 3; k++) if (r32(t.body + AT[k][0]) != r32(OPB(AT[k][1]))) { w32(t.body + AT[k][0], r32(OPB(AT[k][1]))); if (!t.made) F.ltl[j].edited = 1; }
    }
}

/* ---- "Select library tool..." (CLToolPropBase::OnSelectToolPb 0x180264bb0 -> LatheToolLibrarySelect 0x180172980: CLatheToolSelectDlg, template 2542) */
const char *lts_col_name(int c) { static const char *N[5] = { "Number", "Type", "Tool Name", "Insert Info", "Turret" }; return c >= 0 && c < 5 ? N[c] : ""; }   /* InitList 0x1801bb090 */
/* LoadList 0x1801bbb60: the library's lathe tools passing the same filter, by number * 10000 + offset */
static int lts_load(const char *path) {
    char e[300];
    if (!llb_read(path, e, sizeof e)) { cui_message("Tool Selection", "%s", e); return 0; }
    if (path != lts_path) snprintf(lts_path, sizeof lts_path, "%s", path);
    int *p = realloc(lts_idx, sizeof *p * (size_t)(llb.n + 1)); if (!p) return 0;
    lts_idx = p; lts_n = 0; lts_row = -1;
    for (int i = 0; i < llb.n; i++) if (llb_match(llb.t[i].body)) {
        int k = lts_n++; long key = (long)r32(llb.t[i].body + 0x76c) * 10000 + r32(llb.t[i].body + 0x770);
        while (k > 0 && (long)r32(llb.t[lts_idx[k - 1]].body + 0x76c) * 10000 + r32(llb.t[lts_idx[k - 1]].body + 0x770) > key) { lts_idx[k] = lts_idx[k - 1]; k--; }
        lts_idx[k] = i;
    }
    return 1;
}
static void lts_open(void) { char p[1200]; if (lts_load(llb_library(p, sizeof p))) lts_show = 1; }
int lts_rows(void) { return lts_show ? lts_n : 0; }
const char *lts_library(void) { return lts_path; }
int lts_filter_on(void) { return llb_filter; }
void lts_pick(int row) { if (lts_show && row >= -1 && row < lts_n) lts_row = row; }
void lts_set_filter(int on) { if (lts_show) { llb_filter = on != 0; lts_load(lts_path); } }       /* Filter Active 25194 */
void lts_set_library(const char *path) { if (lts_show && path && path[0]) lts_load(path); }        /* OnChangeLibrary 0x1801bc410: after its file dialog */
void lts_cell(int row, int col, char *t, size_t n) {                                                /* SetToolItemText 0x1801bd9c0, report view */
    static const char *TY[6] = { "General Turning", "Threading", "Grooving/Parting", "Boring bar", "Drill/Tap/Reamer", "Custom" };   /* mclatheres 605 .. 625 */
    t[0] = 0; if (row < 0 || row >= lts_rows()) return;
    const uint8_t *b = llb.t[lts_idx[row]].body;
    switch (col) {
    case 0: snprintf(t, n, "T%.2d%.2d", r32(b + 0x76c), r32(b + 0x770)); break;
    case 1: { int k = b[0x758] ? 5 : b[0x1f0]; snprintf(t, n, "%s", k < 6 ? TY[k] : ""); break; }
    case 2: llb_name(b, t, n); break;
    case 3: llb_insert_info(b, t, n); break;
    case 4: snprintf(t, n, "%s", llb_top(b) ? "Top" : "Bottom"); break;
    }
}
void lts_cancel(void) { lts_show = 0; }      /* closed without OK: OnSelectToolPb ends, the page's list stays */
int lts_ok(void) {
    if (!lts_show) return 0;
    int32_t g = llb_group(); char e[300];
    snprintf(llb_path, sizeof llb_path, "%s", lts_path); llb_path_grp = g;    /* SetToolLibrary */
    lts_show = 0;
    if (lts_row < 0) { llb_show_lib(); return 1; }
    uint8_t b[LT_BODY_SIZE]; memcpy(b, llb.t[lts_idx[lts_row]].body, sizeof b);
    int32_t lib_slot = r32(b);
    int same = llb_exists(b, g);                                            /* with the library tools the page shows, as the tool system holds them */
    if (same >= 0) {
        /* mccoreres 5254 / 4909; ltl_make_description 0x1803ce460 of the tool found (4912, type names 3830..3835). Its "do not show again" check is not here */
        static const char *TY[6] = { "General Turning Tool", "Threading Tool", "Grooving Tool", "Boring Bar", "Drilling Tool", "Custom Tool" };
        const uint8_t *s = F.ltl[same].body; int k = s[0x758] ? 5 : s[0x1f0]; char d[200], q[400];
        snprintf(d, 0x77, "T%.2d%.2d: %s - %.80s", r32(s + 0x76c), r32(s + 0x770), k < 6 ? TY[k] : "", (const char *)s + 4);
        snprintf(q, sizeof q, "A similar tool (%s) already exists in tool list.  Add another?", d);
        if (!(cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Lathe Tool Manager", q) : cui_script_yes)) { llb_refilter(); return 1; }
    }
    llb_drop();                                                             /* the part's tools as they were, then the slot, the numbers, the group */
    if (!llb_number(b, g, e, sizeof e)) { llb_refilter(); cui_message("Tool Selection", "%s", e); return 0; }
    /* CheckLToolName 0x1803cb0a0 looks for a similar tool of the same slot (mode 7 compares op_tool_info +0x264): the new slot is free, so the name stays */
    int at = llb_append(b, llb_open_slot(lib_slot), g); if (at < 0) return 0;
    F.ltl[at].made = 1; doc_dirty = 1;                                       /* store_ent_assoc(.., 8): in the part at once, whatever the sheet's end */
    int32_t slot = r32(F.ltl[at].body);
    fill_tools();
    int row = llb_row_of_slot(slot); llb_select(row < 0 ? (lf_nltl > 0 ? 0 : -1) : row);
    return 1;
}

/* ---- the pictures: LATHETOOLCLASS::MakeBitmap 0x180180bc0 at the report view's size (IconSize 0x180180150: display type 1 -> 16; CLtlPgCmn::MakeToolIcons
   0x1801accd0 / CLatheToolSelectDlg::MakeLibIcons 0x1801bbe60): the holder polygon (body +0x910) then the insert's (+0x848), both byte pairs up to
   0xff, scaled size / 254 * 0.9 + a margin, drawn when they have more than 3 entries; none: a red square. The insert's colour is InsertUp 0x1801801a0's
   (top turret xor right spindle xor IsCCW +0x800; the op angles' part is 0 for a list); colours: config 5014 / 5016 / 5018 (lathe_rapid.c, Q-LR2).
   The page marks the tools other ops use with a green tick */
static int llb_poly(const uint8_t *q, int size, int vtl, int (*o)[2]) {
    int n = 0; while (n < 100 && q[2 * n] != 0xff) n++;
    if (n <= 3) return 0;
    double s = size / 254.0; int m = (int)(size * 0.09999999999999998 * 0.5);
    for (int k = 0; k < n - 1; k++) {
        int x = q[2 * k], y = q[2 * k + 1];
        if (!vtl) o[k][0] = (int)(x * s * 0.9 + m), o[k][1] = (int)(s * 0.9 * y + m);
        else o[k][0] = (int)(y * s * 0.9 + m), o[k][1] = size / 2 * 2 - (int)(x * s * 0.9 + m);
    }
    o[n - 1][0] = o[0][0]; o[n - 1][1] = o[0][1];
    return n;
}
static void llb_picture(const uint8_t *b, int tick, LtlPicture *o) {
    memset(o, 0, sizeof *o); o->size = 16;
    int vtl = 0; const struct McGrpLathe *g = lfn_lathe_group(&F, NULL, 0);    /* CCNCMachine::VTL 0x18007bce0: this +0xdc = machine body +4 */
    for (int i = 0; g && F.lgrp_mach && i < F.nlgrp; i++) if (F.lgrp[i].id == g->id)
        for (int k = 0; k < F.nmdrec; k++) if (F.mdrec[k].sub == 22 && F.mdrec[k].idn == F.lgrp_mach[i] && F.mdrec[k].n > 4) vtl = F.mdrec[k].body[4] != 0;
    o->nh = llb_poly(b + 0x910, o->size, vtl, o->h); o->ni = llb_poly(b + 0x848, o->size, vtl, o->i);
    int top = llb_top(b), right = b[0x75a] != 0, ccw = r32(b + 0x800) != 0;
    int up = top == right ? ccw : !ccw;
    static const int key[3] = { 5014, 5016, 5018 }, dflt[3] = { 116, 138, 14 }; int v[3];
    for (int k = 0; k < 3; k++) { char t[64], *e = NULL; mcam_config_value(mcam_is_metric(&F), key[k], t, sizeof t); long x = strtol(t, &e, 10); v[k] = t[0] && e != t && x >= 0 && x <= 255 ? (int)x : dflt[k]; }
    mc_col(v[0], o->hc); mc_col(up ? v[2] : v[1], o->ic);
    if (tick) {   /* MoveTo / LineTo x 2, pen 3, 0x00c000 */
        int a = 2, r = o->size - 5, d = (r - 1) / 3;
        o->tick = 1; o->t[0][0] = a; o->t[0][1] = r - d; o->t[1][0] = (r - a) / 3 + a; o->t[1][1] = r - 1; o->t[2][0] = r; o->t[2][1] = 1;
    }
}
void ltl_row_picture(int row, LtlPicture *o) {
    if (row < 0 || row >= lf_nltl) { memset(o, 0, sizeof *o); return; }
    const uint8_t *b = F.ltl[lf_ltl[row]].body; llb_picture(b, llb_used(r32(b)), o);
}
void lts_row_picture(int row, LtlPicture *o) {
    if (!lts_show || row < 0 || row >= lts_rows()) { memset(o, 0, sizeof *o); return; }
    llb_picture(llb.t[lts_idx[row]].body, 0, o);
}

/* ---- the project lines (ours): a tool added here or whose numbers a sheet wrote: LTOOL idn(0 = made) slot bytes, then LTH hex lines */
void ltl_project_write(FILE *f) {
    for (int i = 0; i < F.nplanes_list; i++) {                               /* the lathe Tplanes added here: LTPLANE id m[9] org[3] name */
        const McamPlaneInfo *q = &F.planes_list[i]; if (!q->made) continue;
        fprintf(f, "LTPLANE %d", q->id); for (int k = 0; k < 9; k++) fprintf(f, " %.17g", q->m[k]); for (int k = 0; k < 3; k++) fprintf(f, " %.17g", q->org[k]);
        fprintf(f, " %s\n", q->name);
    }
    for (int i = 0; i < F.nltl; i++) {
        const struct McLtl *t = &F.ltl[i]; if (t->lib || !(t->made || t->edited)) continue;
        fprintf(f, "LTOOL %d %d %u\n", t->made ? 0 : t->idn, r32(t->body), t->n);
        for (uint32_t k = 0; k < t->n; k += 400) { fputs("LTH ", f); for (uint32_t j = k; j < k + 400 && j < t->n; j++) fprintf(f, "%02x", t->body[j]); fputc('\n', f); }
    }
}
int ltl_project_read(const char *line) {
    static int at = -1; static uint32_t pos;
    if (!strncmp(line, "LTPLANE ", 8)) {
        McamPlaneInfo g; memset(&g, 0, sizeof g); int ps = 0; double *m = g.m, *o = g.org;
        if (sscanf(line + 8, "%d %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf%n", &g.id, m, m + 1, m + 2, m + 3, m + 4, m + 5, m + 6, m + 7, m + 8, o, o + 1, o + 2, &ps) == 13 && g.id > 7) {
            const char *nm = line + 8 + ps; if (*nm == ' ') nm++; snprintf(g.name, sizeof g.name, "%.*s", (int)strcspn(nm, "\r\n"), nm);
            g.cls = 2; g.is_plane = 1; g.wofs = -1; g.disp = 1; g.ptype = 1; planes_add_lathe(&g);
        }
        return 1;
    }
    if (!strncmp(line, "LTOOL ", 6)) {
        int idn = 0, slot = 0; unsigned n = 0; at = -1; pos = 0;
        if (sscanf(line + 6, "%d %d %u", &idn, &slot, &n) != 3 || n != LT_BODY_SIZE) return 1;
        uint8_t z[LT_BODY_SIZE] = { 0 };
        for (int i = 0; i < F.nltl; i++) if (idn ? F.ltl[i].idn == idn : (F.ltl[i].n >= 4 && r32(F.ltl[i].body) == slot)) at = i;   /* made here, but the part has the slot: it was saved into it */
        if (at >= 0 && F.ltl[at].n != n) { at = -1; return 1; }
        if (at < 0) { if (idn) return 1; if ((at = llb_append(z, slot, 0)) >= 0) F.ltl[at].made = 1; } else if (!F.ltl[at].made) F.ltl[at].edited = 1;
        return 1;
    }
    if (!strncmp(line, "LTH ", 4)) {
        for (const char *q = line + 4; at >= 0 && pos < F.ltl[at].n && q[0] && q[1] && q[0] != '\n' && q[0] != '\r'; q += 2) { unsigned v; if (sscanf(q, "%2x", &v) != 1) break; F.ltl[at].body[pos++] = (uint8_t)v; }
        return 1;
    }
    return 0;
}

/* SetDialogText 0x180265b50: a metric part's feed unit radios - mclatheres 747 "mm/rev", 749 "mm/min", 736 "microns" - 405 / 416 / 419 always,
   5192..5194 for the ops 0x3e / 0x42 / 0x44 / 0xd0, 1304..1306 for 0x3c / 0xd8; else the template's inch texts (the others stay inch, as there) */
const char *lface_unit_label(const LfCtl *c) {
    static const char *MM[3] = { "mm/rev", "mm/min", "microns" };
    if (c->page != 0 || !mcam_is_metric(&F)) return c->text;
    int o = lface_opcode;
    switch (c->id) {
    case 405: return MM[0]; case 416: return MM[1]; case 419: return MM[2];
    case 5192: case 5193: case 5194: return o == 0x3e || o == 0x42 || o == 0x44 || o == 0xd0 ? MM[c->id - 5192] : c->text;
    case 1304: case 1305: case 1306: return o == 0x3c || o == 0xd8 ? MM[c->id - 1304] : c->text;
    }
    return c->text;
}
static int ltl_script(const char *st, const char *arg) {   /* tests: ltsel:ROW, ltsfilter:0|1, ltslib:PATH, ltsok, ltscancel, ltsdump[:N] - the Tool Selection dialog */
    if (!strcmp(st, "ltsel") && arg) { lts_pick(atoi(arg)); return 1; }
    if (!strcmp(st, "ltsname") && arg) { char t[100]; for (int r = 0; r < lts_rows(); r++) { lts_cell(r, 2, t, sizeof t); if (strstr(t, arg)) { lts_pick(r); printf("    opdlg ltsel row %d\n", r); return 1; } } printf("    (no library tool \"%s\")\n", arg); return 1; }
    if (!strcmp(st, "ltsfilter") && arg) { lts_set_filter(atoi(arg)); return 1; }
    if (!strcmp(st, "ltslib") && arg) { lts_set_library(arg); return 1; }
    if (!strcmp(st, "ltsok")) { lts_ok(); return 1; }
    if (!strcmp(st, "ltscancel")) { lts_cancel(); return 1; }
    if (!strcmp(st, "ltsdump")) {
        const char *b = strrchr(lts_path, '/');
        printf("    opdlg ltsel show %d library %s filter %d row %d/%d\n", lts_show, b ? b + 1 : lts_path, llb_filter, lts_row, lts_rows());
        for (int r = 0, m = arg ? atoi(arg) : 1 << 30; r < lts_rows() && r < m; r++) { printf("      list %s", r == lts_row ? ">" : " "); for (int c = 0; c < 5; c++) { char t[100]; lts_cell(r, c, t, sizeof t); printf(" %s |", t); } printf("\n"); }
        return 1; }
    if (!strcmp(st, "ltldump")) {            /* the part's lathe tools */
        for (int i = 0; i < F.nltl; i++) { const uint8_t *b = F.ltl[i].body; if (F.ltl[i].n < LT_BODY_SIZE || F.ltl[i].lib) continue;
            printf("      list ltool slot %d T%d offset %d station %d group %d%s%s \"%.80s\"\n", r32(b), r32(b + 0x76c), r32(b + 0x770), r32(b + 0x9d8), r32(b + 0x9dc), F.ltl[i].made ? " made" : "", F.ltl[i].edited ? " edited" : "", (const char *)b + 4); }
        return 1; }
    return 0;
}
