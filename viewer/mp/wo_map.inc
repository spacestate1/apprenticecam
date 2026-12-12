/* WorkOffsetUtil (mastercam.dll) core (needs WoUtil: map / nmap / vec / nvec / allow_conflicts) shared by viewer/mp/nci_ascii.c (RenumberWorkOffsets) and viewer/cam_xformop.c (Transform
   "Match existing offsets"): moved verbatim from nci_ascii.c (2026-12-11); the class layout and sources are cited there. */
static WoNode *wo_map_find(WoUtil *u, int w, int mg) { for (int i = 0; i < u->nmap; i++) if (u->map[i].w == w && u->map[i].mg == mg) return &u->map[i]; return NULL; }
/* WorkOffsetNode::RequiresMachineGroupID @180449150: (kind & ~4) != 0; ValidMachineGroupID @180449820: or mg > 0 */
static int wo_valid_mg(const WoNode *n) { return !((n->kind & ~4) != 0) || n->mg > 0; }
/* GetMatchingWorkOffset(m, o, exact, conflicts_ok, mg) const @1804471c0: map size 0 -> -1; pass 0 = the map in key
   order, pass 1 = the vector in add order; the first node with w >= 0, (exact: how 2 / 3), equal matrix and origin (node
   tols), kind 4 or mg < 1 or the same mg, no conflict (its second sub-pass differs only with conflicts_ok, false here),
   and op id < 1 or +0x180 empty (it is: SetBuildParameters gave an empty list) -> its w */
static int wo_matching(WoUtil *u, const WoNode *q, int exact, int mg) {
    if (u->nmap == 0) return -1;
    for (int pass = 0; pass < 2; pass++) {
        int n = pass ? u->nvec : u->nmap; const WoNode *v = pass ? u->vec : u->map;
        for (int i = 0; i < n; i++) {
            const WoNode *p = &v[i];
            if (p->w < 0 || (exact && !(p->how - 2u < 2))) continue;
            if (!wo_m_eq(p, q->m, q->mbad) || !wo_p_eq(p->o, p->otol, q->o)) continue;
            if (!(p->kind == 4 || mg < 1 || mg == p->mg)) continue;
            if (p->conflict) continue;
            return p->w;
        }
    }
    return -1;
}
/* CheckForConflict @180445cc0: w >= 0 and a valid mg; the map nodes with that w (and mg, when mg > 0;
   GetMapNodesByWorkOffset @180446f70) whose matrix or origin differs (this node's tols) */
static int wo_conflict(WoUtil *u, const WoNode *n) {
    if (n->w < 0 || !wo_valid_mg(n)) return 0;
    for (int i = 0; i < u->nmap; i++) {
        const WoNode *p = &u->map[i];
        if (!(n->mg < 1 || n->mg == p->mg) || p->w != n->w) continue;
        if (!wo_m_eq(n, p->m, p->mbad) || !wo_p_eq(n->o, n->otol, p->o)) return 1;
    }
    return 0;
}
/* MapAdd @180447810's tail (after the machine group and AssignWorkOffsetNumber / CheckForConflict): vector push, then the map
   insert (the std::map keeps the first node of a key) */
static int wo_map_put(WoUtil *u, WoNode *n) {
    u->vec = realloc(u->vec, sizeof *u->vec * (size_t)(u->nvec + 1)); u->vec[u->nvec++] = *n;
    if (!u->allow_conflicts && n->conflict) return 0;
    WoNode *e = wo_map_find(u, n->w, n->mg);
    if (e) return 0;                                              /* same key: the loop's match or the failed insert */
    int at = 0; while (at < u->nmap && wo_key_cmp(u->map[at].w, u->map[at].mg, n->w, n->mg) < 0) at++;
    u->map = realloc(u->map, sizeof *u->map * (size_t)(u->nmap + 1));
    memmove(u->map + at + 1, u->map + at, sizeof *u->map * (size_t)(u->nmap - at));
    u->map[at] = *n; u->nmap++;
    return 1;
}
