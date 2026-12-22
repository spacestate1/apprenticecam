/* mp_nciloop_probe.c - probing in the NCI loop (Renishaw stage 1, formats/probe_post1.md). #included by mp_nciloop.c.
 * mcpost.dll (dump ~/mastercam-re/work/mp/mcpost_all.c):
 *   CPostRunComponents: UnAssembleProbeOption @18011b3f0, ValidatedProbeOn1042 @18011b740, PostSupportsProbe @1801187f0,
 *     GetProbeActiveOutputOption @180117db0, CheckPreventStartOfFile @180117530, Set/GetOutputNcProbe (+0x13de)
 *   CPostReadNci: CaptureCommentParameter @1800fcc40 (1056 part), MarkNciCommentParameterTrigger @1801010b0 (+0x54 part),
 *     ReadNciData @180106df0 (1040..1043), ReadContinue @1801017c0, ReadContinueOnProbe @180101940,
 *     ProbeSectionProcess @1801014c0, ProbeSectionEndProcess @1801013e0, ProbeForceToolChange @1801012b0,
 *     ReadLoopCommentProbeOutput @180105d40, CommentProbeOutput @1800fe1a0, CommentProbeHeadTailOutput @1800fe080,
 *     ProbeCommentBufferCallOnPath @180101270
 *   CPostOutput::CommandVariableOutput @1800d9960 (comment_probe$, probe_head$, inhibit_probe$, uninhibit_probe$,
 *     uninhibit_eof_probe$)
 * Every rule is gated by PostSupportsProbe() (+0x1150 != 0), which only a 1042 record in the NCI can turn on: NCI without
 * probe blocks runs exactly as before. */

static int comment_post_call(Nci *N, NCom *c);

/* CPostRunComponents::PostSupportsProbe @1801187f0 */
static int prb_on(Nci *N) { return N->r->probe_opt != 0; }

/* CPostRunNciUtil::IsProbeType @1801276d0: type 0 = any of 0x96..0x99, else that type */
static int prb_type(int t, int want) { return want == 0 ? (t >= 0x96 && t <= 0x99) : t == want; }

/* GetProbeActiveOutputOption @180117db0 */
static short prb_active_opt(Nci *N, int p)
{
    unsigned o = N->r->probe_opt;
    if (o == 0) return -1;
    if (p == 0) return (o & 4) ? 2 : (o & 2) ? 1 : 0;
    return (o & 0x10000) ? 2 : 0;
}

/* CPostVersion +0x38 = the [POST_VERSION] line's O field (written back as "O%llu" by GetPostFileVersionLine @1801ef870);
   GetVersionLineMastercamOptionSupported(1) @1801efad0 = its bit 0 */
static unsigned long long prb_version_o(Nci *N)
{
    const char *v = N->r->p->version_line;
    if (!v) return 0;
    const char *h = strrchr(v, '#');
    const char *s = h ? h + 1 : v;
    for (; *s; s++)
        if ((*s == 'O' || *s == 'o') && (s == v || s[-1] == ' ' || s[-1] == '\t') && isdigit((unsigned char)s[1]))
            return strtoull(s + 1, NULL, 10);
    return 0;
}

/* CPostRunComponents::UnAssembleProbeOption @18011b3f0 (x_probe_opt$ decimal digits -> +0x1150) */
static void prb_unassemble(Nci *N, long v)
{
    MpRun *r = N->r;
    unsigned o = 0;
    int ver = (prb_version_o(N) & 1) != 0;
    if (!ver) r->probe_1154 |= 0x800;
    /* CPostComponents::GetMastercamOptionMp @18004caf0: sx_support_mc$ read with sscanf "%u" (CPostFindVars::Process) */
    unsigned mcopt = 0;
    int si = mp_str_find(r, "sx_support_mc$");
    if (si >= 0 && mp_get_str(r, si)) sscanf(mp_get_str(r, si), "%u", &mcopt);
    r->probe_opt = 0;
    if (!(mcopt & 1)) { r->probe_1154 |= 0x1000 | 0x204; return; }
    if (!ver) { r->probe_1154 |= 0x204; return; }
    long a = v / 10000000;
    if (a == 1) o |= 0x4000000; else if (a == 2) o |= 0x8000000; else if (a == 3) o |= 0xc000000;
    long m = v % 10000000;
    o |= (m / 1000000) ? 0x2000000 : 0x1000000;
    m %= 1000000;
    a = m / 100000; m %= 100000;
    o |= a == 1 ? 0x200000 : a == 2 ? 0x400000 : a == 3 ? 0x800000 : 0x100000;
    a = m / 10000; m %= 10000;
    o |= a == 1 ? 0x40000 : a == 2 ? 0x80000 : 0x20000;
    o |= (m / 1000) ? 0x10000 : 0x8000;
    m %= 1000;
    a = m / 100; m %= 100;
    o |= a == 1 ? 0x1000 : a == 2 ? 0x2000 : a == 3 ? 0x4000 : 0x800;
    switch (m / 10) {
    case 1: o |= 0x20; break; case 2: o |= 0x40; break; case 3: o |= 0x80; break;
    case 4: o |= 0x100; break; case 5: o |= 0x200; break; case 6: o |= 0x400; break;
    default: o |= 0x10;
    }
    a = m % 10;
    o |= a == 1 ? 2 : a == 2 ? 0xa : a == 3 ? 4 : 1;
    r->probe_opt = o;
}

/* ValidatedProbeOn1042 @18011b740: the first 1042 sets the post return mode 1 (SetMcamPostReturnMode @180051520:
   pst_return_mode$ = UnAssemblePostReturnMode(1)) and decodes x_probe_opt$. Returns 1 when that was done before. */
static int prb_validate_1042(Nci *N)
{
    if (N->r->mcam_ret_mode & 1) return 1;
    N->r->mcam_ret_mode = 1;
    V("pst_return_mode$") = 1.0;
    prb_unassemble(N, (long)V("x_probe_opt$"));
    return 0;
}

/* CheckPreventStartOfFile @180117530 */
static int prb_check_prevent_sof(Nci *N, int f9)
{
    unsigned o = N->r->probe_opt;
    if (prb_on(N) && !f9 && N->r->tt_38e != -2 && (o & 0x5000)) { N->r->tt_38e = -1; return 1; }
    return 0;
}

/* SetOutputNcProbe @18011b240 */
static void prb_set_out(Nci *N, int v) { N->r->out_nc_probe = (short)v; }

static void prb_msg(Nci *N, int id, const char *what)
{
    /* CPostMessages::AddRunGeneralMsg (ours: printed) */
    fprintf(stderr, "mp: run message %#x (%s) at NCI record %d\n", id, what, N->nrec);
}

/* ---- read time (ReadNciData order) */
static void prb_push(NCom **a, int *n, int *c, int g, const char *t, double line, unsigned fl)
{
    push_com(a, n, c, g, t, line, fl);
}

/* CaptureCommentParameter's 1056 branch (code 0x420). FL = the flags so far (0x8000 when in a probe block). Returns 1 = the
   record is consumed here, 0 = it goes on as a normal comment (0x1150 & 0x400) with *G possibly 0x3ee */
static int prb_capture_1056(Nci *N, int *g, const char *text, double line, unsigned *fl)
{
    unsigned o = N->r->probe_opt;
    *fl |= 4;                                              /* (+0x393 == 0: _MCAssert) */
    if (!prb_on(N) || (o & 0x10)) return 1;                /* dropped */
    if (o & 0x400) { if (o & 0x2000000) *g = 0x3ee; return 0; }
    int t = N->tool_op_rd;                                 /* +0x24d0 */
    if (!(o & 0x40) || (!prb_type(t, 0x98) && !prb_type(t, 0x99))) {
        unsigned f = *fl | (~(N->pend >> 8) & 0x10000);
        prb_push(&N->pr.lst, &N->pr.nlst, &N->pr.clst, *g, text, line, f);
        int idx = N->pr.nlst - 1;
        if ((o & 0x80) || (o & 0x40)) {
            if (!(N->pr.pend54 & 0x1000000)) N->pr.p78 = idx;
            N->pr.pend54 |= 0x1000000;
        } else {
            if (!(N->pend & RF_PCOMM)) N->pr.p78 = idx;
            N->pend |= RF_PCOMM;
        }
    } else if (prb_type(t, 0x98)) prb_push(&N->pr.head, &N->pr.nhead, &N->pr.chead, *g, text, line, *fl);
    else prb_push(&N->pr.tail, &N->pr.ntail, &N->pr.ctail, *g, text, line, *fl);
    return 1;
}

/* MarkNciCommentParameterTrigger's +0x54 part (param_2 = +0x393). Returns 0 when the function returns early (+0x392 set
   and not a 1003): the +0x50 part is skipped too */
static int prb_mark54(Nci *N, NRec *rc, int in_probe)
{
    if (N->pr.pend54 == 0 || in_probe) return 1;
    if (N->rd_eof && rc->g != 0x3eb) return 0;
    rc->fl |= N->pr.pend54;
    if (N->pr.nlst > 0) N->pr.lst[N->pr.nlst - 1].fl |= 0x20000;
    rc->prb = N->pr.p78;
    N->pr.pend54 = 0;
    return 1;
}
/* the +0x50 part's probe bit (0x1000000, only with param_2 == 0) */
static void prb_mark50(Nci *N, NRec *rc, int in_probe)
{
    if (in_probe || !(N->pend & RF_PCOMM)) return;
    if (N->pr.nlst > 0) N->pr.lst[N->pr.nlst - 1].fl |= 0x20000;
    rc->prb = N->pr.p78;
}

/* ReadNciData for 1040..1043 (flag 1 already set by the caller) */
static void prb_read_marker(Nci *N, int g)
{
    if (g == 0x412) {
        if (!N->pr.need_bett && !(N->r->mcam_ret_mode & 1)) {   /* BuildEnhancedToolTable's ValidatedProbeOn1042 (ours: here) */
            prb_validate_1042(N);
            N->pr.need_bett = 1;
        }
        N->pr.act394 = prb_active_opt(N, 0);
        N->probe_on = 1;
    } else if (g == 0x413) {
        if (prb_on(N) && !N->pr.c115a) prb_msg(N, 0x2714, "probe block of an op of type 150 without a tool change");
        N->probe_on = 0;
    }
}

/* ---- the read loop */
/* ReadContinueOnProbe @180101940 */
static int prb_continue_on(Nci *N, int flag) { return !(prb_on(N) && flag && N->pr.act394 == 2); }

/* ProbeSectionEndProcess @1801013e0 */
static int prb_section_end(Nci *N, char *p)
{
    unsigned o = N->r->probe_opt;
    if (!*p) return 0;
    if (N->pr.act394 == 1) {
        if (!(o & 8) || prb_type(N->pr.t114c, 0x98)) { prb_set_out(N, 0); *p = 0; }
        if (!prb_type(N->pr.t114c, 0x99)) return 1;
        if (prb_type(N->pr.op24d4, 0x96)) return 1;
    } else if (N->pr.act394 == 2) { *p = 0; return 1; }
    prb_set_out(N, 0);
    *p = 0;
    return 1;
}

/* ReadContinue @1801017c0 for a record with flag 1 (param_6 = 1: the read loop). Always "do not continue" */
static void prb_read_continue(Nci *N, NRec *rc)
{
    if (rc->g == 0x412) {
        N->pr.c1148 = 1; N->pr.c1149 = 1; N->pr.c114a = 0;
        if (prb_on(N)) V("probe_active$") = 1.0;
    } else if (rc->g == 0x413) {
        N->pr.c1148 = 0; N->pr.c1149 = 0; N->pr.c114a = 1;
        if (prb_on(N)) {
            int t = N->pr.t114c;
            V("probe_active$") = ((prb_type(t, 0x96) || prb_type(t, 0x97)) && (N->r->probe_opt & 8)) ? 3.0 : 0.0;
            prb_section_end(N, &N->pr.c114a);
        }
    }
}
/* the lookahead's ReadContinue (param_3 = +0x1158, param_6 = 0) */
static void prb_lookahead_marker(Nci *N, NRec *rc)
{
    if (rc->g == 0x412) N->pr.c1158 = 1;
    else if (rc->g == 0x413) N->pr.c1158 = 0;
}

/* ProbeSectionProcess @1801014c0 */
static void prb_section(Nci *N, NRec *rc)
{
    if (!(rc->fl & RF_PROBE)) {
        if (prb_on(N)) prb_section_end(N, &N->pr.c114a);
        return;
    }
    if (rc->g == 999 && N->pr.c1149) N->pr.t114c = (short)N->tool_op;
    if (N->pr.act394 != 1) {
        if (N->pr.act394 != 2) { prb_set_out(N, 2); return; }
        N->pr.c1149 = 0; prb_set_out(N, 0);
        return;
    }
    if ((prb_type(N->pr.t114c, 0x96) || prb_type(N->pr.t114c, 0x97)) && (N->r->probe_opt & 8)) return;
    prb_set_out(N, 1);
    N->pr.c1149 = 0;
}

/* ProbeForceToolChange @1801012b0 (tool changes 1000 / 1001 / 1002, before rd1000) */
static void prb_force_tlchg(Nci *N, NRec *rc)
{
    if (!prb_on(N)) return;
    if (rc->fl & 0x4000000) {
        VP("force_tlchg$") = V("force_tlchg$");
        if (rc->g0 == 1000) V("force_tlchg$") = 2.0;
        else if (rc->g0 == 0x3e9) V("force_tlchg$") = 3.0;
        else if (rc->g0 == 0x3ea) V("force_tlchg$") = 4.0;
    }
    N->pr.c1159 = N->pr.c1148;
}

/* ReadLoopCommentProbeOutput @180105d40 */
static int prb_rl_output(Nci *N, NRec *rc)
{
    if (rc->prb < 0 || !(rc->fl & RF_PCOMM) || (N->pr.lst[rc->prb].fl & 0x2000)) return 1;
    unsigned o = N->r->probe_opt;
    short sv = N->r->out_nc_probe;
    double sg = V("gcode$"), sl = V("nci_line$");
    int now = 0, start = rc->prb, ok = 1, last = -1;
    double pa = V("probe_active$");
    if (!(o & 0x20)) {
        if (o & 0x80) now = !(pa != 0.0 && (rc->g != 999 || V("synctool_op$") == 150.0));
    } else now = pa == 0.0 || rc->g == 999;
    if (now) { prb_set_out(N, 0); if (N->pr.l80 >= 0) start = N->pr.l80; }
    int reached = 0;
    for (int i = start; i >= 0 && i < N->pr.nlst; i++) {
        NCom *c = &N->pr.lst[i];
        last = i;
        if (!(o & 0x40) && !N->header_done && !(o & 0x4000000)) {
            if (BC(N->r, "pheader$") || 4 < STATUS(N->r)) N->header_done = 1;
            else { ok = 0; goto out; }
        }
        if (now) {
            c->fl |= 0x3000;
            AR(N, (double)c->g, "gcode$");
            AR(N, (double)c->g, "gnci$");
            N->gcode = c->g;
            SSET(N->r, "scomm$", c->text);
            AR(N, (double)strlen(c->text), "commlng$");
            AR(N, c->line, "nci_line$");
            if (!BC(N->r, "pcomment_probe$") && 4 < STATUS(N->r)) { ok = 0; goto out; }
            SSET(N->r, "scomm$", "");
            if (i == rc->prb) reached = 1;
            else if (!reached) continue;
            if (c->fl & 0x20000) break;
        } else {
            if (!(c->fl & 0x1000)) V("comm_cnt_probe$") += 1.0;
            if (c->fl & 0x20000) break;
        }
    }
    if (now) { N->pr.l80 = -1; N->pr.l88 = -1; V("comm_cnt_probe$") = 0.0; }
    else if (N->pr.l80 < 0) { N->pr.l80 = rc->prb; N->pr.l88 = last; }
out:
    V("gcode$") = sg;
    *VR(N->r, "nci_line$", 2) = sl;
    prb_set_out(N, sv);
    return ok;
}

/* CommentProbeOutput @1800fe1a0. Returns 0 on a postblock failure, else 1 (none) / 2 (output) */
static int prb_comment_output(Nci *N)
{
    if (N->pr.l80 < 0 || V("comm_cnt_probe$") <= 0.0) { N->pr.l80 = -1; return 1; }
    short sv = N->r->out_nc_probe;
    prb_set_out(N, 0);
    int n = 0, ok = 1, i = N->pr.l80;
    for (; i < N->pr.nlst; i++) {
        NCom *c = &N->pr.lst[i];
        if (c->fl & 0x1000) continue;
        if (!comment_post_call(N, c)) { ok = 0; break; }
        c->fl |= 0x1000;
        n++;
        if (i + 1 >= N->pr.nlst || (N->pr.l88 == i && (double)n == V("comm_cnt_probe$")) || V("comm_cnt_probe$") <= (double)n) break;
    }
    V("comm_cnt_probe$") = 0.0;
    N->pr.l80 = -1; N->pr.l88 = -1;
    prb_set_out(N, sv);
    return ok ? 2 : 0;
}

/* CommentProbeHeadTailOutput @1800fe080 (HEAD 1 = head list, 0 = tail list) */
static int prb_head_tail(Nci *N, int head, int again)
{
    if (N->r->out_nc_probe != 0) return 1;
    NCom *a = head ? N->pr.head : N->pr.tail;
    int n = head ? N->pr.nhead : N->pr.ntail;
    if (n == 0) return 0;
    for (int i = 0; i < n; i++) {
        if (!again && (a[i].fl & 0x1000)) continue;
        if (!comment_post_call(N, &a[i])) return 0;
        a[i].fl |= 0x1000;
    }
    return 2;
}

/* ProbeCommentBufferCallOnPath @180101270 (after CommentBufferCallOnPath: CommentsBufferCallOnPath @1800fe3b0 with
   ReadNci +0x24da != 1, before it with 1) */
static int prb_buffer_on_path(Nci *N)
{
    if (N->tlkind == 0 && !(N->r->probe_opt & 0x40)) return prb_comment_output(N) != 0;
    return 1;
}

/* CommandVariableOutput's probe commands. Returns 1 handled, 0 not a probe command */
static int prb_cmd(Nci *N, int var)
{
    MpRun *r = N->r;
    unsigned o = r->probe_opt;
    if (var == vi(r, "comment_probe$")) {
        if (o & 0x300) prb_comment_output(N);
        /* else CommandVariableOutput returns 2: OutputVariable @1800dd320 case 900 -> caseD_389 (mcpost l.127087-127107) appends
           local_res20 = DAT_18020d4db = "" (no text, no pad) and clears the one-shot no_spc$ (this[0x1ba] = 0) */
        else r->nospc_once = 0;
        return 1;
    }
    if (var == vi(r, "probe_head$")) { if (prb_on(N)) prb_head_tail(N, 1, 0); return 1; }
    if (var == vi(r, "inhibit_probe$")) {
        if (N->pr.c1149) { prb_set_out(N, 1); V("probe_active$") = 2.0; N->pr.c1149 = 0; }
        return 1;
    }
    if (var == vi(r, "uninhibit_probe$")) {
        if (N->pr.c114a) {
            prb_set_out(N, 0); V("probe_active$") = 0.0; N->pr.c114a = 0;
            N->pr.t114c = (short)(int)V("synctool_op$");
            if ((o & 0x40) || (o & 0x80)) prb_comment_output(N);
        } else if (((o & 0x40) || (o & 0x80)) && V("probe_active$") == 0.0) prb_comment_output(N);
        return 1;
    }
    if (var == vi(r, "uninhibit_eof_probe$")) {
        if (prb_on(N)) { prb_set_out(N, 0); prb_head_tail(N, 0, 0); }
        return 1;
    }
    return 0;
}

/* comment_fx(a, b, MODE) with a numeric target (SolveFormulaVariable op_comment_fx, mcpost l.80441-80480): 5 = the output order
   +0x24d8 (a 0..5), 6 = probe comments before the others +0x24da (a 0 / 1), 7 = CommentProbeOutput, 8 / 9 = the head / tail list
   (again = 1); result 1 done (7..9: the call's return != 0), else 0. Returns 0 = another mode */
int mp_nci_comment_fx(MpRun *r, int mode, int a, double *res)
{
    Nci *N = (Nci *)r->nci;
    if (mode < 5 || mode > 9) return 0;
    *res = 0.0;
    if (!N) return 1;                                      /* (mcpost: always inside a run) */
    if (mode == 5) { if ((unsigned)a < 6) { N->comm_order = a; *res = 1.0; } }
    else if (mode == 6) { if ((unsigned)a < 2) { N->probe_first = a; *res = 1.0; } }
    else if (mode == 7) *res = prb_comment_output(N) != 0;
    else *res = prb_head_tail(N, mode == 8, 1) != 0;
    return 1;
}

/* comment_fx modes 3 / 4 (mp_eval_fn.c): the comment list (CPostRunComponents +0x18) / the probe comment list (+0x88) - their lengths */
int mp_nci_comment_list(MpRun *r, int probe)
{
    Nci *N = (Nci *)r->nci;
    if (!N) return 0;
    return probe ? N->pr.nlst : N->ncom;
}

static void prb_free(Nci *N)
{
    for (int i = 0; i < N->pr.nlst; i++) free(N->pr.lst[i].text);
    for (int i = 0; i < N->pr.nhead; i++) free(N->pr.head[i].text);
    for (int i = 0; i < N->pr.ntail; i++) free(N->pr.tail[i].text);
    free(N->pr.lst); free(N->pr.head); free(N->pr.tail);
}
