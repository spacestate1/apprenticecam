/* ctrl_mdef: the control-type inputs a machine definition gives (formats/control_def.md 2; machine_def.md): CD-4.
 *
 * CCNCMachine::MachTypeToCtrlType @180076420 takes NumRotaryAxes(this, NULL, 0) @18006c0b0 for a lathe: with no operation it is
 * FindComponentsByType(this, list, 5, -1, NULL) @180069090 = CMachineComponent::FindComponentsByType(MachineBase, list, 5, 5, 0, 1)
 * @18008aca0 - the base itself, then (param 5 = 1) its first child, and from there every child and next sibling, recursively; the
 * base's own siblings are not walked (param 4 = 0). A component counts when CMachineComponent::Type (params +0x7c) is 5.
 * The type: ASSOC 12 ent +0xe4 (params +0x7c, machine_def.md 2.2); a ClassEnt (ASSOC 38) archive holds it as the second u32 after
 * the two CStrings (field 4: u32 +0x78, u32 +0x7c, u8 +0x80), i.e. 153 bytes before the MdComponentId mdef_a38_uid_off finds
 * (4 + 4 + 1 + 18 x 8 + 1 + 2 + 1 = 157 after the CStrings). */
#include "ctrl_mdef.h"
#include "ctrl_read.h"

static int32_t rd_i32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }

int ctrl_mdef_comp_type(const mdef_comp *c) {
    if (c->r->sub == 12) return c->r->len >= 0xe8 ? rd_i32(c->r->ent + 0xe4) : -1;
    if (MDEF_CLASSENT_SUB(c->r->sub) && c->a38_uid >= 157) return rd_i32(c->r->ent + c->a38_uid - 153 + (mdef_a38_schema(c->r->ent, c->r->len) == 2));   /* schema 2 (2018): no u8 +0x184 */
    return -1;
}

int ctrl_mdef_num_rotary_axes(const mdef_machine *m) {
    if (!m->ncomp) return 0;
    int n = ctrl_mdef_comp_type(&m->comp[0]) == 5;
    for (int k = 1; k < m->ncomp && m->comp[k].depth > 0; k++) n += ctrl_mdef_comp_type(&m->comp[k]) == 5;   /* the base's subtree (read_comps order) */
    return n;
}

int ctrl_mdef_ctrl_type(const mdef_machine *m) {
    return ctrl_type_of_machine(m->type, m->type == 2 ? ctrl_mdef_num_rotary_axes(m) : 0);
}
