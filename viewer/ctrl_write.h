/* ctrl_write: the control records a part stores, written from a control definition's page set as Mastercam does
 * (CCNCMachine::SaveControlToDb @18005ae70 -> CCNCControl::WriteControlToDB @18003d840, mccontrol.dll; formats/control_def.md 6).
 *
 * The set is read into the in-memory control the way ReadEntToControl @18003ae00 does (each page's struct copied by its Set*;
 * page 2 through ControlTokensToPaths @1800498f0 and SetFileCommon @18003c7b0 with its existence checks and
 * DetermineFilePathName @180035e90), then written as AddBase @180031390 + AddNewData @180032950 (one Add* per page, each a
 * zeroed record with the struct the Get* copies back; page 2 through ControlPathsToTokens @1800495f0, page 3 the active post) and
 * RewriteLink @18003b860 (the ids and links). Kept apart from ctrl_read.c (branch mdef-control2 extends that file). */
#ifndef CTRL_WRITE_H
#define CTRL_WRITE_H
#include "ctrl_read.h"
#include "mdef_read.h"

/* the host: CMastercamApp's folders and the files that exist there */
typedef struct {
    const char *appdir[12];          /* AppDir(id) with its backslash: 2 = the current folder after InitAppDirsToDefault (the program
                                        folder), 7 = the program file's folder, 3 = SharedDir, 4 = UserDir (registry, ReadAppDirsFromRegistry) */
    const char *projdir;             /* the project folder (geo_filename without the name, else geo_prefix; with a backslash); NULL: none */
    /* dir_exists / file_exists of a Windows path (ISDIR 1: a folder). NULL: every path exists (no default substituted) */
    int (*exists)(const char *winpath, int isdir, void *ctx);
    void *ctx;
    /* the defaults SetFileCommon substitutes: CSystemProductFile::FullPath(dflt*, ConvertTypeToProdType) - the user's config item
       2301 + 50 k + slot (formats/machine_def.md 5: k by PTToIdx, slot 0 tool library, 5 post exe, 6 setup sheet), [0] mcamx.config
       (inch), [1] mcamxm.config (mm), its <APP_DIR_*> tokens expanded. NULL = not known: the field is kept and a note written */
    const char *cfg[2][4][7];
    /* MCDir (mastercam.dll ReadMCDirFromRegistry @180163fb0: registry "Software\CNC Software, Inc.\Mastercam 2017" value Directory,
       HKCU then HKLM, else the app's GetDir(2); the user's: "C:\Program Files\mcam2017\"), with its backslash. It is the base of
       dfltNCPrefix / dfltNCIPrefix / dfltMiscValsChook / dfltWireAuxRegChook (InitDefaultFilesAndPaths @180159350 ->
       CSystemProductFile::InitDefaults @180159ff0, CSystemFile::InitDefaults @180453b30; no config item). NULL: not known (MD-4a:
       paths.conf `program` unset) - a field whose default needs it is kept and a note written */
    const char *mcdir;
    int user_type;                   /* get_user_type(): 2 -> AddPostToDB turns the post path into its token */
    int color, level;                /* store_ent_assoc: the session's colour / level */
    uint8_t stamp[7];                /* ent +0x48..+0x4e: store_ent's stamp (the program's version, product, metric; machine_def.md 4) */
    int metric;                      /* the session's units: which config ([1] mm) gives the setup sheet / post exe defaults */
    uint32_t now;                    /* ent +0x30 (rewrite_ent_assoc(ent, 1)) */
} CtrlWriteEnv;

typedef struct { uint8_t *ent; uint32_t len; int sub; int32_t idn; } CtrlOutRec;

/* WriteControlToDB for a machine with no stored control (AddBase + AddNewData + RewriteLink): the control record (sub 23) and the 12
   pages (sub 24) of the file set FILE (ctrl_select_file; FILE_DEF its definition, for the post list) with ids FIRST_ID .. FIRST_ID + 12,
   control type CTYPE (MachTypeToCtrlType) and the machine's post POST (as the machine record stores it; TokensToPaths turns %MCAMDIR%
   into AppDir(3)). Returns the number of records (13), 0 when a page is missing. NOTES (may be NULL) lists what is not modelled. */
int ctrl_write_db(const CtrlView *file, const CtrlDef *file_def, int ctype, const char *post, const CtrlWriteEnv *env, int32_t first_id,
                  CtrlOutRec out[13], char *notes, size_t notesn);
/* WriteControlToDB over a stored control OLD (ctrl_select_db; all 12 pages): each record read back and the Get* of the in-memory
   control (FILE) written over it (RewriteUpdateEnt), page 3 the post list's record (GetRecordFromPost); ids and links kept */
int ctrl_rewrite_db(const CtrlView *old, const CtrlView *file, const CtrlDef *file_def, int ctype, const char *post, const CtrlWriteEnv *env,
                    CtrlOutRec out[13], char *notes, size_t notesn);
void ctrl_out_free(CtrlOutRec *out, int n);
/* SaveControlToDb for a new machine (MD-2): the set of FILE_DEF for M's control type and POST (the machine's PostProcFile), written
   by ctrl_write_db with ids FIRST .. FIRST + 12 into OUT (mdef_saved_add, role 8). Returns the control id, 0 when not written */
int32_t ctrl_write_machine(const mdef_machine *m, const CtrlDef *file_def, const char *post, const CtrlWriteEnv *env, int32_t first,
                           mdef_saved *out, char *notes, size_t notesn);
/* the config items 2301 + 50 k + slot (k 0..3, slot 0..6) of a Mastercam .config file (HOSTPATH: where it can be opened here;
   "NNNN. label? value" lines) into ST, the <APP_DIR_SHARED> / <APP_DIR_INSTALL> / <APP_DIR_USER> prefix expanded with AppDir 3 / 7 / 4
   (left as written when that AppDir is not given); ENV->cfg[UNIT] points at them. Returns the number of items read. */
typedef struct { char v[2][4][7][0x400]; } CtrlCfgStore;
int ctrl_cfg_load(CtrlWriteEnv *env, CtrlCfgStore *st, const char *hostpath, int unit);
/* page 2 alone (the 0xe50-byte file_ctrl from FILE_PAGE2 = the file record's +0x80): the bytes the part stores */
void ctrl_write_file_ctrl(uint8_t fc[0xe50], int ctype, const CtrlWriteEnv *env, char *notes, size_t notesn);
#endif
