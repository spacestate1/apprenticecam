/* Mastercam machine definition files (.mcam-mmd / .mcam-lmd / .mcam-rmd / .mcam-wmd, the older .mmd-9 / .lmd-9 / .rmd-9) and the
   machine records a machine group gets from one: formats/machine_def.md.

   A definition file is an ordinary Mastercam database (u32 length + ent records, formats/mcam.md). The machine is an ASSOC record
   22 (CNC_MACHINE); from it the component tree (ASSOC 12, ClassEnt 38), the component groups (13 + their parameter lists 21), the
   axis combinations (26 + their component lists 15, listed by a 15) and the data streams (29) are reached through ent idns.
   mdef_machine_read follows them as CCNCMachine::InitFromFile (mcmachinedef @1800581d0) does; mdef_save writes them back in the
   order and with the ids CCNCMachine::SaveToDb (@18005b2c0) gives them in the part.

   The control (ASSOC 23 / 24 from the .mcam-control file the machine names) is NOT handled here: mdef_save calls the caller's
   save_control (branch mdef-control) at the place SaveControlToDb (@18005ae70) runs and stores the id it returns. */
#ifndef MDEF_READ_H
#define MDEF_READ_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *ent;      /* the record (ent) bytes, after the u32 length */
    uint32_t len;
    uint32_t off;            /* file offset of the u32 length */
    uint32_t cls;            /* ent +0x00 */
    int32_t sub, idn;        /* ASSOC records (cls 0x4000): +0x2c type, +0x34 ent idn; else -1 / 0 */
} mdef_rec;

typedef struct {
    uint8_t *data; size_t size;
    mdef_rec *rec; int nrec;
    int major, minor, metric, solids;
    size_t walked;               /* bytes walked (a part: the records after the ones this walk reads are not needed) */    /* header record (cls 0x200, type 8): +0x6a / +0x6b version, +0x6f units (1 = mm) */
    char path[1024];
} mdef_file;

typedef struct { const mdef_rec *r; int depth, parent; int a38_uid; /* ClassEnt (38): offset of the MdComponentId in the record */ } mdef_comp;
typedef struct { const mdef_rec *grp; const mdef_rec *params[32]; int nparams; } mdef_group;
typedef struct { const mdef_rec *combo; const mdef_rec *lists[3]; int nlists; } mdef_combo;

typedef struct {
    const mdef_file *f;
    const mdef_rec *mach;        /* ASSOC 22 */
    int type;                    /* cnc_machine_type +0 (ent +0x68): 1 mill, 2 lathe, 3 router, 5 wire (CCNCMachine::Type @18007bb20;
                                    ProductType @180077f90 maps them to the products 0 / 1 / 5 / 2) */
    mdef_comp comp[256]; int ncomp;
    mdef_group grp[64]; int ngrp;
    mdef_combo combo[64]; int ncombo;
    const mdef_rec *combo_list;  /* ASSOC 15 at A22 +0xea4 */
    char err[256];
} mdef_machine;

int  mdef_file_load(mdef_file *f, const char *path, char *err, size_t errn);   /* 1 ok */
int  mdef_part_load(mdef_file *f, const char *path, char *err, size_t errn);   /* a part: the records up to the first this walk does not read */
int  mdef_mem_load(mdef_file *f, const uint8_t *data, size_t size, char *err, size_t errn);   /* a part held in memory (copied) */
void mdef_file_free(mdef_file *f);
const mdef_rec *mdef_find(const mdef_file *f, int sub, int32_t idn);           /* the first ASSOC record SUB with IDN */
/* the machine with ent idn IDN (0: the first ASSOC 22, as import_assoc_ent_ent_idn(.., 0x16, .., 0) in InitFromFile); 1 ok, else 0
   and m->err says what is not supported (the reference positions / machining modes no definition file on the disc has, ...) */
int  mdef_machine_read(mdef_machine *m, const mdef_file *f, int32_t idn);
/* (lathe-parthandling4) the same for reading only (lathe_axis.c la_active_comp_params): a machine with reference positions / machining modes
   (+0xea0 / +0xea8, NOT PORTED) is read without them instead of refused - never written back from this */
int mdef_machine_read_ro(mdef_machine *m, const mdef_file *f, int32_t idn);
const char *mdef_comp_name(const mdef_comp *c);   /* machine_component_type +0 (ent +0x68 / the ClassEnt's archived name) */

/* ---- the records CCNCMachine::SaveToDb writes ---- */
typedef struct { int sub; uint8_t *ent; uint32_t len; int32_t idn; int role; int ref; } mdef_out;   /* ref: index into the source records */
typedef struct { mdef_out *rec; int n, cap; } mdef_saved;
void mdef_saved_free(mdef_saved *s);
int32_t mdef_saved_add(mdef_saved *s, int sub, const uint8_t *ent, uint32_t len, int32_t idn);       /* for save_control */

/* the paths of the machine record as FixPathsAndFiles (@180075520) -> SaveParamsToDb's PathsToTokens leave them: see machine_def.md 5.
   Every path is a Windows path as Mastercam has it; exists() answers PathFileExistsA for one. NULL fields: that search folder / default
   is not known (the field is then left as the definition file has it and mdef_save reports it as not modelled). */
typedef struct {
    const char *mcamdir;              /* AppDirID 3 = "%MCAMDIR%" (C:\Users\Public\Documents\shared Mcam2017\) */
    const char *projdir;              /* the project folder: the part's folder (geo_filename), or geo_prefix for a part without a name;
                                         "%PROJDIR%" (prjToken) in the material / tool library / catalog paths. NULL: no project pass */
    const char *appdir;               /* AppDirID 1 (the program folder) */
    const char *dbfolder;             /* GetDbFileFolder: the part's folder (NULL: the part has no file name yet) */
    const char *dflt_toollib[2], *dflt_insert[2], *dflt_holder[2], *dflt_matl;   /* CSystemProductFile::FullPath of the defaults [inch, mm] */
    const char *dflt_ctrl_dir;        /* CSystemFile::GetPath(dfltCtrlDef) */
    const char *machdef_dir;          /* CSystemProductFile::GetPath(machDefFile, type) */
    const char *post_dir;             /* GetPath(postProc, type) */
    const char *dflt_post_dir;        /* GetPath(dfltPostProc, type) */
    int (*exists)(const char *winpath, void *ctx);
    void *ctx;
} mdef_env;

typedef struct {
    int32_t first_idn;                /* the next ent idn of the part's database */
    int32_t group_id;                 /* op_group id of the machine group (MdComponentId::InitGroupId) */
    int color, level;                 /* the session's main colour / level (store_ent) */
    int product;                      /* ent +0x4a: product_number() when CEntityIdNumbering's state is on, else 0 (-1: the definition's) */
    int metric;                       /* ent +0x4d: IsMetric() when the session started (-1: the definition's) */
    int units;                        /* IsMetric() when the definition is read (the part's units): a definition of the other units is
                                         converted (ConvertUnits); -1: not converted */
    const mdef_env *env;              /* NULL: paths not modelled (left as in the file) */
    int32_t (*save_control)(void *ctx, const mdef_machine *m, const char *ctrl_path, int32_t *next_idn, mdef_saved *out);
    void *control_ctx;                /* NULL save_control: no control records, A22 +0xe94 = 0 */
} mdef_save_opts;

/* 1 ok; out gets the records in database order. notes (may be NULL) lists what was not modelled */
int mdef_save(const mdef_machine *m, const mdef_save_opts *o, mdef_saved *out, char *notes, size_t notesn);

/* the ClassEnt (ASSOC 38) archive: offset of the component's MdComponentId (uid[16], group id, pad; then the ent idns own, prev,
   next, child, machine) - MdComponent::Serialize (@180186b70); -1 when the archive is not one this walk reads */
int mdef_a38_uid_off(const uint8_t *ent, uint32_t len);

/* ---- CGroupPg0::OnOK's machine half (mastercam @1801e0a40): the machine of an existing group written back in place (user decision
   MD-3, 2026-12-03). The records keep their ids and lengths; out lists the A22, the groups (13) and the components (12 / 38) with
   ref = the source record; mdef_file_patch puts them over the file's */
typedef struct {
    uint32_t now;                     /* _time32() for ent +0x30 (rewrite_ent_assoc(ent, 1)) */
    int keep_time;                    /* 1: keep the stored +0x30 (the round-trip check) */
    void (*edit_machine)(void *ctx, uint8_t *ent, uint32_t len);   /* the dialog's edits over the machine record (NULL: unchanged) */
    void *edit_ctx;
} mdef_rewrite_opts;
int mdef_rewrite(const mdef_machine *m, const mdef_rewrite_opts *o, mdef_saved *out, char *notes, size_t notesn);
int mdef_file_patch(const mdef_file *f, const mdef_saved *s, uint8_t **data, size_t *size);
/* ---- API for the Machine Definition Manager UI (branch mdef-ui3, 2026-12-03; for mdef-read to adopt / reshape) ---- */
/* the ClassEnt (ASSOC 38) archive's machine_component_type fields, MdComponent::Serialize (@180186b70) load branch
   (mcmachinedef_all.c l.298893-299088), at their Params offsets: name (CString, strcpy_s 0x78), +0x78 u32, +0x7c u32 type,
   +0x80 u8, +0x88 / +0x90 / +0x98 (RefPt), +0xa0 / +0xa8 / +0xb0, +0xb8 / +0xc0 / +0xc8 (InitPt) doubles, +0xd0 3 x 3 doubles
   (InitXform), +0x181 u8, +0x182 u16 view, +0x184 u8, the MdComponentId +0x218 (0x18), the ent idns +0x230 (4 u32, FUN_180186060),
   +0x240 u32 machine, +0x244 u8 HideInMW, +0x245 u8, +0x248 u32 GeoType; the u32-counted bytes +0x250 (FUN_180185f80) are not read.
   PARAMS (0xa10 bytes, zeroed first) gets them at those offsets, so a ClassEnt component reads like an ASSOC 12 body (ent +0x68).
   1 ok, 0 not an archive this walk reads. */
#define MDEF_PARAMS_SIZE 0xa10
/* (lathe-parthandling4) the component ent subtypes: ASSOC 12 and 0x25..0x28 (CCNCMachine's component-ent switches, mcmachinedef
   mdef_all.c l.62111-62118 / l.195105-195108: case 0xc, 0x25, 0x26, 0x27, 0x28). 0x25..0x28 hold the ClassEnt archive (38 the one met
   first; 39 measured: the Mill-Turn tutorial parts' "Lower Turret" ... components, the same CMachineComponent / MdComponent archive);
   42 (0x2a): the Mastercam 2018 part's linear axes (tien.mcam; MdComponent schema 2 + CLinearAxisComponent, from 2018 records, no
   decompile - user decision POST-2018). MDEF_CLASSENT_NEXT steps over 0x29 (FixtureEnt) */
#define MDEF_CLASSENT_SUB(s) (((s) >= 0x25 && (s) <= 0x28) || (s) == 0x2a)
#define MDEF_CLASSENT_NEXT(s) ((s) == 0x28 ? 0x2a : (s) + 1)
/* 1 ok (2: the Mastercam 2018 linear axis archive, its UParams too: mdef_read.c a42_params), 0 not read */
int mdef_a38_params(const uint8_t *ent, uint32_t len, uint8_t *params);
/* the archive's MdComponent schema (0 = 2017, 2 = 2018 records), -1 not an archive */
int mdef_a38_schema(const uint8_t *ent, uint32_t len);
/* a component's machine_component_type (CMachineComponent::Params, object +0x20): ASSOC 12 = the body at ent +0x68 (copied, the
   record's length bounded), ClassEnt = mdef_a38_params. 1 ok */
int mdef_comp_params(const mdef_comp *c, uint8_t *params);
/* the control file FixPathsAndFiles (@180075520) leaves in CtrlDefFile: TokensToPaths ("%MCAMDIR%"), the name with
   MCCDFileExtension(0x13) ".mcam-control", MakeCDPostSearchPaths (@1800764b0) - GetDbFileFolder (env->dbfolder), the control's own
   folder, GetPath(machDefFile) (machdef_dir), the default control folder (dflt_ctrl_dir), AppDir(1) (appdir); a NULL folder is
   skipped - then the name as written. Windows paths through env->exists. 1 found (OUT = the path), 0 not (OUT = ""). fix_paths
   (mdef_save) runs the same search. */
int mdef_ctrl_search(const char *ctrl, const mdef_env *env, char *out, size_t n);
#endif
