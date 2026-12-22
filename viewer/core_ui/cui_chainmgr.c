/* The Chain Manager (mccore chain_edit / chain_edit_closed -> FUN_180210e90, class CChainMgr, template mccoreres 2665), decoded in
 * formats/chain_manager.md (every section number below is that file's).
 *
 * Ported 2026-12-09 (branch hst-dialogs):
 *  - entry (1): the Toolpaths Manager's Geometry row (COpMgrTree::EditSelectedGeometry2, decomp/opman_tree_all.c l.15405 / 15421 /
 *    15787: role 0xff; Pocket closed-only unless its type 0x13fa is 3 / 4 = chain_edit_closed), the 2D HST Chain geometry Select buttons
 *    of a role that has chains (mcmill l.488969-489557) and Entry Motion's Select... (FUN_18016a800, role 5);
 *  - the role (4): OnInitDialog's FUN_180210840 puts the other roles' chains first (op dirty when that moved one), the tree lists the
 *    role's chains numbered after them; 0xff lists every chain from 1;
 *  - the tree (2.4): one row per chain (its name, header +0xa4) and the insert arrow (last at the start); selection (2.5: click, Ctrl
 *    toggles, Shift a range from the anchor); the arrow buttons (2.6) and drag & drop (FUN_1802059a0: the dragged rows before / after the
 *    target, the order = the chain numbers);
 *  - the context menu (3) with its enable rules for wire chains; Add chain (FUN_1801fe6c0: the Chaining flow with prompt 4236 "Add Chain:",
 *    the new chains at the arrow, closed-only check 4263), Change side (op +0x56a), Rechain all (chain_redo: the role's chains deleted and
 *    chained again, the old names carried over by chain_replace_names - by position here: NOT DECODED), Reverse chains order, Delete chain
 *    (delete_tp_chain: op dirty), Reverse chain (reverse_op_chain, not on a +0xa2 chain: ours a point chain, decision DYN-V3), Rename (24:
 *    header +0xa4, 40 characters);
 *  - Select from graphics (3.2): a pick on a chain's entity selects its row;
 *  - closing (5): OK / Esc / the close box, the 4263 warning once more when an open chain is left (closed-only).
 *  - Start point (20, 2026-12-18): move_chain_start's mover CChainStPt (below, "the start point mover").
 * Greyed, NOT DECODED / NOT PORTED: Resync all (13: no handler in CChainMgr's map), Sort options (14: run_chain_sort_dlg), Analyze chains
 * (17: analyze_chain), Rechain single (16: chain_replace), Edit tabs (21: FUN_180221150), Change at point (18: change_at_pt); the GetProdEnableBits 0x10 items (Multi-Select 25 / Reset Chain 26) are not built (the port takes the bit as
 * off). The Sync Mode combo is hidden: op_is_synced is NULL for every op type that reaches the manager here (2.2: only opcodes 0x15,
 * 0x18-0x1b, 0x30, 0x4f, 0x6d and 0x86 style 4 Blend have one). Solid chains are rows like wire chains (no face / edge / loop children:
 * AddSolidChildrenToTree is NOT DECODED in detail).
 * Dirty: the role reorder, Change side and Delete write op +0x94 (5); every change of the chains makes the Geometry row's op dirty here
 * (pp_geom_commit) - whether save_chain / reverse_op_chain do is NOT DECODED.
 */
#include "core_ui.h"
#include "../cam_fileop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int cm_open;                         /* FUN_180210e90's loop runs (DAT_1813c4ea0) */
static int cm_role = 0xff;           /* DAT_1813c4e98 */
static int cm_closed;                /* +0x1550 closed_only */
static int cm_ret;                   /* ours: what it returns to - 0 the op dialog's page, 1 the 2D HST Chain Options dialog, 2 the Geometry row */
static int cm_arrow;                 /* the insert arrow's place: the number of the role's rows before it */
static int cm_anchor = -1;           /* +0x6878 the Shift-click anchor (a row) */
static int cm_dirty;                 /* op +0x94 written by the dialog itself */
static int cm_pick;                  /* +0x6a89: Select from graphics runs */
static unsigned char *cm_sel;        /* item +0x10 per pending.chains index */
static int cm_seln;
static unsigned long cm_sig0;        /* the chains as they were (the Geometry row's commit) */
int cm_add_pos = -1;                 /* Add chain's insert position (a pending.chains index) while its chaining runs */

static int crole(const Chain *c) { return c->avoid ? 4 : c->role; }
static int role_of(const Chain *c) { return cm_role == 0xff || crole(c) == cm_role; }
/* a root item: FUN_180204e70 puts a stored Solid Chain's header in as one kind-2 item (FUN_180200d90; its children, AddSolidChildrenToTree
   FUN_180200540, NOT DECODED): the other chains its record makes (Chain.solid_sub > 0) are not rows; they go with their header */
static int in_role(const Chain *c) { return !c->solid_sub && role_of(c); }
static int grp_end(int i) { int j = i + 1; while (j < pending.nchains && pending.chains[j].solid_sub > 0) j++; return j; }   /* after chain i's group */
static void cmsel_fit(void) {
    if (cm_seln >= pending.nchains + 1) return;
    cm_sel = realloc(cm_sel, (size_t)pending.nchains + 16); memset(cm_sel + cm_seln, 0, (size_t)(pending.nchains + 16 - cm_seln)); cm_seln = pending.nchains + 16;
}
static unsigned long chain_sig(void) {
    unsigned long h = 1469598103u + (unsigned long)pending.nchains;
    for (int i = 0; i < pending.nchains; i++) {
        const Chain *c = &pending.chains[i];
        h = h * 31u + (unsigned long)(crole(c) * 7 + c->closed) + (unsigned long)c->n * 131u;
        for (int k = 0; k < c->n; k++) h = h * 31u + (unsigned long)c->ent[k] * 2u + (unsigned long)c->rev[k];
        for (const char *s = c->name; *s; s++) h = h * 31u + (unsigned char)*s;
    }
    return h;
}
/* the role's chains as pending.chains indices, in chain-number order; the base number (the other roles' count, 2.4 step 5) */
static int role_rows(int *idx, int cap, int *base) {
    int n = 0, b = 0;
    for (int i = 0; i < pending.nchains; i++) { if (in_role(&pending.chains[i])) { if (n < cap) idx[n] = i; n++; } else if (!pending.chains[i].solid_sub) b++; }
    if (base) *base = cm_role == 0xff ? 0 : b;
    return n;
}
static int nrows(void) { return role_rows(NULL, 0, NULL); }
static int nsel(void) { int n = 0; cmsel_fit(); for (int i = 0; i < pending.nchains; i++) if (cm_sel[i] && in_role(&pending.chains[i])) n++; return n; }
static void cmsel_clear(void) { cmsel_fit(); memset(cm_sel, 0, (size_t)cm_seln); }
/* a +0xa2 chain (Reverse / Start point / Change at point off; ours: a point chain, decision DYN-V3) */
static int chain_a2(const Chain *c) { return cam_chain_is_point(&F, c); }

/* FUN_180201b70(chains, 1): 4263 when a chain is open and not a point chain */
static int open_chain_in(const Chain *c, int n) {
    for (int i = 0; i < n; i++) if (!c[i].closed && !cam_chain_is_point(&F, &c[i])) return 1;
    return 0;
}
static void warn(const char *t) { if (cui_hooks.message) cui_hooks.message("Mastercam", t); else printf("    MESSAGE: %s\n", t); }
static void closed_check(void) {
    if (!cm_closed) return;
    int any = 0;                                     /* list_op_get_chains(op, 0xff): every role */
    for (int i = 0; i < pending.nchains; i++) if (!pending.chains[i].closed && !cam_chain_is_point(&F, &pending.chains[i])) any = 1;
    if (any) warn("All selected chains must be closed.");   /* mccoreres 4263 */
}

/* FUN_180210840: the other roles' chains first, in their order (a stable move); 1 = something moved */
static int role_first(void) {
    if (cm_role == 0xff || pending.nchains < 2) return 0;
    Chain *t = malloc(sizeof(Chain) * (size_t)pending.nchains); int k = 0, moved = 0;
    for (int i = 0; i < pending.nchains; i++) if (!role_of(&pending.chains[i])) t[k++] = pending.chains[i];
    for (int i = 0; i < pending.nchains; i++) if (role_of(&pending.chains[i])) t[k++] = pending.chains[i];
    for (int i = 0; i < pending.nchains; i++) if (memcmp(&t[i], &pending.chains[i], sizeof(Chain))) moved = 1;
    memcpy(pending.chains, t, sizeof(Chain) * (size_t)pending.nchains); free(t);
    return moved;
}
static void begin(int role, int closed, int ret) {
    cm_open = 1; cm_role = role; cm_closed = closed; cm_ret = ret; cm_dirty = 0; cm_pick = 0; cm_anchor = -1; cm_add_pos = -1;
    cm_sig0 = chain_sig();
    if (role_first()) cm_dirty = 1;                  /* op +0x94 = 1 */
    cmsel_clear();
    cm_arrow = nrows();                              /* FUN_180205020(-1): the arrow last */
    closed_check();                                  /* FUN_180201cf0 at the first fill */
    chain_prompt[0] = 0; cam_msg[0] = 0;
    show_params = 0;
    overlay_dirty = 1;
}
/* EditSelectedGeometry2: an op whose Geometry row is chain_edit(0xff) / chain_edit_closed - 1 = taken */
int cm_geom_open(int op_index) {
    if (cm_open || hco_open || show_params || op_index < 0 || op_index >= F.nops) return 0;
    int t = 0;
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == op_index) t = camops[j]->p.type;
    if (!t) t = cam_fileop_type(&F.ops[op_index]);
    /* opcodes 1 / 0x82 contour, 3 pocket, 0x66 face, 0x69 slot, 0x86 styles 3 / 4 (Peel, Blend) */
    if (t != CAM_CONTOUR && t != CAM_POCKET && t != CAM_FACE && t != CAM_SLOT && t != CAM_PEEL && t != CAM_BLENDMILL) return 0;
    if (t == CAM_FACE && F.ops[op_index].opcode == 4) return 0;   /* opcode 4 is not one of the chain_edit cases */
    open_op_params(op_index);
    if (!show_params) return 0;
    int closed = 0;
    if (t == CAM_POCKET) { int pk = (int)pf_field_get(0x13fa, 3); closed = pk != 3 && pk != 4; }   /* l.15421: chain_edit_closed unless type 3 / 4 */
    begin(0xff, closed, 2);
    return 1;
}
/* chain_edit(this, role) from the op dialog (the 2D HST Select buttons, Entry Motion's Select...) or the Chain Options dialog */
int cm_role_open(int role) {
    if (cm_open || !(show_params || hco_idle())) return 0;
    begin(role, 0, hco_open ? 1 : 0);
    return 1;
}
static int csp_on;                   /* the start point mover runs (DAT_1813c7888, below) */
int cm_idle(void) { return cm_open && !hst_chsel && !cm_pick && !csp_on; }
int cm_role_get(void) { return cm_role; }

/* DestroyWindow FUN_180203000 / the loop's code 200 */
static void cm_close(int ok) {
    (void)ok;                                        /* the Sync Mode combo is hidden: OK and Esc do the same here */
    closed_check();
    int chg = chain_sig() != cm_sig0 || cm_dirty, ret = cm_ret;
    cm_open = 0; cm_pick = 0; cm_add_pos = -1; overlay_dirty = 1; chain_prompt[0] = 0;
    if (ret == 2) {
        show_params = 1;
        int d = pp_geom_commit(chg);
        printf("    (chain manager from Geometry: chains %s -> %s)\n", chg ? "changed" : "unchanged", d ? "op dirty" : "op unchanged");
    } else show_params = ret == 0;
}

/* the document is closed or replaced while the dialog is up (cui_geo.c geo_part_closing; ours: its chains are the old part's
   entities - an arrow drawn after File > New read past the new part's table, formats/ui_fuzz.md F7): the dialog goes as Cancel
   of the whole edit - nothing committed, the op dialog it came from (or returns to) dropped as pp_cancel drops it */
void cm_part_closing(void) {
    if (!cm_open) return;
    csp_on = 0; cm_open = 0; cm_pick = 0; cm_add_pos = -1; overlay_dirty = 1; chain_prompt[0] = 0;
    if (cm_ret == 1) hco_forget();
    if (edit_camop >= 0) { pending_free(); edit_camop = -1; }
    show_params = 0; cam_mode = 0; cam_clear_selection();
}

/* ------------------------------------------------------------------------------------------ the rows */
int cm_rows(CmRow *out, int cap) {
    int idx[1024], base, n = role_rows(idx, 1024, &base), k = 0;
    if (n > 1024) n = 1024;
    cmsel_fit();
    for (int r = 0; r <= n; r++) {
        if (r == cm_arrow && k < cap) { CmRow *o = &out[k++]; memset(o, 0, sizeof *o); o->chain = -1; o->image = 14; o->arrow = 1; }
        if (r == n) break;
        if (k >= cap) continue;
        const Chain *c = &pending.chains[idx[r]]; CmRow *o = &out[k++]; memset(o, 0, sizeof *o);
        o->chain = idx[r]; o->number = base + r + 1; o->sel = cm_sel[idx[r]] != 0;
        o->image = (c->solid_idn > 0 || c->sld ? 2 : 0) + o->sel;   /* 0 / 1 chain, 2 / 3 solid chain */
        if (c->name[0]) snprintf(o->text, sizeof o->text, "%s", c->name);
        else snprintf(o->text, sizeof o->text, c->solid_idn > 0 ? "Solid Chain %d" : "Chain %d", base + r + 1);   /* the name save gives it (mcam_saveops.c) */
    }
    return k;
}
/* a display row (cm_rows' index) -> the role row number, -1 the arrow / none */
static int row_of(int disp) {
    if (disp < 0 || disp == cm_arrow) return -1;
    int r = disp > cm_arrow ? disp - 1 : disp;
    return r < nrows() ? r : -1;
}
static int chain_of_row(int r) { int idx[1024], n = role_rows(idx, 1024, NULL); return r >= 0 && r < n && r < 1024 ? idx[r] : -1; }

/* ourSelectItem / FUN_1802112f0: MODS 1 Ctrl (toggle), 2 Shift (range from the anchor), 0 plain */
void cm_click(int disp, int mods) {
    if (!cm_idle()) return;
    int r = row_of(disp); cmsel_fit();
    if (r < 0) { if (!mods) { cmsel_clear(); cm_anchor = -1; overlay_dirty = 1; } return; }
    int ci = chain_of_row(r);
    if (mods & 2 && cm_anchor >= 0) {
        cmsel_clear(); int a = cm_anchor < r ? cm_anchor : r, b = cm_anchor < r ? r : cm_anchor;
        for (int k = a; k <= b; k++) { int c = chain_of_row(k); if (c >= 0) cm_sel[c] = 1; }
    } else if (mods & 1) { cm_sel[ci] = !cm_sel[ci]; cm_anchor = r; }
    else { cmsel_clear(); cm_sel[ci] = 1; cm_anchor = r; }
    overlay_dirty = 1;
}

/* the role's rows reordered: ORDER[k] = the old row at new place k (the database renumbered, FUN_1802096d0) */
static void reorder(const int *order, int n) {
    int idx[1024]; role_rows(idx, 1024, NULL);
    /* the rows' chains with their groups (a Solid Chain header and its other chains) in the new order, back into the slots the role's chains held */
    int m = 0; for (int i = 0; i < pending.nchains; i++) if (role_of(&pending.chains[i])) m++;
    Chain *t = malloc(sizeof(Chain) * (size_t)(m + 1)); unsigned char *s = malloc((size_t)(m + 1)); int k = 0;
    for (int r = 0; r < n; r++) for (int i = idx[order[r]], e = grp_end(i); i < e && k < m; i++) { t[k] = pending.chains[i]; s[k] = cm_sel[i]; k++; }
    for (int i = 0, q = 0; i < pending.nchains && q < k; i++) if (role_of(&pending.chains[i])) { pending.chains[i] = t[q]; cm_sel[i] = s[q]; q++; }
    free(t); free(s); overlay_dirty = 1;
}
/* FUN_180207170 -> FUN_1802059a0: the selected rows dropped after (AFTER) or before display row TARGET (not one of them) */
void cm_drop(int target, int after) {
    if (!cm_idle()) return;
    int tr = row_of(target), n = nrows(); if (tr < 0 || n > 1024) return;
    cmsel_fit();
    int ct = chain_of_row(tr); if (cm_sel[ct]) return;   /* FUN_180201200: not one of the dragged items */
    int order[1024], k = 0;
    for (int r = 0; r < n; r++) {
        int c = chain_of_row(r);
        if (cm_sel[c]) continue;
        if (r == tr && !after) for (int q = 0; q < n; q++) if (cm_sel[chain_of_row(q)]) order[k++] = q;
        order[k++] = r;
        if (r == tr && after) for (int q = 0; q < n; q++) if (cm_sel[chain_of_row(q)]) order[k++] = q;
    }
    reorder(order, n);
}

/* ------------------------------------------------------------------------------------------ the menu (3) */
static int sel_has_a2(int want) {   /* a selected chain with / without the +0xa2 flag */
    for (int i = 0; i < pending.nchains; i++) if (cm_sel[i] && in_role(&pending.chains[i]) && chain_a2(&pending.chains[i]) == want) return 1;
    return 0;
}
/* FUN_180206020's EnableMenuItem: 1 enabled; TIP gets the reason a built item is greyed */
int cm_menu_live(int id, char *tip, size_t tn) {
    cmsel_fit();
    if (tip && tn) tip[0] = 0;
    int ns = nsel();
#define ND(t) do { if (tip) snprintf(tip, tn, "%s", t); return 0; } while (0)
    switch (id) {
    case 10: case 11: case 12: return 1;             /* Add chain (no linked-edges child here), Change side, Rechain all */
    case 13: ND("Resync all: no handler in CChainMgr's message map (MCDialog::OnCmdMsg) - NOT DECODED; the op has no sync mode");
    case 27: return nrows() >= 2;                    /* Reverse chains order: fewer than 2 chains */
    case 14: ND("Sort options: run_chain_sort_dlg / sort_chains - NOT DECODED");
    case 17: ND("Analyze chains: analyze_chain - NOT DECODED");
    case 15: return ns > 0;                          /* Delete chain */
    case 16: ND("Rechain single: chain_replace - NOT DECODED");
    case 19: return sel_has_a2(0);                   /* Reverse chain: a chain-level item without +0xa2, the op not synced */
    case 20: {                                       /* kind 1 (a wire chain's header) with +0xa2 == 0, the op not synced: one selected item */
        if (ns != 1) return 0;
        for (int i = 0; i < pending.nchains; i++) if (cm_sel[i] && in_role(&pending.chains[i])) { const Chain *c = &pending.chains[i];
            return !chain_a2(c) && c->n > 0 && !(c->solid_idn > 0 || c->sld); }   /* a solid chain is a kind-2 item: only its kind-5 loops (NOT PORTED) */
        return 0; }
    case 21: ND("Edit tabs: the tab editor FUN_180221150 / GetProdEnableBits - NOT DECODED");
    case 18: ND("Change at point: change_at_pt - NOT DECODED");
    case 24: return ns == 1;                         /* Rename */
    }
#undef ND
    return 0;
}
/* the menu as FUN_1802042f0 builds it (0 = a separator); Multi-Select 25 / Reset Chain 26 need GetProdEnableBits & 0x10 (off here) */
const int CM_MENU[] = { 10, 11, 12, 13, 27, 14, 17, 0, 15, 0, 16, 19, 20, 21, 0, 18, 0, 24 };
const int CM_NMENU = (int)(sizeof CM_MENU / sizeof CM_MENU[0]);
const char *cm_menu_text(int id) {                  /* mccoreres strings 4245.. / 117 */
    switch (id) {
    case 10: return "&Add chain"; case 11: return "C&hange side"; case 12: return "Rechain al&l"; case 13: return "Res&ync all";
    case 27: return "Reverse chains order"; case 14: return "&Sort options..."; case 17: return "Analy&ze chains"; case 15: return "&Delete chain";
    case 16: return "Rechain sin&gle"; case 19: return "Re&verse chain"; case 20: return "Start &point"; case 21: return "&Edit tabs";
    case 18: return "Cha&nge at point..."; case 24: return "Rena&me";
    }
    return "";
}

static void add_chain(int all) {
    /* FUN_1801fe6c0: not synced -> chain_it_point(4236 "Add Chain:"); the new chains at the arrow (numbers from it shifted) */
    int idx[1024], base, n = role_rows(idx, 1024, &base);
    if (all) cm_add_pos = -2;                        /* Rechain all: chain_redo - the role's chains replaced */
    else cm_add_pos = cm_arrow < n ? idx[cm_arrow] : (n ? grp_end(idx[n - 1]) : pending.nchains);
    hst_chsel_begin(cm_role == 0xff ? 0 : cm_role);
}
/* hst_chsel_ok while the manager is up: NEW (N chains, the role set) go in; 1 = taken */
int cm_take_chains(Chain *nw, int n) {
    if (!cm_open || cm_add_pos == -1) return 0;
    int pos = cm_add_pos; cm_add_pos = -1;
    if (cm_closed && open_chain_in(nw, n)) {        /* 4263, the new chains dropped (free_chains) */
        warn("All selected chains must be closed.");
        for (int i = 0; i < n; i++) cam_chain_free(&nw[i]);
        return 1;
    }
    if (!n) return 1;
    if (pos == -2) {                                 /* delete_op_chain(op, role) + save_chain(chains, 0, ..) + chain_replace_names */
        char names[1024][41]; int nn = 0, k = 0;
        for (int i = 0; i < pending.nchains; i++) {
            if (role_of(&pending.chains[i])) { if (nn < 1024 && !pending.chains[i].solid_sub) snprintf(names[nn++], 41, "%s", pending.chains[i].name); cam_chain_free(&pending.chains[i]); }
            else pending.chains[k++] = pending.chains[i];
        }
        pending.nchains = k;
        for (int i = 0; i < n && i < nn; i++) snprintf(nw[i].name, sizeof nw[i].name, "%s", names[i]);   /* by position: chain_replace_names' rule NOT DECODED */
        pos = pending.nchains;
    }
    pending.chains = realloc(pending.chains, sizeof(Chain) * (size_t)(pending.nchains + n + 1));
    memmove(&pending.chains[pos + n], &pending.chains[pos], sizeof(Chain) * (size_t)(pending.nchains - pos));
    for (int i = 0; i < n; i++) pending.chains[pos + i] = nw[i];
    pending.nchains += n;
    cmsel_fit();
    memmove(&cm_sel[pos + n], &cm_sel[pos], (size_t)(pending.nchains - n - pos)); memset(&cm_sel[pos], 0, (size_t)n);
    int idx[1024], base, nr = role_rows(idx, 1024, &base);
    int r = 0; while (r < nr && idx[r] != pos) r++;
    cm_arrow = r + n <= nr ? r + n : nr;             /* FUN_1802039a0: the arrow after the new chains */
    overlay_dirty = 1;
    return 1;
}

/* ------------------------------------------------------------------------------------------ the start point mover (20) */
/* FUN_180201770 -> FUN_1802017c0 (decomp/chain_manager/range_1fc000_212000.c): the tree's selected item (TVM_GETNEXTITEM caret), the
   manager hidden (FUN_18020f190(1, ..)), move_chain_start(dlg, header, &ok) (mccore 0x180225de0, decomp/mccore_move_chain_start.c), ok ->
   +0x6872 and the item's eptr = the rewritten header; shown again. move_chain_start: a header 0x4000 sub 2 whose first record is not from
   a solid (assoc kind 0x10000: debug_str only, l.133); the chain's records (not kind 6, op id / chain number matching) copied into an
   array; MIN = 1 when the first record is kind 0x1a, else 0 (ours: no such record - MIN 0); MAX = count - 1; the start index S = MIN, the
   end index E = MAX; the start / end parameters SP / EP = header +0xd0 / +0xd8 (here Chain.cut0 / cut1: the part of the first / last
   entity left out, a fraction along the chain - the raw parameter's "> 1e-12" test is the same one, cam2d.c cam_chain_dynamic).
   The mover is the modeless dialog CChainStPt (FUN_180213df0, template mccoreres 1072 "Chaining", 143 x 145 du), DAT_1813c7888; the
   get_event(prompt "" (Ordinal_316), mask 0x200) loop runs until the dialog posts 0x8028 (FUN_1802140f0). Its message map
   (mccore 0x180d2c880):
     795 Move start backward (FUN_180214950)  SP > 1e-12: SP = 0 only; else S - 1 when S > MIN, else S = E.
     799 Move start forward  (FUN_180214a50)  S + 1 when S < E, else S = MIN; SP = 0.
     803 Move dynamic        (FUN_180214240 -> FUN_180220db0): prompt 5437 "Position arrow and click to accept"; every mouse event
                             the nearest record's curve within sel_dist (proj_2d_pt_to_curve) gives S and SP (the arrow follows);
                             a click ends it (S / SP as last found), Esc restores S and SP. Enabled when GetProdEnableBits & 0x10
                             is clear (the port takes the bit as off).
     807 Move end backward   (FUN_180214380)  EP > 1e-12: EP = 0 only; else E - 1 when S < E, else E = MAX.
     809 Move end forward    (FUN_180214480)  E + 1 when E < MAX, else E = S; EP = 0.
     1 OK (FUN_180214940: vtable +0xd0 = FUN_1802140f0, DestroyWindow + the 0x8028 post).
     2 Esc / WM_CLOSE (vtable +0x310 = FUN_180214210 -> FUN_180214220): S = MIN, then the same close - the END index and the
                             parameters are kept (literal).
   OnInitDialog FUN_180214570: bitmaps 1071 (backward) / 1070 (forward) / 5705 (dynamic), tooltips 327 / 329 / 331 / 332 / 333;
   FUN_180214ba0: the end buttons disabled when header +0xa1 (closed) is set. A changed parameter is written into the header at once
   (rewrite_ent_assoc). After the loop: S == MIN and E == MAX -> ok = 0 (nothing else); else the records S..E are stored again in
   order (renumbered), header +0x80 = record S, +0xd0 = SP, an open chain's count = E - S + 1; MIN..S-1 are deleted (open chain)
   or stored after them (closed: the chain starts at S); E+1..MAX are deleted; the tabs re-indexed (ours: no tabs on the manager's
   chains); ok = 1. Ours: an open chain left with S > E (a Dynamic pick past the end: Mastercam would delete every record and keep
   the header) is not changed. */
static int csp_ci, csp_min, csp_max, csp_s, csp_e, csp_dyn, csp_s0;
static double csp_sp, csp_ep, csp_sp0;
static Chain csp_prev;               /* the chain as the mover would leave it (the arrows) */
int cm_sp_on(void) { return cm_open && csp_on; }
int cm_sp_dyn_on(void) { return cm_open && csp_on && csp_dyn; }
int cm_sp_closed(void) { return csp_on && csp_ci >= 0 && csp_ci < pending.nchains && pending.chains[csp_ci].closed; }
/* the chain built from S..E as move_chain_start's exit does (OUT owns new arrays); 0 = it would be refused (ours: S > E, open) */
static int csp_build(const Chain *c, Chain *out) {
    *out = *c;
    int n = c->closed ? csp_max - csp_min + 1 : csp_e - csp_s + 1;
    if (n < 1 || csp_s > csp_max) return 0;
    out->ent = malloc(sizeof(int) * (size_t)n); out->rev = malloc(sizeof(int) * (size_t)n); out->n = 0;
    for (int i = csp_s; i <= csp_e; i++) { out->ent[out->n] = c->ent[i]; out->rev[out->n++] = c->rev[i]; }
    if (c->closed) for (int i = csp_min; i < csp_s; i++) { out->ent[out->n] = c->ent[i]; out->rev[out->n++] = c->rev[i]; }   /* stored after them */
    out->cut0 = csp_sp; out->cut1 = csp_ep;
    out->mark = NULL; out->nmark = 0;
    return 1;
}
static void csp_preview(void) {
    free(csp_prev.ent); free(csp_prev.rev); memset(&csp_prev, 0, sizeof csp_prev);
    if (csp_on && csp_ci >= 0 && csp_ci < pending.nchains && !csp_build(&pending.chains[csp_ci], &csp_prev)) memset(&csp_prev, 0, sizeof csp_prev);
    overlay_dirty = 1;
}
static void csp_begin(void) {
    csp_ci = -1;
    for (int i = 0; i < pending.nchains; i++) if (cm_sel[i] && in_role(&pending.chains[i])) { csp_ci = i; break; }
    if (csp_ci < 0) return;
    const Chain *c = &pending.chains[csp_ci];
    if (c->solid_idn > 0 || c->sld) { printf("    (move_chain_start(); cannot move st. pt. of chain from solid!)\n"); return; }   /* debug_str l.133 */
    csp_min = 0; csp_max = c->n - 1; csp_s = csp_min; csp_e = csp_max; csp_sp = c->cut0; csp_ep = c->cut1; csp_dyn = 0;
    csp_on = 1; chain_prompt[0] = 0;                 /* get_event's prompt: the empty CString */
    csp_preview();
}
static void csp_end(int ok) {
    if (!csp_on) return;
    if (csp_dyn) return;                             /* the dialog is suspended (AfxSuspendWindow) while Move dynamic runs */
    if (!ok) csp_s = csp_min;                        /* FUN_180214220 */
    csp_on = 0; chain_prompt[0] = 0;
    Chain *c = csp_ci >= 0 && csp_ci < pending.nchains ? &pending.chains[csp_ci] : NULL;
    if (c) {
        c->cut0 = csp_sp; c->cut1 = csp_ep;          /* written into the header while the mover ran */
        if (csp_s != csp_min || csp_e != csp_max) {
            Chain nw;
            if (csp_build(c, &nw)) { free(c->ent); free(c->rev); c->ent = nw.ent; c->rev = nw.rev; c->n = nw.n; }   /* the item's eptr = the header (+0x6872) */
            else printf("    (start point: the start lies after the end of the open chain - not changed (ours))\n");
        }
    }
    if (c) { printf("    (start point %s: chain %d ents", ok ? "OK" : "Esc", csp_ci); for (int k = 0; k < c->n; k++) printf(" %d%s", c->ent[k] + 1, c->rev[k] ? "r" : "");
        printf(" cut0 %.6g cut1 %.6g)\n", c->cut0, c->cut1); }   /* (tests) */
    free(csp_prev.ent); free(csp_prev.rev); memset(&csp_prev, 0, sizeof csp_prev);
    overlay_dirty = 1;
}
/* a CChainStPt button: 795 / 799 / 803 / 807 / 809, 1 OK, 2 Esc / close */
void cm_sp_cmd(int id) {
    if (!cm_sp_on() || csp_dyn) return;
    const Chain *c = &pending.chains[csp_ci];
    switch (id) {
    case 795: if (!(csp_sp > 1e-12)) { if (csp_min < csp_s) csp_s--; else csp_s = csp_e; } csp_sp = 0; break;
    case 799: if (csp_s < csp_e) csp_s++; else csp_s = csp_min; csp_sp = 0; break;
    case 803: csp_dyn = 1; csp_s0 = csp_s; csp_sp0 = csp_sp; snprintf(chain_prompt, sizeof chain_prompt, "Position arrow and click to accept"); break;   /* 5437 */
    case 807: if (c->closed) return; if (!(csp_ep > 1e-12)) { if (csp_s < csp_e) csp_e--; else csp_e = csp_max; } csp_ep = 0; break;
    case 809: if (c->closed) return; if (csp_e < csp_max) csp_e++; else csp_e = csp_s; csp_ep = 0; break;
    case 1: csp_end(1); return;
    case 2: csp_end(0); return;
    default: return;
    }
    csp_preview();
}
/* FUN_180220db0 per mouse event: the nearest of the chain's curves within sel_dist (the aperture) - S and SP; 1 = one was found */
static int csp_track(float mx, float my) {
    const Chain *c = &pending.chains[csp_ci];
    int best = -1; double bd = SEL_APERTURE_PX; V3 bp = { 0 };
    for (int k = 0; k < c->n; k++) {
        const Ent *en = &F.ents[c->ent[k]];
        for (int pi = en->first_poly; pi < en->first_poly + en->npoly; pi++) {
            const Poly *p = &F.polys[pi]; float ax = 0, ay = 0; V3 pa = { 0 };
            for (int q = 0; q < p->count; q++) {
                V3 v = F.pts[p->first + q]; float sx, sy;
                if (!scene_to_screen(vp_w, vp_h, v.x, v.y, v.z, &sx, &sy)) continue;
                sx += vp_x; sy += vp_y;
                if (q) { double d = seg_dist(mx, my, ax, ay, sx, sy);
                    if (d < bd) { double ux = sx - ax, uy = sy - ay, l2 = ux * ux + uy * uy, t = l2 > 0 ? ((mx - ax) * ux + (my - ay) * uy) / l2 : 0;
                        t = t < 0 ? 0 : t > 1 ? 1 : t; bd = d; best = k; bp = (V3){ pa.x + (v.x - pa.x) * t, pa.y + (v.y - pa.y) * t, pa.z + (v.z - pa.z) * t }; } }
                ax = sx; ay = sy; pa = v;
            }
        }
    }
    if (best < 0) return 0;
    const Ent *en = &F.ents[c->ent[best]];
    /* ours: the parameter is measured in the XY plane (cam2d.c cam_ent_pick_t), as the Chaining dialog's Dynamic does (cui_chain.c) */
    if (cam_ent_tilted(en)) return 0;
    double t = cam_ent_pick_t(&F, c->ent[best], bp.x, bp.y); if (t < 0) t = 0; if (t > 1) t = 1;
    double u = c->rev[best] ? 1 - t : t;
    csp_s = best; csp_sp = u > 1e-12 ? u : 0;
    return 1;
}
int cm_sp_dyn_move(float mx, float my) {
    if (!cm_sp_dyn_on()) return 0;
    if (csp_track(mx, my)) { csp_preview(); return 1; }
    return 0;
}
/* a click ends Move dynamic (accepted: S / SP as last found); END 0 = Esc: S / SP restored (FUN_180214240) */
void cm_sp_dyn_click(float mx, float my) { if (!cm_sp_dyn_on()) return; csp_track(mx, my); csp_dyn = 0; chain_prompt[0] = 0; csp_preview(); }
void cm_sp_dyn_esc(void) { if (!cm_sp_dyn_on()) return; csp_s = csp_s0; csp_sp = csp_sp0; csp_dyn = 0; chain_prompt[0] = 0; csp_preview(); }

void cm_cmd(int id) {
    if (!cm_open) return;
    if (csp_on) { cm_sp_cmd(id); return; }
    if (id == 1 || id == 2) { if (cm_idle()) cm_close(id == 1); return; }
    if (!cm_idle()) return;
    int n = nrows();
    switch (id) {
    case 25229: if (cm_arrow > 0) cm_arrow--; break;   /* Up: after the item two before it */
    case 25226: if (cm_arrow < n) cm_arrow++; break;   /* Down */
    case 25227: break;                                 /* Visible: TVM_ENSUREVISIBLE (the front end scrolls) */
    case 25228: {                                       /* After item: after the caret item (the anchor) */
        if (cm_anchor >= 0 && cm_anchor < n) cm_arrow = cm_anchor + 1; break; }
    case 25384:                                         /* Select from graphics (3.2) */
        if (n + 1 < 2) break;
        cm_pick = 1; snprintf(chain_prompt, sizeof chain_prompt, "Select a chain"); break;   /* 4256 */
    case 10: add_chain(0); break;
    case 12: add_chain(1); break;
    case 11: pf_change_side(); cm_dirty = 1; overlay_dirty = 1; break;   /* op +0x56a toggled, op +0x94 = 1 */
    case 27: {                                          /* FUN_18020a010 */
        int order[1024]; if (n > 1024) break;
        for (int k = 0; k < n; k++) order[k] = n - 1 - k;
        reorder(order, n); break; }
    case 15: {                                          /* FUN_180201e80: delete_tp_chain per selected chain (op +0x94 = 1) */
        int k = 0, any = 0, drop = 0;
        for (int i = 0; i < pending.nchains; i++) {
            if (!pending.chains[i].solid_sub) drop = cm_sel[i] && in_role(&pending.chains[i]);   /* a header's other chains go with it */
            else if (!drop) { pending.chains[k++] = pending.chains[i]; continue; }
            if (drop) { cam_chain_free(&pending.chains[i]); any = 1; }
            else pending.chains[k++] = pending.chains[i];
        }
        if (any) {
            pending.nchains = k; cm_dirty = 1; cmsel_clear(); cm_anchor = -1;
            int nr = nrows(); if (cm_arrow > nr) cm_arrow = nr;   /* the arrow kept (FUN_180205020(keep)) */
            overlay_dirty = 1;
        }
        break; }
    case 19:                                            /* FUN_180209c80: reverse_op_chain on each selected chain without +0xa2 */
        for (int i = 0; i < pending.nchains; i++)
            if (cm_sel[i] && in_role(&pending.chains[i]) && !chain_a2(&pending.chains[i]) && !pending.chains[i].solid_res) chain_reverse(&pending.chains[i]);   /* a resolved
                                                               stored Solid Chain: the solid reverse FUN_180209dd0 / sld_reverse_chain_toolp is NOT DECODED - left */
        overlay_dirty = 1; break;
    case 20: csp_begin(); break;                        /* FUN_1802017c0: move_chain_start */
    case 24: break;                                     /* Rename: TVM_EDITLABEL - the front end edits, cm_rename ends it */
    default: break;
    }
}
/* TVN_ENDLABELEDIT FUN_180206890: empty ignored, cut to 40 characters, header +0xa4 */
void cm_rename(int disp, const char *text) {
    if (!cm_idle() || !text || !text[0]) return;
    int ci = chain_of_row(row_of(disp)); if (ci < 0) return;
    snprintf(pending.chains[ci].name, sizeof pending.chains[ci].name, "%.40s", text);
}
/* Rename's target: the first selected row (FUN_180201730), -1 none */
int cm_first_sel(void) {
    CmRow r[1100]; int n = cm_rows(r, 1100);
    for (int i = 0; i < n; i++) if (r[i].sel) return i;
    return -1;
}
int cm_arrow_row(void) { return cm_arrow; }

/* Select from graphics: entity E picked (select_ent 4209 "Select chain"): its chain's row selected (plain click); -1 = Esc / done */
int cm_picking(void) { return cm_open && cm_pick; }
void cm_pick_ent(int e) {
    if (!cm_picking()) return;
    if (e < 0) { cm_pick = 0; chain_prompt[0] = 0; return; }
    int idx[1024], n = role_rows(idx, 1024, NULL);
    for (int r = 0; r < n && r < 1024; r++) for (int gi = idx[r], ge = grp_end(idx[r]); gi < ge; gi++) {   /* a header's other chains select its row */
        const Chain *c = &pending.chains[gi];
        for (int k = 0; k < c->n; k++) if (c->ent[k] == e) { cmsel_clear(); cm_sel[idx[r]] = 1; cm_anchor = r; overlay_dirty = 1; return; }
    }
}

/* the GrTemp draw func (6): every chain of the role in tp_linear_color (config 5045: formats/mx_display.md 2), the selected ones in the select colour; the
   start / end arrows FUN_180210560 (cui_chain.c chain_arrows) */
int cm_ov_color(int e, float rgb[3]) {
    if (!cm_open || hst_chsel) return 0;
    int hit = 0, sel = 0; cmsel_fit();
    for (int i = 0, h = 0; i < pending.nchains; i++) {
        const Chain *c = &pending.chains[i];
        if (!c->solid_sub) h = i;                          /* a header's other chains: drawn with it, selected with its row */
        if (!role_of(c)) continue;
        for (int k = 0; k < c->n; k++) if (c->ent[k] == e) { hit = 1; if (cm_sel[h]) sel = 1; }
    }
    if (!hit) return 0;
    mc_rgb(sel ? cfg_select_color : cfg_feed_color, rgb);
    return sel ? 2 : 1;
}
/* the chains whose arrows FUN_180210560 draws (every root item) */
int cm_arrow_chains(const Chain **out, int cap) {
    if (!cm_open || hst_chsel) return 0;
    int k = 0;
    for (int i = 0; i < pending.nchains && k < cap; i++) if (in_role(&pending.chains[i]))   /* the mover: DrawChainArrow at S / SP and E */
        out[k++] = csp_on && i == csp_ci && csp_prev.n > 0 ? &csp_prev : &pending.chains[i];
    return k;
}

/* ------------------------------------------------------------------------------------------ tests (ours) */
/* cmgeom:N (the Geometry row of op N), cmrole:R, cm:ID (a menu id / button / 1 OK / 2 Cancel), cmclick:ROW[,MODS], cmdrop:ROW,AFTER,
   cmrename:ROW,TEXT, cmpick:ENT (1-based F.ents; 0 ends), cmdump */
void cm_dump(void) {
    if (!cm_open) { printf("    (no chain manager)\n"); return; }
    printf("    chainmgr 2665 role %d%s%s%s\n", cm_role, cm_closed ? " closed-only" : "", hst_chsel ? " (chaining)" : "", cm_pick ? " (select from graphics)" : "");
    CmRow r[1100]; int n = cm_rows(r, 1100);
    for (int i = 0; i < n; i++) {
        if (r[i].arrow) { printf("      row %d -> (insert arrow)\n", i); continue; }
        const Chain *c = &pending.chains[r[i].chain];
        printf("      row %d \"%s\" #%d role %d ents %d %s%s img %d%s\n", i, r[i].text, r[i].number, crole(c), c->n, c->closed ? "closed" : "open",
               c->n && c->rev[0] ? " rev0" : "", r[i].image, r[i].sel ? " SELECTED" : "");
    }
    if (csp_on) printf("      startpt 1072 chain %d S %d E %d (min %d max %d) SP %.6g EP %.6g%s%s\n", csp_ci, csp_s, csp_e, csp_min, csp_max, csp_sp, csp_ep,
                       cm_sp_closed() ? " closed (807 / 809 grey)" : "", csp_dyn ? " (Move dynamic)" : "");
    printf("      menu");
    for (int k = 0; k < CM_NMENU; k++) { if (!CM_MENU[k]) { printf(" |"); continue; } char tip[200]; printf(" %d%s", CM_MENU[k], cm_menu_live(CM_MENU[k], tip, sizeof tip) ? "" : "(grey)"); }
    printf("\n");
}
int cui_cm_script(const char *st, const char *arg) {
    if (!strcmp(st, "cmgeom") && arg) { if (!cm_geom_open(atoi(arg) - 1)) printf("    (cmgeom: op %s has no Chain Manager Geometry row)\n", arg); return 1; }
    if (!strcmp(st, "cmrole") && arg) { if (!cm_role_open(atoi(arg))) printf("    (cmrole: no op dialog)\n"); return 1; }
    if (!strcmp(st, "cm") && arg) { if (!cm_open) printf("    (no chain manager)\n"); else cm_cmd(atoi(arg)); return 1; }
    if (!strcmp(st, "cmclick") && arg) { const char *c = strchr(arg, ','); cm_click(atoi(arg), c ? atoi(c + 1) : 0); return 1; }
    if (!strcmp(st, "cmdrop") && arg) { const char *c = strchr(arg, ','); cm_drop(atoi(arg), c ? atoi(c + 1) : 1); return 1; }
    if (!strcmp(st, "cmrename") && arg) { const char *c = strchr(arg, ','); if (c) cm_rename(atoi(arg), c + 1); return 1; }
    if (!strcmp(st, "cmpick") && arg) { cm_pick_ent(atoi(arg) - 1); return 1; }
    if (!strcmp(st, "cmdump")) { cm_dump(); return 1; }
    if (!strcmp(st, "cspat") && arg) {               /* ours: a Move dynamic mouse event at world X,Y,Z (",click" ends it) */
        double w[3] = { 0, 0, 0 }; float sx, sy; sscanf(arg, "%lf,%lf,%lf", &w[0], &w[1], &w[2]);
        if (!cm_sp_dyn_on() || !scene_to_screen(vp_w, vp_h, w[0], w[1], w[2], &sx, &sy)) { printf("    (cspat: no Move dynamic)\n"); return 1; }
        if (strstr(arg, "click")) cm_sp_dyn_click(sx + vp_x, sy + vp_y); else cm_sp_dyn_move(sx + vp_x, sy + vp_y);
        return 1; }
    if (!strcmp(st, "cspesc")) { cm_sp_dyn_esc(); return 1; }
    return 0;
}
