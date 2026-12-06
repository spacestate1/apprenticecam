/* tp_pick.c - the associative point pick of the toolpath commands (point_proc_assoc). See tp_pick.h; spec ../formats/lathe.md 15.8. */
#include "tp_pick.h"
#include "mcam_load.h"
#include "core_ui/core_ui.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

int tpp_pt_undefined(char kind) {
    if (!kind) return 1;
    switch (toupper((unsigned char)kind)) { case 'I': case 'K': case 'L': case 'O': case 'R': case 'V': return 1; }
    return 0;
}

/* point_proc_ap 0x1804eabc0 -> FUN_1804eaab0: the type char is MCEvent +0xd8, which SetupPointEvent (mastercam.dll 0x1802efad0) sets to the
   aPoint's kind byte (aPoint +0), or 'R' when aPoint +0x58 is set; the point = MCEvent +0xe0 (the aPoint's world point). The aPoint is FUN_1804e1bb0's:
   the snap code -> kind (1 'O' no entity, 2 'C', 3 'E', 4 'I' two entities, 5 'M', 6 'P', 7 'L', 8 'R', 9 'U', 10 / 0x15..0x1a 'K', 0xb 'V',
   0x1f '1', 0x20 '2'), then aPointSaveEntSel(slot 0, the snapped entity, t) unless the kind is K / O / V. The codes decoded with their t
   (dl_search_fast): a point entity 'P' t 0, a line's start '1' t 0 / end '2' t 1. The intersection (code 4: two entities) and the origin (code 1: no
   entity) need no t here: tp_pt_undefined takes both (a new point). The other snaps (arc ends / midpoints / centres / quadrants / grid / nearest /
   free positions) and their t: NOT DECODED */
char tpp_ap_kind(const TppSnap *s, double *t) {
    *t = 0;
    if (s->gk == GK_POINT && s->ent >= 0 && s->ent_type == E_POINT) return 'P';
    if (s->gk == GK_END && s->ent >= 0 && s->ent_type == E_LINE && (s->feat == 0 || s->feat == 1)) { *t = s->feat ? 1.0 : 0.0; return s->feat ? '2' : '1'; }
    if (s->gk == GK_INT) return 'I';
    if (s->gk == GK_ORIGIN) return 'O';
    return 0;
}

/* point_proc_assoc (mcmill 0x1800722f0), create (param_3) 1, param_6 0: the point and the entity of the event (get_ent_from_eptr of its slot-0
   eptr; found -> t = the slot's t); tp_pt_undefined(type) or a point entity picked (ent class 0x10000, param_6 0) -> the entity / t cleared and
   create_point_ent at the point, type 'P'; otherwise the picked entity is kept with point_proc_ap's type char and t (init_tp_ent (mccore
   0x18004d5a0) writes TP +0xb0 = toupper(type), +0xb8 / +0xc0 = t; store_ent_assoc ties the entity to the op) */
int tpp_assoc(const TppSnap *s, TppResult *r, char *err, int errn) {
    memset(r, 0, sizeof *r); r->ent = -1;
    double t = 0;
    char k = tpp_ap_kind(s, &t);
    if (!k) {
        snprintf(err, errn, "this AutoCursor point's kind / entity parameter (point_proc_ap's type char, the aPoint t) is NOT DECODED here: pick a point "
                 "entity, a line end, an intersection or the origin");
        return 0;
    }
    memcpy(r->p, s->p, sizeof r->p);
    if (tpp_pt_undefined(k) || (s->ent >= 0 && s->ent_type == E_POINT)) { r->type = 'P'; r->new_point = 1; return 1; }
    r->type = (char)toupper((unsigned char)k); r->ent = s->ent; r->t[0] = t; r->t[1] = 0.0;
    return 1;
}
