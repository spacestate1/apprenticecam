/* ctrl_mdef: control type from a machine definition (ctrl_mdef.c; formats/control_def.md 2, CD-4) */
#ifndef CTRL_MDEF_H
#define CTRL_MDEF_H
#include "mdef_read.h"
int ctrl_mdef_comp_type(const mdef_comp *c);             /* CMachineComponent::Type (params +0x7c), -1 unknown */
int ctrl_mdef_num_rotary_axes(const mdef_machine *m);    /* NumRotaryAxes(NULL, 0): type-5 components under the machine base */
int ctrl_mdef_ctrl_type(const mdef_machine *m);          /* MachTypeToCtrlType with that count */
#endif
