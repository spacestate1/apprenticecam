// posttooldlg - the "Probing Post Tool" (mcproberes dialog 102; mcprobe CPostDlg) on a posted NC file; formats/probe_posttool.md
#pragma once
/* cui_hooks.probe_posttool: modal; a script answers with the step posttool:strip|process|exit[,RENMF] */
void posttool_run(const char *nc, int metric);
