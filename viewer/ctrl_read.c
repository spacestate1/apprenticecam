/* ctrl_read: control definitions (.mcam-control) and a part's stored control (ctrl_read.h, formats/control_def.md) */
#include "ctrl_read.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void cstr(char *o, size_t n, const uint8_t *s, size_t max);

/* the record walk of the entity database (mp_prm.c load / mcam_load.c): u32 length + record; a 0x200 sub 0xF record is
   followed by the machine group table (u32 count + count x 0x1ae0), sub 0xE by its blocks, a 0x20000 solid by its body */
static void walk(CtrlDef *d) {
    const uint8_t *b = d->buf; size_t off = 0, L = d->len;
    int cc = 0, cp = 0;
    while (off + 4 <= L) {
        uint32_t n = rd32(b + off);
        if (n == 0 || n > L - off - 4) break;
        const uint8_t *r = b + off + 4; off += 4 + (size_t)n;
        uint32_t cls = n >= 4 ? rd32(r) : 0;
        if (cls == 0x4000 && n >= 0x80) {
            int sub = (int32_t)rd32(r + 0x2c);
            if (sub == 22 && n == 5000) {
                d->mach = realloc(d->mach, (size_t)(d->nmach + 1) * sizeof *d->mach);
                CtrlMach *m = &d->mach[d->nmach++]; memset(m, 0, sizeof *m);
                m->r = r; m->id = (int32_t)rd32(r + 0x34); m->type = (int32_t)rd32(r + 0x68); m->ctl_id = (int32_t)rd32(r + 0xe94);
                cstr(m->ctrl_file, sizeof m->ctrl_file, r + 0x8ac, 0x104); cstr(m->post, sizeof m->post, r + 0x9b1, 0x104);
                continue;
            }
            if (sub != 23 && sub != 24) continue;
            CtrlRec c; memset(&c, 0, sizeof c);
            c.r = r; c.n = n; c.id = (int32_t)rd32(r + 0x34);
            if (sub == 23) {
                if (d->nctl == cc) { cc = cc ? 2 * cc : 8; d->ctl = realloc(d->ctl, (size_t)cc * sizeof *d->ctl); d->pg_after = realloc(d->pg_after, (size_t)cc * sizeof *d->pg_after); }
                c.page = -1; c.next = (int32_t)rd32(r + 0x70); c.prev = (int32_t)rd32(r + 0x6c); c.ctype = (int16_t)rd16(r + 0x74);
                d->pg_after[d->nctl] = d->npg; d->ctl[d->nctl++] = c;
            } else {
                if (d->npg == cp) { cp = cp ? 2 * cp : 64; d->pg = realloc(d->pg, (size_t)cp * sizeof *d->pg); }
                c.page = (int32_t)rd32(r + 0x68); c.post = (int32_t)rd32(r + 0x6c); c.prev = (int32_t)rd32(r + 0x70);
                c.next = (int32_t)rd32(r + 0x74); c.ctype = (int16_t)rd16(r + 0x78);
                d->pg[d->npg++] = c;
            }
        } else if (cls == 0x200 && n >= 0x6a) {
            uint16_t sub = rd16(r + 0x68);
            if (sub == 0xF && off + 4 <= L) {
                uint64_t ng = rd32(b + off);
                if (ng * 0x1ae0 > L - off - 4) break;
                off += 4 + (size_t)ng * 0x1ae0;
            } else if (sub == 0xE) {
                while (off + 0x28 <= L) {
                    int32_t id = (int32_t)rd32(b + off); uint64_t s = rd32(b + off + 0x10) | (uint64_t)rd32(b + off + 0x14) << 32;
                    off += 0x28; if (id == 0) break; if (s > L - off) { off = L; break; } off += (size_t)s;
                }
            }
        } else if (cls == 0x20000 && n >= 0x16c) {
            uint8_t ver = r[0x49]; uint32_t xs = rd32(r + 0x168);
            if (xs > L - off) break;
            off += xs; off += 4 + (ver > 0x1b ? 0x100 : 0x40); off += 1 + 1 + 4 + 4 + 8;
            if (off + 4 > L) break;
            uint32_t cnt = rd32(b + off); off += 4;
            for (uint32_t i = 0; i < cnt && off + 8 <= L; i++) { size_t sk = 8 + (size_t)rd32(b + off + 4); if (sk > L - off) { off = L; break; } off += sk; }
        }
    }
}

CtrlDef *ctrl_open_mem(const uint8_t *buf, size_t len) {
    CtrlDef *d = calloc(1, sizeof *d);
    d->buf = malloc(len ? len : 1); memcpy(d->buf, buf, len); d->len = len;
    walk(d);
    return d;
}

CtrlDef *ctrl_open(const char *path, char *err, size_t errn) {
    FILE *fp = fopen(path, "rb");
    if (!fp) { if (err) snprintf(err, errn, "%s: cannot open", path); return NULL; }
    fseek(fp, 0, SEEK_END); long L = ftell(fp); fseek(fp, 0, SEEK_SET);
    if (L <= 0) { fclose(fp); if (err) snprintf(err, errn, "%s: empty", path); return NULL; }
    CtrlDef *d = calloc(1, sizeof *d);
    d->buf = malloc((size_t)L); d->len = (size_t)L;
    if (fread(d->buf, 1, d->len, fp) != d->len) { fclose(fp); ctrl_free(d); if (err) snprintf(err, errn, "%s: read error", path); return NULL; }
    fclose(fp);
    walk(d);
    if (!d->npg) { if (err) snprintf(err, errn, "%s: no control pages", path); ctrl_free(d); return NULL; }
    return d;
}

void ctrl_free(CtrlDef *d) {
    if (!d) return;
    free(d->buf); free(d->mach); free(d->ctl); free(d->pg); free(d->pg_after); free(d);
}

int ctrl_type_of_machine(int mach_type, int nrot) {
    if (mach_type == 2) return nrot ? 4 : 2;
    if (mach_type == 3) return 1;
    if (mach_type == 5) return 3;
    return 0;
}

static void cstr(char *o, size_t n, const uint8_t *s, size_t max) {
    size_t i = 0; for (; i + 1 < n && i < max && s[i]; i++) o[i] = (char)s[i];
    if (n) o[i] = 0;
}
/* FileNameIsNone: the name "NONE" or a path whose file name is NONE.<ext> (mccontrol's own test is NOT DECODED; ours: the
   two forms every control file on the disc uses for its NONE sets) */
static int is_none(const char *p) {
    const char *b = p; for (const char *q = p; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
    return !strncasecmp(b, "NONE", 4) && (b[4] == 0 || b[4] == '.');
}

int ctrl_posts(const CtrlDef *d, int ctype, CtrlPost *out, int max) {
    int n = 0;
    for (int i = 0; i < d->npg; i++) {
        const CtrlRec *c = &d->pg[i];
        if (c->page != 3 || c->ctype != ctype || c->n < CTRL_PAGE_DATA + 0x118) continue;
        const uint8_t *s = c->r + CTRL_PAGE_DATA;
        if (n < max) { out[n].id = (int32_t)rd32(s); out[n].status = (int16_t)rd16(s + 4); out[n].ctype = ctype; cstr(out[n].path, sizeof out[n].path, s + 0x14, 0x104); }
        n++;
    }
    return n;
}

int ctrl_select_file(const CtrlDef *d, int ctype, const char *post, CtrlView *v) {
    memset(v, 0, sizeof *v);
    v->ctype = ctype; v->ctl = d->nctl ? &d->ctl[0] : NULL;
    /* GetInternalPostListFromFile: the type's page-3 records, "NONE" paths left out (this+0x140 & 0x80 clear); GetRecordFromPost:
       the first whose path matches POST over strlen(POST) characters, _mbsnicmp; none -> the zero record (id 0) */
    int id = 0;
    if (post && !is_none(post)) {
        CtrlPost pl[64]; int np = ctrl_posts(d, ctype, pl, 64); if (np > 64) np = 64;
        size_t L = strlen(post);
        for (int i = 0; i < np; i++) if (!is_none(pl[i].path) && !strncasecmp(pl[i].path, post, L)) { id = pl[i].id; break; }
    }
    v->post = id;
    int k = 0;
    for (int i = 0; i < d->npg; i++) {   /* the do-loop of GetEntControlFileDB over sub 24: +0x6c == id and +0x78 == type */
        const CtrlRec *c = &d->pg[i];
        if (c->post == id && c->ctype == ctype && c->page >= 0 && c->page < CTRL_NPAGES && !v->pg[c->page]) { v->pg[c->page] = c; k++; }
    }
    return k;
}

static const CtrlRec *pg_by_id(const CtrlDef *d, int id) {
    for (int i = 0; i < d->npg; i++) if (d->pg[i].id == id) return &d->pg[i];
    return NULL;
}

int ctrl_select_db(const CtrlDef *d, int ctl_id, CtrlView *v) {
    memset(v, 0, sizeof *v);
    for (int i = 0; i < d->nctl; i++) if (d->ctl[i].id == ctl_id) { v->ctl = &d->ctl[i]; break; }
    if (!v->ctl) return 0;
    int k = 0;
    /* the chain: control +0x70 -> the first page; each page's +0x74 -> the next; the last page points at itself */
    const CtrlRec *c = pg_by_id(d, v->ctl->next);
    for (int guard = 0; c && guard < 64; guard++) {
        if (c->prev != (guard ? c->prev : ctl_id)) break;
        if (c->page >= 0 && c->page < CTRL_NPAGES && !v->pg[c->page]) { v->pg[c->page] = c; k++; }
        if (c->next == c->id) break;
        c = pg_by_id(d, c->next);
    }
    if (k) { v->by_link = 1; v->ctype = v->pg[0] ? v->pg[0]->ctype : v->ctl->ctype; v->post = v->pg[0] ? v->pg[0]->post : 0; return k; }
    for (int i = 0; i < d->npg; i++) {   /* the id rule (mcam_load.c resolve_machine) */
        const CtrlRec *p = &d->pg[i];
        if (p->page >= 0 && p->page < CTRL_NPAGES && p->id == ctl_id + 1 + p->page && !v->pg[p->page]) { v->pg[p->page] = p; k++; }
    }
    if (v->pg[0]) { v->ctype = v->pg[0]->ctype; v->post = v->pg[0]->post; }
    return k;
}


const char *ctrl_manufacturer(const CtrlView *v, char *out, size_t n) {
    if (!n) return out;
    out[0] = 0;
    if (v && v->ctl && v->ctl->n > 0x78) cstr(out, n, v->ctl->r + 0x78, v->ctl->n - 0x78 < 0x50 ? v->ctl->n - 0x78 : 0x50);
    return out;
}

/* ---- the page structs: CCNCControl::Set* (mccontrol.dll) copy sizes, the ReadEntToControl offsets (struct offset = ent - 0x80) */
static const CtrlStruct STRUCTS[] = {
    { 0, 0x000, 0x1b8, "tolerance_ctrl", "SetTolerance @18003d130" },
    { 1, 0x000, 0x220, "communication_ctrl", "SetCommunication @18003c1b0" },
    { 2, 0x000, 0xe50, "file_ctrl", "SetFileCommon @18003c7b0" },
    { 3, 0x000, 0x21c, "file_postlist_ctrl", "ReadEntToControl default case (0x9c bytes copied) / GetRecordFromPost (0x21c)" },
    { 4, 0x000, 0x10a, "nc_dialog_mill_ctrl", "SetNcdialog_M @18003cb00" },
    { 5, 0x000, 0x10a, "nc_dialog_router_ctrl", "SetNcdialog_R @18003cb80" },
    { 6, 0x000, 0x10a, "nc_dialog_lathe_ctrl", "SetNcdialog_L @18003ca80" },
    { 7, 0x000, 0x10a, "nc_dialog_wire_ctrl", "SetNcdialog_W @18003cc00" },
    { 8, 0x000, 0x238, "nc_output_ctrl", "SetNcoutput @18003cca0" },
    { 9, 0x000, 0x10a, "nc_path_worksys_ctrl", "SetWorksys @18003d2b0" },
    { 9, 0x10a, 0x114, "nc_path_tool_ctrl", "SetTool @18003d1c0" },
    { 9, 0x21e, 0x114, "nc_path_tool_ctrl (MT)", "SetToolMT @18003d230" },
    { 9, 0x332, 0x10e, "nc_path_linear_ctrl", "SetLinear @18003c8d0" },
    { 9, 0x440, 0x10e, "nc_path_linear_ctrl (MT)", "SetLinearMT @18003c950" },
    { 9, 0x54e, 0x120, "nc_path_arc_ctrl", "SetArc @18003bfe0" },
    { 9, 0x66e, 0x120, "nc_path_arc_ctrl (MT)", "SetArcMT @18003c060" },
    { 9, 0x78e, 0x106, "nc_path_rotary_ctrl", "SetRotary @18003cf90" },
    { 9, 0x894, 0x114, "nc_path_feed_ctrl", "SetFeed @18003c6d0" },
    { 9, 0x9a8, 0x114, "nc_path_feed_ctrl (MT)", "SetFeedMT @18003c740" },
    { 9, 0xabc, 0x10e, "nc_path_comp_ctrl", "SetComp @18003c230" },
    { 9, 0xbca, 0x116, "nc_path_subs_ctrl", "SetSubprogram @18003d020" },
    { 9, 0xce0, 2, "misc int/real from op defaults", "SetMiscIntRealFromOpDefs @18003ca20 (ent +0xd60)" },
    { 9, 0xce2, 1, "misc int/real op modal", "SetMiscIntRealOpModal @18003ca30 (ent +0xd62)" },
    { 9, 0xce3, 1, "misc bool", "SetMiscBool @18003c9f0 (ent +0xd63)" },
    { 10, 0x000, 0x10e, "nc_gen_cycles_ctrl", "SetCyclesGen @18003c490 (SetDrillBool: ent +0x88 = +8)" },
    { 10, 0x10e, 0x10c, "nc_drill_cycles_ctrl", "SetDrill @18003c5e0" },
    { 10, 0x21a, 0x10c, "nc_drill_cycles_ctrl (MT)", "SetDrillMT @18003c660" },
    { 10, 0x326, 0x128, "nc_lathe_cycles_ctrl", "SetCycles_L @18003c520" },
    { 11, 0x000, 0x110, "nc_wire_leads_ctrl", "SetLead @18003c860" },
    { 11, 0x110, 0x106, "nc_wire_cuts_ctrl", "SetCut @18003c420" },
    { 11, 0x216, 0x10e, "nc_wire_corner_ctrl", "SetCorner @18003c3a0" },
    { 11, 0x324, 0x128, "nc_wire_reverse_ctrl", "SetReverse @18003cf10" },
    { 11, 0x44c, 0x122, "nc_wire_aux_rev_ctrl", "SetRevAux @18003ce90" },
    { 11, 0x570, 0x120, "nc_wire_taper_ctrl", "SetTaper @18003d0a0" },
    { 11, 0x690, 0x088, "nc_wire_nocore_ctrl", "SetNocore @18003cd50" },
};
const CtrlStruct *ctrl_structs(int *n) { *n = (int)(sizeof STRUCTS / sizeof *STRUCTS); return STRUCTS; }

/* ---- the decoded fields. Offsets from the page struct (ent +0x80). Post variable names = CPostMachineInfo::
   InitialAssignFromCD @1800b32b0 (mp_prm.c OVR); the others name their accessor. */
#define CD "InitialAssignFromCD @1800b32b0"
static const CtrlField FIELDS[] = {
    /* page 0 tolerance_ctrl */
    { 0, 0x00, CF_F64, 0, "mtol$", CD }, { 0, 0x08, CF_F64, 0, "met_mtol$", CD }, { 0, 0x10, CF_F64, 0, "chord_tol$", CD },
    { 0, 0x18, CF_F64, 0, "met_chord_tol$", CD }, { 0, 0x20, CF_F64, 0, "vert_tol$", CD }, { 0, 0x28, CF_F64, 0, "met_vert_tol$", CD },
    { 0, 0x30, CF_F64, 0, "xtol$", CD }, { 0, 0x38, CF_F64, 0, "met_xtol$", CD }, { 0, 0x40, CF_F64, 0, "ltol$", CD },
    { 0, 0x48, CF_F64, 0, "met_ltol$", CD }, { 0, 0x50, CF_F64, 0, "minarc$", CD }, { 0, 0x58, CF_F64, 0, "met_minarc$", CD },
    { 0, 0x60, CF_F64, 0, "minrad$", CD }, { 0, 0x68, CF_F64, 0, "met_minrad$", CD }, { 0, 0x70, CF_F64, 0, "maxrad$", CD },
    { 0, 0x78, CF_F64, 0, "met_maxrad$", CD }, { 0, 0x80, CF_F64, 0, "helix_tol$", CD }, { 0, 0x88, CF_F64, 0, "met_helix_tol$", CD },
    { 0, 0x90, CF_F64, 0, "arc_tol$", CD }, { 0, 0x98, CF_F64, 0, "met_arc_tol$", CD }, { 0, 0xa0, CF_F64, 0, "atol$", CD },
    { 0, 0xa8, CF_F64, 0, "max_atol$", CD }, { 0, 0xb0, CF_I8, 0, "trunc_mtol$", CD },
    /* page 2 file_ctrl (SetFileCommon @18003c7b0: control +0x3430 + offset; GetControlFiles @180049ec0) */
    { 2, 0x000, CF_I16, 0, "error_msg$", CD }, { 2, 0x002, CF_I16, 0, "err_file$", CD },
    { 2, 0x004, CF_I16, 0, "file_ctrl +4 (CallReadOpInfo & 0xfffd)", CD },
    { 2, 0x006, CF_STR, 0x104, "NC folder (NCPrefix)", "SetNcPath @18003ca40 (+0x3436)" },
    { 2, 0x10a, CF_STR, 0x104, "NCI folder", "SetFileCommon dir_exists(+0x353a) / dfltNCIPrefix" },
    { 2, 0x20e, CF_STR, 0x104, "setup sheet", "SetFileCommon file_exists(+0x363e) / dfltSetupSheet" },
    { 2, 0x312, CF_STR, 0x104, "post executable", "SetFileCommon file_exists(+0x3742) / dfltPostExe" },
    { 2, 0x416, CF_STR, 0x104, "operation library (inch)", "SetFileCommon +0x3846 / dfltInchOpLib, OpLibFile" },
    { 2, 0x51a, CF_STR, 0x104, "operation library (metric)", "SetFileCommon +0x394a / dfltMetricOpLib" },
    { 2, 0x61e, CF_STR, 0x104, "operation defaults (inch)", "SetFileCommon +0x3a4e / dfltInchOps, OpDfltsFile" },
    { 2, 0x722, CF_STR, 0x104, "operation defaults (metric)", "SetFileCommon +0x3b52 / dfltMetricOps" },
    { 2, 0x826, CF_STR, 0x104, "misc values chook", "SetMiscChookFile @18003ca00 (+0x3c56)" },
    { 2, 0x92a, CF_STR, 0x104, "wire aux register chook", "SetAuxChookFile (+0x3d5a)" },
    { 2, 0xa2e, CF_STR, 0x104, "tool library (inch)", "SetFileCommon file_exists(+0x3e5e) / dfltInchToolLib" },
    { 2, 0xb32, CF_STR, 0x104, "tool library (metric)", "SetFileCommon file_exists(+0x3f62) / dfltMetricToolLib" },
    { 2, 0xc36, CF_STR, 0x104, "NC suffix", "SetNcSuffix @18003ca60 (+0x4066)" },
    { 2, 0xd3a, CF_U8, 0, "run components +0x13e1", CD },
    { 2, 0xd4a, CF_U8, 0, "quiet re-initialisation (no log)", CD },
    /* page 3 file_postlist_ctrl */
    { 3, 0x00, CF_I32, 0, "post id", "GetRecordFromPost @180038950 / ReadControlTypePostFromFile (this+0x20c)" },
    { 3, 0x04, CF_I16, 0, "post status", "GetInternalPostListFromFile (SetControlPostStatus)" },
    { 3, 0x14, CF_STR, 0x104, "post file", "GetInternalPostListFromFile (TokenToPath of +0x14)" },
    /* page 8 nc_output_ctrl */
    { 8, 0x00, CF_F64, 0, "seqno$ (StartSeqNum)", CD }, { 8, 0x08, CF_F64, 0, "seqinc$ (SeqNumInc)", CD }, { 8, 0x10, CF_F64, 0, "seqmax$", CD },
    { 8, 0x18, CF_I16, 0, "maxnccomment$", CD }, { 8, 0x1a, CF_I16, 0, "dec_seq_left$", CD }, { 8, 0x1c, CF_I16, 0, "dec_seq_right$", CD },
    { 8, 0x1e, CF_I16, 0, "spaces$", CD }, { 8, 0x20, CF_I16, 0, "eob$", CD }, { 8, 0x22, CF_I16, 0, "eob$[1]", CD },
    { 8, 0x128, CF_I8, 0, "absinc$", CD },
    { 8, 0x129, CF_U8, 0, "output operation comments (OutputOpComment; comm_filter$ 7)", "CCNCMachine::OutputOpComment @180077910" },
    { 8, 0x12a, CF_U8, 0, "comm_filter$ 4", CD }, { 8, 0x12b, CF_U8, 0, "comm_filter$ 3", CD }, { 8, 0x12c, CF_U8, 0, "fastmode$ (== 0)", CD },
    { 8, 0x12d, CF_U8, 0, "comm_filter$ 5", CD }, { 8, 0x12e, CF_U8, 0, "omitseq$ (== 0)", CD }, { 8, 0x12f, CF_I8, 0, "sub_seq_typ$", CD },
    { 8, 0x130, CF_I8, 0, "use_dec_seq$", CD }, { 8, 0x131, CF_I8, 0, "omitcrlf$", CD }, { 8, 0x132, CF_I8, 0, "use_alt_eob$", CD },
    /* page 9 nc_path_ctrl */
    { 9, 0x000, CF_I16, 0, "workcoord$", CD }, { 9, 0x002, CF_I16, 0, "tplanemode$", CD }, { 9, 0x004, CF_I8, 0, "maptomachview$", CD },
    { 9, 0x098, CF_U8, 0, "bldnxtool$ source 1", CD }, { 9, 0x1ac, CF_U8, 0, "bldnxtool$ source 2", CD },
    { 9, 0x10a, CF_I16, 0, "tool registers: type (AddToToolRegister(0))", "CtrlToolInfo(0) = GetTool @ ent +0x18a" },
    { 9, 0x10e, CF_I16, 0, "tool registers: length offset add", "LOfsAmt" }, { 9, 0x110, CF_I16, 0, "tool registers: diameter offset add", "DOfsAmt" },
    { 9, 0x114, CF_I16, 0, "tool registers: home position source", "InitOperation mccore_ops.c l.1687" },
    { 9, 0x116, CF_U8, 0, "tool registers: use head number", "UseHeadForTool" },
    { 9, 0x21e, CF_I16, 0, "tool registers MT: type (AddToToolRegister(1))", "CtrlToolInfo(1) = GetToolMT @ ent +0x29e" },
    { 9, 0x222, CF_I16, 0, "tool registers MT: length offset add", "LOfsAmt" }, { 9, 0x224, CF_I16, 0, "tool registers MT: diameter offset add", "DOfsAmt" },
    { 9, 0x228, CF_I16, 0, "tool registers MT: home position source", "InitOperation mccore_ops.c l.1687" },
    { 9, 0x22a, CF_U8, 0, "tool registers MT: use head number", "UseHeadForTool" },
    { 9, 0x332, CF_I16, 0, "linear: rapid mode (RapidMoveTime first short)", "GetLinear (backplot.md 13.6)" },
    { 9, 0x334, CF_I16, 0, "lnobrk$", CD }, { 9, 0x336, CF_I16, 0, "lnobrkxz$", CD }, { 9, 0x338, CF_I16, 0, "lnobrkyz$", CD },
    { 9, 0x33a, CF_I16, 0, "lcutmode$", CD },
    { 9, 0x440, CF_I16, 0, "linear MT: rapid mode", "GetLinearMT" },
    { 9, 0x442, CF_I16, 0, "nobrk$", CD }, { 9, 0x444, CF_I16, 0, "nobrkxz$", CD }, { 9, 0x446, CF_I16, 0, "nobrkyz$", CD }, { 9, 0x448, CF_I16, 0, "cutmode$", CD },
    { 9, 0x54e, CF_I16, 0, "larctype$ - 1", CD }, { 9, 0x550, CF_I16, 0, "larctypexz$ - 1", CD }, { 9, 0x552, CF_I16, 0, "larctypeyz$ - 1", CD },
    { 9, 0x554, CF_I16, 0, "lbreakarcs$", CD }, { 9, 0x556, CF_I16, 0, "lbreakarcsxz$", CD }, { 9, 0x558, CF_I16, 0, "lbreakarcsyz$", CD },
    { 9, 0x55a, CF_I16, 0, "lhelix_arc$", CD }, { 9, 0x55c, CF_I16, 0, "larccheck$ short", CD },
    { 9, 0x55e, CF_I8, 0, "ldo_xy_arcs$", CD }, { 9, 0x55f, CF_I8, 0, "ldo_xz_arcs$", CD }, { 9, 0x560, CF_I8, 0, "ldo_yz_arcs$", CD },
    { 9, 0x561, CF_I8, 0, "ldo_full_arc$", CD }, { 9, 0x562, CF_I8, 0, "ldo_full_arcxz$", CD }, { 9, 0x563, CF_I8, 0, "ldo_full_arcyz$", CD },
    { 9, 0x66e, CF_I16, 0, "arctype$ - 1", CD }, { 9, 0x670, CF_I16, 0, "arctypexz$ - 1", CD }, { 9, 0x672, CF_I16, 0, "arctypeyz$ - 1", CD },
    { 9, 0x674, CF_I16, 0, "breakarcs$", CD }, { 9, 0x676, CF_I16, 0, "breakarcsxz$", CD }, { 9, 0x678, CF_I16, 0, "breakarcsyz$", CD },
    { 9, 0x67a, CF_I16, 0, "helix_arc$", CD }, { 9, 0x67c, CF_I16, 0, "arccheck$ short", CD },
    { 9, 0x67e, CF_I8, 0, "do_xy_arcs$", CD }, { 9, 0x67f, CF_I8, 0, "do_xz_arcs$", CD }, { 9, 0x680, CF_I8, 0, "do_yz_arcs$", CD },
    { 9, 0x681, CF_I8, 0, "do_full_arc$", CD }, { 9, 0x682, CF_I8, 0, "do_full_arcxz$", CD }, { 9, 0x683, CF_I8, 0, "do_full_arcyz$", CD },
    { 9, 0x894, CF_I16, 0, "lfeedtype3$", CD }, { 9, 0x896, CF_I16, 0, "lfeedtype4$", CD }, { 9, 0x898, CF_I16, 0, "lrotfeed4$", CD },
    { 9, 0x89a, CF_I16, 0, "lfeedtype5$", CD }, { 9, 0x89c, CF_I16, 0, "lrotfeed5$", CD }, { 9, 0x89e, CF_I16, 0, "linversefeed$", CD },
    { 9, 0x8a0, CF_I8, 0, "lconvert_rpd$", CD },
    { 9, 0x9a8, CF_I16, 0, "feedtype3$", CD }, { 9, 0x9aa, CF_I16, 0, "feedtype4$", CD }, { 9, 0x9ac, CF_I16, 0, "rotfeed4$", CD },
    { 9, 0x9ae, CF_I16, 0, "feedtype5$", CD }, { 9, 0x9b0, CF_I16, 0, "rotfeed5$", CD }, { 9, 0x9b2, CF_I16, 0, "inversefeed$", CD },
    { 9, 0x9b4, CF_I8, 0, "convert_rpd$", CD },
    { 9, 0x9b5, CF_U8, 0, "adjust arc feedrates (AdjustArcFeedrates(1))", "mdef_grpprops_accessors.c (ent +0xa35)" },
    { 9, 0xac4, CF_U8, 0, "comp +8: new op +0x1309 (GetProdEnableBits & 0x10)", "InitOperation mccore_ops.c l.1475" },
    { 9, 0xac5, CF_U8, 0, "comp +9: new op +0x56c Optimize cutter comp in control", "InitOperation mccore_ops.c l.1471 (CtrlToolComp)" },
    { 9, 0xbca, CF_I16, 0, "sub_level$ source (subs +0)", CD }, { 9, 0xbcc, CF_I16, 0, "sub_level$ source (subs +2)", CD },
    { 9, 0xbd6, CF_U8, 0, "sub_level$ source (subs +0xc)", CD },
    /* page 10 */
    { 10, 0x000, CF_I16, 0, "rtnrefht$", CD }, { 10, 0x002, CF_I16, 0, "peckacel$ x 100", CD }, { 10, 0x004, CF_I8, 0, "bdrl_use_lead$", CD },
    { 10, 0x005, CF_I8, 0, "haspolarcycle$", CD }, { 10, 0x006, CF_I8, 0, "hascylindercycle$", CD }, { 10, 0x007, CF_I8, 0, "hashighspeed$", CD },
    { 10, 0x008, CF_I8, 0, "usecan_lathe$ (SetDrillBool)", CD },
    { 10, 0x10e, CF_I8, 0, "lusecandrill$", CD }, { 10, 0x10f, CF_I8, 0, "lusecanpeck$", CD }, { 10, 0x110, CF_I8, 0, "lusecanchip$", CD },
    { 10, 0x111, CF_I8, 0, "lusecantap$", CD }, { 10, 0x112, CF_I8, 0, "lusecanbore1$", CD }, { 10, 0x113, CF_I8, 0, "lusecanbore2$", CD },
    { 10, 0x114, CF_I8, 0, "lusecanmisc1$", CD }, { 10, 0x115, CF_I8, 0, "lusecanmisc2$", CD },
    { 10, 0x21a, CF_I8, 0, "usecandrill$", CD }, { 10, 0x21b, CF_I8, 0, "usecanpeck$", CD }, { 10, 0x21c, CF_I8, 0, "usecanchip$", CD },
    { 10, 0x21d, CF_I8, 0, "usecantap$", CD }, { 10, 0x21e, CF_I8, 0, "usecanbore1$", CD }, { 10, 0x21f, CF_I8, 0, "usecanbore2$", CD },
    { 10, 0x220, CF_I8, 0, "usecanmisc1$", CD }, { 10, 0x221, CF_I8, 0, "usecanmisc2$", CD },
    /* page 11 */
    { 11, 0x21e, CF_I8, 0, "g60_mode$", CD },
};
#undef CD
const CtrlField *ctrl_fields(int *n) { *n = (int)(sizeof FIELDS / sizeof *FIELDS); return FIELDS; }

static int fsize(const CtrlField *f) { switch (f->type) { case CF_I8: case CF_U8: return 1; case CF_I16: return 2; case CF_I32: return 4; case CF_F64: return 8; default: return f->len; } }

int ctrl_field(const CtrlView *v, const CtrlField *f, double *num, char *s, size_t sn) {
    uint32_t n; const uint8_t *p = ctrl_page(v, f->page, &n);
    if (!p || (uint32_t)(f->off + fsize(f)) > n) return 0;
    p += f->off;
    double x = 0;
    switch (f->type) {
    case CF_I8: x = (int8_t)p[0]; break;
    case CF_U8: x = p[0]; break;
    case CF_I16: x = (int16_t)rd16(p); break;
    case CF_I32: x = (int32_t)rd32(p); break;
    case CF_F64: memcpy(&x, p, 8); break;
    case CF_STR: if (s) cstr(s, sn, p, (size_t)f->len); break;
    }
    if (num) *num = x;
    if (f->type != CF_STR && s && sn) snprintf(s, sn, "%.15g", x);
    return 1;
}


/* ---- the oracle */
static const char *fname(const char *p) { const char *b = p; for (; *p; p++) if (*p == '\\' || *p == '/') b = p + 1; return b; }
/* a file name without its extension, upper case (the stored copies carry the host's suffix: DetermineFilePathName) */
static void stem(char *o, size_t n, const char *p) {
    const char *b = fname(p); size_t i = 0;
    for (; i + 1 < n && b[i] && b[i] != '.'; i++) o[i] = (char)toupper((unsigned char)b[i]);
    o[i] = 0;
}
static const char *field_name(int page, int off, int *len) {
    int nf; const CtrlField *F = ctrl_fields(&nf);
    for (int i = 0; i < nf; i++) if (F[i].page == page && off >= F[i].off && off < F[i].off + fsize(&F[i])) { *len = fsize(&F[i]) - (off - F[i].off); return F[i].name; }
    *len = 1; return NULL;
}

int ctrl_compare(const CtrlView *a, const CtrlView *b, CtrlDiffCb cb, void *ud) {
    int nd = 0, ns; const CtrlStruct *S = ctrl_structs(&ns);
    char sa[0x110], sb[0x110], nm[96];
    for (int p = 0; p < CTRL_NPAGES; p++) {
        uint32_t na, nb; const uint8_t *pa = ctrl_page(a, p, &na), *pb = ctrl_page(b, p, &nb);
        if (!pa || !pb) {
            if (pa || pb) { nd++; if (cb) cb(ud, p, -1, "page", pa ? "present" : "missing", pb ? "present" : "missing"); }
            continue;
        }
        if (p == 2) {
            int nf; const CtrlField *F = ctrl_fields(&nf);
            for (int i = 0; i < nf; i++) {
                if (F[i].page != 2) continue;
                if (F[i].type == CF_STR) {
                    char ra[0x105], rb[0x105];
                    ctrl_field(a, &F[i], NULL, ra, sizeof ra); ctrl_field(b, &F[i], NULL, rb, sizeof rb);
                    /* folders: the stored copy is the host's (dir_exists / dfltNCPrefix): their last component compared */
                    stem(sa, sizeof sa, ra); stem(sb, sizeof sb, rb);
                    if (F[i].off == 0x006 || F[i].off == 0x10a) {
                        size_t la = strlen(ra), lb = strlen(rb);
                        while (la && (ra[la - 1] == '\\' || ra[la - 1] == '/')) ra[--la] = 0;
                        while (lb && (rb[lb - 1] == '\\' || rb[lb - 1] == '/')) rb[--lb] = 0;
                        stem(sa, sizeof sa, ra); stem(sb, sizeof sb, rb);
                    }
                    if (F[i].off == 0xc36) { snprintf(sa, sizeof sa, "%s", ra); snprintf(sb, sizeof sb, "%s", rb); }
                    if (strcasecmp(sa, sb)) { nd++; if (cb) cb(ud, 2, F[i].off, F[i].name, ra, rb); }
                } else {
                    double x, y; ctrl_field(a, &F[i], &x, NULL, 0); ctrl_field(b, &F[i], &y, NULL, 0);
                    if (x != y) { nd++; snprintf(sa, sizeof sa, "%g", x); snprintf(sb, sizeof sb, "%g", y); if (cb) cb(ud, 2, F[i].off, F[i].name, sa, sb); }
                }
            }
            continue;
        }
        if (p == 3) {   /* the post record: id and status are the reader's (WriteControlToDB, SetControlPostStatus); the post's file name */
            char ra[0x105], rb[0x105];
            cstr(ra, sizeof ra, pa + 0x14, na > 0x14 ? na - 0x14 : 0); cstr(rb, sizeof rb, pb + 0x14, nb > 0x14 ? nb - 0x14 : 0);
            if (strcasecmp(fname(ra), fname(rb))) { nd++; if (cb) cb(ud, 3, 0x14, "post file", ra, rb); }
            continue;
        }
        for (int s = 0; s < ns; s++) {
            if (S[s].page != p) continue;
            for (int o = S[s].off; o < S[s].off + S[s].size && (uint32_t)o < na && (uint32_t)o < nb;) {
                int len; const char *n = field_name(p, o, &len);
                if (memcmp(pa + o, pb + o, (size_t)len)) {
                    nd++;
                    if (cb) {
                        if (!n) { snprintf(nm, sizeof nm, "%s +%#x", S[s].name, o - S[s].off); n = nm; }
                        snprintf(sa, sizeof sa, "%02x", pa[o]); snprintf(sb, sizeof sb, "%02x", pb[o]);
                        if (len > 1) {
                            int nf; const CtrlField *F = ctrl_fields(&nf);
                            for (int i = 0; i < nf; i++) if (F[i].page == p && F[i].off == o && F[i].type != CF_STR) {
                                double x, y; ctrl_field(a, &F[i], &x, NULL, 0); ctrl_field(b, &F[i], &y, NULL, 0);
                                snprintf(sa, sizeof sa, "%g", x); snprintf(sb, sizeof sb, "%g", y);
                            }
                        }
                        cb(ud, p, o, n, sa, sb);
                    }
                }
                o += len;
            }
        }
    }
    return nd;
}
