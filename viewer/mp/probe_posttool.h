/* probe_posttool - the Probing Post Tool's parts that need no Renishaw engine (mcprobe.dll CPostingEngine / CPostLog, dialog 102;
 * formats/probe_posttool.md). The final step (Renishaw's PP_* post processor with its encrypted .RenPP) is not here: ppt_process
 * does Mastercam's checks and stops, the NC file untouched. */
#ifndef PROBE_POSTTOOL_H
#define PROBE_POSTTOOL_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* CPostLog: items in order, children below their parent. type (CLogItem +0): 1 error, 2 warning, else a message (0 here) */
typedef struct { int type, parent; char *text; } PptItem;   /* parent = item index, -1 = top level */
typedef struct { PptItem *it; int n; } PptLog;
void ppt_log_reset(PptLog *l);                              /* CPostLog::Reset */
int ppt_log_count(const PptLog *l, int type);               /* GetNumErrors / GetNumWarnings */
char *ppt_log_text(const PptLog *l);                        /* GetLogAsPlainText, "\n" lines; malloc'd */

/* CProbeInterface::CheckForProbeInfo: 1 = a line of the file holds "PRB_PST" */
int ppt_check_probe_info(const char *nc);
/* CPostingEngine::ValidatePostOptions; catalogue "" / NULL = none (Strip NC) */
int ppt_validate(const char *nc, const char *renmf, const char *catalogue, PptLog *l);
/* CPostingEngine::StripNC: the file without its PRB_PST lines. 1 = done */
int ppt_strip_nc(const char *nc, const char *renmf, PptLog *l);
/* CPostingEngine::JoinContinuedLines: the PRB_PSTC runs of the file joined to one PRB_PST line each. 1 = done. The result goes to OUT
   (NULL = the file itself, as Mastercam) */
int ppt_join(const char *nc, const char *renmf, const char *catalogue, const char *out, PptLog *l);
/* Process as far as it goes without Renishaw's engine: PostProcess's Validate, ExtractCSandPrbDBInfo and LoadProbingProgram's tag
   checks on the joined lines, the .RenMF's version / units check, then an error item saying the final step is not available. The NC is
   never written. Returns 1 = every check passed (the log still ends with that error), 0 = a check failed */
int ppt_process(const char *nc, const char *renmf, const char *catalogue, PptLog *l);

typedef struct { int version[3]; int units; char post[260]; } PptRenmf;   /* units 1 metric, 2 imperial, 0 neither; post = the .RenPP name */
int ppt_renmf_read(const char *path, PptRenmf *m, char *err, size_t errn);   /* 1 = a RenMF file */

/* the base folder <shared>/common/PROBEDATA (RunProbePostProcessDlg); 1 = it exists */
int ppt_base(char *out, size_t n);
/* the .RenMF the dialog starts with: the remembered one (ppt_renmf_remember), else <base>/"Default - Metric.RenMF" / "Default - Inch.RenMF" */
void ppt_renmf_initial(int metric, char *out, size_t n);
int ppt_renmf_remember(const char *path);                   /* Browse's registry write; ours: <config dir>/probe_post.conf */
void ppt_catalogue(char *out, size_t n);                    /* <base>/Probe Database/ProbeCatalogue.RenPC */
#ifdef __cplusplus
}
#endif
#endif
