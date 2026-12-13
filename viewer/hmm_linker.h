/* hmm_linker.h - the API of the general HST linker port (hmm_linker.c; McHmm EvaGeneralLinkerPlan, formats/hst_linker.md).
 *
 * hmm_linker.c is part of the cam2d.c unity build (cam3d_finish.c includes it), so its functions are static and the types are defined in
 * hmm_linker.c itself. A caller must therefore be included after cam3d_finish.c's #include "hmm_linker.c", or live in hmm_linker.c.
 * cam2d_area.c is included before it: the Area Mill linker code goes into hmm_linker.c's Area section, or into a file included after
 * cam3d_finish.c.
 * Units: the caller's (op) units, except where noted "mm". gen_raster runs the linker in mm and scales back (N13-27).
 *
 * Types (hmm_linker.c):
 *   C3Link      the retract link's settings and state: lead radii rin / rout, LinkRampHeightOffset off, cut tolerance tol, LinkZClearance clr,
 *               1 mm (mm), StepMinHorizontalChange hmin, StepMachTolerance smt, LinkMaxStayOnSurface maxstay, the layer-0 drop zdrop(zctx, x, y),
 *               the connect's step block maxh / maxv / tr0 / trc / tfl, LinkTrimmingStyle tstyle / maxtrim / r200; counters
 *               nret / nsafe / nblock ...
 *   C3StayDown  the stay-down link (kind 1 / 3 surface ramp): maxstay, tf (SurfaceRampTangentFactor), maxdev (SurfaceRampMaxDeviation),
 *               maxvert (SurfaceRampMaxVerticalChange), cn (the C3Link holding the step block and drop), dia; previous pass have / key / end / dir
 *   C3Emit      one pass's emit context: { MB *b, fp (feed plane), plunge, feed, int *down, C3StayDown *sd, C3Link *lk, int key (the
 *               pass's toolpath item, frag +0x70) }
 *   C3Lead, HlFit, HlSide, C3Sd   internal
 *
 * Entry points:
 *   void c3_emit_run(const double *xyz, int m, void *C3Emit)   one pass (m points xyz): the link to it, then the pass. Order of
 *               attempts: the stay-down link (sd set and decoded), else the retract link c3_link (lk set and decoded), else the SAFE link
 *               (up to fp, across, down: ours, labelled).
 *   int  c3_link(C3Link *, MB *, const double *xyz, int m, int ex, double feed, double plunge)   the retract link: lead-out of the previous
 *               pass (ex), up to LinkZClearance, across, down, lead-in of xyz; 1 = emitted, 0 = keep SAFE.
 *   int  c3_link_end(C3Link *, MB *, double feed)   the final exit (lead-out, offset, up to LinkZClearance); 1 = emitted.
 *   int  c3_staydown(C3StayDown *, MB *, const double *xyz, int m, int key, double feed)   the stay-down link from the previous pass's end to
 *               xyz[0]: 1 = emitted, 2 = hand over to the retract link, 0 = keep SAFE.
 *   double c3_lk_pathz(C3Link *, const double *A, const double *B)   FUN_1801990c0's path height (LinkZClearance's +1 mm rule).
 *   hl_pnodes / hl_fit / hl_rise / hl_check / hl_trim_arcs / hl_wander   the lead attempts' pieces (FindBetterArc, FUN_1801d7b00, the
 *               mode-1 wander FUN_1801deaf0).
 *
 * Not here yet (still in cam3d_finish.c, Raster / Waterline specific): the FragOrderer for Raster (rp_*: rp_prereq, rp_next), Waterline's
 * order and leads (wl_link, wl_ramp_link, wl_retract), the drop (hd_*). */
#ifndef HMM_LINKER_H
#define HMM_LINKER_H
#endif
