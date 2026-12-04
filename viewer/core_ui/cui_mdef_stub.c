/* cui_mdef_stub.c - TEST STUB, used only by the test step `mdefstub:` (cui_mdef.c cui_md_script).
 *
 * It fills an MdefView (viewer/mdef_view.h) from a fixture written by hand for the tests (tools/tests/data/mdef/NAME.mdv). It reads
 * NO Mastercam file: the machine definition reader is the mdef-read work (user decision MD-1 (1)); when it lands, the dialog is
 * opened from its MdefView and this file stays a test fixture loader only. The fixture's values are whatever the test wants the
 * dialog to show - they are not claims about any real .mcam-mmd / -lmd / -rmd.
 *
 * Fixture lines (one per line, '#' comments; fields separated by single spaces, the last one runs to the end of the line):
 *   type N | extensions 0/1 | vtl 0/1 | mapped 0/1 | locked 0/1 | saved 0/1        CCNCMachine fields (mdef_view.h)
 *   group NAME | file PATH | comment TEXT | control PATH | post PATH | library PATH
 *   postlist NONE(0/1) PATH                                                         one control post
 *   lib TYPE NAME                                                                   one library component
 *   node KIND PARENT TYPE CLASS GTYPE HIDDEN TOOL STATION VARIANT NAME              KIND base / group / comp */
#include "../mdef_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void cpy(char *d, size_t n, const char *s) { snprintf(d, n, "%s", s ? s : ""); }

int md_load_stub(const char *path, MdefView *v) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    memset(v, 0, sizeof *v);
    v->posts_known = 1;                                   /* a fixture's post list = its postlist lines */
    char ln[1024];
    while (fgets(ln, sizeof ln, f)) {
        ln[strcspn(ln, "\r\n")] = 0;
        if (!ln[0] || ln[0] == '#') continue;
        char *val = strchr(ln, ' ');
        if (val) *val++ = 0; else val = ln + strlen(ln);
        if (!strcmp(ln, "type")) v->machine_type = atoi(val);
        else if (!strcmp(ln, "extensions")) v->from_extensions = atoi(val);
        else if (!strcmp(ln, "vtl")) v->vtl = atoi(val);
        else if (!strcmp(ln, "mapped")) v->display_mapped = atoi(val);
        else if (!strcmp(ln, "locked")) v->locked = atoi(val);
        else if (!strcmp(ln, "saved")) v->saved = atoi(val);
        else if (!strcmp(ln, "group")) cpy(v->group_name, sizeof v->group_name, val);
        else if (!strcmp(ln, "file")) cpy(v->file, sizeof v->file, val);
        else if (!strcmp(ln, "comment")) cpy(v->comment, sizeof v->comment, val);
        else if (!strcmp(ln, "control")) cpy(v->ctrl_file, sizeof v->ctrl_file, val);
        else if (!strcmp(ln, "post")) cpy(v->post_file, sizeof v->post_file, val);
        else if (!strcmp(ln, "library")) cpy(v->lib_file, sizeof v->lib_file, val);
        else if (!strcmp(ln, "postlist")) {
            char *p = strchr(val, ' ');
            if (!p) continue;
            *p++ = 0;
            v->posts = realloc(v->posts, (size_t)(v->nposts + 1) * sizeof *v->posts);
            v->post_none = realloc(v->post_none, (size_t)(v->nposts + 1));
            v->post_none[v->nposts] = (unsigned char)atoi(val);
            cpy(v->posts[v->nposts], MDV_PATH, p);
            v->nposts++;
        } else if (!strcmp(ln, "lib")) {
            char *p = strchr(val, ' ');
            if (!p) continue;
            *p++ = 0;
            v->lib = realloc(v->lib, (size_t)(v->nlib + 1) * sizeof *v->lib);
            v->lib[v->nlib].type = atoi(val);
            cpy(v->lib[v->nlib].name, MDV_NAME, p);
            v->nlib++;
        } else if (!strcmp(ln, "node")) {
            char kind[16]; int par, ty, cl, gt, hid, tool, st, var, off = 0;
            if (sscanf(val, "%15s %d %d %d %d %d %d %d %d %n", kind, &par, &ty, &cl, &gt, &hid, &tool, &st, &var, &off) < 9) continue;
            v->node = realloc(v->node, (size_t)(v->nnode + 1) * sizeof *v->node);
            MdvNode *n = &v->node[v->nnode++];
            memset(n, 0, sizeof *n);
            n->kind = !strcmp(kind, "base") ? MDV_BASE : !strcmp(kind, "group") ? MDV_GROUP : MDV_COMP;
            n->parent = par; n->type = ty; n->grp_class = cl; n->grp_type = gt; n->hidden = hid;
            n->tool_number = tool; n->station = st; n->variant = var; n->image = -1; n->geo_type = -1;
            cpy(n->name, sizeof n->name, val + off);
        }
    }
    fclose(f);
    return 1;
}
