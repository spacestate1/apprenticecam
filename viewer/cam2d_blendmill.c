/* cam2d_blendmill.c - 2D High Speed (op 134) style 4 "Blend Mill": mcmill FUN_1801b57a0 -> DoDrvCrv(3) (decomp/mcmill_all.c
 * l.35111; the module dumped in decomp/blendmill/drvcrv_module.c). Decode and citations: ../formats/hst2d_blend_mill.md ("bm N.N");
 * "l.N" = decomp/mcmill_all.c line N. Included by cam2d.c after cam2d_dyn.c (hst_record, hst_set_heights, hst_ht_byte, HstLink),
 * cam2d_remach_gen.c (the rm_* pock_bound port, rm_ccomp_pock = ccomp_pock) and cam3d_blend.c (pat = FUN_18002e1d0's point at XY
 * length, bl_spiral = FUN_18002fe10 / FUN_1800c53a0) - the 2D twin of the 3D Surface Finish Blend (formats/blend.md).
 *
 * Decoded and ported: the record -> parameter blocks (FUN_180035a10 l.38007-38160), dcGetCrvs FUN_180032740 (l.36071-37043: two
 * chains, the extensions, the side flag, the compensation through ccomp_pock, break_chain_to_points, the rulings), the passes
 * (FUN_180032020 l.35743-35848, Along FUN_180032280 l.35851-35981), the NCI writer FUN_1800349c0 (l.37384-37845: depth levels with
 * the break-through quirk, plunge_move / retract_move / clear_move of decomp/mccore_moves.c, first pass feed reduction, gr_lin_mill's
 * contour flags), the finish passes (record 0x1241: the walls of dcGetCrvs l.36758-36967, FUN_180094f20 -> FUN_180094540 with leads off,
 * comp Computer / Off: bm_finish, formats/hst2d_finish_passes.md 3).
 * Refused (op->error): the finish-pass cases bm_finish lists (leads, Control / Wear comp, Keep tool down), the HEM feed / speed override (prm_hem::OverrideFeedsAndSpeeds: NOT PORTED),
 * comp to tip record 0x1239 (the global comp_to_tip's consumer is NOT DECODED), chain sync sections (break_chain_to_points' sections:
 * chaining does not make them for this op), point chains and ccomp_pock results of more than one piece (pock_bounds_to_chains +
 * break_chain_to_points on them: NOT DECODED), tool / construction planes other than Top (world_to_view / FUN_1800361f0 frames).
 * No Mastercam oracle exists (bm 8): the op is marked unverified. */

/* ------------------------------------------------------------------------------------------------ geometry helpers */
/* a point on a pock_bound entity at length s from its start (creep_along_ent; lines / arcs, s clamped to the entity) */
static void bm_ent_at(const RmEnt *e, double s, double q[2]) {
    if (e->id == 'L') {
        double dx = e->a[2] - e->a[0], dy = e->a[3] - e->a[1], L = hypot(dx, dy), t = L > 0 ? s / L : 0;
        if (t < 0) t = 0; if (t > 1) t = 1;
        q[0] = e->a[0] + dx * t; q[1] = e->a[1] + dy * t; return;
    }
    if (e->id == 'A') {
        double L = e->a[2] * fabs(e->a[4]), t = L > 0 ? s / L : 0;
        if (t < 0) t = 0; if (t > 1) t = 1;
        double a = e->a[3] + e->a[4] * t; q[0] = e->a[0] + e->a[2] * cos(a); q[1] = e->a[1] + e->a[2] * sin(a); return;
    }
    q[0] = e->a[0]; q[1] = e->a[1];
}
static double bm_ent_len(const RmEnt *e) { return e->id == 'L' ? hypot(e->a[2] - e->a[0], e->a[3] - e->a[1]) : e->id == 'A' ? e->a[2] * fabs(e->a[4]) : 0.0; }
static double bm_bound_len(const RmB *b) { double L = 0; for (int i = 0; i < b->n; i++) L += bm_ent_len(&b->e[i]); return L; }
/* the point at creep length s along the bound (beyond the end: the end point) */
static void bm_bound_at(const RmB *b, double s, double q[2]) {
    double acc = 0;
    for (int i = 0; i < b->n; i++) {
        double l = bm_ent_len(&b->e[i]);
        if (s <= acc + l || i == b->n - 1) { bm_ent_at(&b->e[i], s - acc, q); return; }
        acc += l;
    }
    q[0] = q[1] = 0;
}
static void bm_ends(const RmEnt *e, double s[2], double en[2]) { bm_ent_at(e, 0, s); bm_ent_at(e, 1e300, en); }   /* get_gt_endpoints */
/* the tangent at the start (at = 0) / end (at = 1) of an entity, as dcGetCrvs computes it (l.36386-36411): line p2 - p1; arc at angle a:
   (-r sin a, r cos a) |sweep| for sweep > 0, (r sin a, -r cos a) |sweep| for sweep < 0, 0 for sweep 0; then FUN_180031530 normalises */
static void bm_tan(const RmEnt *e, int at, double t[2]) {
    if (e->id == 'L') { t[0] = e->a[2] - e->a[0]; t[1] = e->a[3] - e->a[1]; }
    else if (e->id == 'A' && e->a[4] != 0) {
        double a = e->a[3] + (at ? e->a[4] : 0.0), r = e->a[2], w = fabs(e->a[4]);
        if (e->a[4] > 0) { t[0] = -r * sin(a) * w; t[1] = r * cos(a) * w; } else { t[0] = r * sin(a) * w; t[1] = -r * cos(a) * w; }
    } else { t[0] = t[1] = 0; }
    double L = hypot(t[0], t[1]); if (L > 0) { t[0] /= L; t[1] /= L; }
}

/* chain_to_pock_bound for a flat chain of points, lines and arcs (cam2d_remach_gen.c rm_chain_bound + 'P') */
static RmB *bm_chain_bound(const McamFile *f, const Chain *ch, char *err, size_t errn) {
    RmB *b = rm_b_new(ch->n);
    for (int i = 0; i < ch->n; i++) {
        const Ent *E = &f->ents[ch->ent[i]]; int r = ch->rev[i]; RmEnt *x = &b->e[i];
        if (E->type == E_LINE) { V3 u = r ? E->b : E->a, v = r ? E->a : E->b; x->id = 'L'; x->a[0] = u.x; x->a[1] = u.y; x->a[2] = v.x; x->a[3] = v.y; }
        else if (E->type == E_ARC && E->vw == 0) { x->id = 'A'; x->a[0] = E->c.x; x->a[1] = E->c.y; x->a[2] = E->r; x->a[3] = r ? E->a0 + E->sw : E->a0; x->a[4] = r ? -E->sw : E->sw; }
        else if (E->type == E_POINT) { x->id = 'P'; x->a[0] = E->a.x; x->a[1] = E->a.y; }
        else { rm_b_free(b); snprintf(err, errn, "Blend Mill: a chain entity of type 0x%x (chains_to_pock_bounds of splines / tilted arcs) is not ported here", E->type); return NULL; }
    }
    b->valid = 1; rm_b_info(b);
    return b;
}

/* ------------------------------------------------------------------------------------------------ the engine */
typedef struct { double *p; int n; } BmPass;   /* a pass: n points x y z (z = 0: the writer drops it, world_to_2d) */
typedef struct {
    MB *b; const CamParams *p; HstLink lk; int ret_on; double tol;
    double feed, plunge, rrate;          /* record 0x378 (tool block +0x30), link op +0x318 = 0x380, op +0x320 = 0x388 */
    HstHts h;                            /* set_heights(d, t) in force: init / retract / clear depths */
    double px, py, pz;                   /* prev_gr_nci_pt */
    int has_prev;
} BmW;
/* gr_lin_mill (decomp/mccore_moves.c gr_lin_mill): one NCI record, rapid (code 0) or feed (1), flags = the contour flags (lin +0x40) */
static void bm_lin(BmW *w, int code, double x, double y, double z, double f, int flags) {
    mv(w->b, code == 0, x, y, z, code == 0 ? 0 : f);
    w->b->m[w->b->n - 1].ctf = flags;
    w->px = x; w->py = y; w->pz = z; w->has_prev = 1;
}
/* mccore plunge_move 0x18089ed00 (decomp/mccore_moves.c), the facing-island branch off (pock_facing_islands = 0 here) */
static void bm_plunge(BmW *w, double x, double y, double z, int *down, int first) {
    if (!*down) {
        if (w->lk.clr_on) { if (w->tol + w->h.init < w->h.clr && w->tol + z < w->h.clr && first) bm_lin(w, 0, x, y, w->h.clr, 0, 0); }
        else if (w->ret_on && w->tol + w->h.init < w->h.ret && w->tol + z < w->h.ret && first) bm_lin(w, 0, x, y, w->h.ret, 0, 0);
        bm_lin(w, 0, x, y, w->tol + z < w->h.init ? w->h.init : z, 0, 0);
    } else if (w->has_prev && hypot(w->px - x, w->py - y) > w->tol) {
        bm_lin(w, 1, x, y, w->pz, w->feed, 0);                 /* op +0x310 at the previous point's height */
    }
    bm_lin(w, 1, x, y, z, w->plunge, 0);                       /* op +0x318 */
    *down = 1;
}
/* mccore retract_move 0x18089f390: returns *zout */
static void bm_retract(BmW *w, double x, double y, double z, double *zout, int *down) {
    double o = z;
    if (!(w->lk.rapid_ret || w->h.init <= w->tol + z)) { bm_lin(w, 1, x, y, w->h.init, w->rrate, 0); o = w->h.init; }   /* op +0x320 */
    if (w->ret_on) { if (w->tol + o < w->h.ret) { bm_lin(w, 0, x, y, w->h.ret, 0, 0); o = w->h.ret; } }
    else if (w->lk.clr_on) { if (w->tol + o < w->h.clr) { bm_lin(w, 0, x, y, w->h.clr, 0, 0); o = w->h.clr; } }
    else if (w->tol + o < w->h.init) { bm_lin(w, 0, x, y, w->h.init, 0, 0); o = w->h.init; }
    *zout = o; *down = 0;
}
/* mccore clear_move 0x18089e6a0 */
static void bm_clear(BmW *w, double x, double y, double z, int *down) {
    if (!w->lk.rapid_ret && w->tol + z < w->h.init) { bm_lin(w, 1, x, y, w->h.init, w->rrate, 0); z = w->h.init; }
    if (w->lk.clr_on) { if (w->tol + z < w->h.clr) bm_lin(w, 0, x, y, w->h.clr, 0, 0); }
    else if (w->ret_on) { if (w->tol + z < w->h.ret) bm_lin(w, 0, x, y, w->h.ret, 0, 0); }
    else if (w->lk.rapid_ret && w->tol + z < w->h.init) bm_lin(w, 0, x, y, w->h.init, 0, 0);
    *down = 0;
}

static void bm_pass_rev(BmPass *P) {   /* FUN_18002fb10 (l.34126): the pass's points in reverse order */
    for (int i = 0, j = P->n - 1; i < j; i++, j--) for (int k = 0; k < 3; k++) { double t = P->p[3 * i + k]; P->p[3 * i + k] = P->p[3 * j + k]; P->p[3 * j + k] = t; }
}
static void bm_passes_free(BmPass *P, int n) { for (int i = 0; i < n; i++) free(P[i].p); free(P); }

/* ------------------------------------------------------------------------------------------------ finish passes (formats/hst2d_finish_passes.md) */
/* dcGetCrvs l.36833-36935: the finish wall X reversed - entities in reverse order, lines swap their ends, arcs start += sweep (wrapped into
   (-2pi, 2pi) with tol_exref), sweep negated */
static RmB *bm_fin_reverse(const RmB *x, double tol) {
    RmB *r = rm_b_new(x->n);
    for (int k = 0; k < x->n; k++) {
        RmEnt e = x->e[x->n - 1 - k];
        if (e.id == 'L') { double a0 = e.a[0], a1 = e.a[1]; e.a[0] = e.a[2]; e.a[1] = e.a[3]; e.a[2] = a0; e.a[3] = a1; }
        else if (e.id == 'A') {
            e.a[3] += e.a[4];
            if (e.a[3] > 2 * M_PI - tol) e.a[3] -= 2 * M_PI; else if (e.a[3] < tol - 2 * M_PI) e.a[3] += 2 * M_PI;
            e.a[4] = -e.a[4];
        }
        r->e[k] = e;
    }
    r->n = x->n; r->valid = 1; r->isl = x->isl; rm_b_info(r);
    return r;
}
/* FUN_180056be0 (decomp/mcmill_ctour.c l.7329) for one finish pass with no leads, no tabs, 2D: the records 2..n (pock_bound_to_ctour: entity
   i ends on record i + 2; record 1 = the start, reached by plunge_move) at depth z, each a line or one arc record (mb_tag_arc) - written with
   no contour flags, as the contour port's pass writer (cam2d.c pass / cam2d_remach_gen.c rm_emit) */
static void bm_fin_write(BmW *w, const RmB *pc, double z, double f) {
    for (int i = 0; i < pc->n; i++) {
        const RmEnt *e = &pc->e[i];
        if (e->id == 'L') { bm_lin(w, 1, e->a[2], e->a[3], z, f, 0); continue; }
        if (e->id != 'A') continue;
        double r = e->a[2], tl = w->p->tol > 0 ? w->p->tol : 0.001;
        double step = r > tl ? 2 * acos(1 - tl / r) : M_PI / 8; if (step > M_PI / 90) step = M_PI / 90;
        int k = (int)ceil(fabs(e->a[4]) / step); if (k < 2) k = 2;
        int k0 = w->b->n;
        for (int j = 1; j <= k; j++) { double t = e->a[3] + e->a[4] * j / k; bm_lin(w, 1, e->a[0] + r * cos(t), e->a[1] + r * sin(t), z, f, 0); }
        mb_tag_arc(w->b, k0, e->a[0], e->a[1], e->a[4] < 0);
    }
}
/* FUN_180094540 (decomp/mcmill_hst2d_dyn.c l.4515-4882; formats/hst2d_finish_passes.md 1-2): the parts both callers share */
typedef struct { int npass, comp, p6; char side; double spacing, stock, D, minfil, feed; const char *who; } FinPrm;
/* the pass count, offsets, side and the refusals (FUN_180051990 with leads off). style 3 / 4; feed0 = op +0x310 as the caller left it */
static int fin_prm(const uint8_t *rec, uint32_t rn, int style, double Ddef, double feed0, FinPrm *q, char *err, size_t errn) {
#define FB(o) ((int)rec[o])
#define FD(o) rdd_rec(rec, rn, o)
    q->who = style == 2 ? "Dynamic Contour" : style == 3 ? "Peel Mill" : "Blend Mill";
    q->npass = (int)(rec[0x1780] | rec[0x1781] << 8 | rec[0x1782] << 16 | (uint32_t)rec[0x1783] << 24);   /* op +0x1718 */
    q->spacing = FD(0x1788); q->D = FD(0x350); if (!(q->D > 0)) q->D = Ddef;                          /* op +0x1720, +0x2e8 */
    /* l.4683-4693: + the wall stock op +0x278 (0x2e0) for style 4, or for style 3 when it is > 0 */
    double st = FD(0x2e0); q->stock = style == 4 || (style == 3 && st > 0.0) ? st : 0.0;
    q->comp = (int)(int16_t)(rec[0x5d0] | rec[0x5d1] << 8);                                             /* op +0x568 */
    /* l.4605-4614: FUN_180095000 runs with leads on (op +0x888 = record 0x8f0) + midpoint (0x990) on a closed bound, or when the first
       entity's parameter (+0x68) is strictly inside (tol, 1 - tol). chain_to_pock_bound (mccore 0x1805d40f0, work/ctour100/remach_helpers.c
       l.787-813) sets it to the chain's start parameter or 1 minus it; the generators take only whole first entities, so it is 0 or 1
       [inference: the extension lines dcGetCrvs / PreparePockBoundsPeel add hold 0 - RecordBoundaries_Add_PockBnd's entities, read as
       zeroed]: not called */
    if (FB(0x8f0)) { snprintf(err, errn, "%s finish passes with Lead In/Out (0x8f0): FUN_180051990's leads for FUN_180094540 are NOT DECODED here", q->who); return 0; }
    /* cc_in_computer / cc_in_control (cam2d_ops.c): Control / Wear / Reverse Wear add the writer's 41 / 42 / 140 codes - not ported for this path */
    if (q->comp != 0 && q->comp != 4) { snprintf(err, errn, "%s finish passes with comp type %d (0x5d0 Control / Wear): FUN_180051990 / FUN_180056be0 codes NOT DECODED here", q->who, q->comp); return 0; }
    /* FUN_180051990 l.56106-56160 with ctour_prm = op +0x1220 (set_ctour_prm l.48480, opcode 0x86 style < 5): +0x228 / +0x240 = records
       0x14b0 / 0x14c8 add further ccomp_pock_from_ctour calls */
    if (FD(0x14b0) > CAM_SYS_TOL || FD(0x14c8) > CAM_SYS_TOL) { snprintf(err, errn, "%s finish passes: records 0x14b0 / 0x14c8 (ctour_prm +0x228 / +0x240) set - NOT DECODED here", q->who); return 0; }
    q->minfil = rec[0x5d3] == 0 ? M_PI : rec[0x5d3] == 1 ? 0.785398 : 0.01;   /* set_min_fil_angle(op +0x56b) */
    /* l.4722-4730: style 3 / 4: 'R' when op +0x1206 (0x126e); else (style 2) 'R' when op +0x56a (0x5d2) == 1 */
    q->side = style == 2 ? (rec[0x5d2] == 1 ? 'R' : 'L') : (FB(0x126e) ? 'R' : 'L');
    q->p6 = FB(0x1298);                                                        /* ctour_prm +0x10 */
    /* l.4745-4758: feed / spindle overrides (op +0x145c -> op +0x310 = op +0x1450; op +0x145d -> op +0x328); FUN_180056be0 l.8117-8124 with
       the finish flag (param_14 = 1): op +0x13fc (record 0x1464) -> op +0x13f0 (0x1458), else op +0x310 */
    double fop = FB(0x14c4) ? FD(0x14b8) : feed0;
    q->feed = FB(0x1464) ? FD(0x1458) : fop;
    return 1;
}
/* pass i's path: 1 = *pc set, -1 = ok stays 0 (FUN_180094540 throws, l.4729-4733; the try wrapper FUN_180094f20 catches it and the
   callers do not read its flag: the wall ends), 0 = refused (err) */
static int fin_pass(const FinPrm *q, const RmB *wall, int i, RmB **pc, char *err, size_t errn) {
    /* l.4683-4693: d = (cc_in_computer ? D / 2 : 0) + (n - i - 1) x spacing + the stock above */
    double d = (q->comp == 0 ? q->D * 0.5 : 0.0) + (double)(q->npass - i - 1) * q->spacing + q->stock;
    *pc = NULL;
    if (fabs(d) > 1e-12) {
        /* FUN_1800518b0 -> FUN_180051990 (wrapper args from mcmill.dll 0x1800518b0-0x180051980): leads off, so only
           ccomp_pock_from_ctour(recs, 1, &n, d, side, ctour_prm +0x10 = record 0x1298, set_min_fil_angle(op +0x56b), ok) (l.56110-56160);
           ccomp_pock_from_ctour (decomp/mccore_ccomp_pock.c) keeps the first bound of ccomp_pock's result */
        const char *why = NULL; RmB *o = NULL;
        if (rm_ccomp_pock(wall, &o, d, q->side, q->minfil, q->p6, 0, 0, &why) || !o) {
            if (why) { snprintf(err, errn, "%s finish pass: MCCECalcContourOffset port refused: %s", q->who, why); return 0; }
            return -1;
        }
        *pc = rm_b_copy(o); rm_b_free_list(&o);
    } else if (q->comp == 4) *pc = rm_b_copy(wall);                             /* l.56161-56163: param_16 == 4 -> ok */
    else return -1;                                                            /* ok stays 0: thrown */
    if ((*pc)->n < 1) { rm_b_free(*pc); *pc = NULL; return -1; }
    return 1;
}
/* FUN_180053e70 (decomp/mcmill_all.c l.57488-57600; only computes, writes no NCI): the keep-tool-down link test of FUN_180094540 l.4770-4790.
   The bound = ctour_to_pock_bound of the wall's uncompensated records (local_168: the wall, as FUN_180095000 does not run here); the link
   = the line from prev_gr_nci_pt (P) to the pass start (S, record 1 of the compensated path, local_108 + 0x60); with cc_in_computer (comp
   Computer / Wear / Reverse wear) the two lines beside it at D / 2 (rotate_pt(S, P, 0, 1) + l_offset, l.57534-57541), else the line itself.
   bound_line_inters(bound, line, 0x32, ..) (mccore 0x1805e2120: cam2d_pock_zz.c zz_bound_line, the same port Pocket's zigzag uses) and the
   link fails when a crossing has t on the line strictly inside (0, 1) and lies farther than nc_tol from both its ends (l.57566-57580).
   1 = ok (local_1b8 = 1), 0 = failed. */
static int fin_kd_ok(const RmB *wall, double px, double py, double sx, double sy, int cc, double D) {
    Gt *g = calloc((size_t)wall->n + 1, sizeof(Gt)); int ng = 0;
    for (int i = 0; i < wall->n; i++) {
        const RmEnt *e = &wall->e[i]; Gt *t = &g[ng];
        if (e->id == 'L') { t->t = 'L'; t->a = pv(e->a[0], e->a[1]); t->b = pv(e->a[2], e->a[3]); ng++; }
        else if (e->id == 'A') { t->t = 'A'; t->c = pv(e->a[0], e->a[1]); t->r = e->a[2]; t->sa = e->a[3]; t->sw = e->a[4];
                                 t->a = pv(t->c.x + t->r * cos(t->sa), t->c.y + t->r * sin(t->sa)); t->b = pv(t->c.x + t->r * cos(t->sa + t->sw), t->c.y + t->r * sin(t->sa + t->sw)); ng++; }
    }
    ZB zb; memset(&zb, 0, sizeof zb); zb.l.e = g; zb.l.n = ng; ZBs B = { &zb, 1 };
    double L = hypot(sx - px, sy - py), nx = L > 0 ? -(sy - py) / L * D * 0.5 : 0, ny = L > 0 ? (sx - px) / L * D * 0.5 : 0;
    int nl = cc ? 2 : 1, ok = 1;
    for (int k = 0; k < nl && ok; k++) {
        double o = cc ? (k ? -1.0 : 1.0) : 0.0;
        PV l0 = pv(px + nx * o, py + ny * o), l1 = pv(sx + nx * o, sy + ny * o);
        ZI rec[0x34]; int n = 0;
        zz_bound_line(&B, 0, l0, l1, 0x32, rec, &n);
        for (int i = 1; i <= n && ok; i++) {
            double t = rec[i].t;
            if (0.0 < t && t < 1.0 && g_nc_tol < hypot(l0.x - rec[i].p.x, l0.y - rec[i].p.y) && g_nc_tol < hypot(l1.x - rec[i].p.x, l1.y - rec[i].p.y)) ok = 0;
        }
    }
    free(g);
    return ok;
}
/* FUN_180094540 with plunge_retract (param_6) = 1, the Blend Mill caller's (FUN_1800349c0 l.37787; formats/hst2d_finish_passes.md 3). wall = one
   bound of the finish list DAT_1804a8240; top = top_of_stock; z = the level's depth; level / last = local_5368 / local_5374[0]. Returns 0 with
   err set on a refusal. */
static int bm_finish(BmW *w, const uint8_t *rec, uint32_t rn, const RmB *wall, double top, double z, int level, int last, char *err, size_t errn) {
    /* l.4597-4599: style 2..4, op +0x11d9 (record 0x1241) on, and op +0x1228 (record 0x1290) set or the last level */
    if (!FB(0x1241) || (!FB(0x1290) && level != last)) return 1;
    FinPrm q; if (!fin_prm(rec, rn, 4, w->p->tool_dia, w->feed, &q, err, errn)) return 0;
    /* l.4770-4790: keep tool down (op +0x860 = record 0x8c8) and the start farther than nc_tol from prev_gr_nci_pt: the link test FUN_180053e70
       (fin_kd_ok) on the wall; when it fails FUN_1801afb70(0, op, P, z, top, 0) = set_heights(z, z), set_heights(z, top) (decomp/mcmill_hst2d_dyn.c
       l.6053-6066) - the heights the plunge_move below uses. It passes: the heights stay (FUN_180094fb0 skipped them after the last pass) */
    int first = 1;                                                               /* local_1b7[0]: FUN_180056be0 clears it (l.8106 / 8115, param_5 = 0) */
    for (int i = 0; i < q.npass; i++) {
        RmB *pc = NULL; int r = fin_pass(&q, wall, i, &pc, err, errn);
        if (r == 0) return 0;
        if (r < 0) return 1;
        double s2[2], e2[2]; bm_ends(&pc->e[0], s2, e2);
        int down = 0; double zo;                                                 /* local_1b7[1] */
        if (FB(0x8c8) && w->has_prev && g_nc_tol < hypot(s2[0] - w->px, s2[1] - w->py)
            && !fin_kd_ok(wall, w->px, w->py, s2[0], s2[1], q.comp == 0, q.D)) w->h = hst_set_heights(w->p, top, &w->lk, z, top);
        bm_plunge(w, s2[0], s2[1], z, &down, first);                             /* l.4807-4810 */
        /* FUN_180056be0's record 1: code param_5 = 0 (a rapid) to the start at z (decomp/mcmill_ctour.c l.8092-8110) - where plunge_move left the
           tool, so ct_lin_mill writes nothing; bnci_wr_ctour_marker(1, 1, 1, z, top, ..) + FUN_1801afb60 (returns 1): no motion (the Blend port
           writes no markers) */
        bm_fin_write(w, pc, z, q.feed); first = 0;
        bm_retract(w, w->px, w->py, z, &zo, &down);                              /* l.4840-4845 */
        /* FUN_180094fb0 (l.99950): i < n - 1 -> op +0x860 (0x8c8); else op +0x800 (record 0x868) and level != last -> op +0x829 (0x891).
           When 0: FUN_1801afb70 = set_heights(z, z) (unless the last pass of the last level) then set_heights(z, top) - no motion */
        int keep = i < q.npass - 1 ? FB(0x8c8) : (FB(0x868) && level != last ? FB(0x891) : 0);
        if (!keep) w->h = hst_set_heights(w->p, top, &w->lk, z, top);
        rm_b_free(pc);
    }
    return 1;
}
/* ---- Peel Mill (style 3): CHST2DProcess +0x340 and the finish group (formats/hst2d_finish_passes.md 4) */
/* PreparePockBoundsPeel l.8243-8713: one finish wall with its extension lines. rev: the bound reversed (bm_fin_reverse), the exit line first
   (E + T(1) x ext_exit -> E) and the entry line last (S -> S - T(0) x ext_entry); else the entry line first (S - T(0) x ext_entry -> S) and
   the exit line last (E -> E + T(1) x ext_exit). S / T(0): the first entity's start / unit start tangent, E / T(1): the last entity's end /
   unit end tangent; a line only when that entity is not a point and its length > this +0x48 (record 0x1288) */
static RmB *peel_fin_wall(const RmB *b, int rev, double ext_in, double ext_out, double tolP, double tol) {
    RmB *src = rev ? bm_fin_reverse(b, tol) : rm_b_copy(b), *r = rm_b_new(b->n + 2);
    const RmEnt *f = &b->e[0], *l = &b->e[b->n - 1];
    double S[2], E[2], T0[2], T1[2], tmp[2];
    bm_ends(f, S, tmp); bm_ends(l, tmp, E); bm_tan(f, 0, T0); bm_tan(l, 1, T1);
    int k = 0, lin_in = f->id != 'P' && tolP < ext_in, lin_out = l->id != 'P' && tolP < ext_out;
    RmEnt x; memset(&x, 0, sizeof x); x.id = 'L';
    if (rev ? lin_out : lin_in) {
        if (rev) { x.a[0] = E[0] + T1[0] * ext_out; x.a[1] = T1[1] * ext_out + E[1]; x.a[2] = E[0]; x.a[3] = E[1]; }
        else { x.a[0] = T0[0] * -1.0 * ext_in + S[0]; x.a[1] = S[1] + T0[1] * -1.0 * ext_in; x.a[2] = S[0]; x.a[3] = S[1]; }
        r->e[k++] = x;
    }
    for (int i = 0; i < src->n; i++) r->e[k++] = src->e[i];
    if (rev ? lin_in : lin_out) {
        if (rev) { x.a[0] = S[0]; x.a[1] = S[1]; x.a[2] = T0[0] * -1.0 * ext_in + S[0]; x.a[3] = T0[1] * -1.0 * ext_in + S[1]; }
        else { x.a[0] = E[0]; x.a[1] = E[1]; x.a[2] = T1[0] * ext_out + E[0]; x.a[3] = E[1] + T1[1] * ext_out; }
        r->e[k++] = x;
    }
    r->n = k; r->valid = 1; r->isl = b->isl; rm_b_info(r); rm_b_free(src);
    return r;
}
/* The Peel finish group of one Execute (FUN_18029cb90 l.156-207): FUN_180094f20(wall, top, z, level) per bound of +0x340 with
   plunge_retract = 0, into "locBnci.tmp"; FUN_18029f830 keeps the motion records - code 0 / 1 as type 4 (flags 0 rapid / 2 feed), arcs as
   type 6 - and they reach OutputMotionToBnci as one group (local_53a == 2), written like the other groups (sVar15 = 3: rapids too). Per pass:
   FUN_180056be0's record 1 = a rapid at z to the start, then records 2..n at the finish feed. Appends to *r.
   Record 1 (decomp/mcmill_ctour.c): FUN_180094540 passes param_14 = 1 (l.4807-4809), so bVar50 / cStack_12b47 = 0 (l.7718-7719); its tab list
   param_13 = &local_148 = 0 (FUN_180094540 l.4600; read at l.7844), so the no-tab path; code NStack_12b84 = param_5 = 0 (l.8092-8110);
   gr_lin_mill(code 0, record 1's point, feed, depth) at l.9686-9690: a rapid NCI record, which FUN_18029f830 keeps as type 4 flags 0. */
static int peel_fin_recs(int style, const uint8_t *rec, uint32_t rn, double Ddef, double feed0, RmB *const *walls, int nwall, double z, McceRec **r, int *nr, char *err, size_t errn) {
    FinPrm q; if (!fin_prm(rec, rn, style, Ddef, feed0, &q, err, errn)) return 0;
    /* l.4762-4766: op +0x145d (0x14c5) sets op +0x328 for the passes. For Peel, OutputMotionToBnci (decomp/mcmill_hst2d.c l.4526-4528) writes
       bnci_wr_4(0, (double) op +0x1458) after the finish group's marker, which FUN_180045770 holds until after the group's first record
       (decomp/mcmill_all.c l.49236-49305), and FUN_180045770 gives the group's wr_sof the override rpm (l.49911-49923): the Peel port writes no
       group blocks (mcce_moves) - not ported. (Blend Mill and Dynamic Contour carry it: Move.dent 8) */
    if (FB(0x14c5)) { snprintf(err, errn, "%s finish passes with the spindle speed override (0x14c5): the S change is NOT PORTED here", q.who); return 0; }
    /* l.4770-4790: op +0x860 (0x8c8) runs FUN_180053e70 whatever param_6 is - it only computes (fin_kd_ok); its result picks FUN_1801afb60's flag
       8 (returns 1, no motion, l.6044-6049) and whether FUN_1801afb70 sets heights (set_heights only, l.6053-6066); with param_6 = 0 no
       plunge_move / retract_move reads them and FUN_18029f830 keeps only the motion records: no effect on the group (decoded 2026-12-10) */
    for (int w = 0; w < nwall; w++)
        for (int i = 0; i < q.npass; i++) {
            RmB *pc = NULL; int k = fin_pass(&q, walls[w], i, &pc, err, errn);
            if (k == 0) return 0;
            if (k < 0) break;
            *r = realloc(*r, sizeof(McceRec) * (size_t)(*nr + pc->n + 1));
            double s2[2], e2[2]; bm_ends(&pc->e[0], s2, e2);
            McceRec m; memset(&m, 0, sizeof m);
            m.id = 'L'; m.x1 = m.x2 = s2[0]; m.y1 = m.y2 = s2[1]; m.z0 = m.z1 = z; m.ce = 1; m.kind = 0;   /* record 1: the rapid */
            (*r)[(*nr)++] = m;
            for (int j = 0; j < pc->n; j++) {
                const RmEnt *e = &pc->e[j]; memset(&m, 0, sizeof m);
                if (e->id == 'L') { m.id = 'L'; m.x1 = e->a[0]; m.y1 = e->a[1]; m.x2 = e->a[2]; m.y2 = e->a[3]; }
                else if (e->id == 'A') { m.id = 'A'; m.cx = e->a[0]; m.cy = e->a[1]; m.r = e->a[2]; m.sa = e->a[3]; m.sw = e->a[4]; }
                else continue;
                m.z0 = m.z1 = z; m.feed = q.feed; m.kind = 2;
                (*r)[(*nr)++] = m;
            }
            rm_b_free(pc);
        }
    return 1;
}
#undef FB
#undef FD

/* PreparePockBoundsPeel's finish bounds CHST2DProcess +0x340 (decomp/mcmill_hst2d.c l.6630-6657, 6823-6836, 8243-8714) and their finish
   group (peel_fin_recs). c1 = NULL: one chain, side curves = ccomp_pock(chain, dR, 'R') and ccomp_pock(chain, dL, 'L') (min fillet
   set_min_fil_angle(2) = 0.01, flags 1, 0, 0); two chains (in PreparePockBoundsPeel's order, c0 first): the chains' bounds, or with the wall stock
   this +0x150 <= -tol their offsets by |stock| ('R' / 'L', l.6823-6834). local_260 = [first, second]; finish Climb (0x126e = 0): +0x340 =
   [the second reversed, the first], Conventional: [the first reversed, the second] (peel_fin_wall). ext_in / ext_out = local_248 / local_218 =
   the entry / exit extensions as the roughing takes them (l.7040-7062). Appends the group to *r; 0 = refused (op->error). */
static int peel_finish(const McamFile *f, CamOp *op, const uint8_t *rec, uint32_t rn, const Chain *c0, const Chain *c1, double dR, double dL,
                       double stock, double ext_in, double ext_out, double z, McceRec **r, int *nr) {
    char err[200] = ""; const double tol = CAM_SYS_TOL; int ok = 0;
    double tolP = rdd_rec(rec, rn, 0x1288);                                    /* this +0x48 (SetParams l.9241) */
    { const McSysTol *st = mc_systol_units(mcam_is_metric(f)); rm_tol = st->tol; rm_nc_tol = g_nc_tol; rm_chain_tol = st->chain_tol; }
    RmB *b0 = NULL, *b1 = NULL, *s[2] = { NULL, NULL }, *wl[2] = { NULL, NULL };
    if (!(b0 = bm_chain_bound(f, c0, err, sizeof err)) || (c1 && !(b1 = bm_chain_bound(f, c1, err, sizeof err)))) goto out;
    if (c0->cut0 != 0 || c0->cut1 != 0 || (c1 && (c1->cut0 != 0 || c1->cut1 != 0))) { snprintf(err, sizeof err, "Peel Mill finish passes: a chain with a partial first / last entity is not ported here"); goto out; }
    double dd[2] = { c1 ? -stock : dR, c1 ? -stock : dL };
    int offs = !c1 || stock <= -tol;
    for (int k = 0; k < 2; k++) {
        RmB *src = k == 0 || !c1 ? b0 : b1;
        if (!offs) { s[k] = rm_b_copy(src); continue; }
        if (fabs(dd[k]) <= 1e-12) { snprintf(err, sizeof err, "Peel Mill finish passes: ccomp_pock of a side at distance 0 (l.6649-6650) is NOT DECODED here"); goto out; }
        const char *why = NULL; RmB *o = NULL;
        if (rm_ccomp_pock(src, &o, fabs(dd[k]), k == 0 ? 'R' : 'L', 0.01, 1, 0, 0, &why) || !o) { snprintf(err, sizeof err, "Peel Mill finish side offset: MCCECalcContourOffset port refused: %s", why ? why : "no result"); goto out; }
        if (o->next) { rm_b_free_list(&o); snprintf(err, sizeof err, "Peel Mill finish passes: a side offset in several pieces (local_260's second bound) - NOT DECODED here"); goto out; }
        s[k] = o;
    }
    int conv = rec[0x126e] != 0;                                                 /* op +0x1206 */
    wl[0] = peel_fin_wall(s[conv ? 0 : 1], 1, ext_in, ext_out, tolP, tol);
    wl[1] = peel_fin_wall(s[conv ? 1 : 0], 0, ext_in, ext_out, tolP, tol);
    ok = peel_fin_recs(3, rec, rn, op->p.tool_dia, rdd_rec(rec, rn, 0x378), wl, 2, z, r, nr, err, sizeof err);
out:
    if (!ok) snprintf(op->error, sizeof op->error, "%s", err[0] ? err : "Peel Mill finish passes failed");
    if (b0) rm_b_free(b0); if (b1) rm_b_free(b1);
    for (int k = 0; k < 2; k++) { if (s[k]) rm_b_free_list(&s[k]); if (wl[k]) rm_b_free(wl[k]); }
    return ok;
}

/* ---- Dynamic Contour (style 2): FUN_1801b58f0's finish passes and FUN_180045770's links to and from them (formats/hst2d_finish_passes.md 5) */
/* FUN_1801b58f0 l.11533-11537 (decomp/mcmill_hst2d.c; call 0x1801b64e8, arguments from the disassembly): after each wall-stock piece's roughing
   (FUN_1801b07d0), FUN_180094f20(piece, top_of_stock, pock_depth, level, n_depth_cuts, plunge_retract = 0, &count, ok = param_2). FUN_180094540
   writes per pass bnci_wr_ctour_marker(1, 1, 1, z, top, 0, 0, 1, n_actual_depth_cuts, 0) and FUN_180056be0's records (record 1 = a rapid to the
   start). FUN_180045770(1, 0, ..) (l.11596; decomp/mcmill_all.c l.48858-49960) then rewrites the file ctour by ctour (no sort for opcode 0x86,
   l.49012-49014):
   - marker read (l.49030-49105): set_heights(depth, top) (l.49101);
   - a marker with +0x33 set (a finish pass, local_bea) is processed only when ctour_prm +8 (op +0x1228 = 0x1290) is set, its depth index +0x1c ==
     +0x34 (n_actual_depth_cuts) or there are no depth cuts (op +0x800 = 0x868) - else skipped whole (l.49907-49927); processed: op +0x310 =
     op +0x1450 with op +0x145c and op +0x328 = op +0x1458 with op +0x145d (restored at the next non-finish ctour, l.49136-49147);
   - the ctour's first record (bVar14, l.49500-49730: retract l.49620-49680, wr_sof l.49682, plunge l.49685-49725): not the first ctour, tool down, marker +0x36 = 0 (always here) and the record's end
     farther than nc_tol from the last point: set_heights(prev depth, prev depth), the same group (+0x18 = 1 for both) -> retract_move, then
     set_heights(depth, top); then wr_sof; then plunge_move(record end, depth, param_5 = first ctour) unless the tool is down at the same
     depth (within tol) and within tol of it (cancel_q_1000); the record itself is not written. The other records are copied as they are;
   - the end (l.49933-49950): set_heights(last depth, start top), init_depth = depth + op +0x128 when (op +0x111 or +0x121) and op +0x130,
     clear_move at the last point.
   FUN_1800451f0 (l.48660-48830) copies a chain's ctours to the further depths: marker depth index +1 per copy, top = the previous copy's depth.
   The roughing's own records and links stay cam2d_dyn.c's (mcce_moves); FUN_1801b07d0 (l.300263-300610) writes nothing for a rapid record but
   FUN_1801afb70's heights and, with its flag 0x10 (FUN_1801b58f0 always), no last FUN_1801afb70 - so the roughing before a finish ends at its
   last cutting record (gen_dyncontour_mcce drops the trailing rapid records there). */
struct DcLink_ { int fin; double bd0; };   /* the last ctour written was a finish pass; local_bd0 = the last ctour's depth */
static DcLink *dc_link_new(void) { return calloc(1, sizeof(DcLink)); }
static int dc_link_fin(const DcLink *L) { return L->fin; }
static void dc_link_depth(DcLink *L, double z) { L->bd0 = z; }
static BmW dc_bmw(MB *b, const CamParams *p, const uint8_t *rec, uint32_t rn, int fin) {
    BmW w; memset(&w, 0, sizeof w); w.b = b; w.p = p; w.tol = CAM_SYS_TOL;
    w.lk = (HstLink){ hst_ht_byte(p, rec, rn, 0x179), hst_ht_byte(p, rec, rn, 0x319), hst_ht_byte(p, rec, rn, 0x1a9), rdd_rec(rec, rn, 0x388) };
    w.rrate = rdd_rec(rec, rn, 0x388); w.ret_on = hst_ht_byte(p, rec, rn, 0x189);
    w.feed = fin && rec[0x14c4] ? rdd_rec(rec, rn, 0x14b8) : rdd_rec(rec, rn, 0x378);   /* op +0x310 as FUN_180045770 left it (plunge_move's tool-down feed) */
    w.plunge = rdd_rec(rec, rn, 0x380);
    if (b->n) { V3 e = lastp(b); w.px = e.x; w.py = e.y; w.pz = e.z; w.has_prev = 1; }
    return w;
}
/* FUN_180045770's link into a finish pass whose first record ends at (sx, sy, z): its block's 1002 holds the overrides (Move.dent 8 / 16) */
static void dc_link_in(BmW *w, int *down, const DcLink *L, double sx, double sy, double z, double top) {
    double zo;
    w->h = hst_set_heights(w->p, w->p->top_z, &w->lk, z, top);
    int first = !w->b->n;
    if (!first && *down && g_nc_tol < hypot(sx - w->px, sy - w->py)) {
        w->h = hst_set_heights(w->p, w->p->top_z, &w->lk, L->bd0, L->bd0);
        bm_retract(w, w->px, w->py, L->bd0, &zo, down);
        w->h = hst_set_heights(w->p, w->p->top_z, &w->lk, z, top);
    }
    if (!*down || CAM_SYS_TOL < fabs(L->bd0 - z) || CAM_SYS_TOL < hypot(sx - w->px, sy - w->py)) {
        g_sof_mb = w->b; g_sof_v = 1; g_sof_dent = 8 | 16;
        bm_plunge(w, sx, sy, z, down, first);                   /* param_5 = cVar31: 1 for the first ctour only (l.49684-49695) */
        if (g_sof_mb == w->b) { g_sof_mb = NULL; g_sof_dent = 0; }
    }
}
/* after a finish pass, the next ctour (the next piece's / copy's roughing, marker depth z, top) whose first cutting record (FUN_1801b07d0 writes
   nothing for the rapid records before it, l.300540-300560) ends at (nx, ny, nz): FUN_180045770 l.49620-49725 - set_heights(depth, top) at the
   marker (l.49101); tool down and the end farther than nc_tol: set_heights(bd0, bd0), retract_move (same group), set_heights(depth, top)
   (l.49620-49680); wr_sof (l.49682); local_bf1 = 0 (op +0x888 leads off, l.49088-49095) -> unless the tool is down, |bd0 - nz| <= tol and the end
   within tol (cancel_q_1000, l.49724), plunge_move(record end, its z dVar6, cVar31) (l.49704-49715) in place of the record. cVar31 (l.49685-
   49695): op +0x111 / +0x2b1 both set -> bVar13 (first ctour, 0 here), else bVar13 or another group -> 0 here (one group). 1 = the first record
   was replaced (the caller writes the records after it) */
static void dc_link_out(MB *b, const CamParams *p, const uint8_t *rec, uint32_t rn, int *down, DcLink *L, double nx, double ny, double nz, double z, double top) {
    BmW w = dc_bmw(b, p, rec, rn, 0); double zo;
    w.h = hst_set_heights(p, p->top_z, &w.lk, z, top);
    if (*down && g_nc_tol < hypot(nx - w.px, ny - w.py)) {
        w.h = hst_set_heights(p, p->top_z, &w.lk, L->bd0, L->bd0);
        bm_retract(&w, w.px, w.py, L->bd0, &zo, down);
        w.h = hst_set_heights(p, p->top_z, &w.lk, z, top);
    }
    if (!*down || CAM_SYS_TOL < fabs(L->bd0 - nz) || CAM_SYS_TOL < hypot(nx - w.px, ny - w.py)) {
        g_sof_mb = b; g_sof_v = 1; g_sof_dent = 0;
        bm_plunge(&w, nx, ny, nz, down, 0);
        if (g_sof_mb == b) { g_sof_mb = NULL; g_sof_dent = 0; }
    }
    L->fin = 0;
}
/* the end of FUN_180045770 when the last ctour was a finish pass (l.49933-49950) */
static void dc_link_end(MB *b, const CamParams *p, const uint8_t *rec, uint32_t rn, int *down, const DcLink *L) {
    BmW w = dc_bmw(b, p, rec, rn, 0);
    w.h = hst_set_heights(p, p->top_z, &w.lk, L->bd0, p->top_z);
    if ((w.lk.clr_on || w.ret_on) && hst_ht_byte(p, rec, rn, 0x198)) { double i = L->bd0 + rdd_rec(rec, rn, 0x190); w.h.init = i < L->bd0 ? L->bd0 : i; }
    bm_clear(&w, w.px, w.py, w.pz, down);
}
/* one wall-stock piece's finish passes at depth z (its marker's top): FUN_180094540 style 2 with param_6 = 0, linked by FUN_180045770. ne / ety /
   ent: the piece's entities (local_2dd8). 0 = refused or failed (op->error) */
static int dc_finish(CamOp *op, MB *b, const uint8_t *rec, uint32_t rn, int ne, const char *ety, const double *ent, double z, double top, int *down, DcLink *L) {
    const CamParams *p = &op->p; char err[200] = "";
    if (ne < 1) { snprintf(op->error, sizeof op->error, "Dynamic Contour finish passes: the piece's lines / arcs are not known here (chains_to_pock_bounds of other entities) - not ported"); return 0; }
    FinPrm q; if (!fin_prm(rec, rn, 2, p->tool_dia, rdd_rec(rec, rn, 0x378), &q, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); return 0; }
    RmB *wall = rm_b_new(ne);
    for (int i = 0; i < ne; i++) { wall->e[i].id = ety[i]; memcpy(wall->e[i].a, ent + 5 * i, sizeof(double) * 5); }
    wall->n = ne; wall->valid = 1; rm_b_info(wall);
    int ok = 1;
    for (int i = 0; i < q.npass && ok; i++) {
        RmB *pc = NULL; int r = fin_pass(&q, wall, i, &pc, err, sizeof err);
        if (r == 0) { snprintf(op->error, sizeof op->error, "%s", err); ok = 0; break; }
        /* ok stays 0: FUN_180094540 throws, FUN_180094f20's catch (0x1802de090) clears its ok flag = FUN_1801b58f0's param_2 (0x1801b64a7), which then
           ends the op unfinished (0x1801b64ed -> LAB_1801b6719) */
        if (r < 0) { snprintf(op->error, sizeof op->error, "Dynamic Contour finish pass %d: ccomp_pock_from_ctour has no result - FUN_180094540 throws and the op fails (FUN_1801b58f0 l.11537)", i + 1); ok = 0; break; }
        double s2[2], e2[2]; bm_ends(&pc->e[0], s2, e2);
        BmW w = dc_bmw(b, p, rec, rn, 1);
        dc_link_in(&w, down, L, s2[0], s2[1], z, top);
        bm_fin_write(&w, pc, z, q.feed);                      /* records 2..n as written (FUN_180056be0, param_14 = 1) */
        *down = 1; L->fin = 1; L->bd0 = z;
        rm_b_free(pc);
    }
    rm_b_free(wall);
    return ok;
}

#define BM_ERR(...) do { snprintf(op->error, sizeof op->error, __VA_ARGS__); goto fail; } while (0)
static int gen_blendmill(const McamFile *f, CamOp *op, MB *b) {
    CamParams *p = &op->p;
    const double tol = CAM_SYS_TOL, nct = g_nc_tol;            /* tol_exref, nc_tol_exref */
    uint32_t rn = 0; const Op *fo = NULL; uint8_t *rec = hst_record(f, p, &fo, &rn);
    RmB *bnd[2] = { NULL, NULL }, *off[2] = { NULL, NULL }, *off2[2] = { NULL, NULL }, *fin[2] = { NULL, NULL }; int nfin = 0; BmPass *P = NULL; int np = 0; double *C[2] = { NULL, NULL };
    if (!fo && rn > 0x1228) rec[0x1228] = 4;                    /* hst_record writes the style of the other HST types; Blend Mill = style 4 */
    /* op +0x800 / +0x829 (records 0x868 / 0x891, the Depth Cuts page) as the dialog holds them (CamParams): hst_record patches only the HST block
       (hst_patch_off), so a new op's record had the defaults op's (2026-12-10) */
    if (rn > 0x891) { rec[0x868] = p->mc_depth_on ? 1 : 0; rec[0x891] = p->mc_keep_down ? 1 : 0; }
    if (rn > 0x14c5 && rec[0x1241] && rec[0x14c5]) { int32_t v; memcpy(&v, rec + 0x14c0, 4); op->sof_rpm[0] = v; }   /* the finish block's 1002 rpm (Move.dent 8; nc_post.c) */
    if (rn < 0x17b8) BM_ERR("Blend Mill: no 2D High Speed record (Mastercam's default style-4 op is missing)");
#define RB(o) ((int)rec[o])
#define RD(o) rdd_rec(rec, rn, o)
#define RS(o) ((int)(int16_t)(rec[o] | rec[(o) + 1] << 8))
    /* FUN_1801b57a0 (l.303655): the op's own checks before DoDrvCrv(3) (GetProdEnableBits() & 6: the product bits, taken as clear) */
    /* prm_hem::OverrideFeedsAndSpeeds (mccore 0x1806c85b0, op +0x1698 = record 0x1700): (b3 && b2) || (b0 && b1); FUN_1800349c0 l.37494-37506 */
    if ((rec[0x1703] && rec[0x1702]) || (rec[0x1700] && rec[0x1701])) BM_ERR("Blend Mill with the HEM feed / speed override (prm_hem::OverrideFeedsAndSpeeds, FUN_1800349c0 l.37494) is NOT PORTED here");
    /* FUN_1800349c0 l.37766-37796: finish passes (op +0x11d9 = record 0x1241) through FUN_180094f20 -> FUN_180094540: bm_finish (its refusals
       are checked there, at the first wall) */
    int fin_on = RB(0x1241);
    /* FUN_180035a10 l.38055 / dcGetCrvs l.36302: heights +0x34 = op +0x11d1 = record 0x1239 -> the global comp_to_tip (the page's Tip comp
       writes 0x2f8, which this engine does not read - Mastercam's quirk, copied); the global's consumer is NOT DECODED */
    if (RB(0x1239)) BM_ERR("Blend Mill with record 0x1239 (comp_to_tip, dcGetCrvs l.36302) set: its consumer is NOT DECODED here");
    if (!cam_op_top(p)) BM_ERR("Blend Mill here needs the Top tool / construction plane (world_to_view / FUN_1800361f0 frames are NOT DECODED here)");
    /* FUN_180035a10 (l.38071-38097): the Blend block */
    int along = RB(0x1562), two_d = RB(0x1563), method = RS(0x1560), comp = (int)(rec[0x17a8] | rec[0x17a9] << 8 | rec[0x17aa] << 16 | (uint32_t)rec[0x17ab] << 24);
    double btol = RD(0x1288), frac = RD(0x1558), stepover = RD(0x1610);
    if (frac < tol) frac = 1.0;                                  /* l.38077-38081 */
    if (stepover < 0.0) stepover = 0.05;                        /* l.38085-38089: < A+0x70, 0 when read (the ctor's) */
    /* dcGetCrvs (l.36283-36288): chains_from_db(0), number_of_chains != 2 -> post_warning 2714; stepover < tol_exref -> post_warning 2819 */
    int nch = 0; const Chain *ch[2] = { NULL, NULL };
    for (int i = 0; i < op->nchains; i++) { if (op->chains[i].role || op->chains[i].avoid) continue; if (nch < 2) ch[nch] = &op->chains[i]; nch++; }
    if (nch != 2) BM_ERR("Finish/Blend needs exactly two chains");   /* mcmillres 2714 */
    if (stepover < tol) BM_ERR("Blend max. stepover is set to zero");   /* mcmillres 2819 */
    double D = RD(0x350);
    if (!(D > 0)) D = p->tool_dia;
    for (int c = 0; c < 2; c++) {
        /* a stored "Solid Chain" (TP_BND class 0x10000, solid_idn > 0): the edges are a SldToolPOp selection of Parasolid tags (sld_get_ToolP_Chains /
           FUN_18028e010, formats/mcam.md "Solid chains"); resolved on load by cam_solid_chain_expand (ExtractToolPChainInput: one chain per
           face loop / edge run, each its edges): taken as wireframe; unresolved (the other HST ports' top-face loop is a correlation, not used
           here): refused. Chains picked here in Solids mode are edge curves (cui_sldchain.c): taken as wireframe */
        if (ch[c]->solid_idn > 0 && ch[c]->solid_res == 0) BM_ERR("Blend Mill on a stored Solid Chain that is not resolved here (cam_solid_chain_loops: loop inputs, or a face / edge the replay does not match) - NOT DECODED");
        for (int k = 0; k < ch[c]->nmark; k++) if (ch[c]->mark[k].type == 2) BM_ERR("Blend Mill with chain sync sections (break_chain_to_points' sections, g_chain_sync_mode) is not ported here");
        if (ch[c]->cut0 != 0 || ch[c]->cut1 != 0) BM_ERR("Blend Mill: a chain with a partial first / last entity is not ported here");
    }
    /* step (l.36307-36316): Along with +0x44 = 1 and the fraction > A+0x70 (1e-6): stepover x fraction */
    double step = stepover;
    if (along == 1 && two_d == 1 && frac > 1e-6) step = stepover * frac;
    { const McSysTol *st = mc_systol_units(mcam_is_metric(f)); rm_tol = st->tol; rm_nc_tol = nct; rm_chain_tol = st->chain_tol; }
    char err[300] = "";
    for (int c = 0; c < 2; c++) if (!(bnd[c] = bm_chain_bound(f, ch[c], err, sizeof err))) BM_ERR("%s", err);
    /* 4.3 extensions (l.36334-36606): e = 0x1278 with 0x1240 on, x = 0x1280 with 0x1272 on; each > nc_tol: a line along the end tangent */
    double ee = RB(0x1240) ? RD(0x1278) : 0.0, xx = RB(0x1272) ? RD(0x1280) : 0.0;
    if (ee > nct || xx > nct) for (int c = 0; c < 2; c++) {
        RmB *o = bnd[c], *nb = rm_b_new(o->n + 2); int k = 0;
        if (o->e[0].id != 'P' && ee > nct) {                     /* entry, l.36377-36428 */
            double s[2], en[2], t[2]; bm_ends(&o->e[0], s, en); bm_tan(&o->e[0], 0, t); t[0] = -t[0]; t[1] = -t[1];
            RmEnt *x = &nb->e[k++]; x->id = 'L'; x->a[0] = t[0] * ee + s[0]; x->a[1] = s[1] + t[1] * ee; x->a[2] = s[0]; x->a[3] = s[1];
        }
        for (int i = 0; i < o->n; i++) nb->e[k++] = o->e[i];
        if (o->e[o->n - 1].id != 'P' && xx > nct) {              /* exit, l.36472-36540 */
            double s[2], en[2], t[2]; bm_ends(&o->e[o->n - 1], s, en); bm_tan(&o->e[o->n - 1], 1, t);
            RmEnt *x = &nb->e[k++]; x->id = 'L'; x->a[0] = en[0]; x->a[1] = en[1]; x->a[2] = en[0] + t[0] * xx; x->a[3] = en[1] + t[1] * xx;
        }
        nb->n = k; nb->valid = 1; rm_b_info(nb); rm_b_free(o); bnd[c] = nb;
    }
    if (comp < 5) {
        /* 4.4 side flag (l.36611-36697): P = start point, T = start tangent of each bound; cross(u, v) = ux vy - uy vx */
        int p1 = bnd[0]->e[0].id == 'P', p2 = bnd[1]->e[0].id == 'P', flag = 0;
        double P1[2], P2[2], T1[2], T2[2], en[2];
        bm_ends(&bnd[0]->e[0], P1, en); bm_ends(&bnd[1]->e[0], P2, en); bm_tan(&bnd[0]->e[0], 0, T1); bm_tan(&bnd[1]->e[0], 0, T2);
        if (!p1 && !p2) { double c1 = T1[0] * (P2[1] - P1[1]) - T1[1] * (P2[0] - P1[0]), c2 = T2[0] * (P1[1] - P2[1]) - T2[1] * (P1[0] - P2[0]); flag = c1 >= 0 && c2 < 0; }
        else if (p1 && !p2) { double c = T2[0] * (P1[1] - P2[1]) - T2[1] * (P1[0] - P2[0]); flag = !(c > 0); }
        else if (!p1 && p2) { double c = T1[0] * (P2[1] - P1[1]) - T1[1] * (P2[0] - P1[0]); flag = c > 0; }
        if (p1 || p2) BM_ERR("Blend Mill with a point chain: ccomp_pock of a point bound (dcGetCrvs l.36756) is NOT DECODED here");
        /* 4.5 compensation (l.36695-36771): r0 = D / 2 when 0x17a8 != 0; s = wall stock 0x2e0 (p->stock_xy: the page writes it, mcam_saveops.c)
           + n (op +0x1718 = 0x1780) x spacing (op +0x1720 = 0x1788) with finish passes on (l.36706-36709); d = r0 - s for Outside (4), r0 + s
           otherwise; the sides by 0x17a8 and the flag */
        double r0 = comp != 0 ? D * 0.5 : 0.0, s = p->stock_xy;
        if (fin_on) s += (double)(int)(rec[0x1780] | rec[0x1781] << 8 | rec[0x1782] << 16 | (uint32_t)rec[0x1783] << 24) * RD(0x1788);
        double d = comp == 4 ? r0 - s : r0 + s;
        for (int c = 0; c < 2; c++) {
            char side = 'R';
            if (comp == 0 || comp == 3) side = c == 0 ? (flag ? 'L' : 'R') : (flag ? 'R' : 'L');
            else if (comp == 1) side = 'L';
            else if (comp == 2) side = 'R';
            else side = c == 0 ? (flag ? 'R' : 'L') : (flag ? 'L' : 'R');
            const char *why = NULL; RmB *o = NULL;
            if (rm_ccomp_pock(bnd[c], &o, d, side, 0.785398, 1, 0, 0, &why) || !o) BM_ERR("Blend Mill: the MCCECalcContourOffset port refused a chain offset (ccomp_pock, l.36756): %s", why ? why : "no result");
            if (o->next) { rm_b_free_list(&o); BM_ERR("Blend Mill: a chain offset came out in several pieces (pock_bounds_to_chains + break_chain_to_points on them, l.36771-36801) - NOT DECODED here"); }
            off[c] = o;
            /* the second offsets (Off / Outside, l.36758-36767): d2 = D / 2 + d + s for Outside, -D / 2 for Off, same side; kept for the finish
               walls (made whatever 0x1241; used only with it) */
            if (fin_on && (comp == 0 || comp == 4)) {
                double d2 = comp == 4 ? D * 0.5 + d + s : D * -0.5; RmB *o2 = NULL;
                if (rm_ccomp_pock(bnd[c], &o2, d2, side, 0.785398, 1, 0, 0, &why) || !o2) BM_ERR("Blend Mill finish wall offset (l.36766): MCCECalcContourOffset port refused: %s", why ? why : "no result");
                if (o2->next) { rm_b_free_list(&o2); BM_ERR("Blend Mill: a finish wall offset in several pieces (l.36767: which is W's second bound) - NOT DECODED here"); }
                off2[c] = o2;
            }
        }
        /* 4.6 the finish walls (l.36802-36967): W = the second offsets (Off / Outside) or the extended chains (local_5678); flag == 0x126e:
           G48 = copy of W's second, X = W's first; else G48 = copy of the first, X = the second; G50 = X reversed (bm_fin_reverse); the list
           DAT_1804a8240: Left: 0x126e = 0 -> G48 else G50; Right: 0x126e != 0 -> G48 else G50; Off / Inside / Outside: flag == 0x126e ->
           [G50, G48], else [G48, G50] */
        if (fin_on) {
            RmB **W = (comp == 0 || comp == 4) ? off2 : bnd;
            int same = flag == RB(0x126e);
            RmB *g48 = rm_b_copy(same ? W[1] : W[0]), *g50 = bm_fin_reverse(same ? W[0] : W[1], tol);
            if (comp == 1) { if (!RB(0x126e)) { fin[0] = g48; rm_b_free(g50); } else { fin[0] = g50; rm_b_free(g48); } nfin = 1; }
            else if (comp == 2) { if (RB(0x126e)) { fin[0] = g48; rm_b_free(g50); } else { fin[0] = g50; rm_b_free(g48); } nfin = 1; }
            else { fin[0] = same ? g50 : g48; fin[1] = same ? g48 : g50; nfin = 2; }
        }
    } else {                                                     /* 0x17a8 >= 5: the chains broken as they are (l.36975-36979) */
        if (fin_on) BM_ERR("Blend Mill finish passes, comp direction %d >= 5: no finish walls (l.36975); DAT_1804a8240 then NOT DECODED here", comp);
        off[0] = bnd[0]; off[1] = bnd[1]; bnd[0] = bnd[1] = NULL;
    }
    /* 4.7 break_chain_to_points(chains, 0, 1, 2, step, ..) (core 0x1801ea480 / FUN_1801ea9c0, formats/blend.md 4.2): one section per chain,
       n = (int)(1 / step x max length + 2), 2..0x7fff; each chain at its own spacing, the spacing accumulated */
    double L0 = bm_bound_len(off[0]), L1 = bm_bound_len(off[1]), mx = L0 > L1 ? L0 : L1, v = 1.0 / step * mx + 2.0;
    int npts = v > 32767 ? 32767 : (int)v; if (npts < 2) npts = 2;
    for (int c = 0; c < 2; c++) {
        C[c] = malloc(sizeof(double) * 2 * npts); double dd = (c ? L1 : L0) / (npts - 1), sacc = 0;
        for (int j = 0; j < npts; j++) { bm_bound_at(off[c], sacc, C[c] + 2 * j); sacc += dd; }
    }
    /* make_loft_surf + FUN_180034110 (l.36994-37005, l.37045): ruling j = the straight line chain1[j] -> chain2[j] */
    if (!along) {                                                /* Across: FUN_180032590 returns 0 - the passes are the rulings */
        np = npts; P = calloc(np, sizeof *P);
        for (int j = 0; j < np; j++) { P[j].n = 2; P[j].p = calloc(6, sizeof(double)); P[j].p[0] = C[0][2 * j]; P[j].p[1] = C[0][2 * j + 1]; P[j].p[3] = C[1][2 * j]; P[j].p[4] = C[1][2 * j + 1]; }
    } else if (two_d == 1) {                                    /* Along: FUN_180032280 (l.35851-35981); Top construction plane */
        double *len = calloc(npts, sizeof(double)), mxl = 0;
        for (int j = 0; j < npts; j++) { len[j] = hypot(C[1][2 * j] - C[0][2 * j], C[1][2 * j + 1] - C[0][2 * j + 1]); if (mxl < len[j]) mxl = len[j]; }   /* FUN_18002d1c0: XY length */
        int m = (int)(mxl / stepover); if (m < 1) m = 1;      /* l.35906-35917 */
        double lim = stepover * 1.05, t2 = btol * 2.0; if (lim <= t2) lim = t2;
        if (lim < mxl / (double)m) m++;
        for (int j = 0; j < npts; j++) len[j] = len[j] / (double)m;
        np = m + 1; P = calloc(np, sizeof *P);
        for (int i = 0; i < np; i++) {
            P[i].n = npts; P[i].p = calloc(3 * (size_t)npts, sizeof(double));
            for (int j = 0; j < npts; j++) { double r[6] = { C[0][2 * j], C[0][2 * j + 1], 0, C[1][2 * j], C[1][2 * j + 1], 0 }; pat(r, 2, 2, (double)i * len[j], P[i].p + 3 * j); }   /* FUN_18002e1d0(1, ..) */
        }
        free(len);
    } else BM_ERR("Blend Mill: Along with record 0x1563 != 1 builds no passes (FUN_180032020 l.35771) - not reachable from the page");
    /* 5.3 From center (3) / To center (4): the permutation FUN_180036170 (l.35779-35801) */
    if (method == 3 || method == 4) {
        int k = 0;
        for (int u = np; u > 1; u--) { int j = u / 2 + k; while (k < j) { BmPass t = P[j]; P[j] = P[j - 1]; P[j - 1] = t; j--; } k++; }
        if (method == 4) for (int i = 0, j = np - 1; i < j; i++, j--) { BmPass t = P[i]; P[i] = P[j]; P[j] = t; }
    }
    /* 5.4 Zigzag / From / To center: every odd pass reversed (l.35803-35818); 5.5 Spiral with Along: FUN_18002fe10 pass i to pass i + 1 */
    if (method == 0 || method == 3 || method == 4) { for (int i = 1; i < np; i += 2) bm_pass_rev(&P[i]); }
    else if (method == 2 && along == 1) { for (int i = 0; i < np - 1; i++) if (P[i].n == P[i + 1].n) bl_spiral(P[i].p, P[i + 1].p, P[i].n); }
    /* ---- 6. the NCI writer FUN_1800349c0 (l.37384-37845) */
    if (!np) BM_ERR("Blend Mill: no passes (FUN_1800349c0 error 0xb)");
    BmW w; memset(&w, 0, sizeof w); w.b = b; w.p = p; w.tol = tol;
    w.lk = (HstLink){ hst_ht_byte(p, rec, rn, 0x179), hst_ht_byte(p, rec, rn, 0x319), hst_ht_byte(p, rec, rn, 0x1a9), RD(0x388) };
    w.rrate = RD(0x388); w.ret_on = hst_ht_byte(p, rec, rn, 0x189);
    w.feed = RD(0x378); w.plunge = RD(0x380);
    double feed = w.feed, fred = 0; int red = 0;
    if (RD(0x17b0) > tol) { red = 1; fred = feed - RD(0x17b0) * feed * 0.01; }   /* op +0x1748 (l.37611-37616) */
    int retracting = (method == 1 || method == 3 || method == 4) || (method == 2 && along != 1);   /* ((m - 1) & ~3) == 0 && m != 2, or m == 2 && Across */
    /* depths (l.37514-37531): set_depths -> zf (final_z holds set_depths' break through / floor stock); calc_depth_cuts = hst_depths */
    double top = p->top_z, zf = p->final_z, z, fs = p->mc_depth_fs, rough = 0;
    int dc = p->mc_depth_on || p->stepdown > 1e-6, total = 1, nr = 0, nf = 0;
    if (dc) { double zl[200]; total = hst_depths(p, zl, 200, &nr, &rough); nf = total - nr; z = top - (nr < 1 ? fs : rough); }
    else z = zf;
    double topc = top, curz;
    w.h = hst_set_heights(p, top, &w.lk, z, topc);              /* set_heights(dVar29, top_of_stock) */
    int down = 0, first = 1, plunged = 0, firstcall = 1, idx = 0, lp = 0, nr_c = nr, nf_c = nf, level = 1;   /* local_5368 = 1 */
    double lx = P[0].p[0], ly = P[0].p[1];
    bm_plunge(&w, lx, ly, z, &down, 1); curz = z;               /* l.37641: plunge_move(.., dVar29, tool down flag, 1, ..) */
    for (;;) {
        BmPass *ps; double fcur = feed;
        if (!dc) { ps = &P[idx]; if (red && (idx == 0 || (idx == 1 && method == 4))) fcur = fred; }
        else {
            int k = lp;
            if (idx % np == 0) {                                 /* a new level (l.37663-37683) */
                if (nr_c < 1) { if (nf_c < 1) break; nf_c--; } else nr_c--;
                if (idx > 0) topc = z;
                z = (double)nf_c * fs + zf + (double)nr_c * rough;
                if (RB(0x13d0)) z -= RD(0x13d8);                 /* op +0x1368 / +0x1370: break through at every level (as decompiled) */
                w.h = hst_set_heights(p, top, &w.lk, z, topc);
                k = 0;
                if (idx > 0) { g_sof_mb = b; g_sof_v = 1; g_sof_dent = 0; }      /* markers -5 / -4, wr_sof */
            }
            ps = &P[k];
            if (red && (k == 0 || (k == 1 && method == 4))) fcur = fred;
            lp = k + 1;
        }
        for (int j = 0; j < ps->n; j++) {
            lx = ps->p[3 * j]; ly = ps->p[3 * j + 1];
            if (!w.ret_on || j != 0 || plunged) {
                int fl = first ? 1 : 0;
                if (j == ps->n - 1) { if (retracting) fl |= 2; if ((idx + 1) % np == 0) fl |= 2; }
                bm_lin(&w, 1, lx, ly, z, fcur, fl);
                first = 0;
                if (w.ret_on && j == ps->n - 1 && plunged && retracting) { down = 0; plunged = 0; first = 1; }
            } else { bm_plunge(&w, lx, ly, z, &down, firstcall); curz = z; plunged = 1; firstcall = 0; }
        }
        if (retracting) bm_retract(&w, lx, ly, z, &curz, &down);
        idx++;
        if (idx % np == 0 && fin_on) {                            /* l.37766-37796: the finish passes after every level */
            /* spindle override op +0x145d (0x14c5) -> op +0x328 = op +0x1458 (0x14c0) once for the block (l.37768-37772), then wr_sof when no depth
               cuts (op +0x800 = 0x868), op +0x1228 (0x1290) or the last level (l.37773-37777): that block's 1002 carries the override rpm (Move.dent 8,
               nci_write.c wr_1002); restored after the walls (l.37790-37793) - the next level's block has the op's */
            if (!RB(0x868) || RB(0x1290) || level == total) { g_sof_mb = b; g_sof_v = 1; g_sof_dent = 8; }
            for (int k = 0; k < nfin; k++) {
                bm_retract(&w, w.px, w.py, z, &curz, &down);           /* retract_move(prev_gr_nci_pt, dVar29, ..) - as decompiled, also when up */
                if (!bm_finish(&w, rec, rn, fin[k], top, z, level, total, err, sizeof err)) BM_ERR("%s", err);   /* FUN_180094f20(wall, top, z, level) */
                bm_retract(&w, w.px, w.py, z, &curz, &down);
            }
            level++;                                              /* local_5368 + 1 */
        }
        if (idx % np == 0 && idx < total * np) {
            if (!w.lk.clr_on || !w.lk.clr_end) bm_clear(&w, lx, ly, curz, &down); else bm_retract(&w, lx, ly, z, &curz, &down);
            plunged = 0;
        }
        if (total * np <= idx) break;
    }
    bm_clear(&w, lx, ly, curz, &down);                         /* l.37810-37813 */
    g_sof_mb = NULL; g_sof_dent = 0;
    op->nci_blocks = 1;
    bm_passes_free(P, np); free(C[0]); free(C[1]);
    for (int c = 0; c < 2; c++) { if (bnd[c]) rm_b_free(bnd[c]); if (off[c]) rm_b_free_list(&off[c]); if (off2[c]) rm_b_free_list(&off2[c]); if (fin[c]) rm_b_free(fin[c]); }
    free(rec);
    if (!b->n) { snprintf(op->error, sizeof op->error, "nothing to cut"); return 0; }
    hst_unverified(op, "Blend Mill");
    return 1;
fail:
    g_sof_mb = NULL; g_sof_dent = 0;
    if (P) bm_passes_free(P, np);
    free(C[0]); free(C[1]);
    for (int c = 0; c < 2; c++) { if (bnd[c]) rm_b_free(bnd[c]); if (off[c]) rm_b_free_list(&off[c]); if (off2[c]) rm_b_free_list(&off2[c]); if (fin[c]) rm_b_free(fin[c]); }
    free(rec);
    return 0;
#undef RB
#undef RD
#undef RS
}
#undef BM_ERR
