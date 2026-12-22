/* cam_cli - test harness for cam2d: list chains of a part, generate a toolpath, write G-code + an SVG preview.
 *
 * Usage: cam_cli PART.mcx-9 list
 *        cam_cli PART.mcx-9 contour|pocket|drill CHAIN[,CHAIN..] [--dia D] [--depth Z] [--step S] [--side out|in|on]
 *                [--top Z] [--stepover PCT] [--nc OUT.nc] [--svg OUT.svg]
 *                [--tool N (part tool number)] [--lib LIB.tooldb|.tools --libtool NAME-or-index]
 *                [--tipcomp] [--coolant]
 * ops: contour pocket drill face slot helix circle thread dynamic area dyncontour peel
 *      [--chamfer W --chamfer-tip T --chamfer-depth D | --engrave] [--pitch P --major D --external --lh --passes N --single]
 *      [--outside --wall W --width W --minrad PCT] [--oneway --angle DEG --box X0 Y0 X1 Y1]
 * CHAIN = index printed by `list`.
 * ours (test tooling, cli-opts 2026-11-19) - each sets an operation record field with its decoded meaning:
 *      [--comp left|right] [--comp-type computer|control|wear|reverse|off] [--chain-dir cw|ccw]
 *      [--tab-auto | --tab-manual (also implied by --tabpts)] [--tab-num N | --tab-maxdist D] [--tab-width W]
 *      [--tab-height H] [--tab-full | --tab-partial]
 *      [--tab-ramp DEG | --tab-vertical]
 *        cam_cli PART.mcx-9 list [--ids]   (--ids: each chain's entity ids as an ids: spec)
 *        cam_cli PART.mcx-9 ents           (every entity: id, type, geometry, chain index)
 *        cam_cli PART.mcx-9 probe [--props] (the Probe ops' stored Renishaw programs: statement trees, probe_data.c)
 *        cam_cli PART.mcx-9 probe-nci ID|all [OUT] [--archive F] (a Probe op's NCI section regenerated, vs the stored one)
 *        cam_cli PART.mcx-9 lmisc-nci ID|all [OUT] (a lathe / Mill-Turn misc op's NCI section regenerated, vs the stored one)
 *        cam_cli PART.mcx-9 probe-edit OUT.archive [--op ID ...] [--set OP:STMT:PROPHEX=VALUE ...] (the probe program with edits)
 *
 * Subcommands (each is one cmd_* function below, its options described there; main picks it):
 *   without a part:  sobool A B, sooff A B, encoff A B, chktrim-test, nci-filter IN OUT ..., areacore-model MODEL D MIN MAX [TOL],
 *                    arealink-check HMM MODEL D PLR STAY [TOL], areacore-run MODEL D MIN MAX PLR STAY CLIMB [TOL]
 *                    areaweave STL D RC TOL Z PCO X0 Y0 X1 Y1
 *                    vorpass-replay HMMERR S1 E1 TAU1 S E TAU MAXRAD PUSHUP PUSHLIM STEPTOL PCO P9 PREC RAB SX SY PLR MINOFF
 *   on a part:       bpinfo, vsim, nci-filterpost, post, reverse, areaparams, areacore, nciw-replace, nciw, fileop, stockmodel,
 *                    tprefs, saveref, list, ents
 *   anything else:   an operation type name (the names[] table in cmd_operation: contour, pocket, drill, ...) on the
 *                    chains given as CHAIN[,CHAIN..] or ids:...
 */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "cam2d.h"
#include "am_troch.h"
#include "toollib.h"
#include "offset.h"
#include "mcam_saveops.h"
#include "xt_mesh.h"
#include "fbm_drill.h"
#include "fbm_op.h"
#include "cam_fileop.h"
#include "sldtoolp.h"
#include "nc_post.h"
#include "backplot.h"
#include "probe_data.h"
#include "probe_regen.h"
#include "lathe_comp.h"
#include "lathe_misc.h"
#include "lathe_bdry.h"
#include "verify.h"
#include "nci_reverse.h"
#include "area_mill.h"
#include "nci_write.h"
#include "stockmodel.h"
#include "mcce_ctour.h"
#include "mcce_dyn.h"   /* mcce_encoff_file */
#include "lathe_axis.h"
#include "lathe_simtool.h"
#include "lathe_rapid.h"
#include "post_text.h"
#include "lathe_nciw.h"
#include "ctrl_mdef.h"
#include "paths.h"
#include "op_compat.h"
#include "feedspeed.h"
#include "mx_curve5ax_regen.h"

/* ------------------------------------------------------------------------------------------------ constants */

#define MAX_CHAINS 4096                 /* chains found in a part (`list`) */
#define MAX_OP_CHAINS 64                /* chains given to one operation (ids: specs) */
#define MAX_ENGAGEMENT_SAMPLES 4000000  /* --verify: engagement angles kept */

/* operation record fields the --comp / --comp-type / --tab-* options set (described where they are parsed) */
enum {
    REC_COMP_TYPE = 0x5d0,      /* S16: 0 Computer, 1 Control, 2 Wear, 3 Reverse wear, 4 Off */
    REC_COMP_DIR = 0x5d2,       /* u8: 0 left, 1 right */
    REC_TAB_ON = 0x1380,        /* u8: tabs on */
    REC_TAB_AUTO = 0x1381,      /* u8: 1 Automatic, 0 Manual */
    REC_TAB_NUM = 0x1382,       /* S16: the number of tabs */
    REC_TAB_WIDTH = 0x1388,     /* double */
    REC_TAB_HEIGHT = 0x1390,    /* double: thickness */
    REC_TAB_FULL = 0x1398,      /* u8: 1 full, 0 partial */
    REC_TAB_RAMP = 0x139c,      /* S16: 1 Ramp, 0 vertical */
    REC_TAB_RAMP_ANGLE = 0x13b0,/* double: angle (rad) */
    REC_TAB_BY = 0x1440,        /* u8: 0 by number, 1 by max distance */
    REC_TAB_MAXDIST = 0x1448,   /* double */
};
#define COMP_TYPE_OFF 4         /* REC_COMP_TYPE: Off */

/* --------------------------------------------------------------------------------------- chains of the part */

static Chain chains[MAX_CHAINS];
static int nch;

/* Chains every planar line / arc of F (each entity in one chain at most) into chains[] / nch. */
static void find_chains(const McamFile *f) {
    char *used = calloc(f->nents, 1);
    for (int i = 0; i < f->nents && nch < MAX_CHAINS; i++) {
        if (used[i] || !(f->ents[i].type == E_LINE || f->ents[i].type == E_ARC) || !f->ents[i].planar)
            continue;
        Chain c;
        if (!cam_chain(f, i, cam_chain_tol(mcam_is_metric(f)), &c))
            continue;
        for (int k = 0; k < c.n; k++)
            used[c.ent[k]] = 1;
        chains[nch++] = c;
    }
    free(used);
}

/* -------------------------------------------------------------------------------------------- small helpers */

/* Q moved past the current item of a comma-separated list (and its comma). */
static const char *next_list_item(const char *q) {
    while (*q && *q != ',')
        q++;
    if (*q)
        q++;
    return q;
}

/* The index in F.ops of the stored op with id ID (the last one if the id repeats); -1 when there is none. */
static int op_index_by_id(const McamFile *f, int id) {
    int idx = -1;
    for (int i = 0; i < f->nops; i++)
        if (f->ops[i].id == id)
            idx = i;
    return idx;
}

/* Appends a hole (centre X, Y, diameter D) to OP. */
static void add_hole(CamOp *op, double x, double y, double d) {
    op->holes = realloc(op->holes, (op->nholes + 1) * sizeof(Hole));
    memset(&op->holes[op->nholes], 0, sizeof(Hole));
    op->holes[op->nholes].x = x;
    op->holes[op->nholes].y = y;
    op->holes[op->nholes].d = d;
    op->holes[op->nholes].z = 0;    /* TAP-2: the command line's holes stay at z 0 (its heights are given absolute) */
    op->holes[op->nholes].num = 0; op->holes[op->nholes].name[0] = 0;
    op->nholes++;
}

/* Grows the box LO..HI to hold the point V (x, y). */
static void grow_box(double lo[2], double hi[2], const double *v) {
    for (int j = 0; j < 2; j++) {
        if (v[j] < lo[j])
            lo[j] = v[j];
        if (v[j] > hi[j])
            hi[j] = v[j];
    }
}

/* Moves of an op not in the Top plane: from world coordinates into the op's view (tool plane). */
static void moves_to_view(CamOp *op) {
    if (!cam_op_top(&op->p))
        for (int i = 0; i < op->nm; i++) {
            double w[3] = { op->m[i].p.x, op->m[i].p.y, op->m[i].p.z }, v[3];
            cam_plane_w2v(op->p.tplane, op->p.torg, w, v);
            op->m[i].p.x = v[0];
            op->m[i].p.y = v[1];
            op->m[i].p.z = v[2];
        }
}

/* Writes the moves to PATH, one "x y z rapid" line each (--moves, for comparisons). */
static void write_moves(const char *path, const CamOp *op) {
    FILE *o = fopen(path, "w");
    for (int i = 0; o && i < op->nm; i++)
        fprintf(o, "%.6f %.6f %.6f %d\n", op->m[i].p.x, op->m[i].p.y, op->m[i].p.z, op->m[i].rapid);
    if (o)
        fclose(o);
}

/* --movesf: as write_moves plus the feed. */
static void write_moves_feed(const char *path, const CamOp *op) {
    FILE *o = fopen(path, "w");
    for (int k = 0; o && k < op->nm; k++)
        fprintf(o, "%.6f %.6f %.6f %d %.4f\n", op->m[k].p.x, op->m[k].p.y, op->m[k].p.z, op->m[k].rapid,
                op->m[k].feed);
    if (o)
        fclose(o);
}

/* --moves-arcs: as write_moves plus each move's arc tag (arc, cw, cx, cy). */
static void write_moves_arcs(const char *path, const CamOp *op) {
    FILE *o = fopen(path, "w");
    for (int k = 0; o && k < op->nm; k++)
        fprintf(o, "%.6f %.6f %.6f %d %d %d %.10f %.10f\n", op->m[k].p.x, op->m[k].p.y, op->m[k].p.z,
                op->m[k].rapid, op->m[k].arc, op->m[k].cw, op->m[k].cx, op->m[k].cy);
    if (o)
        fclose(o);
}

/* --moves-full (ours, tools/tests/lathe_oracle.py): as --moves-arcs plus the feed, every number with 17 significant digits */
static void write_moves_full(const char *path, const CamOp *op) {
    FILE *o = fopen(path, "w");
    for (int k = 0; o && k < op->nm; k++)
        fprintf(o, "%.17g %.17g %.17g %d %d %d %.17g %.17g %.17g\n", op->m[k].p.x, op->m[k].p.y, op->m[k].p.z, op->m[k].rapid,
                op->m[k].arc, op->m[k].cw, op->m[k].cx, op->m[k].cy, op->m[k].feed);
    if (o)
        fclose(o);
}

/* --moves-rec (ours, tools/tests/tab_nci_cmp.py): as --moves-full plus what the NCI writer's record rules read (nci_write.c, ct_lin_mill):
   sof (a section-start block before the move), apl (the arc's plane), cc, then the point in the op's tool plane (wpt_to_op: the NCI's
   line records hold tool-plane coordinates) and 1 when that plane is not Top at the origin */
static void write_moves_rec(const char *path, const CamOp *op) {
    FILE *o = fopen(path, "w");
    int top = cam_op_top(&op->p);
    for (int k = 0; o && k < op->nm; k++) {
        double w[3] = { op->m[k].p.x, op->m[k].p.y, op->m[k].p.z }, v[3] = { w[0], w[1], w[2] };
        if (!top) cam_plane_w2v(op->p.tplane, op->p.torg, w, v);
        fprintf(o, "%.17g %.17g %.17g %d %d %d %.17g %.17g %.17g %d %d %d %.17g %.17g %.17g %d\n", op->m[k].p.x, op->m[k].p.y, op->m[k].p.z, op->m[k].rapid,
                op->m[k].arc, op->m[k].cw, op->m[k].cx, op->m[k].cy, op->m[k].feed, (int)op->m[k].sof, (int)op->m[k].apl, (int)op->m[k].cc, v[0], v[1], v[2], !top);
    }
    if (o)
        fclose(o);
}

/* --chains-out: the op's chains as polylines: "chain N closed|open", then x y per point. */
static void write_chain_polylines(const McamFile *f, const char *path, const CamOp *op) {
    FILE *o = fopen(path, "w");
    for (int c = 0; o && c < op->nchains; c++) {
        double *xy, z;
        int n = cam_chain_polyline(f, &op->chains[c], 0.01, &xy, &z);
        fprintf(o, "chain %d %s\n", c, op->chains[c].closed ? "closed" : "open");
        for (int k = 0; k < n; k++)
            fprintf(o, "%.6f %.6f\n", xy[2 * k], xy[2 * k + 1]);
        free(xy);
    }
    if (o)
        fclose(o);
}

/* ------------------------------------------------------------------------------------------------- --verify */

/* --verify: replay the moves at final depth on a raster of the region (cell = D / 60). Reports the region left uncut,
 * cuts outside the region (gouges into walls / islands, beyond 0.02 mm) and the engagement angle (contact arc on the
 * tool's front half against material not yet cut) along cutting moves. */

/* the raster: cell (i, j) = index j * nx + i, its centre at x0 + (i + 0.5) * res, y0 + (j + 0.5) * res */
typedef struct {
    double x0, y0, res;
    int nx, ny;
    unsigned char *in;          /* 1 = inside the region */
    unsigned char *mat;         /* 1 = material left */
    unsigned char *cut;         /* 1 = cut */
} VRaster;

/* qsort comparator: doubles in ascending order. */
static int cmpd(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

/* The region of OP: its closed chains as polylines into REG, their bounding box into LO / HI. */
static void verify_region(const McamFile *f, const CamOp *op, CPaths *reg, double lo[2], double hi[2]) {
    for (int c = 0; c < op->nchains; c++) {
        double *xy, z;
        int n = cam_chain_polyline(f, &op->chains[c], 0.005, &xy, &z);
        if (!op->chains[c].closed || n < 3) {
            free(xy);
            continue;
        }
        reg->p[reg->n].xy = xy;
        reg->p[reg->n].n = n;
        reg->n++;
        for (int k = 0; k < n; k++)
            for (int j = 0; j < 2; j++) {
                lo[j] = fmin(lo[j], xy[2 * k + j]);
                hi[j] = fmax(hi[j], xy[2 * k + j]);
            }
    }
}

/* Marks the raster cells inside REG (R->in). */
static void verify_fill(const CPaths *reg, VRaster *r) {
    for (int j = 0; j < r->ny; j++) {                  /* scanline even-odd fill */
        double y = r->y0 + (j + 0.5) * r->res;
        double xs[4096];
        int nxs = 0;
        for (int c = 0; c < reg->n; c++) {
            const CPath *pp = &reg->p[c];
            for (int i = 0, k = pp->n - 1; i < pp->n; k = i++) {
                double ya = pp->xy[2 * k + 1], yb = pp->xy[2 * i + 1];
                if ((ya > y) != (yb > y) && nxs < 4096)
                    xs[nxs++] = pp->xy[2 * k] + (y - ya) * (pp->xy[2 * i] - pp->xy[2 * k]) / (yb - ya);
            }
        }
        qsort(xs, nxs, sizeof(double), cmpd);
        for (int q = 0; q + 1 < nxs; q += 2)
            for (int i = (int)((xs[q] - r->x0) / r->res - 0.5); i <= (int)((xs[q + 1] - r->x0) / r->res - 0.5); i++)
                if (i >= 0 && i < r->nx) {
                    double x = r->x0 + (i + 0.5) * r->res;
                    if (x >= xs[q] && x <= xs[q + 1])
                        r->in[(size_t)j * r->nx + i] = 1;
                }
    }
}

/* The tool (radius R) at X, Y moving along HX, HY: of the ring samples on its front half, how many are on material
   (returned) and how many there are (*TOT). */
static int verify_ring_hits(const VRaster *r, double x, double y, double R, double hx, double hy, int *tot) {
    int hit = 0;
    *tot = 0;
    for (int q = 0; q < 180; q++) {
        double an = 2 * M_PI * q / 180, ux = cos(an), uy = sin(an);
        if (ux * hx + uy * hy < 0)
            continue;
        (*tot)++;
        int ix = (int)((x + R * ux - r->x0) / r->res), iy = (int)((y + R * uy - r->y0) / r->res);
        if (ix >= 0 && iy >= 0 && ix < r->nx && iy < r->ny && r->mat[(size_t)iy * r->nx + ix])
            hit++;
    }
    return hit;
}

/* Sweeps the tool (radius R) along every cutting move of OP at or below ZCUT: clears R->mat, marks R->cut, and keeps
   the engagement angle of each step of a cutting move in ENGS. Returns the number of angles kept. */
static long verify_sweep(const CamOp *op, VRaster *r, double R, double zcut, double *engs) {
    int rr = (int)ceil(R / r->res) + 1;                /* tool radius in cells (+1) */
    long ne = 0;
    for (int k = 1; k < op->nm; k++) {
        const Move *a = &op->m[k - 1], *b = &op->m[k];
        if (b->rapid || a->p.z > zcut || b->p.z > zcut)
            continue;
        /* links (back feed) and entry helix / plunges (plunge feed) */
        int link = fabs(b->feed - op->p.feed) > 1e-6;
        double L = hypot(b->p.x - a->p.x, b->p.y - a->p.y);
        int steps = (int)(L / (r->res * 0.7)) + 1;
        double hx = L > 0 ? (b->p.x - a->p.x) / L : 1, hy = L > 0 ? (b->p.y - a->p.y) / L : 0;   /* move direction */
        for (int s = 1; s <= steps; s++) {
            double x = a->p.x + (b->p.x - a->p.x) * s / steps, y = a->p.y + (b->p.y - a->p.y) * s / steps;
            int cx = (int)((x - r->x0) / r->res), cy = (int)((y - r->y0) / r->res);
            if (!link && L > 0 && ne < MAX_ENGAGEMENT_SAMPLES) {   /* engagement: front-half ring samples on material */
                int tot;
                int hit = verify_ring_hits(r, x, y, R, hx, hy, &tot);
                if (hit)
                    engs[ne++] = 180.0 * hit / tot;
                if (getenv("VERIFY_HIGH") && hit && 180.0 * hit / tot > atof(getenv("VERIFY_HIGH")))
                    fprintf(stderr, "high %.0f at move %d (%.2f,%.2f) feed %.0f\n", 180.0 * hit / tot, k, x, y,
                            b->feed);
            }
            /* the tool's disc: material removed, cells cut */
            for (int j = cy - rr; j <= cy + rr; j++)
                for (int i = cx - rr; i <= cx + rr; i++) {
                    if (i < 0 || j < 0 || i >= r->nx || j >= r->ny)
                        continue;
                    double px = r->x0 + (i + 0.5) * r->res - x, py = r->y0 + (j + 0.5) * r->res - y;
                    if (px * px + py * py <= R * R) {
                        r->mat[(size_t)j * r->nx + i] = 0;
                        r->cut[(size_t)j * r->nx + i] = 1;
                    }
                }
        }
    }
    return ne;
}

/* 1 when a cell within G cells of (I, J) is inside the region. */
static int verify_near_region(const VRaster *r, int i, int j, int g) {
    int nearb = 0;
    for (int dj = -g; dj <= g && !nearb; dj++)
        for (int di = -g; di <= g && !nearb; di++) {
            int ii = i + di, jj = j + dj;
            if (ii >= 0 && jj >= 0 && ii < r->nx && jj < r->ny && r->in[(size_t)jj * r->nx + ii])
                nearb = 1;
        }
    return nearb;
}

/* Prints the --verify report from the swept raster and the NE engagement angles ENGS (sorted here); VERIFY_PGM=FILE
   writes the raster map. */
static void verify_report(const CamOp *op, const VRaster *r, double D, double R, int stay_inside, double *engs,
                          long ne) {
    double res = r->res;
    long nin = 0, left = 0, gouge = 0;
    int g = (int)ceil(0.02 / res);                       /* tolerance band at the boundary */
    for (int j = 0; j < r->ny; j++)
        for (int i = 0; i < r->nx; i++) {
            size_t c = (size_t)j * r->nx + i;
            if (r->in[c]) {
                nin++;
                if (r->mat[c])
                    left++;
            } else if (r->cut[c] && stay_inside) {
                /* outside the region: only a gouge if clear of the boundary band */
                if (!verify_near_region(r, i, j, g))
                    gouge++;
            }
        }
    printf("verify: region %.1f mm2, left uncut %.2f%% (%.1f mm2), gouge outside the region %.2f mm2\n",
           nin * res * res, 100.0 * left / (nin ? nin : 1), left * res * res, gouge * res * res);
    if (ne) {
        qsort(engs, ne, sizeof(double), cmpd);
        printf("verify: engagement deg  p50 %.0f  p90 %.0f  p99 %.0f  max %.0f"
               "  (stepover %.0f%% -> %.0f deg nominal)\n",
               engs[ne / 2], engs[ne * 9 / 10], engs[ne * 99 / 100], engs[ne - 1], op->p.stepover_pct,
               acos(1 - D * op->p.stepover_pct / 100 / R) * 180 / M_PI);
    }
    if (getenv("VERIFY_PGM")) {                        /* map: white = region cut, black = left, grey = outside */
        FILE *o = fopen(getenv("VERIFY_PGM"), "wb");
        fprintf(o, "P5 %d %d 255\n", r->nx, r->ny);
        for (int j = r->ny - 1; j >= 0; j--)
            for (int i = 0; i < r->nx; i++) {
                size_t c = (size_t)j * r->nx + i;
                fputc(!r->in[c] ? (r->cut[c] ? 160 : 90) : r->mat[c] ? 0 : 255, o);
            }
        fclose(o);
    }
}

/* Prints the --verify report for OP (see above). STAY_INSIDE: count cuts outside the region as gouges.
   Environment: VERIFY_HIGH=DEG prints each engagement above DEG to stderr; VERIFY_PGM=FILE writes the raster map. */
static void verify(const McamFile *f, const CamOp *op, int stay_inside) {
    double D = op->p.tool_dia;
    double R = D / 2;
    double res = D / 60;                               /* raster cell */
    double zcut = op->p.final_z + 1e-3;                /* moves above this are not at final depth */

    /* the region: the closed chains as polylines, and its bounding box */
    CPaths reg = { calloc(op->nchains + 1, sizeof(CPath)), 0 };
    double lo[2] = { 1e300, 1e300 }, hi[2] = { -1e300, -1e300 };
    verify_region(f, op, &reg, lo, hi);
    if (!reg.n) {
        printf("verify: needs closed chains\n");
        return;
    }

    /* the raster: the box grown by 2 D on every side */
    VRaster r;
    r.res = res;
    r.x0 = lo[0] - D * 2;
    r.y0 = lo[1] - D * 2;
    r.nx = (int)((hi[0] - lo[0] + 4 * D) / res) + 1;
    r.ny = (int)((hi[1] - lo[1] + 4 * D) / res) + 1;
    r.in = calloc((size_t)r.nx * r.ny, 1);
    r.mat = calloc((size_t)r.nx * r.ny, 1);
    r.cut = calloc((size_t)r.nx * r.ny, 1);
    verify_fill(&reg, &r);
    memcpy(r.mat, r.in, (size_t)r.nx * r.ny);

    double *engs = malloc(sizeof(double) * MAX_ENGAGEMENT_SAMPLES);
    long ne = verify_sweep(op, &r, R, zcut, engs);
    verify_report(op, &r, D, R, stay_inside, engs, ne);
    free(engs);
    free(r.in);
    free(r.mat);
    free(r.cut);
    cl_free(&reg);
}

/* ---------------------------------------------------------------------------------------- parameter options */

static int idn_max;     /* the part's highest entity id (set in main) */

/* --set name=value,...: any CamParams field (for replaying a Mastercam operation's settings) */
#define PF(n, t) { #n, offsetof(CamParams, n), t }
static const struct { const char *name; size_t off; int dbl; } PFIELDS[] = {
    PF(tool_num, 0), PF(tool_dia, 1), PF(rpm, 0), PF(feed, 1), PF(plunge_feed, 1), PF(top_z, 1), PF(final_z, 1),
    PF(stepdown, 1), PF(clearance, 1), PF(retract_z, 1), PF(feed_plane, 1), PF(side, 0), PF(roll, 0), PF(side_rel, 0),
    PF(lead_mid, 0), PF(lead_sw, 1), PF(stock_xy, 1), PF(stepover_pct, 1), PF(ramp_deg, 1), PF(pocket_style, 0),
    PF(pocket_angle, 1), PF(helix_r, 1), PF(helix_zclr, 1), PF(r_plane, 1), PF(peck, 1), PF(drill_cycle, 0),
    PF(tol, 1), PF(lead_r, 1), PF(lead_len, 1), PF(finish_n, 0), PF(finish_step, 1), PF(tabs, 0), PF(tab_w, 1),
    PF(tab_h, 1), PF(arcs, 0),
    PF(cleanup, 0), PF(tool_type, 0), PF(corner_r, 1), PF(tip_angle, 1), PF(coolant, 0), PF(tip_comp, 0),
    PF(contour_type, 0),
    PF(chamfer_w, 1), PF(chamfer_tip, 1), PF(chamfer_dep, 1), PF(tip_dia, 1), PF(flute_len, 1), PF(helix_pitch, 1), PF(thread_major, 1),
    PF(thread_pitch, 1),
    PF(thread_depth, 1), PF(thread_internal, 0), PF(thread_rh, 0), PF(thread_passes, 0), PF(thread_full, 0),
    PF(thread_step, 1), PF(thread_up, 0), PF(face_style, 0), PF(face_along, 1),
    PF(face_angle, 1), PF(face_overlap, 1), PF(dyn_outside, 0), PF(min_rad_pct, 1), PF(micro_lift, 1), PF(back_feed, 1),
    PF(link_retract, 1), PF(entry_r, 1), PF(wall_stock, 1), PF(slot_width, 1),
    PF(lead_on, 0), PF(lead_in_on, 0), PF(lead_out_on, 0), PF(lead_in_perp, 0), PF(lead_out_perp, 0), PF(lead_xlen, 1),
    PF(lead_xr, 1),
    PF(ct_rtype, 0), PF(rm_src, 0), PF(rm_dia, 1), PF(rm_clr, 1), PF(rm_clr_pct, 1), PF(rm_cell, 1), PF(rm_tol_pct, 1),
    PF(rm_notrim, 0), PF(ct_comp, 0),
    PF(lead_xsw, 1), PF(lead_ovl, 1), PF(lead_gouge, 0), PF(dc_taper, 0), PF(dc_taper_a, 1), PF(dc_bydepth, 0),
    PF(mc_lead_dz[0], 1), PF(mc_lead_dz[1], 1), PF(mc_lead_dz[2], 1), PF(mc_lead_dz[3], 1), PF(adj_s, 0),
    PF(adj_s_ext, 0), PF(adj_s_len, 1),
    PF(adj_e, 0), PF(adj_e_ext, 0), PF(adj_e_len, 1), PF(mc_depth_nf, 0), PF(mc_depth_fs, 1), PF(mc_depth_on, 0),
};

/* --lead / --set lead_r / lead_len / lead_sw: this program's one lead for both sides, as before the two sides
   (2026-10-23), unless an exit value is given as well */
static int cli_lead_in, cli_lead_out;

/* Copies the entry lead onto the exit (see above) when only the entry was given. */
static void cli_lead_mirror(CamParams *p) {
    if (!cli_lead_in || cli_lead_out)
        return;
    p->lead_on = p->lead_r > 0;
    p->lead_in_on = p->lead_out_on = 1;
    p->lead_pct = 0;
    p->lead_xr = p->lead_r;
    p->lead_xlen = p->lead_len;
    p->lead_xsw = p->lead_sw;
}

/* --rec OFF=b:V / s:V / d:V (ours, test tooling, batch 6): a record patch as the op dialog writes it
   (cam_params_from_patches). A appends one patch (hex offset; b u8, s S16, i S32, anything else a double). */
static void cli_rec_patch(CamParams *p, const char *a) {
    unsigned off = 0;
    char t = 0;
    double v = 0;
    if (sscanf(a, "%x=%c:%lf", &off, &t, &v) != 3 || p->nrpatch >= CAM_NRPATCH) {
        fprintf(stderr, "bad --rec %s\n", a);
        return;
    }
    int k = p->nrpatch++;
    p->rpatch[k].off = (uint16_t)off;
    p->rpatch[k].height = 0;
    if (t == 'b') {
        p->rpatch[k].n = 1;
        p->rpatch[k].v[0] = (uint8_t)v;
    } else if (t == 's') {
        int16_t x = (int16_t)v;
        p->rpatch[k].n = 2;
        memcpy(p->rpatch[k].v, &x, 2);
    } else if (t == 'i') {
        int32_t x = (int32_t)v;
        p->rpatch[k].n = 4;
        memcpy(p->rpatch[k].v, &x, 4);
    } else {
        p->rpatch[k].n = 8;
        memcpy(p->rpatch[k].v, &v, 8);
    }
}

/* ours (test tooling, cli-opts 2026-11-19): one record field set as the op dialog would (a record patch, replacing an
   earlier patch of the same offset): cam_params_from_patches maps it onto the engines' fields (cam_fileop.c, e.g.
   cam_tab_mirror for the Tabs page), and the save writes it over the saved record. t: 'b' u8, 's' S16, 'd' double */
static void cli_rec_set(CamParams *p, unsigned off, char t, double v) {
    int k = 0;
    while (k < p->nrpatch && p->rpatch[k].off != off)
        k++;
    if (k == p->nrpatch) {                             /* a new patch */
        if (p->nrpatch >= CAM_NRPATCH) {
            cam_rpatch_full((int)off);
            return;
        }
        p->nrpatch++;
    }
    p->rpatch[k].off = (uint16_t)off;
    p->rpatch[k].height = 0;
    if (t == 'b') {
        p->rpatch[k].n = 1;
        p->rpatch[k].v[0] = (uint8_t)v;
    } else if (t == 's') {
        int16_t x = (int16_t)v;
        p->rpatch[k].n = 2;
        memcpy(p->rpatch[k].v, &x, 2);
    } else {
        p->rpatch[k].n = 8;
        memcpy(p->rpatch[k].v, &v, 8);
    }
}

/* --rp OFF:HEX record patches, as the operations sidecar's "RP OFF 0 HEX" lines (an op dialog edit: decimal or
   0x offset, little-endian bytes in hex, e.g. --rp 0x12a2:0100 = S16 1). A appends one patch and applies the
   patches to P. */
static void cli_rp_patch(CamParams *p, const char *a) {
    unsigned off;
    char hx[40];
    int k = p->nrpatch;
    if (k < CAM_NRPATCH && sscanf(a, "%i:%39s", (int *)&off, hx) == 2 && strlen(hx) % 2 == 0 && strlen(hx) <= 16) {
        p->rpatch[k].off = (uint16_t)off;
        p->rpatch[k].height = 0;
        p->rpatch[k].n = (uint8_t)(strlen(hx) / 2);
        for (int b = 0; b < p->rpatch[k].n; b++) {
            unsigned v;
            sscanf(hx + 2 * b, "%2x", &v);
            p->rpatch[k].v[b] = (uint8_t)v;
        }
        p->nrpatch++;
        cam_params_from_patches(p);
    } else {
        fprintf(stderr, "bad --rp %s\n", a);
    }
}

/* --set: applies SPEC (name=value,...) to P - a PFIELDS field, else a sidecar key; notes the lead options given. */
static void set_params(CamParams *p, const char *spec) {
    char buf[2048];
    snprintf(buf, sizeof buf, "%s", spec);
    for (char *sv = NULL, *kv = strtok_r(buf, ",", &sv); kv; kv = strtok_r(NULL, ",", &sv)) {
        char *eq = strchr(kv, '=');
        if (!eq)
            continue;
        *eq++ = 0;
        int hit = 0;
        if (!strcmp(kv, "lead_r") || !strcmp(kv, "lead_len") || !strcmp(kv, "lead_sw"))
            cli_lead_in = 1;
        if (!strncmp(kv, "lead_x", 6) || !strcmp(kv, "lead_out_on"))
            cli_lead_out = 1;
        for (size_t k = 0; k < sizeof PFIELDS / sizeof PFIELDS[0]; k++)
            if (!strcmp(PFIELDS[k].name, kv)) {
                if (PFIELDS[k].dbl)
                    *(double *)((char *)p + PFIELDS[k].off) = atof(eq);
                else
                    *(int *)((char *)p + PFIELDS[k].off) = atoi(eq);
                hit = 1;
            }
        if (!hit)
            hit = cam_set_param(p, kv, atof(eq));   /* the sidecar keys (cam2d.c PKEYS) */
        if (!hit)
            fprintf(stderr, "unknown parameter %s\n", kv);
    }
}

/* ---------------------------------------------------------------------------------------------- ids: chains */

/* Appends entity index ENT (reversed: REV) to the chain OUT, growing its arrays (capacity *CAP). */
static void chain_append(Chain *out, int *cap, int ent, int rev) {
    if (out->n == *cap) {
        *cap *= 2;
        out->ent = realloc(out->ent, sizeof(int) * *cap);
        out->rev = realloc(out->rev, sizeof(int) * *cap);
    }
    out->ent[out->n] = ent;
    out->rev[out->n] = rev;
    out->n++;
}

/* a chain from entity ids in order; each entity runs from the previous one's end (rev set accordingly).
   An id with a suffix gives the direction instead: 12f forward, 12r reversed (Mastercam's chain record flag).
   Returns 0 when no entity was found. */
static int chain_from_ids(McamFile *f, const char *ids, Chain *out) {
    memset(out, 0, sizeof *out);
    int cap = 16, explicit_dir = 0;
    out->ent = malloc(sizeof(int) * cap);
    out->rev = malloc(sizeof(int) * cap);
    char buf[4096];
    snprintf(buf, sizeof buf, "%s", ids);
    for (char *sv = NULL, *t = strtok_r(buf, ",", &sv); t; t = strtok_r(NULL, ",", &sv)) {
        int id = atoi(t), k = -1;
        char sfx = t[strlen(t) - 1];
        for (int i = 0; i < f->nents; i++)
            if (f->ents[i].type && f->ents[i].idn == id) {
                k = i;
                break;
            }
        if (k < 0) {                                   /* a solid: its loop, in loop order (explicit directions) */
            int n, first = cam_solid_chain_ents(f, id, &n);
            for (int j = 0; j < n; j++)
                chain_append(out, &cap, first + j, sfx == 'r');
            if (n > 0)
                explicit_dir = 1;
            continue;
        }
        if (sfx == 'f' || sfx == 'r')
            explicit_dir = 1;
        chain_append(out, &cap, k, sfx == 'r');
    }
    if (!out->n)
        return 0;
    double tol = cam_chain_tol(mcam_is_metric(f));
/* END / BEG: the end / start of chain member i traversed reversed (r) or not; D2: XY distance */
#define END(i, r) ((r) ? f->ents[out->ent[i]].a : f->ents[out->ent[i]].b)
#define BEG(i, r) ((r) ? f->ents[out->ent[i]].b : f->ents[out->ent[i]].a)
#define D2(p, q) hypot((p).x - (q).x, (p).y - (q).y)
    if (out->n > 1 && !explicit_dir) {                 /* direction of the first: towards the second */
        V3 a = f->ents[out->ent[0]].a, b = f->ents[out->ent[0]].b;
        V3 s2 = f->ents[out->ent[1]].a, e2 = f->ents[out->ent[1]].b;
        out->rev[0] = fmin(D2(a, s2), D2(a, e2)) < fmin(D2(b, s2), D2(b, e2)) - tol;
    }
    for (int i = 1; i < out->n && !explicit_dir; i++) {   /* each next one: from the previous one's end */
        V3 pe = END(i - 1, out->rev[i - 1]);
        out->rev[i] = D2(f->ents[out->ent[i]].b, pe) < D2(f->ents[out->ent[i]].a, pe);
    }
    out->closed = D2(END(out->n - 1, out->rev[out->n - 1]), BEG(0, out->rev[0])) < tol;
    if (out->n == 1 && f->ents[out->ent[0]].type == E_ARC && fabs(fabs(f->ents[out->ent[0]].sw) - 2 * M_PI) < 1e-6)
        out->closed = 1;                               /* a full circle */
#undef END
#undef BEG
#undef D2
    return 1;
}

/* ------------------------------------------------------------------------------ subcommands without a part */

/* batch 10 (testing, the oracle): nci-filter IN OUT tol rmin rmax look xy xz yz oneway rtype rval metric - the
   Line/Arc filter (cam_filter.c) over nodes "type x y z cx cy cz plane feed cc". Returns the exit code. */
static int cmd_nci_filter(int argc, char **argv) {
    if (argc < 15) {
        fprintf(stderr, "nci-filter IN OUT tol rmin rmax look xy xz yz oneway rtype rval metric\n");
        return 1;
    }
    FILE *in = fopen(argv[2], "r"), *out = fopen(argv[3], "w");
    if (!in || !out) {
        fprintf(stderr, "cannot open\n");
        return 1;
    }
    cam_filter_nodes(in, out, atof(argv[4]), atof(argv[5]), atof(argv[6]), atoi(argv[7]), atoi(argv[8]),
                     atoi(argv[9]), atoi(argv[10]), atoi(argv[11]), atoi(argv[12]), atof(argv[13]), atoi(argv[14]));
    fclose(in);
    fclose(out);
    return 0;
}

/* ----------------------------------------------------------------------------------- subcommands on a part */

/* bpinfo: backplot motion list + Info tab values (formats/backplot.md). Returns the exit code. */
static int cmd_bpinfo(McamFile *f) {
    NcMotion *mo;
    NcFrame *fr;
    int nfr, nm = nc_motions_bp(f, NULL, 0, NULL, &mo, &fr, &nfr);
    Backplot bp;
    bp_init(&bp, mo, nm);
    bp_planes(&bp, fr, nfr);
    BpInfo in;
    bp_info(&bp, &in);
    int k[6] = { 0 };                                  /* motions by kind */
    for (int i = 0; i < nm; i++)
        if (mo[i].kind >= 0 && mo[i].kind < 6)
            k[mo[i].kind]++;
    printf("motions %d (rapid %d line %d cw %d ccw %d drill %d tool %d), path %.3f\n", nm, k[0], k[1], k[2], k[3],
           k[4], k[5], bp.total);
    if (getenv("BPINFO_DRILL"))   /* ours (tests): each drill motion's cycle values (Verify's expansion, verify.c mw_drill_cycle) */
        for (int i = 0; i < nm; i++)
            if (mo[i].kind == NCM_DRILL)
                printf("drill op %d at %.4f %.4f %.4f cyc %d peck %.6g peck2 %.6g clr %.6g cbr %.6g dwell %.6g init %.6g r %.6g\n", mo[i].op_index + 1,
                       mo[i].b[0], mo[i].b[1], mo[i].b[2], mo[i].cyc, mo[i].peck, mo[i].peck2, mo[i].peck_clr, mo[i].cb_retract, mo[i].dwell,
                       mo[i].init, mo[i].rplane);
    printf("feed length %.3f rapid length %.3f feed time %.2f s;"
           " X %.3f..%.3f Y %.3f..%.3f Z %.3f..%.3f; feed %.1f..%.1f\n",
           in.feed_len, in.rapid_len, in.feed_time_s, in.lo[0], in.hi[0], in.lo[1], in.hi[1], in.lo[2], in.hi[2],
           in.fmin, in.fmax);
    bp.cs.at_ops = 1;
    bp_compute_stops(&bp);
    printf("stops at operations: %d\n", bp.nstops);
    bp.cs.at_ops = 0;
    bp.cs.at_toolchange = 1;
    bp_compute_stops(&bp);
    printf("stops at tool changes: %d\n", bp.nstops);
    bp_free(&bp);
    return 0;
}

/* vsim: the ops' highest top of stock into *ZTOP; returns 0 when no op could be read. */
static int vsim_ops_top(McamFile *f, double *ztop) {
    int have_top = 0;               /* the ops' highest top of stock (op record +0x280 via cam_op_from_file) */
    for (int i = 0; i < f->nops; i++) {
        CamOp t;
        char e[64];
        if (cam_op_from_file(f, i, &t, e, sizeof e)) {
            if (!have_top || t.p.top_z > *ztop)
                *ztop = t.p.top_z;
            have_top = 1;
            for (int ci = 0; ci < t.nchains; ci++)
                cam_chain_free(&t.chains[ci]);   /* stack CamOp: free the arrays only */
            free(t.chains);
            free(t.holes);
            free(t.m);
        }
    }
    return have_top;
}

/* vsim, VSIM_MESH set: prints the stock mesh's vertex count and box. */
static void vsim_mesh_report(VF *v) {
    float *mv = NULL;
    int vn = vf_mesh(v, NULL, NULL, 0, NULL, &mv);
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    int bad = 0;
    for (int i = 0; i < vn; i++) {
        for (int k = 0; k < 3; k++) {
            float q = mv[i * 9 + k];
            if (!isfinite(q)) {
                bad = 1;
                continue;
            }
            if (q < lo[k])
                lo[k] = q;
            if (q > hi[k])
                hi[k] = q;
        }
    }
    printf("mesh: %d verts, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f%s\n", vn, lo[0], hi[0], lo[1], hi[1], lo[2],
           hi[2], bad ? " NON-FINITE!" : "");
    free(mv);
}

/* vsim [--cell X] [--pgm F]: the stock-removal simulation (verify.c, OURS - not Mastercam's Verify), all stored ops
   in order. Returns the exit code. */
static int cmd_vsim(McamFile *f, int argc, char **argv) {
    double cell = 0;
    const char *pgm = NULL;
    for (int i = 3; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--cell"))
            cell = atof(argv[++i]);
        else if (!strcmp(argv[i], "--pgm"))
            pgm = argv[++i];
    }
    NcMotion *mo;
    NcFrame *fr;
    int nfr, nm = nc_motions_fr(f, NULL, 0, NULL, &mo, &fr, &nfr);
    if (nm <= 0) {
        printf("vsim: no motions\n");
        free(mo);
        free(fr);
        return 1;
    }
    double maxr = 0, mind = 1e300;                     /* the largest tool radius, the smallest diameter */
    for (int i = 0; i < nm; i++) {
        const Tool *tl = mcam_tool(f, mo[i].tool);
        if (tl && tl->dia > 0) {
            if (tl->dia / 2 > maxr)
                maxr = tl->dia / 2;
            if (tl->dia < mind)
                mind = tl->dia;
        }
    }
    double ztop = 0;
    int have_top = vsim_ops_top(f, &ztop);
    double box[6];
    if (!vf_stock_box(f, mo, nm, fr, maxr, have_top ? ztop : NAN, 1, box)) {
        printf("vsim: no stock box\n");
        free(mo);
        return 1;
    }
    double diag = hypot(box[3] - box[0], box[4] - box[1]);
    if (cell <= 0)
        cell = diag / 400;
    if (mind < 1e200 && mind / 20 > cell)
        cell = mind / 20;   /* ours */
    VF *v = vf_new(box[0], box[1], box[3], box[4], box[5], box[2], cell);
    printf("vsim: stock %.3f..%.3f x %.3f..%.3f, z %.3f..%.3f; %d x %d cells of %.4f\n",
           box[0], box[3], box[1], box[4], box[2], box[5], v->nx, v->ny, cell);
    /* the tools built, by their index in the part's tool list (was by tool number < 256, ours: T256+ were not cut) */
    VfTool *vt = calloc((size_t)(f->ntools > 0 ? f->ntools : 1), sizeof *vt);
    int *have = calloc((size_t)(f->ntools > 0 ? f->ntools : 1), sizeof *have);   /* 0 not built, 1 ok, -1 failed */
    int curop = -1;
    double vol0 = 0;
    for (int i = 0; i < nm; i++) {
        if (mo[i].op_index != curop) {                 /* an op ends: the volume it removed */
            if (curop >= 0) {
                double vol1 = vf_volume_removed(v);
                printf("  op %d (%s): removed %.2f\n", curop, f->ops[mo[i - 1].op_index].type, vol1 - vol0);
                vol0 = vol1;
            }
            curop = mo[i].op_index;
        }
        const Tool *tl = mcam_tool(f, mo[i].tool);
        if (!tl || tl->num < 0)
            continue;
        int ti = (int)(tl - f->tools);
        if (!have[ti])
            have[ti] = vf_tool(tl, &vt[ti]) ? 1 : -1;
        if (have[ti] == 1)
            vf_cut(v, &vt[ti], &mo[i], mo[i].frame ? &fr[mo[i].frame] : NULL);
    }
    printf("vsim: removed %.2f total, %d rapid-collision warning(s)\n", vf_volume_removed(v), v->nwarn);
    for (int i = 0; i < v->nwarn && i < 8; i++)
        printf("  rapid cut at %.3f %.3f %.3f\n", v->warn[i][0], v->warn[i][1], v->warn[i][2]);
    if (pgm) {                                         /* the stock's heights as a grey map */
        FILE *o = fopen(pgm, "wb");
        fprintf(o, "P5 %d %d 255\n", v->nx, v->ny);
        for (int j = v->ny - 1; j >= 0; j--)
            for (int i = 0; i < v->nx; i++) {
                double t = (vf_top(v, (size_t)j * v->nx + i, NULL) - v->zbot) / (v->ztop - v->zbot);
                fputc(t > 0 ? (int)(t * 255) : 0, o);
            }
        fclose(o);
    }
    if (getenv("VSIM_MESH"))
        vsim_mesh_report(v);
    for (int i = 0; i < f->ntools; i++) if (have[i] == 1) vf_tool_free(&vt[i]);
    free(vt); free(have);
    vf_free(v);
    free(mo);
    free(fr);
    return 0;
}

/* batch 10 (testing, ours): nci-filterpost IN OUT.nc tol rmin rmax look xy xz yz oneway rtype rval - the filtered
   nodes as a contour op in place of the part's first op, posted. Returns the exit code. */
static int cmd_nci_filterpost(McamFile *f, char **argv) {
    FILE *in = fopen(argv[3], "r");
    if (!in)
        return 1;
    CamOp op;
    memset(&op, 0, sizeof op);
    cam_defaults(&op.p, CAM_CONTOUR, f);
    op.op_index = 0;   /* in place of the first stored op */
    op.filtered = 1;
    snprintf(op.name, sizeof op.name, "FILTER TEST");
    cam_filter_nodes_moves(in, atof(argv[5]), atof(argv[6]), atof(argv[7]), atoi(argv[8]), atoi(argv[9]),
                           atoi(argv[10]), atoi(argv[11]), atoi(argv[12]), atoi(argv[13]), atof(argv[14]),
                           mcam_is_metric(f), &op.m, &op.nm);
    fclose(in);
    FILE *o = fopen(argv[4], "w");
    CamOp *ops1[1] = { &op };
    NcPostOpts po = { "r180", NULL, NULL };
    char err[200];
    if (!o)
        return 1;
    int ok = nc_post_part(o, f, ops1, 1, &po, err, sizeof err);
    fclose(o);
    printf("%d moves\n", op.nm);
    if (!ok) {
        fprintf(stderr, "post: %s\n", err);
        return 1;
    }
    return 0;
}

extern int mp_nci_op_machine_group(const McamFile *f, int op_index) __attribute__((weak));
/* post [OUT.nc] [--style r180|ij-quad]: the LinuxCNC post, all ops. Returns the exit code. */
static int cmd_post(McamFile *f, int argc, char **argv) {
    NcPostOpts po = { "r180", NULL, NULL };
    const char *outp = NULL;
    static char only[4096];
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--style") && i + 1 < argc) {
            po.style = argv[++i];
        } else if (!strcmp(argv[i], "--ops") && i + 1 < argc) {
            /* batch 8 (ours, testing): --ops N[,N..] = the 1-based tree positions */
            memset(only, 0, sizeof only);
            for (char *q = argv[++i]; *q; ) {
                int n = atoi(q);
                if (n >= 1 && n <= (int)sizeof only)
                    only[n - 1] = 1;
                q = strchr(q, ',');
                if (!q)
                    break;
                q++;
            }
            po.only = only;
        } else {
            outp = argv[i];
        }
    }
    /* user decision POST-MG5: several machine groups -> one program per group, as the app (POST-MG3), named by POST-MG4: OUT's
       stem + " - <machine group name>" + OUT's extension (to stdout: the programs one after another). Ours: no group is made the
       active one here (the app switches to it): the LinuxCNC post reads no group setting but the material (NcPostOpts.mat_from). */
    {
        static char all[4096], m[4096]; int32_t g[64]; int ng = 0;
        for (int i = 0; i < f->nops && i < (int)sizeof all; i++) {
            all[i] = !po.only || po.only[i];
            int32_t id = all[i] && mp_nci_op_machine_group ? mp_nci_op_machine_group(f, i) : 0; if (!id) continue;
            int k = 0; while (k < ng && g[k] != id) k++;
            if (k == ng && ng < 64) g[ng++] = id;
        }
        if (ng > 1) {
            NciwPart *P = nciw_part_load(f->path[0] ? f->path : NULL);
            int rc = 0;
            for (int k = 0; k < ng && !rc; k++) {
                for (int i = 0; i < f->nops && i < (int)sizeof m; i++) m[i] = all[i] && mp_nci_op_machine_group(f, i) == g[k];
                char gname[0x105], sfx[0x120], path[1400]; nciw_part_group_name(P, g[k], gname, sizeof gname);
                nc_post_group_suffix(gname, k + 1, sfx, sizeof sfx);
                FILE *o = stdout;
                if (outp) {
                    const char *sl = strrchr(outp, '/'), *dot = strrchr(outp, '.');
                    if (!dot || (sl && dot < sl)) dot = outp + strlen(outp);
                    snprintf(path, sizeof path, "%.*s%s%s", (int)(dot - outp), outp, sfx, *dot ? dot : ".nc");
                    if (!(o = fopen(path, "w"))) { fprintf(stderr, "cannot write %s\n", path); rc = 1; break; }
                }
                NcPostOpts pg = po; pg.only = m; pg.mat_from = all;
                char err[200];
                int ok = nc_post_part(o, f, NULL, 0, &pg, err, sizeof err);
                if (outp) { fclose(o); if (!ok) remove(path); }   /* no empty program for a refused group (the app writes a .tmp first) */
                if (!ok) { fprintf(stderr, "post: machine group %d (%s): %s\n", (int)g[k], gname, err); rc = 1; }
                else if (outp) printf("posted machine group %d (%s) to %s\n", (int)g[k], gname, path);
            }
            nciw_part_free(P);
            return rc;
        }
    }
    FILE *o = outp ? fopen(outp, "w") : stdout;
    char err[200];
    if (!o) {
        fprintf(stderr, "cannot write %s\n", outp);
        return 1;
    }
    int ok = nc_post_part(o, f, NULL, 0, &po, err, sizeof err);
    if (outp)
        fclose(o);
    if (!ok) {
        fprintf(stderr, "post: %s\n", err);
        return 1;
    }
    return 0;
}

/* reverse N[,N..] [--post OUT.nc] [--save OUT.mcx-9]: Reverse toolpath on tree operations N (1-based, repeats
   allowed), then post / save. Returns the exit code. */
static int cmd_reverse(McamFile *f, int argc, char **argv) {
    const char *outp = NULL, *savep = NULL;
    int rc = 0;
    for (int i = 4; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--post"))
            outp = argv[++i];
        else if (!strcmp(argv[i], "--save"))
            savep = argv[++i];
    }
    for (const char *q = argv[3]; *q; ) {
        int k = atoi(q) - 1;
        char msg[300];
        int r = nci_reverse_op(f, k, msg, sizeof msg);
        printf("op %d (id %d): %s%s%s\n", k + 1, k >= 0 && k < f->nops ? f->ops[k].id : -1,
               r > 0 ? "reversed" : r < 0 ? "skipped (multiaxis)" : "not reversed", msg[0] ? " - " : "", msg);
        if (!r)
            rc = 1;
        q = next_list_item(q);
    }
    if (outp) {
        FILE *o = fopen(outp, "w");
        char err[200];
        NcPostOpts po = { "r180", NULL, NULL };
        if (!o || !nc_post_part(o, f, NULL, 0, &po, err, sizeof err)) {
            fprintf(stderr, "post: %s\n", o ? err : "cannot write");
            rc = 1;
        }
        if (o)
            fclose(o);
    }
    if (savep) {
        char msg[700];
        int ok = mcam_save_with_ops(argv[1], savep, f, NULL, 0, msg, sizeof msg);
        printf("%s\n", msg);
        if (!ok)
            rc = 1;
    }
    return rc;
}

/* areaparams <op id>: the NCG macro mckernel builds for an Area Mill op (viewer/area_mill.c, formats/area_mill.md);
   units from the NCI. Returns the exit code. */
static int cmd_areaparams(McamFile *f, char **argv) {
    int id = atoi(argv[3]);
    AreaMillMacro m;
    for (int i = 0; i < f->nops; i++)
        if (f->ops[i].id == id) {
            if (!area_mill_macro(f->ops[i].raw, f->ops[i].raw_n, mcam_is_metric(f),
                                 mc_systol_units(mcam_is_metric(f))->tol, 0, 0.0, &m)) {
                printf("not an Area Mill op\n");
                return 1;
            }
            printf("mode %d: %s (0x%x), %s (0x%x)%s; tol %g, scale %g%s\n", m.mode, m.passes_plan, m.passes_id,
                   m.linking_plan, m.linking_id,
                   m.edit_to_boundaries ? " + Edit Passes to Boundaries (0x1416)" : "", m.tol, m.scale,
                   m.expansion_not_decoded ? " (CoreRoughingExpansionX/Y: 1.0 placeholders, mode 0 takes them from the layer boxes - cam_cli PART areacore ID)" : "");
            for (int k = 0; k < m.n; k++)
                printf("  %s = %.9g\n", m.p[k].name, m.p[k].value);
            return 0;
        }
    printf("no such op\n");
    return 1;
}

/* nciw-replace ID[,ID..] OUT.mcx-9: those stored ops regenerated here, their NCI sections replaced by nci_write.c's
   (the op's own record), saved as OUT (the NC oracle: mp_cli posts OUT and the part, tools/tests/nciw_nc_cmp.sh).
   Returns the exit code. */
static int cmd_nciw_replace(McamFile *f, char **argv) {
    NciwPart *P = nciw_part_load(argv[1]);
    int rc = 0;
    for (const char *q = argv[3]; *q; ) {
        int id = atoi(q);
        int idx = op_index_by_id(f, id);
        CamOp op;
        char err[300] = "";
        if (idx < 0 || !cam_op_from_file(f, idx, &op, err, sizeof err) || !cam_generate(f, &op)) {
            printf("op %d: FAILED %s\n", id, err[0] ? err : op.error);
            rc = 1;
        } else {
            int lathe = f->ops[idx].raw && f->ops[idx].raw_n >= 0x2938 && f->ops[idx].opcode < 0x100 && ((uint16_t)(f->ops[idx].opcode - 0x3c) <= 12 || (uint16_t)(f->ops[idx].opcode - 0xc9) <= 0x23);
            if (!lathe) moves_to_view(&op);                          /* a lathe op's moves are in the NCI frame (CamOp.lrec) */
            NciwOp no = { f->ops[idx].raw, f->ops[idx].raw_n, NULL, 0, f, mcam_is_metric(f), 0 };
            NciwBuf b = { 0 };
            NciwStats st;
            memset(&st, 0, sizeof st);
            if (lathe ? !lnciw_section(f, P, &no, op.m, op.nm, &LNCIW_EXTRA(&op), getenv("LTN_MCAMDIR") ? getenv("LTN_MCAMDIR") : LNCIW_MCAMDIR_2017, &b, &st, err, sizeof err)   /* POST-LNCI: as the app's post */
                      : !nciw_section(P, &no, op.m, op.nm, &b, &st, err, sizeof err)) {
                printf("op %d: REFUSED %s\n", id, err);
                rc = 1;
                free(b.b);
            } else {
                mcam_op_set_nci(f, idx, b.b, b.n);
                printf("op %d: %ld records written\n", id, st.records);
            }
        }
        q = next_list_item(q);
    }
    nciw_part_free(P);
    char msg[700];
    int ok = mcam_save_with_ops(argv[1], argv[4], f, NULL, 0, msg, sizeof msg);
    printf("%s\n", msg);
    return ok ? rc : 1;
}

/* nciw <op id> OUT [--sof X,Y,Z] [--set / --rp / --rec as fileop]: the NCI writer (nci_write.c) on a stored op's own record - the section from the op
   regenerated here (fileop), or with --sof the -2 + section-start records alone at that first position
   (tools/tests/nciw_oracle.py). Returns the exit code. */
static void fileop_edits(CamParams *p, int argc, char **argv);
static int cmd_nciw(McamFile *f, int argc, char **argv) {
    int id = atoi(argv[3]);
    double first[3];
    int sofonly = 0;
    for (int i = 5; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--sof") && sscanf(argv[i + 1], "%lf,%lf,%lf", &first[0], &first[1], &first[2]) == 3)
            sofonly = 1;
    int idx = op_index_by_id(f, id);
    if (idx < 0 || !f->ops[idx].raw) {
        printf("FAILED: no such op\n");
        return 1;
    }
    NciwPart *P = nciw_part_load(argv[1]);
    NciwOp no = { f->ops[idx].raw, f->ops[idx].raw_n, NULL, 0, f, mcam_is_metric(f), 0 };
    NciwBuf b = { 0 };
    NciwStats st;
    memset(&st, 0, sizeof st);
    char err[300] = "";
    int ok = 1;
    if (sofonly) {
        nciw_sof(P, &no, first, &b, &st);
    } else if (f->ops[idx].opcode == 0x132) {   /* Router Block Drill: bnci_multi_drill from the op's points and head (no cam2d moves) */
        ok = nciw_section(P, &no, NULL, 0, &b, &st, err, sizeof err);
    } else {
        CamOp op;
        if (!cam_op_from_file(f, idx, &op, err, sizeof err)) {
            printf("FAILED: %s\n", err);
            return 1;
        }
        fileop_edits(&op.p, argc, argv);   /* ours (test tooling, ccomp-audit 2026-12-06): fileop's --set / --rp / --rec edits */
        if (!cam_generate(f, &op)) {
            printf("FAILED: %s\n", op.error);
            return 1;
        }
        moves_to_view(&op);
        /* the record patches also go into the record the writer reads (as the save writes them: mcam_saveops), test tooling */
        uint8_t *rc = NULL;
        if (op.p.nrpatch) {
            rc = malloc(f->ops[idx].raw_n); memcpy(rc, f->ops[idx].raw, f->ops[idx].raw_n);
            for (int k = 0; k < op.p.nrpatch; k++) if (op.p.rpatch[k].off + op.p.rpatch[k].n <= f->ops[idx].raw_n) memcpy(rc + op.p.rpatch[k].off, op.p.rpatch[k].v, op.p.rpatch[k].n);
            no.rec = rc;
        }
        ok = nciw_section(P, &no, op.m, op.nm, &b, &st, err, sizeof err);
        free(rc);
    }
    if (ok) {
        FILE *o = fopen(argv[4], "wb");
        if (o) {
            fwrite(b.b, 1, b.n, o);
            fclose(o);
        }
    }
    printf("%s: %ld records, %ld stand-in values%s%s%s%s\n", ok ? "ok" : "REFUSED", st.records, st.not_decoded,
           st.note[0] ? " (" : "", st.note, st.note[0] ? ")" : "", ok ? "" : err);
    free(b.b);
    nciw_part_free(P);
    return ok ? 0 : 2;
}

/* fileop: the edits of the command line (--set, --rp, --rec, then the lead mirror) applied to the stored op's
   parameters P. */
static void fileop_edits(CamParams *p, int argc, char **argv) {
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--set"))
            set_params(p, argv[++i]);   /* edits */
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--rp"))
            cli_rp_patch(p, argv[++i]);
    {   /* --rec patches (see cli_rec_patch), applied together */
        int np0 = p->nrpatch;
        for (int i = 4; i + 1 < argc; i++)
            if (!strcmp(argv[i], "--rec"))
                cli_rec_patch(p, argv[++i]);
        if (p->nrpatch > np0)
            cam_params_from_patches(p);
    }
    cli_lead_mirror(p);
}

/* fileop on a stored Multiaxis Curve op (opcode 29; user decision MC-4 (b), formats/mx_curve5ax.md 10): its g 11 records regenerated
   (mx_curve5ax_regen.c) into its NCI section, or the refusal with the reason. Options: --recs F (the records as wr_five_axis receives them,
   %a, as tools/peloader --c5full prints them), --moves-full F (each record's tip as a move: rapid = feed -2, the --moves-full columns),
   --nci F (the section bytes), --post F (the part's post with the section in place), --mcam F (the part saved with it). */
static int fileop_mx_curve(McamFile *f, int idx, int argc, char **argv) {
    uint8_t *sec; size_t n; MxC5Recs R; char err[600];
    if (!mx_c5_regen_section(f, idx, &sec, &n, &R, err, sizeof err)) {
        printf("FAILED: %s; the operation stays as stored\n", err);
        return 1;
    }
    printf("Multiaxis Curve (To point, 5-axis): regenerated, %d g 11 records (formats/mx_curve5ax.md 10)\n", R.n);
    for (int i = 4; i + 1 < argc; i++) {
        const char *a = argv[i], *path = argv[i + 1];
        if (!strcmp(a, "--recs") || !strcmp(a, "--moves-full")) {
            FILE *o = fopen(path, "w");
            for (int k = 0; o && k < R.n; k++) {
                const MxC5Rec *r = &R.r[k];
                if (a[2] == 'r')
                    fprintf(o, "REC %d %d %a  tip %a %a %a  axp %a %a %a  u %a %a %a\n", r->code, (int16_t)r->kind, r->feed, r->tip[0], r->tip[1],
                            r->tip[2], r->axp[0], r->axp[1], r->axp[2], r->u[0], r->u[1], r->u[2]);
                else
                    fprintf(o, "%.17g %.17g %.17g %d %d %d %.17g %.17g %.17g\n", r->tip[0], r->tip[1], r->tip[2], r->feed == -2.0, 0, 0, 0.0, 0.0,
                            r->feed);
            }
            if (o) fclose(o);
        } else if (!strcmp(a, "--nci")) {
            FILE *o = fopen(path, "wb");
            if (o) { fwrite(sec, 1, n, o); fclose(o); }
        }
    }
    mx_c5_recs_free(&R);
    mcam_op_set_nci(f, idx, sec, n);                    /* as the app's Regenerate (core_ui cui_dirty.c): the section in place */
    f->ops[idx].regen = 0; f->ops[idx].stale = 0; f->ops[idx].nci_regen = 1;
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--post")) {
            FILE *o = fopen(argv[i + 1], "w");
            NcPostOpts po = { "r180", NULL, NULL };
            char perr[300];
            if (!o) return 1;
            int ok = nc_post_part(o, f, NULL, 0, &po, perr, sizeof perr);
            fclose(o);
            if (!ok) { printf("post: %s\n", perr); return 1; }
        }
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--mcam")) {
            char msg[700];
            int ok = mcam_save_with_ops(argv[1], argv[i + 1], f, NULL, 0, msg, sizeof msg);
            printf("%s\n", msg);
            if (!ok) return 1;
        }
    return 0;
}

/* fileop <op id> [--moves F] [--nc F]: regenerate a stored op. Returns the exit code. */
static void fbm_say(void *u, const char *s) { (void)u; printf("message: %s\n", s); }
static void fbm_group_say(const McamFile *f, const FbmOp *o) {
    const char *nm = "?"; for (int a = 0; a < f->nmga; a++) if (f->mga[a].tid == o->grp) nm = f->mga[a].tname;
    for (int k = 0; !strcmp(nm, "?") && k < f->nlgrp && k < f->ngrp_names; k++) if (f->lgrp[k].id == o->grp) nm = f->grp_names[k];
    printf("group %d \"%s\" in machine group %d%s\n", o->grp, nm, o->mgrp, o->grp_new ? " (made)" : " (kept)");
}
/* ours (tests): an FBM Drill op made on a solid and saved; BLOCKOFF=VALUE (hex offset in the op's block, +0x11c0) changes a setting first (a value with a '.' = a double) */
static int cmd_fbm_op(McamFile *f, int argc, char **argv) {
    int solid = -1; char err[400] = ""; uint32_t rn = 0; int metric = mcam_is_metric(f);
    const uint8_t *d = cam_default_rec_opcode(136, -1, metric, &rn); if (!d) { printf("FAILED: no default op 136\n"); return 1; }
    uint8_t *rec = malloc(rn); memcpy(rec, d, rn);
    for (int i = 4; i < argc; i++) { char *e = strchr(argv[i], '='); if (!e) { solid = atoi(argv[i]); continue; }
        long o = 0x1228 + strtol(argv[i], NULL, 16); if (strchr(e, '.')) { double v = atof(e + 1); memcpy(rec + o, &v, 8); } else { int v = atoi(e + 1); memcpy(rec + o, &v, 4); } }
    FbmEnv env; memset(&env, 0, sizeof env); env.msg = fbm_say; env.g.mode = f->have_grp ? f->grp_fs_mode : FS_TOOL; env.g.user_rpm = f->grp_rpm; env.g.user_feed = f->grp_feed; env.g.user_plunge = f->grp_plunge; env.g.user_retract = f->grp_retract; env.grp_step = f->grp_tcfg[2];
    MatLib ml; char mp[1024], e2[300]; memset(&ml, 0, sizeof ml);
    if (f->matlib[0]) matlib_resolve(f->matlib, mp, sizeof mp);
    if (f->matlib[0] && matlib_load(mp, &ml, e2, sizeof e2)) env.mat = matlib_find(&ml, f->grp_material);
    if (!env.mat) snprintf(env.matwhy, sizeof env.matwhy, "material '%s' not found", f->grp_material);
    int from = solid >= 0 ? solid : 0, to = solid >= 0 ? solid + 1 : f->nsolids; CamOp **ch = NULL; int n = 0; FbmOp *o = NULL;
    for (int s = from; s < to && !o; s++) o = fbm_op_make(f, rec, rn, s, &env, &ch, &n, err, sizeof err);
    free(rec);
    if (!o) { printf("FAILED: %s\n", err); return 1; }
    memset(o->rec + 0x158, 0, 2);   /* store_ent_assoc (decomp/mccore_tooladd.c l.7434) */
    if (!mcam_fbm_group(f, o, ch, n, 0, err, sizeof err)) { printf("FAILED: %s\n", err); return 1; }   /* GroupOperations: the "FBM Drill" group (a new op: always made) */
    fbm_edit_count(o->rec);         /* FBM_DrillAssoc's edit_operation after the dialog (fbm_op.c) */
    fbm_group_say(f, o);
    for (int i = 0; i < n; i++) { const CamParams *p = &ch[i]->p; printf("op %d: T%d D%g S%d F%g, clearance %.4f r %.4f top %.4f depth %.4f, %d points:", i + 1, p->tool_num, p->tool_dia, p->rpm, p->feed, p->clearance, p->top_z + p->feed_plane, p->top_z, cam_drill_z(p), ch[i]->nholes);
        for (int h = 0; h < ch[i]->nholes; h++) printf(" (%.4f %.4f %.4f)", ch[i]->holes[h].x, ch[i]->holes[h].y, ch[i]->holes[h].z); printf("\n"); }
    char msg[1000] = ""; int ok = mcam_save_part(argv[1], argv[3], f, ch, n, msg, sizeof msg);
    printf("%s: %s\n", ok ? "saved" : "FAILED", msg);
    return !ok;
}
/* ours (tests): the stored FBM Drill parent (its op id, or the first) regenerated and the part saved: "fbm-regen OUT.mcam [OPID]" - the old
   children leave the list (FUN_180113bd0's RemoveOperation), the parent is rewritten, the new children added (formats/fbm_probe_stock_plan.md 1.12)
   directly after the parent (FUN_180117310's MoveOperation: the save gives them the places after the parent's, record +0xe6, later ops moved down) */
static int cmd_fbm_regen(McamFile *f, int argc, char **argv) {
    int want = argc > 4 ? atoi(argv[4]) : 0, pi = -1; char err[400] = "";
    for (int i = 0; i < f->nops && pi < 0; i++) if (f->ops[i].opcode == 0x88 && (!want || f->ops[i].id == want)) pi = i;
    if (pi < 0) { printf("FAILED: no FBM Drill operation\n"); return 1; }
    FbmEnv env; memset(&env, 0, sizeof env); env.msg = fbm_say; env.g.mode = f->have_grp ? f->grp_fs_mode : FS_TOOL; env.g.user_rpm = f->grp_rpm; env.g.user_feed = f->grp_feed; env.g.user_plunge = f->grp_plunge; env.g.user_retract = f->grp_retract; env.grp_step = f->grp_tcfg[2];
    MatLib ml; char mp[1024], e2[300]; memset(&ml, 0, sizeof ml);
    if (f->matlib[0]) matlib_resolve(f->matlib, mp, sizeof mp);
    if (f->matlib[0] && matlib_load(mp, &ml, e2, sizeof e2)) env.mat = matlib_find(&ml, f->grp_material);
    if (!env.mat) snprintf(env.matwhy, sizeof env.matwhy, "material '%s' not found", f->grp_material);
    CamOp **ch = NULL; int n = 0;
    FbmOp *o = fbm_op_regen(f, pi, &env, &ch, &n, err, sizeof err);
    if (!o) { printf("FAILED: %s\n", err); return 1; }
    if (!mcam_fbm_group(f, o, ch, n, 0, err, sizeof err)) { printf("FAILED: %s\n", err); return 1; }   /* GroupOperations: record +0x158 < 1 or its group gone: a new group (a regeneration does not count an edit) */
    fbm_group_say(f, o);
    printf("parent %d: %d old children:", o->file_id, o->nold); for (int i = 0; i < o->nold; i++) printf(" %d", o->old_child[i]); printf("\n");
    for (int i = 0; i < n; i++) { const CamParams *p = &ch[i]->p; printf("op %d: T%d D%g S%d F%g, clearance %.4f r %.4f top %.4f depth %.4f, %d points:", i + 1, p->tool_num, p->tool_dia, p->rpm, p->feed, p->clearance, p->top_z + p->feed_plane, p->top_z, cam_drill_z(p), ch[i]->nholes);
        for (int h = 0; h < ch[i]->nholes; h++) printf(" (%.4f %.4f %.4f)", ch[i]->holes[h].x, ch[i]->holes[h].y, ch[i]->holes[h].z); printf("\n"); }
    for (int i = f->nops - 1; i >= 0; i--) for (int k = 0; k < o->nold; k++) if (f->ops[i].id == o->old_child[k]) {   /* out of the list: the save drops their records */
        memmove(f->ops + i, f->ops + i + 1, sizeof *f->ops * (size_t)(f->nops - i - 1)); f->nops--; break; }
    char msg[1000] = ""; int ok = mcam_save_part(argv[1], argv[3], f, ch, n, msg, sizeof msg);
    printf("%s: %s\n", ok ? "saved" : "FAILED", msg);
    return !ok;
}
static int cmd_fileop(McamFile *f, int argc, char **argv) {
    int id = atoi(argv[3]);
    const char *mo = NULL, *ncf = NULL;
    const char *mc = NULL;
    for (int i = 4; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--moves"))
            mo = argv[++i];
        else if (!strcmp(argv[i], "--nc"))
            ncf = argv[++i];
        else if (!strcmp(argv[i], "--mcam"))
            mc = argv[++i];
    }
    int idx = op_index_by_id(f, id);
    CamOp op;
    char err[200];
    if (idx >= 0 && f->ops[idx].opcode == MX_C5_OPCODE && f->ops[idx].raw)   /* Multiaxis Curve: its NCI section rewritten (MC-4 (b)) */
        return fileop_mx_curve(f, idx, argc, argv);
    if (idx < 0 || !cam_op_from_file(f, idx, &op, err, sizeof err)) {
        printf("FAILED: %s\n", idx < 0 ? "no such op" : err);
        return 1;
    }
    fileop_edits(&op.p, argc, argv);
    if (!cam_generate(f, &op)) {
        printf("FAILED: %s\n", op.error);
        return 1;
    }
    if (op.warning[0])
        printf("WARNING: %s\n", op.warning);   /* decisions batch dec1: a generated op's stand-in warning */
    printf("%s (%s): %d moves, %d chains, %d holes, tool T%d D%.3f, top %.3f -> %.3f\n", cam_op_label(&op),
           cam_type_label(op.p.type), op.nm, op.nchains, op.nholes, op.p.tool_num, op.p.tool_dia, op.p.top_z,
           op.p.final_z);
    for (int i = 4; i < argc; i++)
        if (!strcmp(argv[i], "--verify"))
            verify(f, &op, 1);   /* as the chain path's --verify */
    /* --params: ours (tests, tools/tests/regen_consistency.py): the op's parameters as the sidecar writes them */
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--params")) {
            CamOp *ops1[1] = { &op };
            cam_save_ops(argv[++i], ops1, 1);
        }
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--movesf"))              /* ours (tests): --moves + the feed */
            write_moves_feed(argv[++i], &op);
    if (mo)
        write_moves(mo, &op);
    /* --moves-arcs F (ours, tools/tests/engrave_test.sh APP=1): as --moves plus the arc tag of each move (Move.arc,
       cw, cx, cy: a run of moves with one tag = one arc from the move before the run, the Line/Arc filter's or the
       engine's) */
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--moves-arcs"))
            write_moves_arcs(argv[++i], &op);
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--moves-full"))
            write_moves_full(argv[++i], &op);
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--moves-rec"))
            write_moves_rec(argv[++i], &op);
    /* --stock-after (ours, tools/tests/lathe_oracle.py): the components the lathe op leaves against the copies Mastercam stored with it (op +0xb40 ..): per
       copy the entity counts and the largest distance of an end point / arc centre when they agree; "none" = not computable here */
    for (int i = 4; i < argc; i++)
        if (!strcmp(argv[i], "--stock-after")) {
            static const int off[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };
            for (int k = 0; k < 6; k++) {
                int32_t id = 0;
                const struct McLbdry *b = NULL;
                memcpy(&id, f->ops[idx].raw + 0x68 + off[k], 4);
                for (int q = 0; id && q < f->nlbdry; q++)
                    if (f->lbdry[q].idn == id)
                        b = &f->lbdry[q];
                if (!b && !op.lb[k])
                    continue;
                int32_t n0 = 0, n1 = 0;
                double sc = 1, mx = 0;
                if (b) {
                    memcpy(&n0, b->rec, 4);
                    memcpy(&sc, b->rec + 0x28, 8);
                }
                if (op.lb[k])
                    memcpy(&n1, op.lb[k], 4);
                for (int e = 0; b && op.lb[k] && n0 == n1 && e < n0; e++)
                    for (int c = 0; c < 2; c++) {
                        LbEnt s, o;
                        memcpy(&s, b->rec + 0x90 + 0x78 * e, sizeof s);
                        memcpy(&o, op.lb[k] + 0x90 + 0x78 * e, sizeof o);
                        mx = fmax(mx, fmax(fabs(s.s[c] - o.s[c]), fabs(s.e[c] - o.e[c])) / sc);
                    }
                printf("stock-after %d: ours %d stored %d entities", k, op.lb[k] ? n1 : -1, b ? n0 : -1);
                if (b && op.lb[k] && n0 == n1)
                    printf(", max %.3e", mx);
                printf("\n");
                if (getenv("LATHE_STOCK_DEBUG"))
                    for (int w = 0; w < 2; w++)
                        for (int e = 0; e < (w ? n1 : n0); e++) {
                            LbEnt s;
                            memcpy(&s, (w ? op.lb[k] : b->rec) + 0x90 + 0x78 * e, sizeof s);
                            printf("  %s %d t%d (%.4f %.4f)-(%.4f %.4f)\n", w ? "ours" : "stored", e, s.type, s.s[0] / sc, s.s[1] / sc, s.e[0] / sc, s.e[1] / sc);
                        }
            }
        }
    /* --lthread F (ours, tools/tests/lathe_oracle.py): a Lathe Thread's cycle records, "200" + its 8 fields, "201" + its 13 (17 digits) */
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--lthread")) {
            FILE *o = fopen(argv[++i], "w");
            for (int k = 0; o && op.lthr && k < 21; k++)
                fprintf(o, "%s%.17g%s", k == 0 ? "200 " : k == 8 ? "201 " : "", op.lthr_rec[k], k == 7 || k == 20 ? "\n" : " ");
            if (o) fclose(o);
        }
    if (ncf) {
        FILE *o = fopen(ncf, "w");
        CamOp *ops1[1] = { &op };
        if (o) {
            cam_write_gcode(o, f, ops1, 1, "FILEOP");
            fclose(o);
        }
    }
    /* --chains-out: ours (testing, tools/tests/hst_check.py), as the chain path's */
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--chains-out"))
            write_chain_polylines(f, argv[++i], &op);
    /* --post: batch 10 (testing, ours): the LinuxCNC post (nc_post.c) of the part with this op regenerated in place
       of the stored one */
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--post")) {
            FILE *o = fopen(argv[i + 1], "w");
            CamOp *ops1[1] = { &op };
            NcPostOpts po = { "r180", NULL, NULL };
            char err[200];
            op.op_index = idx;
            if (!o)
                return 1;
            int ok = nc_post_part(o, f, ops1, 1, &po, err, sizeof err);
            fclose(o);
            if (!ok) {
                fprintf(stderr, "post: %s\n", err);
                return 1;
            }
        }
    if (mc) {
        char msg[700];
        CamOp *ops1[1] = { &op };
        int ok = mcam_save_with_ops(argv[1], mc, f, ops1, 1, msg, sizeof msg);
        printf("%s\n", msg);
        if (!ok)
            return 1;
    }
    return 0;
}

/* stockmodel: the stored Stock Model ops (opcode 139; stockmodel.c, ours: a test harness). Returns the exit code. */
static int cmd_stockmodel(McamFile *f) {
    int n = 0;
    for (int i = 0; i < f->nops; i++) {
        StockModelOp sm;
        if (stockmodel_read(f, &f->ops[i], &sm)) {
            stockmodel_print(stdout, &sm);
            n++;
        }
    }
    printf("machine group stock: %.6f %.6f %.6f origin %.6f %.6f %.6f sel %d\n", f->stock[0], f->stock[1], f->stock[2],
           f->stock_org[0], f->stock_org[1], f->stock_org[2], f->stock_sel);
    printf("%d stock model op(s) of %d\n", n, f->nops);
    return 0;
}

/* ltoolctx OPID (ours, testing; tools/tests/lathe_tool_test.sh): the lathe op's tool context that SetLToolAngles / Make_op_tool read from the
   machine definition (lathe_axis.c la_lt_ctx_angles): prints "B AUTO" (LtCtx.b_axis / auto_grp) for the op's machine group */
static int cmd_ltoolctx(McamFile *f, int id) {
    for (int i = 0; i < f->nops; i++) {
        const Op *o = &f->ops[i];
        if (o->id != id || !o->raw || o->raw_n < 0x68 + 0x2938 - 0x68) continue;
        const uint8_t *op = o->raw + 0x68; int32_t slot, gid; memcpy(&slot, op + 0x544, 4); memcpy(&gid, op + 0x28c, 4);
        const struct McLtl *tl = NULL;
        for (int k = 0; k < f->nltl; k++) if (f->ltl[k].n >= 4 && !memcmp(f->ltl[k].body, &slot, 4)) { tl = &f->ltl[k]; break; }
        LtCtx cx; memset(&cx, 0, sizeof cx); char err[300];
        int32_t mg = la_machine_group_of(f, gid);
        if (!la_lt_ctx_angles(f, mg ? mg : f->stock_grp, op, tl ? tl->body : NULL, tl ? tl->n : 0, &cx, err, sizeof err)) { printf("ERR %s\n", err); return 1; }
        printf("%d %d\n", cx.b_axis, cx.auto_grp);
        return 0;
    }
    printf("ERR no op %d\n", id);
    return 1;
}

/* ltoolnci [OPID] (ours, testing; POST-LNCI, tools/tests/lathe_toolnci_test.sh): each lathe op's tool records 20001 20002 20100 .. 20112 as
   LATHETOOLCLASS::SetBNciInfo writes them (lathe_tool.c lt_bnci_records) against the first ones of its stored NCI section, byte for byte
   (the record's first bnci_bytes - 2 bytes, less +0x10 / +0x14: bnci_write_to_disk's file position and size; text records up to their NUL).
   +8 = the tool's LTL_ID entity id; the 20112 tool folder (ToolPrefix) is taken from the stored record. Prints one line per op ("op N same 15/15" or the records that differ).
   lsof-nci: also the section start up to the first 1002 (nciw_lathe_sof); lsec-nci: the whole section, the op computed here (cam_generate) and its
   moves written by nciw_lathe_moves, record by record against the stored one (LTN_V=1: the differing bytes) */
static uint8_t g_sof_r[80], g_sof_i[40];
static int32_t I32cli(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static double sof_misc_int(int page, int idx) { (void)page; int32_t v; memcpy(&v, g_sof_i + 4 * (idx - 1), 4); return v; }
static double sof_misc_real(int page, int idx) { (void)page; double v; memcpy(&v, g_sof_r + 8 * (idx - 12), 8); return v; }
/* LTN_PT: 1011 / 1012 as InitToPostText reads them (post_text.c): machine group MG's machine - its CtrlDefFile (record +0x8ac), its
   PostProcFile (+0x9b1, host_path), MachTypeToCtrlType (ctrl_mdef.c) - into g_sof_i / g_sof_r */
static int cli_post_misc(const McamFile *f, int32_t mg, int opcode, char *err, size_t errn) {
    int k = -1; for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == mg) k = i;
    if (k < 0 || !f->lgrp_mach || !f->lgrp_mach[k]) { snprintf(err, errn, "no machine for group %d", mg); return 0; }
    static mdef_file mf; static mdef_machine m;
    if (!mdef_part_load(&mf, f->path, err, errn)) return 0;
    if (!mdef_machine_read_ro(&m, &mf, f->lgrp_mach[k]) || !m.mach || m.mach->len < 0xab6) { snprintf(err, errn, "the machine definition: %s", m.err); mdef_file_free(&mf); return 0; }
    char ctl[0x106], pst[0x106], hp[2048];
    snprintf(ctl, sizeof ctl, "%.*s", 0x104, (const char *)m.mach->ent + 0x8ac); snprintf(pst, sizeof pst, "%.*s", 0x104, (const char *)m.mach->ent + 0x9b1);
    if (m.mach->ent[0x158]) {   /* CCNCMachine::FromMCExtensions (object +0x1c8, mcmachinedef 0x180075dc0): the part's read (mccore DbProcess
                                   FUN_1802d4c70: SuppressMTPostTextChange) ends in FUN_1802cd740: AllowMTPostTextChange, then for an active
                                   MC-extensions machine PostTextGroupChange -> CPostText +0x418 = 1: ScanForMajorHeaderInFile / ScanForTextInFile
                                   return before reading, so every misc value is 0 (post_text.h) */
        memset(g_sof_i, 0, 40); memset(g_sof_r, 0, 80); mdef_file_free(&mf);
        if (getenv("LTN_M")) fprintf(stderr, "PT MC extensions machine [%s]: 0\n", ctl);
        return 1; }
    int ct = ctrl_mdef_ctrl_type(&m);
    host_path(pst, hp, sizeof hp);
    int32_t iv[10]; double rv[10];
    int ok = pt_misc_values(ct, ctl, hp, pt_pick_lathe_page(opcode) ? 0x26 : 0x25, mcam_is_metric(f) == 1, iv, rv, err, errn);
    if (getenv("LTN_M")) { int32_t st1; memcpy(&st1, g_sof_i, 4); double sr; memcpy(&sr, g_sof_r, 8);
        fprintf(stderr, "PT type %d ctrl [%s] post [%s] -> [%s] ok %d ints %d %d %d stored %d reals %g stored %g\n", ct, ctl, pst, hp, ok, iv[0], iv[1], iv[2], st1, rv[0], sr); }
    if (ok) { memcpy(g_sof_i, iv, 40); memcpy(g_sof_r, rv, 80); }
    mdef_file_free(&mf);
    return ok;
}
static int cmd_ltoolnci(McamFile *f, const char *path, int only, int sof_mode) {
    int bad = 0, nop = 0; NciwPart *P = sof_mode ? nciw_part_load(path) : NULL;
    for (int i = 0; i < f->nops; i++) {
        const Op *o = &f->ops[i];
        if ((only && o->id != only) || !o->raw || o->raw_n < 0x2938) continue;
        const uint8_t *op = o->raw + 0x68; int32_t slot, gid; memcpy(&slot, op + 0x544, 4); memcpy(&gid, op + 0x28c, 4);
        const struct McLtl *tl = NULL;
        for (int k = 0; k < f->nltl; k++) if (f->ltl[k].n >= 4 && !memcmp(f->ltl[k].body, &slot, 4)) { tl = &f->ltl[k]; break; }
        if (!tl) continue;                                       /* not a lathe tool op */
        uint8_t *sec = NULL; size_t sn = 0;
        if (!mcam_op_nci_section(f, i, &sec, &sn)) { printf("op %d no stored NCI\n", o->id); continue; }
        const uint8_t *st[LT_BNCI_N] = { 0 }; size_t stn[LT_BNCI_N] = { 0 };
        static const int16_t codes[LT_BNCI_N] = { 20001, 20002, 20100, 20101, 20102, 20103, 20104, 20105, 20106, 20107, 20108, 20109, 20110, 20111, 20112 };
        for (size_t off = 0; off + 2 <= sn;) {
            uint16_t sz = (uint16_t)(sec[off] | sec[off + 1] << 8);
            if (!sz || off + 2 + sz > sn) break;
            int16_t g; memcpy(&g, sec + off + 2, 2);
            for (int k = 0; k < LT_BNCI_N; k++) if (codes[k] == g && !st[k]) { st[k] = sec + off + 2; stn[k] = sz; }
            off += 2u + sz;
        }
        if (!st[2]) { printf("op %d no stored 20100\n", o->id); free(sec); continue; }
        if (getenv("LTN_SOF")) {                                 /* the stored 1011 / 1012 against the op's misc values (op +0x780 / +0x784 / +0x7b0) */
            const uint8_t *r11 = NULL, *r12 = NULL;
            for (size_t off = 0; off + 2 <= sn;) { uint16_t sz = (uint16_t)(sec[off] | sec[off + 1] << 8); if (!sz || off + 2 + sz > sn) break;
                int16_t g; memcpy(&g, sec + off + 2, 2); if (g == 1011 && !r11) r11 = sec + off + 2; if (g == 1012 && !r12) r12 = sec + off + 2; off += 2u + sz; }
            printf("op %d code %d set %d\n  1012", o->id, o->opcode, op[0x780]);
            for (int k = 0; k < 10 && r12; k++) { int32_t v; memcpy(&v, r12 + 0x18 + 4 * k, 4); printf(" %d", v); }
            printf("\n  op   "); for (int k = 0; k < 10; k++) { int32_t v; memcpy(&v, op + 0x784 + 4 * k, 4); printf(" %d", v); }
            printf("\n  1011"); for (int k = 0; k < 10 && r11; k++) { double v; memcpy(&v, r11 + 0x18 + 8 * k, 8); printf(" %g", v); }
            printf("\n  op   "); for (int k = 0; k < 10; k++) { double v; memcpy(&v, op + 0x7b0 + 8 * k, 8); printf(" %g", v); }
            printf("\n");
        }
        nop++;
        LtCtx cx; memset(&cx, 0, sizeof cx); char err[300] = "";
        cx.metric = mcam_is_metric(f); memcpy(&cx.op_axis_combo, op + 0x11bc, 4); cx.op_flip = op[0x2b3]; cx.tol = mc_systol_units(cx.metric)->tol;
        int32_t mg = la_machine_group_of(f, gid);
        if (!la_lt_ctx_angles(f, mg ? mg : f->stock_grp, op, tl->body, tl->n, &cx, err, sizeof err)) { printf("op %d ERR %s\n", o->id, err); bad++; free(sec); continue; }
        int32_t r8 = tl->idn;                                    /* the tool system record +0x34 = the LTL_ID entity id (all corpus ops) */
        char pre[0x104] = "";
        if (st[14] && stn[14] > 0x18) {                          /* the stored 20112 less its "NONE" */
            size_t L = strnlen((const char *)st[14] + 0x18, stn[14] - 0x18); if (L > sizeof pre - 1) L = sizeof pre - 1;
            memcpy(pre, st[14] + 0x18, L); pre[L] = 0; if (L >= 4 && !strcmp(pre + L - 4, "NONE")) pre[L - 4] = 0;
        }
        if (getenv("LTN_MCAMDIR")) {                             /* ToolPrefix(NULL) as Mastercam computes it (lt_tool_prefix): the machine's
                                                                    tool library folder, %MCAMDIR% = the writing install's shared folder */
            char e2[300]; if (!lt_tool_prefix(f->toollib[mcam_is_metric(f) == 1], getenv("LTN_MCAMDIR"), pre, sizeof pre, e2, sizeof e2)) {
                printf("op %d refused: %s\n", o->id, e2); bad++; free(sec); continue; } }
        static uint8_t rec[LT_BNCI_N][LT_BNCI_REC];
        static LstTool lt; lst_free(&lt);
        if (!lst_tool(f, o->raw, (uint32_t)o->raw_n, &lt) && !lt.have_cls) { printf("op %d MakeGeo refused: %s\n", o->id, lt.err); bad++; free(sec); continue; }
        if (!lt_bnci_records(lt.cls, sizeof lt.cls, lt.hld_trim, &cx, o->id, r8, pre, rec, err, sizeof err)) { printf("op %d refused: %s\n", o->id, err); bad++; free(sec); continue; }
        int same = 0; char msg[2000] = ""; size_t ml = 0;
        for (int k = 0; k < LT_BNCI_N; k++) {
            if (!st[k]) { ml += (size_t)snprintf(msg + ml, sizeof msg - ml, " %d:missing", codes[k]); continue; }
            size_t sz = nciw_bytes(codes[k]) - 2; if (sz > stn[k]) sz = stn[k];
            int d0 = -1, d1 = -1;
            int txt = codes[k] == 20001 || codes[k] == 20002 || codes[k] == 20103 || codes[k] == 20110 || codes[k] == 20112;
            if (txt) { size_t e = 0x18; while (e < sz && st[k][e]) e++; if (e < sz) sz = e + 1; }   /* the text and its NUL: after it, X8-era parts
                                                                    have the 0xfe fill of a debug _mbsnbcpy_s, 2017 zeros */
            for (size_t b = 0; b < sz; b++) { if (b >= 0x10 && b < 0x18) continue; if (rec[k][b] != st[k][b]) { if (d0 < 0) d0 = (int)b; d1 = (int)b; } }
            if (d0 < 0) { same++; continue; }
            if (ml < sizeof msg - 200) ml += (size_t)snprintf(msg + ml, sizeof msg - ml, " %d:+0x%x..0x%x", codes[k], d0, d1);
            if (getenv("LTN_V")) {                               /* the differing bytes, ours / stored */
                printf("  %d ours  ", codes[k]); for (int b = d0; b <= d1; b++) printf("%02x", rec[k][b]);
                printf("\n  %d store ", codes[k]); for (int b = d0; b <= d1; b++) printf("%02x", st[k][b]); printf("\n");
            }
        }
        printf("op %d code %d tool %d type %d r8 %d idn %d same %d/%d%s\n", o->id, o->opcode, slot, lt_tool_type(tl->body, tl->n), r8, tl->idn, same, LT_BNCI_N, msg);
        if (sof_mode) {                                          /* lsof-nci: the section start up to its first 1002 (nciw_lathe_sof) */
            NciwLathe L; memset(&L, 0, sizeof L); L.tool = &rec[0][0]; L.ntool = LT_BNCI_N; int nsi = 0;
            if (!lmisc_setup_stock_size(f, op, L.setup, &nsi, err, sizeof err)) { printf("  sof: setup stock size: %s\n", err); bad++; free(sec); continue; }
            L.mat = nciw_op_material(P, op);
            const uint8_t *s1002 = NULL, *s1011 = NULL, *s1012 = NULL; size_t end = 0;
            for (size_t off = 0; off + 2 <= sn;) { uint16_t sz = (uint16_t)(sec[off] | sec[off + 1] << 8); if (!sz || off + 2 + sz > sn) break;
                int16_t g; memcpy(&g, sec + off + 2, 2); if (g == 1011 && !s1011) s1011 = sec + off + 2; if (g == 1012 && !s1012) s1012 = sec + off + 2;
                off += 2u + sz; if (g == 1002) { s1002 = sec + off - sz; end = off; break; } }
            if (!s1002) { printf("  sof: no stored 1002\n"); bad++; free(sec); continue; }
            /* taken from the stored records (not decoded here): the 1002's first point (the first move) and home (get_lhome_pos_nci), the
               post text's misc values (InitToPostText of the part's post) */
            memcpy(L.first, s1002 + 0x58, 24); memcpy(L.home, s1002 + 0x70, 24);
            static CamOp gop; int have_gop = 0;
            if (sof_mode == 2) {                                 /* lsec-nci: the op computed here; the 1002's first point = its first tool point
                                                                    (UpdateToolChangeRapid 0x18020c600 / add_rapid_to_tool_change: XY_to_lathe of it) */
                char ge[200] = "";
                if (!cam_op_from_file(f, i, &gop, ge, sizeof ge) || !cam_generate(f, &gop)) { printf("  sec: not computed: %s\n", ge[0] ? ge : gop.error); bad++; free(sec); continue; }
                have_gop = 1;
                if (gop.nm < 1) { printf("  sec: no moves\n"); bad++; free(sec); continue; }
                L.first[0] = gop.m[0].p.y; L.first[1] = gop.m[0].arc ? -0.0 : 0.0; L.first[2] = gop.m[0].p.x;
                if (!lr_home_nci(f, mg ? mg : f->stock_grp, op, L.home, ge, sizeof ge)) { printf("  sec: home: %s\n", ge); bad++; free(sec); continue; }
                end = sn;                                        /* compare through the -3 */
            }
            if (s1011) memcpy(g_sof_r, s1011 + 0x18, 80); if (s1012) memcpy(g_sof_i, s1012 + 0x18, 40);
            if (getenv("LTN_PT")) { char pe[300] = "";
                if (!cli_post_misc(f, mg ? mg : f->stock_grp, I32cli(op + 4), pe, sizeof pe)) { printf("  sof: post text: %s\n", pe); bad++; free(sec); continue; } }
            L.misc_int = sof_misc_int; L.misc_real = sof_misc_real; if (have_gop && gop.lthr) L.thr = gop.lthr_rec; if (have_gop && gop.ldrl) L.drl_hz = &gop.ldrl_hz; if (have_gop) { L.prof = gop.lcan; L.nprof = gop.nlcan; }
            NciwOp no = { o->raw, (uint32_t)o->raw_n, NULL, 0, f, mcam_is_metric(f), (long)(sec[2 + 0x10] | sec[2 + 0x11] << 8 | sec[2 + 0x12] << 16 | (uint32_t)sec[2 + 0x13] << 24), NULL, 0 };
            NciwBuf b = { 0 }; NciwStats ns; memset(&ns, 0, sizeof ns);
            if (!nciw_lathe_sof(P, &no, &L, &b, &ns, err, sizeof err)) { printf("  sof: refused: %s\n", err); bad++; free(sec); continue; }
            double rf = 0;
            if (getenv("LTN_D")) {   /* the op's view ids and origins (op +0x6d2 / +0x720, tool plane +0x572 / +0x5c0), signed zeros shown */
                int16_t va, vb; memcpy(&va, op + 0x6d2, 2); memcpy(&vb, op + 0x572, 2); printf("    D op view %d tplane %d:", va, vb);
                for (uint32_t k = 0; k < 6; k++) { double v; memcpy(&v, op + (k < 3 ? 0x720 : 0x5c0 - 0x18) + 8 * k, 8); printf(" %s%g", v == 0 && signbit(v) ? "-" : "", v); }
                printf("\n");
                for (int vi = 0; vi < f->nfviews; vi++) if (f->fviews[vi].n == vb || f->fviews[vi].n == va) { printf("    D view %d:", f->fviews[vi].n);
                    for (int k = 0; k < 9; k++) { double v = f->fviews[vi].m[k]; printf(" %s%g", v == 0 && signbit(v) ? "-" : "", v); } printf("\n"); } }
            if (have_gop && !la_rapid_feedrate(f, mg ? mg : f->stock_grp, I32cli(op + 0x11bc), mcam_is_metric(f) == 1, 0, &rf, err, sizeof err)) { printf("  sec: RapidFeedrate: %s\n", err); bad++; free(sec); free(b.b); continue; }
            if (have_gop && err[0]) printf("  sec: note: %s\n", err);
            if (have_gop && !nciw_lathe_moves(P, &no, &L, gop.m, gop.nm, rf, &b, &ns, err, sizeof err)) { printf("  sec: refused: %s\n", err); bad++; free(sec); free(b.b); continue; }
            if (have_gop && getenv("LTN_APP")) {                 /* the section as the app's post writes it (lathe_nciw.c lnciw_section: every fact computed,
                                                                    the 20112 folder with LTN_MCAMDIR or Mastercam 2017's) */
                b.n = 0; memset(&ns, 0, sizeof ns);
                const char *md = getenv("LTN_MCAMDIR") ? getenv("LTN_MCAMDIR") : LNCIW_MCAMDIR_2017;
                if (!lnciw_section(f, P, &no, gop.m, gop.nm, &LNCIW_EXTRA(&gop), md, &b, &ns, err, sizeof err)) { printf("  sec: app refused: %s\n", err); bad++; free(sec); free(b.b); continue; }
                if (ns.note[0]) printf("  sec: app note: %s\n", ns.note);
            }
            size_t a = 0, q = 0; int nrec = 0, ndiff = 0; char kinds[600] = ""; size_t kl = 0;
            while (a + 2 <= b.n || q + 2 <= end) {
                int ha = a + 2 <= b.n, hb = q + 2 <= end;
                uint16_t la = ha ? (uint16_t)(b.b[a] | b.b[a + 1] << 8) : 0, lb = hb ? (uint16_t)(sec[q] | sec[q + 1] << 8) : 0;
                int16_t ga = 0, gb = 0; if (ha) memcpy(&ga, b.b + a + 2, 2); if (hb) memcpy(&gb, sec + q + 2, 2);
                int same2 = ha && hb && la == lb && ga == gb; int nd = 0; char bytes[400] = ""; size_t bl = 0;
                for (size_t k = 0; same2 && k < la; k++) {
                    if (k >= 0x10 && k < 0x18) continue;                 /* file position / size */
                    if (ga == -2 && k >= 0x24 && k < 0x28) continue;     /* sos +0x24 (op record +0x30) */
                    if (ga == -3 && k >= 0x1c && k < 0x20) continue;     /* eos +0x1c (_time32) */
                    if (b.b[a + 2 + k] != sec[q + 2 + k]) { nd++; if (bl < 380 && nd <= 16) bl += (size_t)snprintf(bytes + bl, sizeof bytes - bl, " +%zx %02x/%02x", k, b.b[a + 2 + k], sec[q + 2 + k]); }
                }
                if (nd || !same2) { ndiff++; if (kl < sizeof kinds - 40) kl += (size_t)snprintf(kinds + kl, sizeof kinds - kl, " %d%s", hb ? gb : ga, same2 ? "" : (ha && hb ? "(gcode/len)" : ha ? "(extra)" : "(missing)"));
                    if (getenv("LTN_V")) printf("    rec %d g %d/%d len %u/%u:%s\n", nrec + 1, ga, gb, la, lb, bytes); }
                if (getenv("LTN_G")) printf("    G %d stored %d ours %s%d\n", nrec + 1, hb ? gb : 0, ha ? "" : "-", ha ? ga : 0);   /* the record sequence */
                if (getenv("LTN_D") && hb && atoi(getenv("LTN_D")) == gb) {   /* the stored record's doubles from +0x18, signed zeros shown */
                    printf("    D %d g %d:", nrec + 1, gb);
                    for (uint32_t k = 0x18; k + 8 <= lb; k += 8) { double v; memcpy(&v, sec + q + 2 + k, 8); printf(" +%x=%s%g", k, v == 0 && signbit(v) ? "-" : "", v); }
                    printf("\n"); }
                if (getenv("LTN_X") && atoi(getenv("LTN_X")) == nrec + 1) {   /* record N's bytes, stored and ours */
                    printf("    X %d stored:", nrec + 1); for (size_t k = 0; hb && k < lb; k++) printf("%s%02x", k % 8 ? "" : " ", sec[q + 2 + k]);
                    printf("\n    X %d ours  :", nrec + 1); for (size_t k = 0; ha && k < la; k++) printf("%s%02x", k % 8 ? "" : " ", b.b[a + 2 + k]); printf("\n"); }
                if (getenv("LTN_F") && hb && gb >= 0 && gb <= 3) {      /* the stored move's flag word (and ours) */
                    int fo = gb <= 1 ? 0x40 : 0x58; uint16_t fs = (uint16_t)(sec[q + 2 + fo] | sec[q + 3 + fo] << 8), fa = 0;
                    if (ha && ga == gb) fa = (uint16_t)(b.b[a + 2 + fo] | b.b[a + 3 + fo] << 8);
                    double x, z; memcpy(&x, sec + q + 2 + 0x20, 8); memcpy(&z, sec + q + 2 + (gb <= 1 ? 0x30 : 0x28), 8);
                    printf("    F %d g %d stored %04x ours %04x  X %.4f Z %.4f", nrec + 1, gb, fs, fa, x, z);
                    if (ha && ga >= 0 && ga <= 3) { double xa, za; memcpy(&xa, b.b + a + 2 + 0x20, 8); memcpy(&za, b.b + a + 2 + (ga <= 1 ? 0x30 : 0x28), 8);
                        printf("  ours g %d X %.4f Z %.4f", ga, xa, za); }   /* our record at the same position */
                    printf("\n");
                }
                nrec++;
                if (ha) a += 2u + la;
                if (hb) q += 2u + lb;
            }
            printf("  %s: %d records, %d differ%s\n", have_gop ? "sec" : "sof", nrec, ndiff, kinds);
            if (ndiff) bad++;
            free(b.b);
            if (have_gop) { free(gop.m); gop.m = NULL; }   /* the moves (the rest as fileop leaves it: a test tool) */
        }
        if (same != LT_BNCI_N) bad++;
        free(sec);
    }
    printf("%s: %d ops, %d differ\n", sof_mode == 2 ? "lsec-nci" : sof_mode ? "lsof-nci" : "ltoolnci", nop, bad);
    if (P) nciw_part_free(P);
    return bad ? 1 : 0;
}

/* tprefs (ours, testing): the parsed TP references of every op - kind 4 as CamRefs (cam_refs_from_tp), kinds 6 / 7 /
   1 by their fields (formats/surface_selection.md 2.1). Returns the exit code. */
static int cmd_tprefs(McamFile *f) {
    for (int i = 0; i < f->nops; i++) {
        const Op *o = &f->ops[i];
        static CamRef rr[CAM_REF_MAX];
        char e[200] = "";
        int n = cam_refs_from_tp(f, o->id, rr, CAM_REF_MAX, e, sizeof e);
        if (n < 0) {
            printf("op %d %s\n", o->id, e);
            continue;
        }
        for (int k = 0; k < n; k++)
            printf("op %d code %d k4 cls %x fl %x link %d ent %d idx %d\n", o->id, o->opcode, rr[k].cls,
                   rr[k].flags, rr[k].link, rr[k].idn, rr[k].index);
        for (int k = 0; k < f->ntp; k++) {
            const TpRef *t = &f->tp[k];
            if (t->op_id != o->id)
                continue;
            if (t->kind == 6)
                printf("op %d code %d k6 role %d chain %d\n", o->id, o->opcode, t->role, t->chain);
            else if (t->kind == 7)
                printf("op %d code %d k7 chain %d index %d rev %d ent %d\n", o->id, o->opcode, t->chain, t->index, t->rev, t->ent);
            else if (t->kind == 1)
                printf("op %d code %d k1 ent %d xyz %.6f %.6f %.6f\n", o->id, o->opcode, t->ent, t->xyz[0], t->xyz[1], t->xyz[2]);
        }
    }
    return 0;
}

/* saveref ID[,ID..]|all OUT [--gen] [--tpdump DIR] (ours, testing; formats/surface_selection.md 6 "S6"): the stored
   3D ops with TP kind 4 records taken over as edited ops of their port type (parameters from their record, chains
   from their kind 6 / 7 records) and saved as OUT (mcam_save_part; "-" = only the records, mcam_op_records_tp).
   --gen: the references as a CamRef list (the writer's new records) instead of the records kept as stored;
   --newsolid: as --gen with every solid reference made a whole body picked here (link 0: a new SldToolPOp).
   --tpdump DIR: each op's TP / OP records as the save made them, DIR/op<ID>.tp / .op */

/* saveref: the port type of stored op O (0: none) - opcode 132 by its style (*ST_OUT, -1 for other opcodes), the
   others by opcode. */
static int saveref_port_type(const Op *o, int *st_out) {
    int st = o->opcode == 132 && o->raw_n > 0x16bc ? o->raw[0x16bc] : -1, type = 0;
    for (int t = 1; t < CAM_NTYPES && !type; t++) {
        if (t == CAM_OPTIROUGH ? (o->opcode == 132 && st == 1)
                               : cam_hst_style(t) >= 0 ? (o->opcode == 132 && st == cam_hst_style(t)) : 0)
            type = t;
    }
    static const int oc3[][2] = {
        { 5, CAM_SRPARALLEL }, { 7, CAM_SRPROJECT }, { 10, CAM_SRPOCKET }, { 11, CAM_SFPARALLEL },
        { 12, CAM_SFRADIAL }, { 13, CAM_SFPROJECT }, { 14, CAM_SFFLOW }, { 15, CAM_SFCONTOUR }, { 39, CAM_SFPENCIL },
        { 44, CAM_SRPLUNGE }, { 109, CAM_BLEND }, { 131, CAM_SRMPOCKET }
    };
    for (size_t k = 0; k < sizeof oc3 / sizeof oc3[0] && !type; k++)
        if (o->opcode == oc3[k][0])
            type = oc3[k][1];
    *st_out = st;
    return type;
}

/* saveref: OP's chains rebuilt from stored op O's TP records; returns the number of chains that could not be. */
static int saveref_chains(McamFile *f, const Op *o, CamOp *op) {
    /* chains: the kind 6 headers and their kind 7 members (roles 2 / 3) */
    int32_t *ids = malloc(sizeof(int32_t) * (size_t)(f->ntp + 1));
    int *rv = malloc(sizeof(int) * (size_t)(f->ntp + 1));
    int nid = 0, role = 0, lost = 0;
    for (int k = 0; k <= f->ntp; k++) {
        const TpRef *t = k < f->ntp ? &f->tp[k] : NULL;   /* NULL: past the last record */
        if (t && t->op_id != o->id)
            continue;
        if (!t || t->kind == 6) {                      /* a header (or the end): the chain before it is complete */
            if (nid) {
                Chain c;
                if (cam_chain_from_idns(f, ids, rv, nid, &c)) {
                    c.role = role;
                    op->chains = realloc(op->chains, sizeof(Chain) * (size_t)(op->nchains + 1));
                    op->chains[op->nchains++] = c;
                } else {
                    lost++;
                }
            }
            nid = 0;
            if (!t)
                break;
            role = t->role;
            continue;
        }
        if (t->kind == 7) {
            ids[nid] = t->ent;
            rv[nid++] = t->rev;
        }
    }
    free(ids);
    free(rv);
    return lost;
}

/* saveref: stored op F.ops[I] taken over as an edited op of its port type; NULL (with a message) when it cannot be.
   OUT: the save's file name ("-": the records only); GEN: --gen (1) / --newsolid (2). */
static CamOp *saveref_take_op(McamFile *f, int i, const char *out, int gen) {
    const Op *o = &f->ops[i];
    int st;
    int type = saveref_port_type(o, &st);
    if (!type) {
        printf("op %d code %d style %d: not a port type\n", o->id, o->opcode, st);
        return NULL;
    }
    CamOp *op = calloc(1, sizeof *op);
    cam_defaults_base(&op->p, type, f);
    int ti = cam_op_tool_index(f, i);
    if (ti >= 0)
        cam_params_from_tool(&op->p, &f->tools[ti]);
    cam_params_from_raw(f, o->raw, o->raw_n, type, op);
    op->p.type = type;
    op->p.file_op_id = o->id;
    {
        char why[200] = "";
        /* "-": the records only (2018 test copies: their plane ids are not read here) */
        if (!cam_planes_from_record_f(f, o->raw, o->raw_n, &op->p, why, sizeof why) && strcmp(out, "-")) {
            printf("op %d code %d: planes: %s\n", o->id, o->opcode, why);
            free(op);
            return NULL;
        }
    }
    snprintf(op->name, sizeof op->name, "%s", o->comment);   /* op +6, none = none (L-5) */
    int lost = saveref_chains(f, o, op);
    if (lost) {
        printf("op %d code %d: %d chain(s) not rebuilt here\n", o->id, o->opcode, lost);
        free(op->chains);
        free(op);
        return NULL;
    }
    if (gen) {
        char e[200] = "";
        op->nref = cam_refs_from_tp(f, o->id, op->ref, CAM_REF_MAX, e, sizeof e);
        if (op->nref < 0) {
            printf("op %d: %s\n", o->id, e);
            op->nref = 0;
        }
    }
    for (int q = 0; gen == 2 && q < op->nref; q++)
        if (op->ref[q].cls == TP_ECLS_SOLID)
            op->ref[q].link = 0;   /* --newsolid: as a whole body picked here (a new SldToolPOp) */
    printf("op %d code %d style %d: taken as %s, %d chain(s)%s\n", o->id, o->opcode, st, cam_type_label(type),
           op->nchains, gen ? ", references as a list" : "");
    return op;
}

/* saveref: see above. Returns the exit code. */
static int cmd_saveref(McamFile *f, int argc, char **argv) {
    int gen = 0;
    const char *dump = NULL;
    for (int i = 5; i < argc; i++) {
        if (!strcmp(argv[i], "--gen"))
            gen = 1;
        else if (!strcmp(argv[i], "--newsolid"))
            gen = 2;
        else if (!strcmp(argv[i], "--tpdump") && i + 1 < argc)
            dump = argv[++i];
    }
    CamOp **ops = calloc((size_t)f->nops + 1, sizeof *ops);
    int n = 0, rc = 0;
    for (int i = 0; i < f->nops; i++) {
        const Op *o = &f->ops[i];
        int want = !strcmp(argv[3], "all");            /* the op is in the ID list */
        for (const char *q = argv[3]; !want && *q; ) {
            if (atoi(q) == o->id)
                want = 1;
            q = next_list_item(q);
        }
        int nk4 = 0;                                   /* its kind 4 records */
        for (int k = 0; k < f->ntp; k++)
            if (f->tp[k].op_id == o->id && f->tp[k].kind == 4)
                nk4++;
        if (!want || !nk4 || !o->raw)
            continue;
        CamOp *op = saveref_take_op(f, i, argv[4], gen);
        if (op)
            ops[n++] = op;
    }
    /* the records (for "-" or --tpdump), then the save */
    char msg[2000] = "";
    int ok;
    uint8_t **rec = calloc((size_t)n + 1, sizeof *rec), **tl = calloc((size_t)n + 1, sizeof *tl),
            **tp = calloc((size_t)n + 1, sizeof *tp);
    uint32_t *recn = calloc((size_t)n + 1, sizeof *recn), *tln = calloc((size_t)n + 1, sizeof *tln),
             *tpn = calloc((size_t)n + 1, sizeof *tpn);
    if (!strcmp(argv[4], "-") || dump)
        ok = mcam_op_records_tp(argv[1], f, ops, n, rec, recn, tl, tln, tp, tpn, msg, sizeof msg);
    else
        ok = 1;
    for (int k = 0; dump && k < n; k++) {
        char path[1200];
        FILE *g;
        snprintf(path, sizeof path, "%s/op%d.tp", dump, ops[k]->p.file_op_id);
        if (tp[k] && (g = fopen(path, "wb"))) {
            fwrite(tp[k], 1, tpn[k], g);
            fclose(g);
        }
        snprintf(path, sizeof path, "%s/op%d.op", dump, ops[k]->p.file_op_id);
        if (rec[k] && (g = fopen(path, "wb"))) {
            fwrite(rec[k], 1, recn[k], g);
            fclose(g);
        }
    }
    for (int k = 0; k < n; k++) {
        free(rec[k]);
        free(tl[k]);
        free(tp[k]);
    }
    free(rec);
    free(tl);
    free(tp);
    free(recn);
    free(tln);
    free(tpn);
    if (msg[0])
        printf("records: %s\n", msg);
    if (strcmp(argv[4], "-")) {
        msg[0] = 0;
        ok = mcam_save_with_ops(argv[1], argv[4], f, ops, n, msg, sizeof msg);
        printf("%s\n", msg);
    }
    for (int k = 0; k < n; k++) {
        for (int c = 0; c < ops[k]->nchains; c++)
            cam_chain_free(&ops[k]->chains[c]);
        free(ops[k]->chains);
        free(ops[k]);
    }
    free(ops);
    if (!ok)
        rc = 1;
    return rc;
}

/* probe [--props]: ours (test tooling): the PROBE_DATA record (formats/probe.md 3.1, 14) - every Probe op's statement tree
   (prb_dump_op), --props with every property (names from the local PP_resResources_EN strings when present, prb_names_load),
   and whether the record rebuilds byte-identical from the tree. Returns the exit code (1: no record / not parsed / rebuild differs). */
static int cmd_probe(McamFile *f, int argc, char **argv) {
    int props = argc > 3 && !strcmp(argv[3], "--props");
    if (!f->probe_body) { printf("no PROBE_DATA record\n"); return 1; }
    if (props) prb_names_load(NULL);
    PrbArchive a; char err[256] = "";
    int rc = prb_archive_parse(f->probe_body, f->probe_n, &a, err, sizeof err);
    printf("PROBE_DATA record %d: %u bytes, %d ops, probe database %u bytes%s%s\n", f->probe_idn, f->probe_n, a.nops, a.ndb,
           rc ? ", parse: " : "", rc ? err : "");
    for (int i = 0; i < a.nops; i++) {
        const char *cm = "";
        for (int k = 0; k < f->nops; k++) if (f->ops[k].id == a.ops[i].op_id) cm = f->ops[k].comment;
        printf("op %d \"%s\"\n", a.ops[i].op_id, cm);
        prb_dump_op(stdout, &a.ops[i], props);
    }
    size_t n; uint8_t *b = prb_archive_build(&a, &n);
    int same = n == f->probe_n && !memcmp(b, f->probe_body, n);
    printf("rebuild from the tree: %s\n", same ? "identical" : "DIFFERS");
    free(b); prb_archive_free(&a);
    return rc || !same;
}

/* probe-edit OUT [--op ID ...] [--set OP:STMT:PROPHEX=VALUE ...]: ours (test tooling, formats/probe.md 15.3): the part's PROBE_DATA
   archive with property edits made as the Probing dialog port makes them (probe_data.c prb_prop_set, the same code as core_ui
   cui_probe.c pd_set_prop), written as the record body (prb_archive_build). --op keeps only those ops (as tools/probe_wine/make_input.py)
   so the Wine oracle runs on exactly this file. VALUE as typed in the dialog (a number, an enum value in decimal, "x;y;z", a string,
   a tolerance field "E:upper|lower|value=V"; probe.md 16.1). */
static int cmd_probe_edit(McamFile *f, int argc, char **argv) {
    if (!f->probe_body) { printf("FAILED: no PROBE_DATA record\n"); return 1; }
    PrbArchive a; char err[300];
    if (prb_archive_parse(f->probe_body, f->probe_n, &a, err, sizeof err)) { printf("FAILED: %s\n", err); return 1; }
    int keep[64], nkeep = 0, rc = 0, edited[64], nedited = 0;
    for (int i = 4; i < argc; i++) if (!strcmp(argv[i], "--op") && i + 1 < argc && nkeep < 64) keep[nkeep++] = atoi(argv[++i]);
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--set") || i + 1 >= argc) continue;
        char spec[512]; snprintf(spec, sizeof spec, "%s", argv[++i]);
        char *eq = strchr(spec, '='), *c1 = strchr(spec, ':'), *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
        if (!eq || !c1 || !c2 || c2 > eq) { printf("FAILED: bad --set %s\n", spec); rc = 1; continue; }
        *eq = *c1 = *c2 = 0;
        PrbStatement *s = prb_find_statement(&a, atoi(spec), c1 + 1);
        uint32_t pid = (uint32_t)strtoul(c2 + 1, NULL, 16); PrbProp *p = NULL;
        for (int k = 0; s && k < s->nprops; k++) if (s->props[k].id == pid) p = &s->props[k];
        if (!p) { printf("FAILED: op %s statement %s property %x not found\n", spec, c1 + 1, pid); rc = 1; continue; }
        if (prb_prop_set_unit(p, s->type, (int)s->unit_mode, eq + 1, err, sizeof err)) { printf("REFUSED: %s\n", err); rc = 1; continue; }
        printf("op %s %s %x = %s\n", spec, c1 + 1, pid, p->raw);
        int op_id = atoi(spec), seen = 0;
        for (int j = 0; j < nedited; j++) seen |= edited[j] == op_id;
        if (!seen && nedited < 64) edited[nedited++] = op_id;
    }
    for (int k = 0; k < a.nops; k++) {   /* Renishaw's load step on the edited ops (prb_op_renishaw_load, formats/probe.md 15.6) */
        int in = 0; for (int j = 0; j < nedited; j++) in |= a.ops[k].op_id == edited[j];
        if (in && prb_op_renishaw_load2(&a, &a.ops[k], err, sizeof err)) printf("load step: %s\n", err);
    }
    if (nkeep) {
        int w = 0;
        for (int k = 0; k < a.nops; k++) {
            int in = 0; for (int j = 0; j < nkeep; j++) in |= a.ops[k].op_id == keep[j];
            if (in) { PrbOp t = a.ops[w]; a.ops[w] = a.ops[k]; a.ops[k] = t; w++; }
        }
        PrbArchive drop = a; drop.ops = a.ops + w; drop.nops = a.nops - w; drop.db = NULL; drop.ndb = 0; drop.rest = NULL; drop.nrest = 0;
        for (int k = 0; k < drop.nops; k++) {   /* free the dropped ops (prb_archive_free frees a->ops itself: done per op here) */
            PrbOp *op = &drop.ops[k];
            for (int l = 0; l < op->nlines; l++) { free(op->lines[l].text); free(op->lines[l].plain); free(op->lines[l].tail); prb_statements_free(op->lines[l].top, op->lines[l].ntop); }
            free(op->lines); free(op->bytes);
        }
        a.nops = w;
    }
    size_t n; uint8_t *b = prb_archive_build(&a, &n);
    FILE *o = fopen(argv[3], "wb"); if (!o || fwrite(b, 1, n, o) != n) { printf("FAILED: write %s\n", argv[3]); rc = 1; }
    if (o) fclose(o);
    free(b); prb_archive_free(&a);
    return rc;
}

/* probe-nci ID|all [OUT] [--archive F]: ours (test tooling, formats/probe.md 15): the Probe op's NCI section as Mastercam's
   regeneration writes it (probe_regen_section: make_path + nciw_probe_section), compared with the op's stored section record by record
   (all bytes but the -3 record's _time32 +0x1c; the section is written at the stored section's file offset). OUT = the section
   (one op). --archive F = a PROBE_DATA archive in place of the part's (tools/probe_wine/make_input.py / an edited op). */
static int16_t pn_i16(const uint8_t *b, size_t o) { int16_t v; memcpy(&v, b + o, 2); return v; }
static int32_t pn_i32(const uint8_t *b, size_t o) { int32_t v; memcpy(&v, b + o, 4); return v; }
static int cmd_probe_nci(McamFile *f, const char *path, int argc, char **argv) {
    const char *outp = NULL, *arch = NULL; int all = !strcmp(argv[3], "all"), id = atoi(argv[3]);
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "--archive") && i + 1 < argc) arch = argv[++i];
        else outp = argv[i];
    }
    uint8_t *ab = NULL; size_t an = 0;
    if (arch) {
        FILE *a = fopen(arch, "rb"); if (!a) { printf("FAILED: %s\n", arch); return 1; }
        fseek(a, 0, SEEK_END); an = (size_t)ftell(a); fseek(a, 0, SEEK_SET); ab = malloc(an ? an : 1);
        if (fread(ab, 1, an, a) != an) an = 0; fclose(a);
    }
    NciwPart *P = nciw_part_load(path);
    int nbad = 0, nok = 0;
    for (int i = 0; i < f->nops; i++) {
        if (f->ops[i].opcode != 150 || (!all && f->ops[i].id != id)) continue;
        uint8_t *st = NULL; size_t sn = 0;
        int have = mcam_op_nci_section(f, i, &st, &sn);
        long base = have && sn >= 0x16 ? (long)pn_i32(st, 2 + 0x10) : 0;
        uint8_t *sec = NULL; size_t secn = 0; char err[300] = "";
        if (probe_regen_section(f, P, i, ab, an, base, &sec, &secn, err, sizeof err)) {
            printf("op %d: REFUSED: %s\n", f->ops[i].id, err); nbad++; free(st); continue;
        }
        if (outp && !all) { FILE *o = fopen(outp, "wb"); if (o) { fwrite(sec, 1, secn, o); fclose(o); } }
        /* record by record. Not compared: +0x10 (the record's file offset) beyond the offset the records ours adds shift it by, the
           time stamps (-2 +0x24, -3 +0x1c). Records ours writes and the stored section lacks are stepped over and counted: 1040 / 1041
           (make_path's no-path markers) and 20020 / 20021 (2017 writes them, the X8 / X9 writers did not: formats/nci_writer.md 6) */
        size_t a = 0, b = 0; int nrec = 0, ndiff = 0, nhid = 0, n2002x = 0, nmot = 0, nmotd = 0; char first[200] = "", kinds[400] = "";
        while (a + 2 <= secn || (have && b + 2 <= sn)) {
            int ha = a + 2 <= secn, hb = have && b + 2 <= sn;
            uint16_t la = ha ? (uint16_t)(sec[a] | sec[a + 1] << 8) : 0, lb = hb ? (uint16_t)(st[b] | st[b + 1] << 8) : 0;
            int ga = ha ? pn_i16(sec, a + 2) : 99999, gb = hb ? pn_i16(st, b + 2) : 99999;
            if (ha && ga != gb && (ga == 0x410 || ga == 0x411)) { nhid++; a += 2 + la; continue; }
            if (ha && ga != gb && (ga == 20020 || ga == 20021)) { n2002x++; a += 2 + la; continue; }
            int same = ha && hb && la == lb && ga == gb, nd = 0; char bytes[300] = ""; size_t bl = 0;
            for (size_t k = 0; same && k < la; k++) {
                if ((ga == -3 && k >= 0x1c && k < 0x20) || (ga == -2 && k >= 0x24 && k < 0x28)) continue;
                if (k >= 0x10 && k < 0x14) {
                    if (k == 0x10 && la >= 0x14 && (long)pn_i32(sec, a + 2 + 0x10) - (long)pn_i32(st, b + 2 + 0x10) != (long)a - (long)b) { nd++;
                        if (bl < 250) bl += (size_t)snprintf(bytes + bl, sizeof bytes - bl, " +10(offset)"); }
                    continue;
                }
                if (sec[a + 2 + k] != st[b + 2 + k]) { nd++; if (bl < 250 && nd <= 16) bl += (size_t)snprintf(bytes + bl, sizeof bytes - bl, " +%zx %02x/%02x", k, sec[a + 2 + k], st[b + 2 + k]); }
            }
            if (nd) same = 0;
            nrec++;
            if (ga == 0 || ga == 1) { nmot++; nmotd += !same; }
            if (!same) {
                ndiff++;
                if (!first[0]) snprintf(first, sizeof first, "record %d: ours %d (%u bytes), stored %d (%u bytes)", nrec, ha ? ga : 0, la, hb ? gb : 0, lb);
                char k1[16]; snprintf(k1, sizeof k1, " %d", hb ? gb : ga);
                if (strlen(kinds) + strlen(k1) < sizeof kinds - 1) strcat(kinds, k1);
                if (getenv("PNCI_V")) printf("  rec %d g %d/%d len %u/%u:%s\n", nrec, ga, gb, la, lb, bytes);
            }
            if (ha) a += 2 + la;
            if (hb) b += 2 + lb;
        }
        printf("op %d: %s, %d records, motion %d/%d equal%s%s%s%s", f->ops[i].id, !have ? "no stored section" : ndiff ? "DIFF" : "IDENTICAL", nrec,
               nmot - nmotd, nmot, nhid ? ", ours adds make_path's no-path 1040 / 1041" : "", n2002x ? ", ours adds 20020 / 20021" : "",
               ndiff ? ", differing records:" : "", kinds);
        printf("\n");
        if (ndiff || !have) nbad++; else nok++;
        free(sec); free(st);
    }
    nciw_part_free(P); free(ab);
    printf("probe-nci: %d identical, %d not\n", nok, nbad);
    return nbad ? 1 : 0;
}

/* lmisc-nci ID|all [OUT]: ours (test tooling, formats/lathe_part_handling.md 6.3 / 9): a lathe misc op's (214..219) or Mill-Turn misc op's
   (232 / 233 / 234 / 236) NCI section as lathe_misc.c regenerates it (lmisc_regen_section: the start records + the op's records), compared
   with the stored section record by record: every byte but the time stamps (-2 +0x24, -3 +0x1c) and +0x10 (the record's file offset:
   checked relative). The fields whose engine is NOT DECODED (922 +0x30, 923 +0x28 / +0x38) are the stored ones (counted: "stand-ins") */
static int cmd_lmisc_nci(McamFile *f, const char *path, int argc, char **argv) {
    const char *outp = argc > 4 ? argv[4] : NULL; int all = !strcmp(argv[3], "all"), id = atoi(argv[3]);
    NciwPart *P = nciw_part_load(path);
    int nbad = 0, nok = 0, nsi = 0;
    for (int i = 0; i < f->nops; i++) {
        int oc = f->ops[i].opcode;
        if ((!lmisc_is_lathe(oc) && !lmisc_is_mt(oc)) || (!all && f->ops[i].id != id)) continue;
        uint8_t *st = NULL; size_t sn = 0;
        int have = mcam_op_nci_section(f, i, &st, &sn);
        long base = have && sn >= 0x16 ? (long)pn_i32(st, 2 + 0x10) : 0;
        uint8_t *sec = NULL; size_t secn = 0; char err[400] = ""; int si = 0;
        if (!lmisc_regen_section(f, P, i, base, &sec, &secn, &si, err, sizeof err)) {
            printf("op %d (%s): REFUSED: %s\n", f->ops[i].id, lmisc_name(oc), err); nbad++; free(st); continue; }
        nsi += si;
        if (outp && !all) { FILE *o = fopen(outp, "wb"); if (o) { fwrite(sec, 1, secn, o); fclose(o); } }
        size_t a = 0, b = 0; int nrec = 0, ndiff = 0; char kinds[300] = "";
        while (a + 2 <= secn || (have && b + 2 <= sn)) {
            int ha = a + 2 <= secn, hb = have && b + 2 <= sn;
            uint16_t la = ha ? (uint16_t)(sec[a] | sec[a + 1] << 8) : 0, lb = hb ? (uint16_t)(st[b] | st[b + 1] << 8) : 0;
            int ga = ha ? pn_i16(sec, a + 2) : 99999, gb = hb ? pn_i16(st, b + 2) : 99999;
            int same = ha && hb && la == lb && ga == gb; char bytes[300] = ""; size_t bl = 0; int nd = 0;
            for (size_t k = 0; same && k < la; k++) {
                if ((ga == -3 && k >= 0x1c && k < 0x20) || (ga == -2 && k >= 0x24 && k < 0x28)) continue;
                if (k >= 0x10 && k < 0x14) {
                    if (k == 0x10 && (long)pn_i32(sec, a + 2 + 0x10) - (long)pn_i32(st, b + 2 + 0x10) != (long)a - (long)b) nd++;
                    continue;
                }
                if (sec[a + 2 + k] != st[b + 2 + k]) { nd++; if (bl < 250 && nd <= 12) bl += (size_t)snprintf(bytes + bl, sizeof bytes - bl, " +%zx %02x/%02x", k, sec[a + 2 + k], st[b + 2 + k]); }
            }
            if (nd) same = 0;
            nrec++;
            if (!same) {
                ndiff++;
                char k1[24]; snprintf(k1, sizeof k1, " %d", hb ? gb : ga);
                if (strlen(kinds) + strlen(k1) < sizeof kinds - 1) strcat(kinds, k1);
                if (getenv("LMNCI_V")) printf("  rec %d g %d/%d len %u/%u:%s\n", nrec, ga, gb, la, lb, bytes);
            }
            if (ha) a += 2 + la;
            if (hb) b += 2 + lb;
        }
        printf("op %d (%s): %s, %d records%s%s", f->ops[i].id, lmisc_name(oc), !have ? "no stored section" : ndiff ? "DIFF" : "IDENTICAL", nrec,
               ndiff ? ", differing records:" : "", kinds);
        if (si) printf(", %d stand-in field%s (NOT DECODED engine)", si, si == 1 ? "" : "s");
        printf("\n");
        if (ndiff || !have) nbad++; else nok++;
        free(sec); free(st);
    }
    nciw_part_free(P);
    printf("lmisc-nci: %d identical, %d not, %d stand-in fields\n", nok, nbad, nsi);
    return nbad ? 1 : 0;
}

/* list [--ids]: the part's chains (index, entities, z, box, area). Returns the exit code. */
static int cmd_list(McamFile *f, int argc, char **argv) {
    for (int i = 0; i < nch; i++) {
        double *xy, z;
        int n = cam_chain_polyline(f, &chains[i], 0.01, &xy, &z);
        double lo[2] = { 1e300, 1e300 }, hi[2] = { -1e300, -1e300 }, a = 0;   /* box, twice the signed area */
        for (int k = 0; k < n; k++) {
            grow_box(lo, hi, &xy[2 * k]);
            int q = (k + 1) % n;
            a += xy[2 * k] * xy[2 * q + 1] - xy[2 * q] * xy[2 * k + 1];
        }
        printf("chain %3d: %3d entities %-6s z=%.3f  box %.2f..%.2f x %.2f..%.2f  area %.2f", i, chains[i].n,
               chains[i].closed ? "closed" : "open", z, lo[0], hi[0], lo[1], hi[1],
               chains[i].closed ? fabs(a) / 2 : 0);
        /* ours (test tooling): the chain as an ids: spec (chain_from_ids: f / r = as chained here, the chain's
           direction = its signed area: + CCW) */
        if (argc > 3 && !strcmp(argv[3], "--ids")) {
            printf("  %s  ids:", chains[i].closed ? (a > 0 ? "ccw" : "cw") : "");
            for (int k = 0; k < chains[i].n; k++)
                printf("%s%d%c", k ? "," : "", f->ents[chains[i].ent[k]].idn, chains[i].rev[k] ? 'r' : 'f');
        }
        printf("\n");
        free(xy);
    }
    return 0;
}

/* ents: ours (test tooling): every entity - id (ent idn, as ids: specs take), type, geometry (line a -> b; arc
   centre, radius, start angle, sweep in deg, its ends), and the `list` chain it is in (-1 = none). Returns the exit
   code. */
static int cmd_ents(McamFile *f) {
    int *inch = malloc(sizeof(int) * (size_t)(f->nents + 1));   /* entity -> its chain */
    for (int i = 0; i < f->nents; i++)
        inch[i] = -1;
    for (int c = 0; c < nch; c++)
        for (int k = 0; k < chains[c].n; k++)
            inch[chains[c].ent[k]] = c;
    for (int i = 0; i < f->nents; i++) {
        const Ent *e = &f->ents[i];
        if (!e->type)
            continue;
        printf("ent %6d chain %3d ", e->idn, inch[i]);
        if (e->type == E_LINE)
            printf("line  %.4f %.4f %.4f -> %.4f %.4f %.4f\n", e->a.x, e->a.y, e->a.z, e->b.x, e->b.y, e->b.z);
        else if (e->type == E_ARC)
            printf("arc   c %.4f %.4f %.4f r %.4f start %.3f sweep %.3f  %.4f %.4f -> %.4f %.4f%s\n",
                   e->c.x, e->c.y, e->c.z, e->r, e->a0 * 180 / M_PI, e->sw * 180 / M_PI,
                   e->a.x, e->a.y, e->b.x, e->b.y,
                   e->vw ? " (not an XY arc)" : "");
        else if (e->type == E_POINT)
            printf("point %.4f %.4f %.4f\n", e->a.x, e->a.y, e->a.z);
        else if (e->type == E_SPLINE)
            printf("spline %.4f %.4f %.4f -> %.4f %.4f %.4f\n", e->a.x, e->a.y, e->a.z, e->b.x, e->b.y, e->b.z);
        else
            printf("type 0x%x\n", e->type);
    }
    free(inch);
    return 0;
}

/* ------------------------------------------------------------------------------ an operation made on chains */

/* what an operation run's options ask for besides the op's own fields */
typedef struct {
    const char *nc, *svg, *moves_out, *chains_out;   /* output files */
    const char *mcam_out;
    int top_set;            /* --top (or --set top_z=) given */
    int side_svg;           /* --side-svg: the SVG in side view (x, z * 5) */
    int do_verify;
    /* ours (test tooling): --comp / --comp-type / --chain-dir / --tab-* */
    int cli_comp_dir, cli_comp_off, cli_chain_dir, cli_tab_on;
} OpCli;

/* --tool N: the part's tool number N into P; 0 when the part has none. */
static int use_part_tool(McamFile *f, CamParams *p, int n) {
    for (int k = 0; k < f->ntools; k++)
        if (f->tools[k].num == n) {
            cam_params_from_tool(p, &f->tools[k]);
            if (f->tools[k].retract > 0)
                p->mc_rrate = f->tools[k].retract;
            return 1;
        }
    return 0;
}

/* --lib LIB --libtool WANT: a library tool (the first whose name contains WANT, else WANT as an index) into P, added
   to the part's tools; 0 (with a message) when there is none. */
static int use_library_tool(McamFile *f, CamParams *p, const char *lib, const char *want) {
    ToolLib L;
    char err[256];
    if (!toollib_load(lib, &L, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        return 0;
    }
    int k = -1;
    for (int j = 0; j < L.n && k < 0; j++)
        if (strstr(L.t[j].name, want))
            k = j;
    if (k < 0 && want[0] >= '0' && want[0] <= '9')
        k = atoi(want);
    if (k < 0 || k >= L.n) {
        fprintf(stderr, "no tool '%s' in %s\n", want, lib);
        return 0;
    }
    Tool *t = &L.t[k];
    cam_params_from_tool(p, t);
    if (t->retract > 0)
        p->mc_rrate = t->retract;   /* GetFeedsAndSpeedsFromTool (cam_fileop.c cam_defaults_from_file) */
    /* the library tool keeps its number (a part may hold two tools of one number in different slots: a tool is
       its slot + number, cam_fileop.c op_tool / NAKTO-BRAKE-BRACKET's two T2). regen-consistency 2026-11-19: it
       gets a slot of its own (op_tool_info +0x264 = record 0x5ac, CamParams.tool_slot) - with none, the save
       took the part's first tool of that number (mcam_saveops.c: mcam_tool) and the saved op regenerated with
       another tool. The save gives the new tool its part slot (TpToolList::OpenSlot, mcam_saveops.c open_slot);
       here only one no part tool holds */
    if (f->ntools < 256) {
        int s = 0;
        for (int j = 0; j < f->ntools; j++)
            if (f->tools[j].slot > s)
                s = f->tools[j].slot;
        tool_copy(&f->tools[f->ntools], t);
        f->tools[f->ntools++].slot = s + 1;
        p->tool_slot = s + 1;
    }
    printf("library tool: T%d %s D%.3f %s S%d F%.0f\n", t->num, tool_type_name(t->type), t->dia, t->name,
           t->rpm, t->feed);
    toollib_free(&L);
    return 1;
}

/* --holes: x,y,d;x,y,d;... holes in this order (after any from chains) */
static void parse_holes(CamOp *op, const char *spec) {
    static char hb[8192];
    snprintf(hb, sizeof hb, "%s", spec);
    for (char *sv = NULL, *t = strtok_r(hb, ";", &sv); t; t = strtok_r(NULL, ";", &sv)) {
        double x, y, dd;
        if (sscanf(t, "%lf,%lf,%lf", &x, &y, &dd) != 3)
            continue;
        add_hole(op, x, y, dd);
    }
}

/* --tabpts: x,y;x,y;... tab centres. Ours (test tooling, user decision CLI-2 2026-11-19): they make the op's tabs
   Manual - the decoded record field 0x1381 = 0 (cam_tab_mirror -> tab_auto; Automatic would make the tabs again and
   drop these, cam2d.c gen_contour); --tab-auto after it wins */
static void parse_tab_points(CamParams *p, const char *spec) {
    char buf[2048];
    snprintf(buf, sizeof buf, "%s", spec);
    p->ntab_xy = 0;
    cli_rec_set(p, REC_TAB_AUTO, 'b', 0);
    for (char *sv = NULL, *t = strtok_r(buf, ";", &sv); t && p->ntab_xy < CAM_TAB_MAX; t = strtok_r(NULL, ";", &sv))
        if (sscanf(t, "%lf,%lf", &p->tab_xy[2 * p->ntab_xy], &p->tab_xy[2 * p->ntab_xy + 1]) == 2)
            p->ntab_xy++;
}

/* Reads the options (argv[4..]) of an operation run into OP and CLI; 0 (with a message) on a bad option. */
static int op_parse_options(McamFile *f, CamOp *op, OpCli *cli, int argc, char **argv) {
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "--dia")) {
            op->p.tool_dia = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--depth")) {
            op->p.final_z = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--top")) {
            op->p.top_z = atof(argv[++i]);
            cli->top_set = 1;
        } else if (!strcmp(argv[i], "--step")) {
            op->p.stepdown = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--stepover")) {
            op->p.stepover_pct = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--side")) {
            const char *s = argv[++i];
            op->p.side = !strcmp(s, "in") ? SIDE_INSIDE : !strcmp(s, "on") ? SIDE_ON : SIDE_OUTSIDE;
        } else if (!strcmp(argv[i], "--tabs")) {
            op->p.tabs = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--finish")) {
            op->p.finish_n = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--lead")) {
            op->p.lead_r = atof(argv[++i]);
            cli_lead_in = 1;
        } else if (!strcmp(argv[i], "--stock")) {
            op->p.stock_xy = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--noarcs")) {
            op->p.arcs = 0;
        } else if (!strcmp(argv[i], "--side-svg")) {
            cli->side_svg = 1;
        } else if (!strcmp(argv[i], "--tool")) {       /* a tool of the part, by its number */
            int n = atoi(argv[++i]);
            if (!use_part_tool(f, &op->p, n)) {
                fprintf(stderr, "no tool T%d in the part\n", n);
                return 0;
            }
        } else if (!strcmp(argv[i], "--lib") && i + 2 < argc && !strcmp(argv[i + 2], "--libtool") && i + 3 < argc) {
            if (!use_library_tool(f, &op->p, argv[i + 1], argv[i + 3]))
                return 0;
            i += 3;
        } else if (!strcmp(argv[i], "--holes")) {
            parse_holes(op, argv[++i]);
        } else if (!strcmp(argv[i], "--tabpts")) {
            parse_tab_points(&op->p, argv[++i]);
        }
        /* ours (test tooling, cli-opts 2026-11-19): Compensation direction / type and the chain direction, as
           Mastercam's record and chaining: --comp = record 0x5d2 (0 left, 1 right of the chain's direction; a stored
           contour with chain directions reads as side 1 / 2 + side_rel, cam_fileop.c params_from_record; slot / helix /
           circle read it as mc_comp_right); --comp-type = 0x5d0 (0 Computer, 1 Control, 2 Wear, 3 Reverse wear, 4 Off:
           a contour with 4 is SIDE_ON, params_from_record); --chain-dir = every closed chain turned CW / CCW as
           FUN_1801e8660 turns a chain to config 6001 (cam_chain_set_dir) */
        else if (!strcmp(argv[i], "--comp") && i + 1 < argc) {
            int right = !strcmp(argv[++i], "right");
            if (!right && strcmp(argv[i], "left")) {
                fprintf(stderr, "--comp left|right\n");
                return 0;
            }
            cli_rec_set(&op->p, REC_COMP_DIR, 'b', right);
            cli->cli_comp_dir = 1;
        } else if (!strcmp(argv[i], "--comp-type") && i + 1 < argc) {
            static const char *ct[] = { "computer", "control", "wear", "reverse", "off" };
            int k = -1;
            for (int j = 0; j < 5; j++)
                if (!strcmp(argv[i + 1], ct[j]))
                    k = j;
            if (k < 0) {
                fprintf(stderr, "--comp-type computer|control|wear|reverse|off\n");
                return 0;
            }
            i++;
            cli_rec_set(&op->p, REC_COMP_TYPE, 's', k);
            cli->cli_comp_off = k == COMP_TYPE_OFF ? 1 : -1;
        } else if (!strcmp(argv[i], "--chain-dir") && i + 1 < argc) {
            i++;
            cli->cli_chain_dir = !strcmp(argv[i], "ccw") ? 1 : !strcmp(argv[i], "cw") ? 0 : -1;
            if (cli->cli_chain_dir < 0) {
                fprintf(stderr, "--chain-dir cw|ccw\n");
                return 0;
            }
        }
        /* ours (test tooling, cli-opts 2026-11-19): the Tabs page 2834 as record fields (cam_fileop.c
           params_from_record / cam_tab_mirror; cam2d.c gen_contour, ct_auto_tabs, cut_path). Any of them turns tabs on
           (0x1380; tabs = the number 0x1382, at least 1, as params_from_record). --tab-auto / --tab-manual 0x1381
           (Manual: the --tabpts centres); --tab-num N = 0x1440 0 (by number) + 0x1382 N; --tab-maxdist D = 0x1440 1 +
           0x1448 D; --tab-width 0x1388, --tab-height (thickness) 0x1390; --tab-full / --tab-partial 0x1398; --tab-ramp
           DEG = 0x139c Ramp (1) + 0x13b0 angle (rad); --tab-vertical = 0x139c 0 */
        else if (!strcmp(argv[i], "--tab-auto")) {
            cli_rec_set(&op->p, REC_TAB_AUTO, 'b', 1);
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-manual")) {
            cli_rec_set(&op->p, REC_TAB_AUTO, 'b', 0);
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-num") && i + 1 < argc) {
            cli_rec_set(&op->p, REC_TAB_BY, 'b', 0);
            cli_rec_set(&op->p, REC_TAB_NUM, 's', atoi(argv[++i]));
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-maxdist") && i + 1 < argc) {
            cli_rec_set(&op->p, REC_TAB_BY, 'b', 1);
            cli_rec_set(&op->p, REC_TAB_MAXDIST, 'd', atof(argv[++i]));
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-width") && i + 1 < argc) {
            op->p.tab_w = atof(argv[++i]);
            cli_rec_set(&op->p, REC_TAB_WIDTH, 'd', op->p.tab_w);
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-height") && i + 1 < argc) {
            op->p.tab_h = atof(argv[++i]);
            cli_rec_set(&op->p, REC_TAB_HEIGHT, 'd', op->p.tab_h);
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-full") || !strcmp(argv[i], "--tab-partial")) {
            cli_rec_set(&op->p, REC_TAB_FULL, 'b', !strcmp(argv[i], "--tab-full"));
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-ramp") && i + 1 < argc) {
            cli_rec_set(&op->p, REC_TAB_RAMP, 's', 1);
            cli_rec_set(&op->p, REC_TAB_RAMP_ANGLE, 'd', atof(argv[++i]) * M_PI / 180);
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tab-vertical")) {
            cli_rec_set(&op->p, REC_TAB_RAMP, 's', 0);
            cli->cli_tab_on = 1;
        } else if (!strcmp(argv[i], "--tipcomp")) {
            op->p.tip_comp = 1;
        } else if (!strcmp(argv[i], "--chamfer")) {
            op->p.contour_type = 1;
            op->p.chamfer_w = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--chamfer-tip")) {
            op->p.chamfer_tip = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--chamfer-depth")) {   /* record 0x1298: the ball / bull chamfer's Depth */
            op->p.chamfer_dep = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--engrave")) {
            op->p.contour_type = 2;
        } else if (!strcmp(argv[i], "--pitch")) {
            op->p.thread_pitch = atof(argv[++i]);
            op->p.helix_pitch = op->p.thread_pitch;
        } else if (!strcmp(argv[i], "--major")) {
            op->p.thread_major = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--external")) {
            op->p.thread_internal = 0;
        } else if (!strcmp(argv[i], "--lh")) {
            op->p.thread_rh = 0;
        } else if (!strcmp(argv[i], "--passes")) {
            op->p.thread_passes = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--single")) {
            op->p.thread_full = 0;
        } else if (!strcmp(argv[i], "--outside")) {
            op->p.dyn_outside = 1;
        } else if (!strcmp(argv[i], "--wall")) {
            op->p.wall_stock = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--width")) {
            op->p.slot_width = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--minrad")) {
            op->p.min_rad_pct = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--oneway")) {
            op->p.face_style = 1;
        } else if (!strcmp(argv[i], "--angle")) {
            op->p.face_angle = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--box")) {
            for (int k = 0; k < 4; k++)
                op->p.box[k] = atof(argv[++i]);
            op->p.use_box = 1;
        } else if (!strcmp(argv[i], "--coolant")) {
            op->p.coolant = 1;
        } else if (!strcmp(argv[i], "--verify")) {
            cli->do_verify = 1;
        } else if (!strcmp(argv[i], "--mcam")) {
            cli->mcam_out = argv[++i];
        } else if (!strcmp(argv[i], "--nc")) {
            cli->nc = argv[++i];
        } else if (!strcmp(argv[i], "--svg")) {
            cli->svg = argv[++i];
        } else if (!strcmp(argv[i], "--moves")) {
            cli->moves_out = argv[++i];
        } else if (!strcmp(argv[i], "--chains-out")) {
            cli->chains_out = argv[++i];   /* ours (testing, tools/tests/hst_check.py): chain polylines */
        } else if (!strcmp(argv[i], "--set")) {
            if (strstr(argv[i + 1], "top_z="))
                cli->top_set = 1;
            set_params(&op->p, argv[++i]);
        } else if (!strcmp(argv[i], "--rec")) {
            cli_rec_patch(&op->p, argv[++i]);
        } else if (!strcmp(argv[i], "--solid") && op->nref < CAM_REF_MAX) {   /* 3drough: a drive solid (1-based) */
            CamRef *r = &op->ref[op->nref++];
            memset(r, 0, sizeof *r);
            r->cls = TP_ECLS_SOLID;
            r->index = atoi(argv[++i]) - 1;
            if (r->index >= 0 && r->index < f->nsolids)
                r->idn = f->solids[r->index].idn;
        } else if (!strcmp(argv[i], "--surf") && op->nref < CAM_REF_MAX) {
            /* a drive surface (1-based, F.surfs order) */
            CamRef *r = &op->ref[op->nref++];
            memset(r, 0, sizeof *r);
            r->cls = TP_ECLS_SURF;
            r->index = atoi(argv[++i]) - 1;
            if (r->index >= 0 && r->index < f->nsurfs)
                r->idn = f->surfs[r->index].idn;
        } else if (!strcmp(argv[i], "--stl")) {
            cam3d_set_stl(argv[++i]);   /* 3drough (ours, testing): an STL drive model */
        } else if (!strcmp(argv[i], "--lathe-defaults")) {
            /* lface (ours, testing): the lathe .mcam-defaults a new lathe op takes its record from */
            cam_lathe_defaults_set(argv[++i]);
        }
    }
    return 1;
}

/* The record fields the options set: the patches applied, tabs on, the contour's compensation side. */
static void op_apply_record_options(CamOp *op, int type, const OpCli *cli) {
    if (op->p.nrpatch)
        cam_params_from_patches(&op->p);
    /* Tabs on 0x1380 (params_from_record: tabs = max(1, the number 0x1382)) */
    if (cli->cli_tab_on) {
        cli_rec_set(&op->p, REC_TAB_ON, 'b', 1);
        if (op->p.tabs <= 0)
            op->p.tabs = op->p.tab_n > 0 ? op->p.tab_n : 1;
        if (!op->p.tab_rec)
            fprintf(stderr, "warning: no default operation record - the --tab-* fields are not read by this op\n");
    }
    if (type == CAM_CONTOUR && cli->cli_comp_off > 0) {
        op->p.side = SIDE_ON;   /* 0x5d0 = 4 (params_from_record: off -> SIDE_ON) */
        op->p.side_rel = 1;     /* 0x5d2 (--comp) against each chain's direction, as params_from_record's known-direction branch: the 2D
                                   chamfer still offsets to that side under Off (cam2d.c gen_contour cham_off) and the save keeps 0x5d2 */
    } else if (type == CAM_CONTOUR && (cli->cli_comp_dir || cli->cli_comp_off < 0)) {
        /* 0x5d2 (ct_off_right, after the patches) against each chain's direction: params_from_record's known-direction
           branch */
        if (op->p.side == SIDE_ON && cli->cli_comp_off == 0) {
            fprintf(stderr, "note: --comp with compensation Off (0x5d0 = 4): kept off\n");
        } else {
            op->p.side = op->p.ct_off_right ? 2 : 1;
            op->p.side_rel = 1;
        }
    }
}

/* The op's chains from LIST (ids:... specs, or chain indexes of `list`), and for the hole ops their holes; then the
   --chain-dir and the top of stock (the first chain's z) unless given. LIST is consumed. */
static void op_add_chains(McamFile *f, CamOp *op, int type, char *list, const OpCli *cli) {
    op->chains = calloc(MAX_OP_CHAINS, sizeof(Chain));
    /* ids:1,7,34/20 - chains as entity ids in the operation's order */
    if (!strncmp(list, "ids:", 4)) {
        for (char *sv = NULL, *c = strtok_r(list + 4, "/", &sv); c && op->nchains < MAX_OP_CHAINS;
             c = strtok_r(NULL, "/", &sv)) {
            int avoid = !strncmp(c, "a:", 2);
            if (avoid)
                c += 2;   /* a:ids - an avoidance region (Dynamic family) */
            Chain ch;
            if (chain_from_ids(f, c, &ch)) {
                ch.avoid = avoid;
                ch.role = avoid ? 4 : 0;
                op->chains[op->nchains++] = ch;
            }
            if (cam_type_uses_holes(type))             /* holes: its arcs' centres and points */
                for (int e = 0; e < ch.n; e++) {
                    const Ent *en = &f->ents[ch.ent[e]];
                    if (en->type == E_ARC || en->type == E_POINT)
                        add_hole(op, en->type == E_ARC ? en->c.x : en->a.x, en->type == E_ARC ? en->c.y : en->a.y,
                                 en->type == E_ARC ? 2 * en->r : 0);
                }
        }
        list[0] = 0;
    }
    for (char *t = strtok(list, ","); t; t = strtok(NULL, ",")) {   /* chain indexes of `list` */
        int k = atoi(t);
        if (k < 0 || k >= nch)
            continue;
        op->chains[op->nchains++] = chains[k];
        if (cam_type_uses_holes(type)) {   /* holes: centres (and diameters) of circles in the chain */
            for (int e = 0; e < chains[k].n; e++) {
                const Ent *en = &f->ents[chains[k].ent[e]];
                if (en->type == E_ARC && fabs(fabs(en->sw) - 2 * M_PI) < 1e-6)
                    add_hole(op, en->c.x, en->c.y, 2 * en->r);
            }
        }
    }
    if (cli->cli_chain_dir >= 0)                       /* --chain-dir: FUN_1801e8660 (closed chains only) */
        for (int c = 0; c < op->nchains; c++)
            cam_chain_set_dir(f, &op->chains[c], cli->cli_chain_dir);
    if (!cli->top_set && op->nchains) {                /* top of stock: the first chain's z */
        double *xy, z;
        cam_chain_polyline(f, &op->chains[0], 0.01, &xy, &z);
        free(xy);
        op->p.top_z = z;
    }
}

/* The record rules a saved op is regenerated with, applied to the op as cut here (below); 0 (with a message) when
   --engrave contradicts --comp-type. */
static int op_record_rules(CamOp *op, int type, const OpCli *cli) {
    /* regen-consistency 2026-11-19: depth cuts on (record 0x868) as the save writes it for a contour / pocket - more
       than one cut at the max rough step (mcam_saveops.c op_fields_to_record) - so the rules that read 0x868 (cam2d.c
       gen_contour: keep tool down between depths op +0x829, warning 0x93b's rough / finish counts) act on the op as cut
       as on the saved op */
    if ((type == CAM_CONTOUR || type == CAM_POCKET) && op->p.stepdown > 1e-6 && !op->p.mc_depth_on)
        op->p.mc_depth_on = (int)ceil((op->p.top_z - op->p.final_z) / op->p.stepdown - 1e-9) > 1;
    /* regen-consistency 2026-11-19: --finish N on a contour = Multi Passes on (record 0x8a8) with rough 1 (0x8aa) and N
       finish passes (0x8b8) at the finish spacing (0x8c0), as the save writes it (mcam_saveops.c op_fields_to_record);
       the pass rules then read the default op's own Multi Passes fields (rough spacing 0x8b0, finish at every depth
       0x1230: cam2d.c gen_contour, decomp/mcmill_ctour.c l.1506-1700) as the saved op does */
    if (type == CAM_CONTOUR && op->p.ct_mp_rec && op->p.finish_n > 0 && !op->p.mc_mp_on) {
        op->p.mc_mp_on = 1;
        op->p.mc_mp_nr = 1;
        op->p.mc_mp_nf = op->p.finish_n;
        op->p.mc_mp_fs = op->p.finish_step;
    }
    /* --engrave (or --set contour_type=2): not a Mastercam Contour mode - the contour type combo (record S16 0x1308) is
       0 2D, 1 3D, 2 2D chamfer, 3 3D chamfer, 4 Ramp, 5 Remachining, 6 Oscillate (cam_fileop.c params_from_record;
       formats/audit_2026-10-26_coreui.md 1.7: "Engrave" was ours, Mastercam's Engrave is engrave.dll opcode 416 =
       CAM_ENGRAVE). It made a 2D contour with the tool on the chain and no leads (cam2d.c gen_contour) while the save
       wrote 0x8f0 from lead_on, i.e. the default op's Lead In/Out (on in Mill_MM.mcam-defaults): the saved op
       regenerated with ~R10 arcs. regen-consistency 2026-11-19: it is now that 2D contour in the record's own terms -
       Compensation Off (0x5d0 = 4, params_from_record -> SIDE_ON) and Lead In/Out off (0x8f0 = 0, LEADS -> lead_on;
       after --lead) - which the save writes and every regeneration reads (tools/tests/regen_consistency.py) */
    if (type == CAM_CONTOUR && op->p.contour_type == 2) {
        if (cli->cli_comp_off < 0) {
            fprintf(stderr, "--engrave is Compensation Off (0x5d0 = 4): --comp-type %s contradicts it\n",
                    "computer|control|wear|reverse");
            return 0;
        }
        cam_contour_engrave_compat(&op->p);
    }
    return 1;
}

/* --svg: the op as an SVG picture - top view (SIDE_SVG: side view, x, z * 5): chains black, moves coloured. */
static void write_svg(McamFile *f, const CamOp *op, const char *svg, int side_svg) {
    double lo[2] = { 1e300, 1e300 }, hi[2] = { -1e300, -1e300 };
    for (int i = 0; i < op->nm; i++) {
        double v[2] = { op->m[i].p.x, side_svg ? op->m[i].p.z * 5 : op->m[i].p.y };
        grow_box(lo, hi, v);
    }
    for (int c = 0; c < op->nchains && !side_svg; c++) {
        double *xy, z;
        int n = cam_chain_polyline(f, &op->chains[c], 0.01, &xy, &z);
        for (int k = 0; k < n; k++)
            grow_box(lo, hi, &xy[2 * k]);
        free(xy);
    }
    /* scale (800 px across, 90 %) and origin (5 % margin) */
    double s = 800 / fmax(hi[0] - lo[0], hi[1] - lo[1]) * 0.9;
    double ox = lo[0] - (hi[0] - lo[0]) * 0.05, oy = hi[1] + (hi[1] - lo[1]) * 0.05;
    FILE *o = fopen(svg, "w");
    fprintf(o, "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d' style='background:#fff'>\n",
            (int)((hi[0] - lo[0]) * s * 1.12) + 20, (int)((hi[1] - lo[1]) * s * 1.12) + 20);
    for (int c = 0; c < op->nchains && !side_svg; c++) {
        double *xy, z;
        int n = cam_chain_polyline(f, &op->chains[c], 0.01, &xy, &z);
        fprintf(o, "<polyline fill='none' stroke='#000' stroke-width='2' points='");
        for (int k = 0; k <= n - (op->chains[c].closed ? 0 : 1); k++)
            fprintf(o, "%.2f,%.2f ", (xy[2 * (k % n)] - ox) * s, (oy - xy[2 * (k % n) + 1]) * s);
        fprintf(o, "'/>\n");
        free(xy);
    }
    /* moves: rapid orange, at final depth blue, above it green */
    for (int i = 1; i < op->nm; i++)
        fprintf(o, "<line x1='%.2f' y1='%.2f' x2='%.2f' y2='%.2f' stroke='%s' stroke-width='%s'/>\n",
                (op->m[i - 1].p.x - ox) * s, (oy - (side_svg ? op->m[i - 1].p.z * 5 : op->m[i - 1].p.y)) * s,
                (op->m[i].p.x - ox) * s, (oy - (side_svg ? op->m[i].p.z * 5 : op->m[i].p.y)) * s,
                op->m[i].rapid ? "#e0a000" : (op->m[i].p.z <= op->p.final_z + 1e-6 ? "#0050d0" : "#20a040"),
                op->m[i].rapid ? "0.6" : "1");
    fprintf(o, "</svg>\n");
    fclose(o);
    printf("wrote %s\n", svg);
}

/* an operation type (argv[2]) on chains (argv[3]): CHAIN[,CHAIN..] indexes of `list`, or ids:... - generated,
   reported, written. Returns the exit code. */
static int cmd_operation(McamFile *f, int argc, char **argv) {
    static const char *names[] = {
        "", "contour", "pocket", "drill", "face", "slot", "helix", "circle", "thread", "dynamic", "area", "dyncontour",
        "peel", "optirough", "srpocket", "srparallel", "waterline", "sfparallel", "raster", "arearough", "spiral",
        "radial", "scallop", "sfcontour", "hstproject", "srproject", "engrave", "pencil", "blend", "srmpocket",
        "srplunge", "sfradial", "sfproject", "horizarea", "sfpencil", "lface", "sfflow", "blendmill"
    };
    int type = 0;
    for (int t = 1; t < (int)(sizeof names / sizeof *names); t++)   /* types past the table (CAM_MANUAL, CAM_POINT): no name here */
        if (!strcmp(argv[2], names[t]))
            type = t;
    if (!type) {
        fprintf(stderr, "unknown operation %s\n", argv[2]);
        return 1;
    }
    CamOp op;
    memset(&op, 0, sizeof op);
    cam_defaults(&op.p, type, f);
    op.name[0] = 0;   /* a new op's comment (op +6) is empty (InitOperation, L-7) */
    OpCli cli = { .cli_chain_dir = -1 };
    char *list = argc > 3 ? strdup(argv[3]) : strdup("");

    if (!op_parse_options(f, &op, &cli, argc, argv))
        return 1;
    op_apply_record_options(&op, type, &cli);
    op_add_chains(f, &op, type, list, &cli);
    cli_lead_mirror(&op.p);
    if (!op_record_rules(&op, type, &cli))
        return 1;

    /* generate, report, write the outputs */
    if (!cam_generate(f, &op)) {
        printf("FAILED: %s\n", op.error);
        return 1;
    }
    if (op.warning[0])
        printf("WARNING: %s\n", op.warning);   /* decisions batch dec1: a generated op's stand-in warning */
    double len = 0;
    int cuts = 0;
    for (int i = 1; i < op.nm; i++)
        if (!op.m[i].rapid) {
            cuts++;
            len += sqrt(pow(op.m[i].p.x - op.m[i - 1].p.x, 2) + pow(op.m[i].p.y - op.m[i - 1].p.y, 2)
                        + pow(op.m[i].p.z - op.m[i - 1].p.z, 2));
        }
    printf("%s: %d moves (%d cutting), cut length %.1f, tool D%.3f, top %.3f -> %.3f\n", argv[2], op.nm, cuts, len,
           op.p.tool_dia, op.p.top_z, op.p.final_z);
    if (cli.do_verify)
        verify(f, &op, !op.p.dyn_outside && type != CAM_FACE);
    if (cli.mcam_out) {
        char msg[600];
        CamOp *ops1[1] = { &op };
        mcam_save_with_ops(argv[1], cli.mcam_out, f, ops1, 1, msg, sizeof msg);
        printf("%s\n", msg);
    }
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--params")) {            /* ours (tests, as fileop's) */
            CamOp *ops1[1] = { &op };
            cam_save_ops(argv[++i], ops1, 1);
        }
    for (int i = 4; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--movesf"))              /* ours (tests, as fileop's) */
            write_moves_feed(argv[++i], &op);
    if (cli.moves_out)                                 /* x y z rapid per move, for comparisons */
        write_moves(cli.moves_out, &op);
    if (cli.chains_out)                                /* "chain N closed|open", then x y per point */
        write_chain_polylines(f, cli.chains_out, &op);
    if (cli.nc) {
        FILE *o = fopen(cli.nc, "w");
        CamOp *ops[1] = { &op };
        cam_write_gcode(o, f, ops, 1, "CAM_CLI");
        fclose(o);
        printf("wrote %s\n", cli.nc);
    }
    if (cli.svg)
        write_svg(f, &op, cli.svg, cli.side_svg);
    return 0;
}

/* ----------------------------------------------------------------------------------------------------- main */

int cam3d_chktrim_selftest(FILE *fo);   /* cam3d_checktrim.c (through cam2d.c) */
int rm_map_selftest(FILE *fo);          /* cam2d_remach.c */
int pgeo_offset_selftest(FILE *fo);     /* pgeo.c */

int main(int argc, char **argv) {
    /* ---- the subcommands without a part */
    /* ours (testing): mcce.dll region boolean unit oracle, port side (tools/tests/sobool_oracle.sh) */
    if (argc == 4 && !strcmp(argv[1], "sobool"))
        return mcce_region_bool_file(argv[2], argv[3]);
    /* ours (testing): mcce.dll MCCECalcOffset unit oracle, port side (tools/tests/off_oracle.sh) */
    if (argc == 4 && !strcmp(argv[1], "sooff"))
        return mcce_offset_file(argv[2], argv[3]);
    /* ours (testing): mcce.dll MCCECalcEncasedOffset unit oracle, port side (tools/tests/encoff_oracle.sh; formats/mcce_encased_offset.md) */
    if (argc == 4 && !strcmp(argv[1], "encoff"))
        return mcce_encoff_file(argv[2], argv[3]);
    /* ours (testing): the size check of the material map (tools/tests/rm_map_test.py) */
    if (argc == 2 && !strcmp(argv[1], "rmmap-test")) return rm_map_selftest(stdout) ? 0 : 1;
    /* ours (testing): offsets of loops with nearly parallel neighbours (same test) */
    if (argc == 2 && !strcmp(argv[1], "pgeo-test")) return pgeo_offset_selftest(stdout) ? 0 : 1;
    /* ours (testing): Edit Passes to Surfaces 0x141f on analytic cases */
    if (argc == 2 && !strcmp(argv[1], "chktrim-test"))
        return cam3d_chktrim_selftest(stdout) ? 1 : 0;
    if (argc < 3) {
        fprintf(stderr, "usage: see source\n");
        return 1;
    }
    if (!strcmp(argv[1], "nci-filter"))
        return cmd_nci_filter(argc, argv);
    /* ours (testing): Area Mill From outside (McHmm Core Roughing) pass geometry on tools/hmm_area_oracle.py's model, port side
       (tools/tests/areacore_oracle.sh): areacore-model MODEL D MIN MAX [TOL] */
    /* ours (testing): the Trochoidal Motion post-step on a record list (tools/tests/areatroch_oracle.sh): areatroch-run CASE */
    if (argc >= 3 && !strcmp(argv[1], "areatroch-run")) return am_troch_cli(argv[2]);
    if (argc >= 6 && !strcmp(argv[1], "areacore-model"))
        return cam_area_core_model(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), argc > 6 ? atof(argv[6]) : 0.025, stdout);
    /* ours (testing): the whole Core Roughing op (am_core_link) on the oracle's model (tools/tests/areacore_e2e.py): areacore-run MODEL D MIN MAX PLR STAY CLIMB [TOL] */
    if (argc >= 9 && !strcmp(argv[1], "areacore-run"))
        return cam_area_core_run(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), atof(argv[6]), atof(argv[7]), atoi(argv[8]), argc > 9 ? atof(argv[9]) : 0.025, stdout);
    /* ours (testing): the Core leads (am_core_lead) on our extension boundary, "Px Py Dx Dy r" lines on stdin (tools/tests/areacore_port.py): areacore-lead MODEL D MIN MAX [TOL] */
    if (argc >= 6 && !strcmp(argv[1], "areacore-lead"))
        return cam_area_core_leads(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), argc > 6 ? atof(argv[6]) : 0.025, stdout);
    /* ours (testing): the Core ramp re-entry (am_core_ramp) on a loop file (tools/tests/areacore_ramp.py): areacore-ramp LOOP LEVEL TOP SCAN DROP */
    if (argc >= 7 && !strcmp(argv[1], "areacore-ramp"))
        return cam_area_core_ramp(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), atof(argv[6]), stdout);
    /* ours (testing): our Area Clearance passes + order on the oracle's model (cam2d_area.c cam_area_order_model): arealink-model MODEL D MIN MAX PLR [RULE3] */
    if (argc >= 7 && !strcmp(argv[1], "arealink-model"))
        return cam_area_order_model(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), atof(argv[6]), argc > 7 ? atoi(argv[7]) : 0, stdout);
    /* ours (testing): the app's whole Area Clearance run on the oracle's model (tools/tests/arealink_run.py): arealink-run MODEL D MIN MAX PLR STAY */
    if (argc >= 8 && !strcmp(argv[1], "arealink-run")) {
        int cam_area_run_model(const char *path, double D, double mn, double mx, double plr, double stay, FILE *fp);
        return cam_area_run_model(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), atof(argv[6]), atof(argv[7]), stdout);
    }
    /* McHmm's pocket loops from a DLL trace through our Voronoi pass chain (cam3d_finish.c cam_vorpass_replay; formats/area_mill.md 11.30) */
    if (argc == 21 && !strcmp(argv[1], "vorpass-replay")) {
        int cam_vorpass_replay(const char *hmmerr, const double *a, FILE *fp);
        double a[18]; for (int i = 0; i < 18; i++) a[i] = atof(argv[3 + i]);
        return cam_vorpass_replay(argv[2], a, stdout);
    }
    /* the triangles McHmm's weave gets from an ASCII STL (cam3d_finish.c cam_stlmesh, hmm_stlmesh.h; formats/area_mill.md 11.37) */
    if (argc == 3 && !strcmp(argv[1], "stlmesh")) { int cam_stlmesh(const char *stl, FILE *fp); return cam_stlmesh(argv[2], stdout); }
    /* our weave pockets + keep bytes on an STL, as the DLL trace's W< loops (cam3d_finish.c cam_area_weave; formats/area_mill.md 11.33) */
    if (argc == 12 && !strcmp(argv[1], "areaweave")) {
        int cam_area_weave(const char *stl, double D, double Rc, double tol, double z, int pco, const double *box, FILE *fp);
        double bx[4] = { atof(argv[8]), atof(argv[9]), atof(argv[10]), atof(argv[11]) };
        return cam_area_weave(argv[2], atof(argv[3]), atof(argv[4]), atof(argv[5]), atof(argv[6]), atoi(argv[7]), bx, stdout);
    }
    /* the decoded Area Clearance links against mchmm.dll's own (cam2d_area.c cam_area_link_check): arealink-check HMM MODEL D PLR STAY [TOL] */
    if (argc >= 7 && !strcmp(argv[1], "arealink-check"))
        return cam_area_link_check(argv[2], argv[3], atof(argv[4]), atof(argv[5]), atof(argv[6]), argc > 7 ? atof(argv[7]) : 0.012, stdout);

    /* ---- load the part */
    cam_set_prev_ops_fn(cam_prev_ops_stored);   /* Remachining sources 0 / 1 on a stored op */
    McamFile f;
    if (!mcam_load(&f, argv[1])) {
        fprintf(stderr, "%s\n", mcam_error());   /* (a newer release's part: mccoreres 5280) */
        return 1;
    }
    for (int i = 0; i < f.nents; i++)
        if (f.ents[i].type && f.ents[i].idn > 0 && f.ents[i].idn < 1 << 20)
            idn_max = f.ents[i].idn > idn_max ? f.ents[i].idn : idn_max;
    find_chains(&f);

    /* ---- the subcommands on a part */
    if (!strcmp(argv[2], "bpinfo"))
        return cmd_bpinfo(&f);
    if (!strcmp(argv[2], "vsim"))
        return cmd_vsim(&f, argc, argv);
    if (!strcmp(argv[2], "nci-filterpost") && argc > 14)
        return cmd_nci_filterpost(&f, argv);
    if (!strcmp(argv[2], "post"))
        return cmd_post(&f, argc, argv);
    if (!strcmp(argv[2], "reverse") && argc > 3)
        return cmd_reverse(&f, argc, argv);
    if (!strcmp(argv[2], "areaparams") && argc > 3)
        return cmd_areaparams(&f, argv);
    if (!strcmp(argv[2], "areacore") && argc > 3) {   /* Area Mill From outside: the decoded Core Roughing pass geometry (cam2d_area.c) */
        int idx = op_index_by_id(&f, atoi(argv[3]));
        CamOp op; char err[300] = "";
        if (idx < 0 || !cam_op_from_file(&f, idx, &op, err, sizeof err)) { printf("op %s: %s\n", argv[3], err[0] ? err : "no such op"); return 1; }
        return cam_area_core_dump(&f, &op, stdout);
    }
    if (!strcmp(argv[2], "params-load") && argc > 3) {   /* ours (tests): params-load FILE - the ops of an operations file (fileop --params) read
                                                           back as a project's are (cam_load_ops, not computed): the drill values kept in
                                                           the op keys (PX lines) */
        CamOp **ops = NULL; cam_load_nogen = 1;
        int n = cam_load_ops(argv[3], &f, &ops);
        for (int i = 0; i < n; i++)
            printf("op %d type %d drill_cycle %d peck %.17g drill_peck2 %.17g drill_cb_retract %.17g drill_dwell %.17g\n", i + 1, ops[i]->p.type,
                   ops[i]->p.drill_cycle, ops[i]->p.peck, ops[i]->p.drill_peck2, ops[i]->p.drill_cb_retract, ops[i]->p.drill_dwell);
        return n > 0 ? 0 : 1;
    }
    if (!strcmp(argv[2], "nciw-replace") && argc > 4)
        return cmd_nciw_replace(&f, argv);
    if (!strcmp(argv[2], "nciw") && argc > 4)
        return cmd_nciw(&f, argc, argv);
    if (!strcmp(argv[2], "fileop") && argc > 3)
        return cmd_fileop(&f, argc, argv);
    if (!strcmp(argv[2], "fbm-detect")) {   /* FBM Drill's hole detection (fbm_drill.h) on every solid, with the default op 136's parameters (Mastercam asks
                                               for one solid when several are visible): "fbm-detect [RMIN RMAX]" the radius limits instead */
        int metric = mcam_is_metric(&f); uint32_t rn = 0; FbmDetectParams dp; char why[256] = "";
        const uint8_t *rec = cam_default_rec_opcode(136, -1, metric, &rn);
        if (!fbm_detect_params(rec, rn, &dp, why, sizeof why)) { fprintf(stderr, "%s\n", why); return 1; }
        if (argc > 4) { dp.rmin = atof(argv[3]); dp.rmax = atof(argv[4]); }
        const McSysTol *st = mc_systol_units(metric); int bad = 0;
        for (int i = 0; i < f.nsolids; i++) {
            const Solid *s = &f.solids[i]; FbmHole *h = NULL; if (!s->xt || !s->xt_size) continue;
            int k = fbm_detect_xt(s->xt, s->xt_size, metric ? 1000.0 : 39.37007874015748, st->tol, st->nc_tol, &dp, &h, why, sizeof why);
            if (k < 0) { printf("%s: refused: %s\n", s->name, why); bad = 1; continue; }
            printf("%s: %d holes\n", s->name, k);
            for (int j = 0; j < k; j++) printf("  D%.4f at %.4f %.4f  z %.4f .. %.4f  %s%s  cones %.1f / %.1f deg\n", 2 * h[j].r, h[j].p1[0], h[j].p1[1], h[j].p1[2], h[j].p2[2],
                                               h[j].blind ? "blind" : "through", h[j].partial ? " split" : "", h[j].ang1, h[j].ang2);
            free(h);
        }
        return bad;
    }
    if (!strcmp(argv[2], "fbm-op") && argc > 3)   /* FBM Drill on the part's first solid with holes, saved: "fbm-op OUT.mcam [SOLID] [BLOCKOFF=VALUE ..]" */
        return cmd_fbm_op(&f, argc, argv);
    if (!strcmp(argv[2], "fbm-regen") && argc > 3) return cmd_fbm_regen(&f, argc, argv);
    if (!strcmp(argv[2], "fbm-list")) {   /* ours (tests): the stored FBM Drill parents: their record fields and TP records, their children's */
        for (int i = 0; i < f.nops; i++) { const uint8_t *r = f.ops[i].raw; if (!r || f.ops[i].raw_n < 0x1e90) continue; int32_t v[5]; int16_t lk = 0;
            memcpy(v, r + 0x138, 4); memcpy(v + 1, r + 0xcf8, 4); memcpy(v + 2, r + 0xf0, 4); memcpy(v + 3, r + 0x13c, 4); memcpy(v + 4, r + 0x1e88, 4); memcpy(&lk, r + 0x1228, 2);
            if (f.ops[i].opcode != 136 && v[0] <= 0) continue;
            int n[64] = { 0 }; for (int t = 0; t < f.ntp; t++) if (f.tp[t].op_id == f.ops[i].id && f.tp[t].kind >= 0 && f.tp[t].kind < 64) n[f.tp[t].kind]++;
            printf("op %d opcode %d parent %d %d entries %d %d", f.ops[i].id, f.ops[i].opcode, v[0], v[1], v[2], v[3]);
            if (f.ops[i].opcode == 136) printf(" link %d solid %d", lk, v[4]);
            for (int k = 0; k < 64; k++) if (n[k]) printf(" k%d=%d", k, n[k]);
            for (int t = 0; t < f.ntp; t++) if (f.tp[t].op_id == f.ops[i].id && f.tp[t].kind == 0x17) printf(" child %d", f.tp[t].chain);
            printf("\n"); }
        return 0; }
    if (!strcmp(argv[2], "fbm-groups")) {   /* ours (tests): the ops in the Operations Manager's order (record +0xe6) with their groups, then the group list */
        for (int i = 0; i < f.nops; i++) { int32_t g = 0, mg = 0; for (int k = 0; k < f.nopgrp; k++) if (f.opgrp[k].id == f.ops[i].id) { g = f.opgrp[k].tp; mg = f.opgrp[k].mg; }
            int16_t p158 = 0; if (f.ops[i].raw && f.ops[i].raw_n >= 0x15a) memcpy(&p158, f.ops[i].raw + 0x158, 2);
            printf("op %d opcode %d seq %d group %d mgroup %d r158 %d\n", f.ops[i].id, f.ops[i].opcode, f.ops[i].seq, g, mg, p158); }
        for (int k = 0; k < f.nlgrp; k++) printf("grp %d parent %d name %s\n", f.lgrp[k].id, f.lgrp[k].parent, k < f.ngrp_names ? f.grp_names[k] : "?");
        return 0; }
    if (!strcmp(argv[2], "fbm-rec") && argc > 3) {   /* the default FBM Drill op 136 record of the part's units, to a file (tools/tests/fbm_tools_oracle.sh) */
        uint32_t rn = 0; const uint8_t *rec = cam_default_rec_opcode(136, -1, mcam_is_metric(&f), &rn); FILE *o = rec ? fopen(argv[3], "wb") : NULL;
        if (!o) { fprintf(stderr, "fbm-rec: no default op 136\n"); return 1; }
        fwrite(rec, 1, rn, o); fclose(o); return 0;
    }
    if (!strcmp(argv[2], "stockmodel"))
        return cmd_stockmodel(&f);
    if (!strcmp(argv[2], "deftool")) {   /* ours (tests): a new op's default tool per op type - "old" = rule 3 alone in the part's order
                                            (before X9F-6), "new" = cam_default_tool + rule 3 (cui_ops.c open_params); ROUTER as arg 3 */
        int router = argc > 3 && !strcmp(argv[3], "router");
        for (int ty = 1; ty < CAM_NTYPES; ty++) {
            if (ty == CAM_LFACE) continue;
            CamParams p; cam_defaults(&p, ty, &f);
            int st, oc = mcam_opcode_for(&p, &st); if (!oc) continue;
            int need_mill = oc <= 0x39 || (oc >= 100 && oc <= 200) || oc == 0x1a0;
            int need_drill = oc == 2 || oc == 0x1c || (oc >= 0x37 && oc <= 0x39) || oc == 0x132;   /* optree_text.inc otx_is_drill */
            int old = -1;
            for (int i = 0; i < f.ntools && old < 0; i++) {
                if (need_mill && !tool_is_mill(f.tools[i].type)) continue;
                if (need_drill && !tool_is_drill(f.tools[i].type)) continue;
                old = i;
            }
            int rule = 0, nw = cam_default_tool(&f, f.tools, f.ntools, ty, oc, f.grp_id, &rule);
            if (nw < 0 && !router) { nw = cam_default_tool_fit(f.tools, f.ntools, f.grp_id, need_mill, need_drill); if (nw >= 0) rule = 3; }
            #define TD(i) (i) < 0 ? -1 : f.tools[i].num, (i) < 0 ? "-" : f.tools[i].name
            printf("%-24s op %3d  old T%d %-28s new T%d %-28s rule %d%s", cam_type_label(ty), oc, TD(old), TD(nw), rule, old == nw ? "" : "  CHANGED");
            /* DT-1 (config 17028 = y, core_ui cui_ops.c prev_op_copy): list_op_get_prev's stored op of this opcode (the style bytes of
               0x84 / 0x86, the active machine group, the greatest id), its tool by slot (record +0x5ac) else rule 3; the 3D opcodes /
               Engrave keep the defaults (DT-3) */
            int is3d = oc == 0x84 || oc == 416 || oc == 5 || oc == 7 || (oc >= 10 && oc <= 15) || oc == 39 || oc == 44 || oc == 109 || oc == 131;
            int pv = -1;
            for (int i = 0; !is3d && i < f.nops; i++) {
                const Op *o = &f.ops[i]; if (o->opcode != oc || !o->raw || o->raw_n < 0x900) continue;
                if (oc == 0x86 && (o->raw_n <= 0x1228 || o->raw[0x1228] != st)) continue;
                int32_t g; memcpy(&g, o->raw + 0x2f4, 4); int32_t mg = la_machine_group_of(&f, g);
                if (mg && f.grp_id && mg != f.grp_id) continue;
                if (pv < 0 || f.ops[pv].id < o->id) pv = i;
            }
            if (pv >= 0) {
                CamOp tmp; char why[300] = ""; memset(&tmp, 0, sizeof tmp);
                int ok = cam_op_from_file(&f, pv, &tmp, why, sizeof why);
                int32_t slot; memcpy(&slot, f.ops[pv].raw + 0x5ac, 4); int pt = -1;
                for (int k = 0; k < f.ntools; k++) if (f.tools[k].slot >= 0 && f.tools[k].slot == slot) { pt = k; break; }
                int pr = 1; if (pt < 0 && !router) { pt = cam_default_tool_fit(f.tools, f.ntools, f.grp_id, need_mill, need_drill); pr = 3; }
                if (ok) printf("  prev op %d T%d %s (%s)%s", f.ops[pv].id, TD(pt), pr == 1 ? "its slot" : "rule 3", pt == nw ? "" : " DT1-CHANGED");
                else printf("  prev op %d REFUSED: %s", f.ops[pv].id, why);
            }
            printf("\n");
            #undef TD
        }
        int ord[256], n = cam_tool_order(f.tools, f.ntools < 256 ? f.ntools : 256, ord);
        printf("tools (GetAssemblies order):");
        for (int k = 0; k < n; k++) printf(" T%d%s/slot%d/mg%d,%d", f.tools[ord[k]].num, f.tools[ord[k]].has_asm_id ? "" : "*", f.tools[ord[k]].slot, f.tools[ord[k]].asm_mgroup, f.tools[ord[k]].tool_mgroup);
        printf("  (part order:"); for (int i = 0; i < f.ntools; i++) printf(" T%d", f.tools[i].num); printf(") grp %d\n", f.grp_id);
        return 0;
    }
    if (!strcmp(argv[2], "opcompat")) {   /* every op against every machine group's machine (op_compat.c): level / data level, combination, codes */
        printf("part T%d\n", f.mach_type);
        for (int g = 0; g < f.nlgrp; g++) if (f.lgrp[g].parent == 0) {
            char e[200] = ""; LaAc ac[LA_AC_MAX]; const uint8_t *m = la_machine_body(&f, f.lgrp[g].id, e, sizeof e);
            printf("group %d: %s", f.lgrp[g].id, m ? "" : e);
            if (m) {
                int n = la_ac_list(&f, m, ac, LA_AC_MAX), t; memcpy(&t, m, 4); printf("type %d mcx %d seqtools %d", t, m[0xf0], f.grp_tcfg[0]);
                for (int i = 0; i < n; i++) printf(" [%d \"%.40s\"%s]", ac[i].id, (const char *)ac[i].b, la_ac_mapped(&f, &ac[i]) ? " mapped" : "");
            }
            printf("\n");
        }
        for (int g = 0; g < f.nlgrp; g++) if (f.lgrp[g].parent == 0) {
            static McamFile t; mcam_load_active_grp = f.lgrp[g].id; int ok = mcam_load(&t, argv[1]); mcam_load_active_grp = 0;
            if (!ok) { printf("load: %s\n", mcam_error()); continue; }
            for (int i = 0; i < f.nops; i++) if (f.ops[i].raw) {
                int32_t tp; memcpy(&tp, f.ops[i].raw + 0x2f4, 4); int32_t mg = la_machine_group_of(&f, tp);
                if (mg == f.lgrp[g].id) continue;
                OpCompat c; op_compat(&f, &t, mg, f.lgrp[g].id, f.ops[i].raw, f.ops[i].raw_n, &c);
                printf("op %d (0x%x) %d -> %d: ", f.ops[i].id, f.ops[i].opcode, mg, f.lgrp[g].id);
                if (c.nd[0]) printf("refused: %s", c.nd);
                else { printf("level %d data %d", c.level, c.data); if (c.has_combo) printf(" combination %d \"%s\" stream %d", c.combo_id, c.combo, c.stream);
                    for (int k = 0; k < c.ncode; k++) printf(" %d%s%s%s", c.code[k].code, c.code[k].combo[0] ? "(" : "", c.code[k].combo, c.code[k].combo[0] ? ")" : "");
                    const uint32_t (*r)[2]; int nr = op_compat_ranges(&r);
                    for (int k = 0; k < nr; k++) if (memcmp(c.cor + r[k][0], f.ops[i].raw + r[k][0], r[k][1])) printf(" ~%x", r[k][0]); }
                printf("\n"); op_compat_free(&c);
            }
            mcam_free(&t);
        }
        return 0;
    }
    if (!strcmp(argv[2], "ltoolnci") || !strcmp(argv[2], "lsof-nci") || !strcmp(argv[2], "lsec-nci"))
        return cmd_ltoolnci(&f, argv[1], argc > 3 ? atoi(argv[3]) : 0, !strcmp(argv[2], "lsec-nci") ? 2 : !strcmp(argv[2], "lsof-nci"));
    if (!strcmp(argv[2], "ltoolctx") && argc > 3)
        return cmd_ltoolctx(&f, atoi(argv[3]));
    if (!strcmp(argv[2], "lbackstock") && argc > 3) {   /* SetBackFaceStock (lathe_axis.c la_back_face_stock) on the active group, SPINDLE */
        double v = 0; char e[300] = "";
        int r = la_back_face_stock(&f, f.stock_grp, atoi(argv[3]), &v, e, sizeof e);
        if (r) printf("%.6f\n", v); else printf("NONE %s\n", e);
        return 0;
    }
    if (!strcmp(argv[2], "sldchains")) {   /* ours (tests): every stored "Solid Chain" (TP kind 7 naming a solid): its SldToolPOp lists and
                                              cam_solid_chain_loops' chains, next to the correlation (cam_solid_face_loops) */
        for (int k = 0; k < f.ntp; k++) {
            const TpRef *t = &f.tp[k];
            if (t->kind != 7 || !sldtoolp_solid_by_idn(&f, t->ent)) continue;
            const Solid *so = sldtoolp_solid_by_idn(&f, t->ent); SldToolP tp; char e[128] = "";
            int g = sldtoolp_get_chain(so, t->index, &tp, e);
            printf("op %d chain %d solid %d link %d", t->op_id, t->chain, t->ent, t->index);
            if (g > 0) { printf(" kind %d faces %d edges %d loops %d order", tp.kind, tp.nfaces, tp.nedges, tp.nloops);
                for (int i = 0; i < tp.norder; i++) printf(" %d", tp.order[i]);
                printf(" fbytes"); for (int i = 0; i < tp.nfbytes; i++) printf(" %d", tp.fbytes[i]);
                printf(" runs"); for (int i = 0; i < tp.nruns; i++) printf(" %d", tp.runs[i]); sldtoolp_free(&tp); }
            else printf(" sldtoolp %d %s", g, e);
            printf("\n");
            XtEdge *x = NULL; int cn[256], nc = 0; char w[300] = "";
            int n = cam_solid_chain_loops(&f, t->ent, t->index, &x, cn, 256, &nc, w, sizeof w);
            if (n < 0) printf("  unresolved: %s\n", w);
            for (int c = 0, i0 = 0; c < nc; i0 += cn[c], c++) {
                printf("  chain %d: %d edges\n", c + 1, cn[c]);
                for (int i = i0; i < i0 + cn[c]; i++) printf("    %s %.4f %.4f %.4f -> %.4f %.4f %.4f%s\n", x[i].type == 2 ? "L" : "A", x[i].a[0], x[i].a[1], x[i].a[2], x[i].b[0], x[i].b[1], x[i].b[2],
                                                            x[i].type == 4 ? (x[i].sw > 0 ? " ccw" : " cw") : "");
            }
            free(x);
            int ln[256], nl = 0, ol = -1; x = NULL; n = cam_solid_face_loops(&f, t->ent, &x, ln, 256, &nl, &ol);
            for (int c = 0, i0 = 0; c < nl; i0 += ln[c], c++) {
                printf("  correlation loop %d%s: %d edges\n", c + 1, c == ol ? " (outer)" : "", ln[c]);
                for (int i = i0; i < i0 + ln[c]; i++) printf("    %s %.4f %.4f %.4f -> %.4f %.4f %.4f%s\n", x[i].type == 2 ? "L" : "A", x[i].a[0], x[i].a[1], x[i].a[2], x[i].b[0], x[i].b[1], x[i].b[2],
                                                            x[i].type == 4 ? (x[i].sw > 0 ? " ccw" : " cw") : "");
            }
            free(x);
        }
        return 0;
    }
    if (!strcmp(argv[2], "chainregen")) {   /* ours (tests): chain_regen_op (cam2d.c cam_chain_regen) on every chain of every op: 0 unchanged,
                                               1 closed flag set, 2 chained again (the new entity list), -1 refused */
        for (int i = 0; i < f.nops; i++) {
            CamOp op; memset(&op, 0, sizeof op); char why[300] = "";
            if (!cam_op_from_file(&f, i, &op, why, sizeof why)) continue;
            for (int c = 0; c < op.nchains; c++) {
                int n0 = op.chains[c].n; char w[300] = "";   /* lathe: op_is_lathe = opcode 0x3c-0x48, 0xc9-0xec (formats/feeds_speeds.md) */
                int r = cam_chain_regen(&f, &op.chains[c], cam_chain_tol(mcam_is_metric(&f)), 1, ((f.ops[i].opcode >= 0x3c && f.ops[i].opcode <= 0x48) || (f.ops[i].opcode >= 0xc9 && f.ops[i].opcode <= 0xec)), w, sizeof w);
                printf("op %d chain %d n %d -> %d: %d closed %d", f.ops[i].id, c + 1, n0, op.chains[c].n, r, op.chains[c].closed);
                if (r == 2) for (int k = 0; k < op.chains[c].n; k++) printf(" %d%s", f.ents[op.chains[c].ent[k]].idn, op.chains[c].rev[k] ? "r" : "");
                printf("%s%s\n", w[0] ? " " : "", w);
            }
        }
        return 0;
    }
    if (!strcmp(argv[2], "chainhdr")) {   /* ours (tests): every TP chain header's bytes +0xa1 / +0xa2 / +0xa3 (chain_regen_op's closed / skip / 2D) */
        for (int k = 0; k < f.ntp; k++) if (f.tp[k].kind == 6)
            printf("op %d chain %d a1 %d a2 %d a3 %d\n", f.tp[k].op_id, f.tp[k].chain, f.tp[k].hdr_a1, f.tp[k].hdr_a2, f.tp[k].hdr_a3);
        return 0;
    }
    if (!strcmp(argv[2], "tprefs"))
        return cmd_tprefs(&f);
    if (!strcmp(argv[2], "dt4copy") && argc > 4) {   /* ours (tests, DT-4: formats/default_tool.md 7): each stored op ID made again as a
                                                        new op copied from it (core_ui prev_op_copy: its parameters, src_op_id = ID, no comment,
                                                        not taking the stored op over), generated, the part saved as OUT with the copies added */
        CamOp **ops = calloc((size_t)f.nops + 1, sizeof *ops); int n = 0;
        for (const char *q = argv[3]; *q; q = next_list_item(q)) {
            int id = atoi(q), i = -1; for (int k = 0; k < f.nops; k++) if (f.ops[k].id == id) i = k;
            if (i < 0) { printf("op %d: not in the part\n", id); continue; }
            CamOp *op = calloc(1, sizeof *op); char why[300] = "";
            if (!cam_op_from_file(&f, i, op, why, sizeof why)) { printf("op %d: %s\n", id, why); free(op); continue; }
            op->p.file_op_id = 0; op->p.src_op_id = id; op->name[0] = 0; op->op_index = -1;
            free(op->m); op->m = NULL; op->nm = 0;
            if (!cam_generate(&f, op)) printf("op %d copy: %s\n", id, op->error);
            printf("op %d copy: %ld moves\n", id, (long)op->nm);
            ops[n++] = op;
        }
        char msg[2000] = ""; int ok = mcam_save_with_ops(argv[1], argv[4], &f, ops, n, msg, sizeof msg);
        printf("%s%s\n", ok ? "" : "FAILED ", msg);
        return ok ? 0 : 1;
    }
    if (!strcmp(argv[2], "saveref") && argc > 4)
        return cmd_saveref(&f, argc, argv);
    if (!strcmp(argv[2], "list"))
        return cmd_list(&f, argc, argv);
    if (!strcmp(argv[2], "postoff")) {   /* ours: the ops with op +0xe8 "POSTING OFF" (record +0x150; Op.raw is the 2017 layout): the post leaves them out */
        int nh = 0;
        for (int i = 0; i < f.nops; i++) if (f.ops[i].raw && f.ops[i].raw_n > 0x150 && f.ops[i].raw[0x150]) {
            printf("postoff op %d (#%d) opcode %d value %d comment \"%.120s\"\n", f.ops[i].id, i + 1, f.ops[i].opcode, f.ops[i].raw[0x150],
                   f.ops[i].raw_n >= 0x6e + 0x78 ? (const char *)f.ops[i].raw + 0x6e : ""); nh++; }
        printf("ops %d postoff %d\n", f.nops, nh);
        return 0;
    }
    if (!strcmp(argv[2], "ents"))
        return cmd_ents(&f);
    if (!strcmp(argv[2], "probe"))
        return cmd_probe(&f, argc, argv);
    if (!strcmp(argv[2], "probe-nci") && argc > 3)
        return cmd_probe_nci(&f, argv[1], argc, argv);
    if (!strcmp(argv[2], "lmisc-nci") && argc > 3)
        return cmd_lmisc_nci(&f, argv[1], argc, argv);
    if (!strcmp(argv[2], "hem")) {   /* ours (formats/iscar_hem.md 4): every op's prm_hem vs CalcHemFeedSpeed as UpdateHemPrmsOnExit runs it */
        int same = 0, diff = 0;
        for (int i = 0; i < f.nops; i++) {
            const uint8_t *r = f.ops[i].raw; uint32_t n = f.ops[i].raw_n; HemPrm h;
            if (!r || !hem_read(r, n, &h)) continue;
            int oc = f.ops[i].opcode; double D, so = 0, fz = h.chip, sfm = h.sfm; int16_t z; memcpy(&D, r + 0x350, 8); memcpy(&z, r + 0x39a, 2);
            int metric = r[0x5a0] != 0;
            int so_off = oc == 3 ? 0x1248 : oc == 0x66 ? 0x1240 : oc == 0x86 ? 0x1580 : 0x1268;   /* UpdateHemPrmsOnExit's stepover % (iscar_hem.md 2) */
            memcpy(&so, r + so_off, 8);
            if (!(D > mc_systol.tol)) D = metric ? 6.0 : 0.25;
            double mxf = 3.4028234663852886e+38, mxr = 3.4028234663852886e+38; char e[200] = ""; long lr = 0; int32_t combo; memcpy(&combo, r + 0x1224, 4);
            if (!la_machine_feed_max(&f, f.stock_grp, metric, &mxf, e, sizeof e)) mxf = 3.4028234663852886e+38;
            int rr = la_tool_spindle_max(&f, f.stock_grp, combo, &lr, e, sizeof e); if (rr > 0) mxr = (double)lr;
            if (hem_is_blank(&h)) { printf("op %d (opcode 0x%x): blank\n", f.ops[i].id, oc); continue; }
            double fac = h.factor, fd = 0, rp = 0;
            hem_calc(metric, D, z, so, mxf, mxr, h.rct_avail && h.rct_on, fz, sfm, h.so, &fac, &fd, &rp);
            int ok = fabs(fac - h.factor) < 1e-9 && fabs(fd - h.feed) < 1e-6 * (1 + fabs(fd)) && fabs(rp - h.rpm) < 1e-6 * (1 + fabs(rp));
            if (ok) same++; else diff++;
            printf("op %d (opcode 0x%x%s): flags %d%d%d%d D %g z %d so %g max feed %g max rpm %g | stored factor %g feed %.6g rpm %.6g | calc %g %.6g %.6g %s\n",
                   f.ops[i].id, oc, n == 0x2940 ? ", 0x2940 record" : "", h.avail, h.on, h.rct_on, h.rct_avail, D, z, so, mxf, mxr, h.factor, h.feed, h.rpm, fac, fd, rp, ok ? "SAME" : "DIFF");
        }
        printf("hem: %d same, %d differ\n", same, diff);
        return 0;
    }
    if (!strcmp(argv[2], "lathe-stock-set") && argc > 7) {   /* ours (tests): lathe-stock-set OUT SIDE OD ID LENGTH Z [LEFT RIGHT OD ID margins]: the stock component of the first lathe group, as its dialog's OK */
        struct McGrpLathe *q = NULL; for (int g = 0; g < f.nlgrp && !q; g++) if (!f.lgrp[g].parent && (f.lgrp[g].gtype == 1 || f.lgrp[g].gtype == 6)) q = &f.lgrp[g];
        static LcComp c[512]; char e[300] = "no lathe group", msg[1200] = ""; int side = atoi(argv[4]), have, par, n = q ? lc_tree(&f, q->id, c, 512, e, sizeof e) : 0;
        if (!n || !lc_stock_place(&f, c, n, side, &have, &par, e, sizeof e)) { printf("lathe-stock-set: REFUSED %s\n", e); return 1; }
        uint8_t p[LC_PARAMS]; if (have >= 0) memcpy(p, c[have].p, LC_PARAMS); else lc_stock_new(&f, q->id, c, n, side, p);
        double v[8] = { 0 }; for (int k = 5; k < argc && k < 13; k++) v[k - 5] = atof(argv[k]);
        double r = v[0] / 2, ri = v[1] / 2; memcpy(p + 0x250, &r, 8); memcpy(p + 0x258, &v[2], 8); memcpy(p + 0x278, &v[3], 8); memcpy(p + 0x290, &ri, 8);
        uint8_t *b = LC_BAR(q, side); b[0x21] = argc > 9; if (argc > 9) { memcpy(b + 0x38, &v[4], 8); memcpy(b + 0x40, &v[5], 8); memcpy(b + 0x28, &v[6], 8); memcpy(b + 0x30, &v[7], 8); }
        int32_t gid = q->id; lc_touch_group(&f, gid);
        if (have >= 0) lc_set_comp(&f, gid, c[have].idn, p); else lc_add_comp(&f, gid, c[par].idn, p);
        LbClass *bc = lc_bc_open(&f, gid); if (!lc_make_bdry(bc, LC_K(side), p, b, 0, e, sizeof e)) { printf("lathe-stock-set: no boundary: %s\n", e); return 1; }
        lc_map_group_stock(q, side, p); *LC_G(q, 0x16dc + side) = 1; q->ls_disp = 1;
        int nop = lc_save_bdrys(&f, gid, bc); lc_bc_free(bc);
        int ok = mcam_save_part(f.path, argv[3], &f, NULL, 0, msg, sizeof msg);
        printf("lathe-stock-set: %s the stock of spindle %d, %d lathe operations' copies; save %s%s%s\n", have >= 0 ? "edited" : "made", side, nop, ok ? "ok" : "FAILED", msg[0] ? ": " : "", msg);
        return !ok;
    }
    if (!strcmp(argv[2], "lathe-comp-check")) {   /* ours (formats/lathe_stock_setup.md): the boundary made from each stored component vs the group's stored one */
        int same = 0, diff = 0, ref = 0;
        for (int g = 0; g < f.nlgrp; g++) {
            static LcComp c[512]; char e[300] = ""; int32_t gid = f.lgrp[g].id;
            if (f.lgrp[g].parent) continue;
            int any = 0; for (int s = 0; s < 6; s++) any |= f.lgrp[g].comp[s];
            if (!any) continue;
            int n = lc_tree(&f, gid, c, 512, e, sizeof e);
            if (!n) { printf("group %d: REFUSED %s\n", gid, e); ref++; continue; }
            for (int i = 0; i < n; i++) {
                int sl = c[i].type == LC_STOCK ? c[i].spindle : c[i].type == LC_JAWS ? 2 + c[i].spindle : c[i].type == LC_CENTER ? 4 : c[i].type == LC_STEADY ? 5 : -1;
                if (sl < 0 || sl > 5) continue;
                int32_t id = f.lgrp[g].comp[sl]; const struct McLbdry *b = NULL;
                for (int k = 0; id && k < f.nlbdry; k++) if (f.lbdry[k].idn == id) b = &f.lbdry[k];
                printf("group %d component %d (type %d, geometry %d) boundary %d: ", gid, c[i].idn, c[i].type, *(const int32_t *)(c[i].p + 0x248), sl);
                if (!b) { printf("not stored\n"); continue; }
                LbClass *bc = lc_bc_open(&f, 0); e[0] = 0;
                if (!lc_make_bdry(bc, LC_K(sl), c[i].p, sl < 2 ? LC_BAR(&f.lgrp[g], sl) : NULL, sl == 2 || sl == 3 ? lc_chuck_len(&f, gid, c, i) : sl == 4 ? lc_center_sign(c, lc_parent_of_type(c, i, LC_TAIL)) : 0, e, sizeof e)) { printf("REFUSED %s\n", e); ref++; lc_bc_free(bc); continue; }
                uint32_t bn = 0; uint8_t *r = lmisc_lbdry_body(bc, LC_K(sl), 0x7fffffff, &bn); int nd = 0, at = -1;
                int lo = 0;   /* body +0x8c (an X8 part has 2, the 2017 parts 0): shown, not counted */
                for (uint32_t k = 0; r && k < bn && k < b->n; k++) if (r[k] != b->rec[k]) { if (k == 0x8c) { lo = b->rec[k]; continue; } if (at < 0) at = (int)k; nd++; }
                if (r && bn == b->n && !nd) { printf("equal (%u bytes%s)\n", bn, lo ? ", but the head byte +8c" : ""); same++; }
                else { printf("DIFFERS (%u / %u bytes, %d differ, first at %x)\n", bn, b->n, nd, (unsigned)at); diff++; }
                free(r); lc_bc_free(bc);
                if (sl < 4) {                          /* the group's own copy of the parameters (MapToGroupStock / MapToGroupChuck) */
                    struct McGrpLathe *q = &f.lgrp[g]; uint8_t was[0x50], now[0x50], *blk = sl < 2 ? LC_BAR(q, sl) : LC_GCHUCK(q, sl - 2); memcpy(was, blk, 0x50);
                    if (sl < 2) lc_map_group_stock(q, sl, c[i].p); else lc_map_group_chuck(q, sl - 2, c[i].p);
                    memcpy(now, blk, 0x50); memcpy(blk, was, 0x50); int md = 0, mf = -1; for (int k = 0; k < 0x50; k++) if (was[k] != now[k]) { if (mf < 0) mf = k; md++; }
                    if (md) { printf("    the group's block: %d bytes DIFFER, first at +%x\n", md, mf); diff++; } else { printf("    the group's block: equal\n"); same++; }
                }
                if (sl == 2 || sl == 3) { double d; bc = lc_bc_open(&f, gid); if (lc_jaws_offset(&f, gid, bc, c, n, i, &d)) printf("    machine position off by %g\n", d); lc_bc_free(bc); }
            }
        }
        printf("lathe-comp-check: %d equal, %d differ, %d refused\n", same, diff, ref);
        return diff ? 1 : 0;
    }
    if (!strcmp(argv[2], "lbdry-check")) {   /* ours (formats/lathe_part_handling.md 11): the LBDRY writer vs every stored op's copies */
        int same = 0, diff = 0;
        for (int i = 0; i < f.nops; i++) {
            if (!f.ops[i].raw || f.ops[i].raw_n < 0x68 + 0xb88) continue;
            const uint8_t *op = f.ops[i].raw + 0x68; int32_t b40, b44; memcpy(&b40, op + 0xb40, 4); memcpy(&b44, op + 0xb44, 4);
            if (!b40 && !b44) continue;
            int res[6], nd[6], at[6]; char e[300] = "";
            if (!lmisc_lbdry_check(&f, i, res, nd, at, e, sizeof e)) { printf("op %d (opcode %d): REFUSED %s\n", f.ops[i].id, f.ops[i].opcode, e); continue; }
            printf("op %d (opcode %d):", f.ops[i].id, f.ops[i].opcode);
            for (int s = 0; s < 6; s++) {
                if (res[s] == 1) { printf(" %d=", s); same++; }
                else if (res[s] == 0) { printf(" %d:%d@%x", s, nd[s], at[s]); diff++; }
                else if (res[s] == -2) { printf(" %d:new", s); diff++; }
            }
            printf("\n");
        }
        printf("lbdry-check: %d copies equal, %d differ\n", same, diff);
        return 0;
    }
    if (!strcmp(argv[2], "probe-edit") && argc > 3)
        return cmd_probe_edit(&f, argc, argv);

    /* ---- anything else: an operation type */
    return cmd_operation(&f, argc, argv);
}
