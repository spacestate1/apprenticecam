/* mcam_lathecomp.inc - included by mcam_saveops.c after mga_apply. The lathe Stock Setup edits (lathe_comp.c: F->lsg / lsc / lso) into the
 * part image the save starts from (formats/lathe_stock_setup.md 6):
 *  - the machine's component records made / changed / deleted (CMachineComponent::SaveToDb / RewriteToDb / CCNCMachine::DeleteComponent),
 *  - the group's boundary records (LATHEPROJECTCLASS::SaveComponentsToDb 0x180110b60: the old ones deleted, new ones stored) and the lathe
 *    ops' copies (UpdateOpChuckTlstockStdyRest 0x180112040, UpdateOpStock 0x180112400),
 *  - the group record's lathe stock fields (+0x1228, +0x1260, +0x1264, +0x16a8 .. +0x189f, the stock plane +0x8a8).
 * Records made here get the part's next ent idns: the components first, then the boundaries (tien.mcam: component 438, boundary 439). The
 * new records go after the part's last machine record, as mga_apply's. */
typedef struct { int32_t from, to; } LseId;
static int32_t lse_map(const LseId *t, int n, int32_t id) { if (id >= LC_PROV) for (int i = 0; i < n; i++) if (t[i].from == id) return t[i].to; return id >= LC_PROV ? 0 : id; }
static const struct McMdRec *lse_rec(const McamFile *F, int32_t idn) {
    for (int i = 0; i < F->nmdrec; i++) if (F->mdrec[i].idn == idn && (F->mdrec[i].sub == 12 || MDEF_CLASSENT_SUB(F->mdrec[i].sub))) return &F->mdrec[i];
    return NULL;
}
static int lse_link_base(const struct McMdRec *r) {   /* the body offset of the ent_idn block's own id; the five ids follow (own, 4 links, machine) */
    if (r->sub == 12) return r->n >= LC_PARAMS ? 0x230 : -1;
    uint8_t *e = xmalloc((size_t)r->n + 0x68); memset(e, 0, 0x68); w32(e + 0x34, (uint32_t)r->idn); memcpy(e + 0x68, r->body, r->n);
    int u = mdef_a38_uid_off(e, r->n + 0x68); free(e); return u < 0 ? -1 : u - 0x68 + 0x18;
}
static int lse_apply(McwFile *m, const McamFile *F, char *msg, size_t msgn) {
    static const int OFF[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };
    if (!F->nlsg && !F->nlsc) return 1;
    int gi = grp_seg(m); if (gi < 0) { snprintf(msg, msgn, "the part has no group block for the lathe stock setup"); return 0; }
    int hdr = -1; int64_t ep = 0;
    for (int i = 0; i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT) {
        const uint8_t *e = m->d + m->seg[i].off + 4;
        if (m->seg[i].cls == 0x200 && m->seg[i].sub == 0x0d && m->seg[i].len >= 4 + 0x80) hdr = i;
        if (m->seg[i].len >= 4 + 0x28 && (int64_t)rd64(e + 0x20) > ep) ep = (int64_t)rd64(e + 0x20);
    }
    if (hdr < 0) { snprintf(msg, msgn, "the part has no header record"); return 0; }
    memcpy(g_vstamp, m->d + m->seg[hdr].off + 4 + 0x48, 7);
    ep = (ep + 0x1000) & ~(int64_t)0xf;
    int y18 = m->major == 0x14, lev = F->main_level > 0 ? F->main_level : 1; int32_t now = save_time(), next = m->max_ent_idn + 1;
    LseId *t = xmalloc(sizeof *t * (size_t)(F->nlsc + 6 * F->nlsg + F->nlso + 1)); int nt = 0;
    for (int i = 0; i < F->nlsc; i++) if (F->lsc[i].st == 1) t[nt++] = (LseId){ F->lsc[i].idn, next++ };
    for (int i = 0; i < F->nlsg; i++) { const struct McGrpLathe *q = NULL; for (int k = 0; k < F->nlgrp; k++) if (F->lgrp[k].id == F->lsg[i].gid) q = &F->lgrp[k];
        for (int s = 0; q && s < 6; s++) if (q->comp[s] >= LC_PROV) t[nt++] = (LseId){ q->comp[s], next++ }; }
    for (int i = 0; i < F->nlso; i++) t[nt++] = (LseId){ F->lso[i].idn, next++ };
    /* the kept records patched in place, the replaced ones dropped */
    char *keep = xmalloc((size_t)m->nseg); memset(keep, 1, (size_t)m->nseg); int after = -1, bad = 0;
    for (int i = 0; i < m->nseg; i++) {
        if (m->seg[i].kind != SEG_ENT || m->seg[i].cls != 0x4000 || m->seg[i].len < 4 + 0x68) continue;
        uint8_t *e = m->d + m->seg[i].off + 4; int32_t idn = (int32_t)rd32(e + 0x34); int sub = m->seg[i].sub; uint32_t n = (uint32_t)m->seg[i].len - 4 - 0x68;
        if (sub == 22) after = i;
        if (sub == 10) {
            for (int k = 0; k < F->nlsg; k++) for (int s = 0; s < 6; s++) if (F->lsg[k].orig[s] == idn) {
                int still = 0; for (int j = 0; j < F->nlgrp; j++) if (F->lgrp[j].id == F->lsg[k].gid) for (int z = 0; z < 6; z++) still |= F->lgrp[j].comp[z] == idn;
                if (!still) keep[i] = 0; }
            for (int k = 0; k < F->nlso; k++) if (F->lso[k].orig == idn) keep[i] = 0;
        } else if (sub == 12 || MDEF_CLASSENT_SUB(sub)) {
            for (int k = 0; k < F->nlsc; k++) if (F->lsc[k].idn == idn && F->lsc[k].st != 1) {
                if (F->lsc[k].st == 4) { keep[i] = 0; continue; }
                const struct McMdRec *r = lse_rec(F, idn); int lb = r ? lse_link_base(r) : -1;
                if (!r || r->n != n || lb < 0) { bad = idn; continue; }
                memcpy(e + 0x68, r->body, n); for (int l = 0; l < 5; l++) w32(e + 0x68 + lb + 4 * l, (uint32_t)lse_map(t, nt, (int32_t)rd32(e + 0x68 + lb + 4 * l)));
            }
        } else if (sub == 1) {                           /* the ops' copies */
            uint32_t sh = y18 ? 8 : 0;                   /* (mcam_load.c mcam_op_rec_2018: 8 bytes more before op +0x90) */
            if (n < 0xb88 + sh) continue;
            for (int k = 0; k < F->nlso; k++) if (F->lso[k].op == (int32_t)rd32(e + 0x68)) { w32(e + 0x68 + sh + OFF[F->lso[k].slot], (uint32_t)lse_map(t, nt, F->lso[k].idn)); e[0x68 + sh + 0xb3b] = 0; }
        }
    }
    if (bad) { free(keep); free(t); snprintf(msg, msgn, "the machine component record %d is not written back (another size than read)", bad); return 0; }
    /* the group records */
    {   const uint8_t *gr[256]; int ng = 0; mcam_grp_block(m->d + m->seg[gi + 1].off, m->seg[gi + 1].len, gr, 256, &ng);
        for (int i = 0; i < F->nlsg; i++) for (int k = 0; k < ng && k < 256; k++) if ((int32_t)rd32(gr[k]) == F->lsg[i].gid)
            for (int j = 0; j < F->nlgrp; j++) if (F->lgrp[j].id == F->lsg[i].gid) {
                uint8_t *g = (uint8_t *)gr[k]; const struct McGrpLathe *q = &F->lgrp[j];
                g[0x1228] = q->ls_fit; g[0x1260] = q->ls_disp; w32(g + 0x1264, (uint32_t)q->ls_shape); memcpy(g + 0x16a8, q->ls, sizeof q->ls);
                for (int s = 0; s < 6; s++) w32(g + 0x16ac + 8 * s, (uint32_t)lse_map(t, nt, q->comp[s]));
                if (F->lsg[i].plane) memcpy(g + 0x8a8, q->ls_gv, sizeof q->ls_gv);
            }
    }
    /* the new records. The head: measured on 67 / 75 of lathe.mcam_8, 9006 / 9235 of a 2017 part, 438 / 439 of a 2018 one: ASSOC, the main
       level, the colour current then (0x0b, 0, 0x9f: the level's, not the component's; 0x9f here, as the other records this save makes) */
    uint8_t *recs = NULL; size_t rn = 0;
    #define LSE_PUT(sub_, idn_, body_, n_) do { uint32_t L_ = 0x68 + (uint32_t)(n_); recs = xrealloc(recs, rn + 4 + L_); uint8_t *r_ = recs + rn; memset(r_, 0, 4 + L_); w32(r_, L_); \
        head(r_ + 4, 0x4000, 1, (sub_), 0x9f, lev, ep, now, (idn_), m->major, m->minor, 0); ep += (L_ + 0xfff) & ~0xfffu; r_[4 + 0x4a] = 1; memcpy(r_ + 4 + 0x68, (body_), (n_)); rn += 4 + L_; } while (0)
    for (int i = 0; i < nt; i++) {
        const struct McMdRec *c = NULL; for (int k = 0; k < F->nlsc && !c; k++) if (F->lsc[k].idn == t[i].from && F->lsc[k].st == 1) c = lse_rec(F, t[i].from);
        if (c) {
            uint8_t *b = xmalloc(c->n); memcpy(b, c->body, c->n); for (int l = 0; l < 5; l++) w32(b + 0x230 + 4 * l, (uint32_t)lse_map(t, nt, (int32_t)rd32(b + 0x230 + 4 * l)));
            LSE_PUT(12, t[i].to, b, c->n); free(b);
        } else for (int k = 0; k < F->nlbdry; k++) if (F->lbdry[k].idn == t[i].from) { LSE_PUT(10, t[i].to, F->lbdry[k].rec, F->lbdry[k].n); break; }
    }
    #undef LSE_PUT
    free(t);
    int before = after >= 0 ? after + 1 : m->first_nci >= 0 ? m->first_nci : m->nseg; if (before <= gi + 1) before = gi + 2;
    McwInsert ins[1] = { { before, recs, rn } }; int nins = rn ? 1 : 0; size_t n; uint8_t *d = mcw_build(m, keep, ins, nins, &n);
    {   uint8_t *H = d + new_pos(m, keep, ins, nins, m->seg[hdr].off) + 4, *Hs = H + (y18 ? 0x78 : 0x74), *Hn = H + (y18 ? 0x80 : 0x78); uint32_t sp = rd32(Hs), np = rd32(Hn);
        if (sp && sp != 0xffffffffu) w32(Hs, (uint32_t)new_pos(m, keep, ins, nins, sp));
        if (np && np != 0xffffffffu) w32(Hn, (uint32_t)new_pos(m, keep, ins, nins, np)); }
    free(keep); free(recs);
    char path[1024], err[200]; snprintf(path, sizeof path, "%s", m->path); mcw_close(m);
    if (!mcw_open_mem(m, d, n, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; }
    snprintf(m->path, sizeof m->path, "%s", path);
    return 1;
}
