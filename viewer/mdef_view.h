/* mdef_view.h - what the Machine Definition Manager shows (formats/machine_def_ui.md 6): the interface a machine definition reader
   fills (user decision MD-1 (1), the mdef-read work: CCNCMachine built from a .mcam-mmd / -lmd / -rmd or a machine group).
   viewer/core_ui/cui_mdef.c applies the dialog's decoded rules (title, visibility, unused groups, posts, tree texts, type strings)
   on top of it; nothing here is computed - every field is a value Mastercam's CCNCMachine / components hold (named below). */
#ifndef MDEF_VIEW_H
#define MDEF_VIEW_H
#ifdef __cplusplus
extern "C" {
#endif

#define MDV_NAME 121                    /* CCNCMachine::Comment (0x78 + NUL); names (the tree's label edit keeps 0x77) */
#define MDV_PATH 261                    /* MAX_PATH + 1 */

enum { MDV_BASE = 0, MDV_GROUP = 1, MDV_COMP = 2 };

typedef struct {
    int kind;                           /* MDV_BASE (CCNCMachine::MachineBase, the tree's root) / MDV_GROUP / MDV_COMP */
    int parent;                         /* node index: a component's parent component (IMdComponent vtable +0x40); for a component
                                           whose parent is the machine base: its group's node (CMachineComponent::Group); the
                                           machine base and the groups: -1 */
    char name[MDV_NAME];                /* CMachineComponent::Name / CComponentGroup::Name (no " (Mapped)") */
    int type;                           /* a component's factory type (IMdComponent vtable +0x30; machine_def_ui.md 3.1) */
    int grp_class, grp_type;            /* a group's CComponentGroupParams::Class / Type (mapped groups: class 100 / 101) */
    int hidden;                         /* a component: CMachineComponent::HideInMW; a group: AllCompsAreHidden */
    int tool_number;                    /* type 201: CToolComponent::GetToolNumber */
    int station;                        /* a component inside a type 207 tool locator: MdToolLocator +0xc70 vtable +0xd8 (the
                                           tree's "Station %d"), else -1 */
    int geo_type;                       /* a component's CMachineComponent::GeoType @18008b7c0 (params +0x248 = ent +0x2b0, ASSOC 12;
                                           ClassEnt: the archive's, mdef_a38_params); -1 = not read */
    int image;                       /* a group's CComponentGroup::ImageIndex @1800a0380 (object +0x80 = ent +0xe0); -1 = not given */
    int variant;                      /* TypeStrID's own switch: type 106 chuck params +0x4a8 (1 = collet chuck), type 107
                                           the chuck jaws' collet flag (1 = collet; NOT DECODED which field) */
    unsigned char *params;              /* a component's machine_component_type image (CMachineComponent::Params, object +0x20;
                                           MDEF_PARAMS_SIZE bytes, mdef_comp_params): what the component pages show (MDU-6); NULL = none */
} MdvNode;

typedef struct {                        /* a record the pages read besides the components' (cui_mdef_pages.c, machine_def_ui.md 4.3) */
    int sub; int idn;                   /* ASSOC type (ent +0x2c) / ent idn (+0x34): 3 TL_ID, 8 LTL_ID, 16 / 17 aggregate / station */
    unsigned len; unsigned char *ent;   /* the record (ent) bytes, copied */
} MdvRec;

typedef struct {
    char name[MDV_NAME];                /* the library component's name (vtable +0x10) */
    int type;                           /* its factory type: the Type column (vtable +0x100 TypeStrID) */
} MdvLibComp;

typedef struct {
    int machine_type;                   /* CCNCMachine::Type (0 = the generic / component library machine) */
    int from_extensions;                /* CCNCMachine::FromMCExtensions */
    int vtl;                            /* CCNCMachine::VTL */
    int display_mapped;                 /* CCNCMachine::DisplayMappedParams */
    int use_max_lin_feed;               /* CCNCMachine::UseMaxLinearFeedrate @18007bcb0 (object +0x210 = A22 ent +0x1a0) */
    double max_lin_feed[2];             /* CCNCMachine::MaxLinearFeedrate(inch / mm) @180076ac0 (object +0x1f8 / +0x200 = ent +0x188 / +0x190) */
    int locked;                         /* mdIsLocked (password protected) */
    int saved;                          /* mdFileSaved: the machine is a file's */
    char group_name[MDV_NAME];          /* CCNCMachine::TpGroup's name (group +4); "" = no toolpath group */
    char file[MDV_PATH];                /* machDefFile of the product (genericMachDefFile for type 0): the title */
    char comment[MDV_NAME];             /* CCNCMachine::Comment */
    char ctrl_file[MDV_PATH];           /* CCNCMachine::CtrlDefFile */
    char post_file[MDV_PATH];           /* CCNCMachine::PostProcFile */
    int posts_known;                    /* 0: the control's post list is not read (a definition file without mdef-control) */
    int nposts;                         /* CCNCControl::GetPostFilesList: the control's posts */
    char (*posts)[MDV_PATH];
    unsigned char *post_none;           /* per post: FileNameIsNone (NOT DECODED here: the reader's answer) */
    char lib_file[MDV_PATH];            /* the component library (compLib, or the Mastercam Extensions file map's) */
    int nlib; MdvLibComp *lib;          /* its components (FUN_18010ac10); none = not loaded */
    int nnode; MdvNode *node;           /* node 0 = the machine base; groups in FirstGroup / GetNext order, components in
                                           first-child / next-sibling order under their parents (the components: InitComponentsFromFile's
                                           walk from the machine base = CMachineComponent::FindComponentsByType's order) */
    int nrec; MdvRec *rec;              /* the file's ASSOC 3 / 8 / 16 / 17 records (get_assoc_ent_ent_idn of the pages) */
    char tool_lib[2][MDV_PATH];         /* CCNCMachine::ToolLibFile(0 inch / 1 metric) @18007bb00: machine record +0xab6 / +0xbbb
                                           (object +0xb26 / +0xc2b; mcam_load.h mach_toollib) */
} MdefView;

const MdvNode *md_cur_node(void);       /* the component the property sheet shows (cui_mdef.c), NULL = none */
const MdefView *md_cur_view(void);      /* the dialog's view */
void mdv_free(MdefView *v);             /* frees the arrays and zeroes the view */
int mdv_from_file(const char *path, MdefView *v, char *err, int errn);   /* cui_mdef_file.c: a definition file through mdef-read's
                                           reader (viewer/mdef_read.c); 1 ok, else err */
int mdv_from_part(const char *part, int mach, const char *group, MdefView *v, char *err, int errn);   /* mode 0: a part's machine
                                           group records (machine record id MACH = op_group +0x1170) */
int md_ribbon_ok(void);                 /* the ribbon command can open the active group's definition (else greyed) */
int md_run_ribbon(char *msg, int msgn);   /* Machine > Machine Definition (mode 1): the active group's definition file; 0 + MSG */
int md_start(MdefView *v, int group);   /* cui_mdef.c: opens the Machine Definition Manager on the view (taken over: v is zeroed);
                                           group = opened from a toolpath group (+0xa4a0: the first six toolbar entries left out) */

#ifdef __cplusplus
}
#endif
#endif
