/* mx_rotary4 - Multiaxis Rotary 4-Axis (opcode 46 = 0x2e): what is decoded and verified of Mastercam 2017's op (formats/mx_rotary4.md).
 *
 * Mastercam's chain (formats/mx_rotary4.md 1): mcmultiax.dll bnci_rotary4ax @18006e780 -> FUN_18006e360 (surfaces check / pick, then)
 * mcmsurf.dll bnci_surface @1800110b0 -> FUN_1800135a0 -> stage 1 FUN_18012a960 / stage 2 FUN_18012e440, two cut patterns chosen by
 * op +0x139a (record 0x1402):
 *   - != 0 "axial" (MX_R4_AXIAL): stage 1 FUN_1801296d0 -> FUN_1802c86a0 (XSurfPly.cpp, reads the tmpmm2 machine model), stage 2
 *     FUN_1801295b0 -> FUN_1802ca9d0 (flow.tmp) -> FUN_1802c7ca0 + FUN_1802cd040 -> mccore wr_five_axis / bnci_wr_5ax;
 *   - == 0 "around" (MX_R4_AROUND): stage 1 FUN_1802a14e0(1) / stage 2 FUN_1802a0710 (the classic z-level engine shared with Surface
 *     Rough Pocket / Finish Contour) -> FUN_18035d150 (rotary mapping) -> FUN_18029f160 / FUN_18029e8f0 -> wr_five_axis.
 * PORTED here (and checked against the stored NCI of the 13 corpus ops, tools/tests/mx_rotary4_test.sh): the op parameters this chain
 * reads, the NCI g 11 record (bnci_wr_5ax + wr_five_axis), and the axial NCI writer (FUN_1802c7ca0's coding + FUN_1802cd040's
 * approach / retract links) - fed with cut points. NOT PORTED: both cutter-location engines (the cut points themselves), so a Rotary
 * op is not regenerated: mx_r4_regen refuses with the reason.
 */
#ifndef MX_ROTARY4_H
#define MX_ROTARY4_H
#include <stddef.h>
#include <stdint.h>

#define MX_R4_OPCODE 0x2e
#define MX_R4_REC_MIN 0x2938      /* the 2017 op record size (OP_ID record, op = record + 0x68) */
#define MX_R4_NCI_N 0x70          /* stored g 11 payload bytes (bnci_write_to_disk of bnci_wr_5ax's 0x370 record, measured: 112) */

enum { MX_R4_AROUND = 0, MX_R4_AXIAL = 1 };

/* The fields the chain reads (op offset; record = op + 0x68). Source per field in mx_rotary4.c mx_r4_params. */
typedef struct {
    int pattern;            /* op +0x139a u8 != 0: axial (msurf_map case 0x2e mcmsurf l.340341; FUN_18012a960 l.197750, FUN_18012e440 l.199472) */
    int through_pt;         /* op +0x1368 u8 -> msurf_prompt_st_pt (l.340327; cleared for axial l.340350); FUN_18035d150 l.541931 */
    int cut_method;         /* op +0x136a i16 -> msurf_cutting_method; 1 = one way (rough_one_way l.340330) */
    int climb_off;          /* op +0x136c u8: rough_climb = (== 0) (l.340331) */
    double angle_deg;       /* op +0x1370 -> DAT_1805034b8 = deg * pi / 180 (l.340335) */
    double damp_len;        /* op +0x1378 -> DAT_1804d7278 (l.340336); > tol: FUN_180336490 in FUN_18035d150 l.541922 */
    int rot_axis;           /* op +0x1398 i16 -> FUN_18022c7e0(axis, Cplane) in FUN_180129b40 (l.197049) */
    double step_deg, start_deg, sweep_deg;   /* op +0x13a0 / +0x13a8 / +0x13b0, axial only (l.340351-340353) */
    double axis_len;        /* op +0x13b8: the tool-axis point = tip + unit * len (FUN_1802c7ca0 l.460193, FUN_18029f160 l.437281);
                               <= 0.001 -> tool dia / 2 (FUN_1802c7ca0 l.460041 axial); FUN_18029f160: <= tol -> dia / 2, < tol -> 3.0 */
    double chord_dev;       /* op +0x11d8 * 0.3 -> msurf_chord_dev (l.340325) */
    int comp_to_tip;        /* op +0x11d1 u8 -> comp_to_tip (l.339999) */
    double tool_dia, tool_r;/* op +0x2e8 / +0x2f0 */
    double clr; int clr_on; /* op +0x108 / +0x111 (clearance) */
    double retr; int retr_on;   /* op +0x118 / +0x121 (retract) */
    double fplane;          /* op +0x128 (feed plane) */
    int rapid_retract;      /* op +0x141 */
    double feed, plunge, retract_feed;   /* op +0x310 (init_feedrate), +0x318, +0x320 */
} MxR4Params;
int mx_r4_params(const uint8_t *rec, uint32_t n, MxR4Params *p, char *err, int errn);   /* 1 ok, 0 = not a 2017 Rotary op record */

/* One NCI g 11 move as bnci_wr_5ax (mccore @180090f40) stores it: +0x18 tip, +0x30 tool-axis point, +0x48 feed (-2 = rapid),
   +0x50 i16 code, +0x52 i16 kind (wr_five_axis @1808ce0a0's rule, mx_r4_kind), +0x58 unit tool axis. Coordinates in the Tplane
   (world_to_view of Tplane = Top: unchanged; other Tplanes / an active origin are refused by the writers here). */
typedef struct { double tip[3], axp[3], feed; int code, kind; double u[3]; } MxR4Move;
void mx_r4_encode(const MxR4Move *m, int32_t opid, uint8_t rec[MX_R4_NCI_N]);
int mx_r4_decode(const uint8_t *rec, size_t n, MxR4Move *m);   /* 1 = a g 11 record */
int mx_r4_kind(int code, int param6);                           /* wr_five_axis: +0x52 from the code and the caller's param_6 */

/* flow.tmp point (rd_temp_pt @18025fcc0: 3 doubles + i16 marker, 0x20 bytes): marker 0 / -4 = a point (followed by its tool-axis
   direction point), -1 gap, -2 new pass, -3 break, -100 end (FUN_1802c7ca0's switch l.460077-460212). */
typedef struct { double p[3]; int m; } MxR4Flow;
typedef struct { MxR4Move *m; int n, cap; } MxR4Out;
/* FUN_1802c7ca0(param_1) + FUN_1802cd040: the axial NCI writer over a flow stream; axial_flag = FUN_1802ca9d0's param_7 != 0 (code x2);
   short_gap = msurf_max_short_gap; tol = tol_exref. 1 ok, 0 refused (err). */
int mx_r4_axial_write(const MxR4Params *p, int axial_flag, const MxR4Flow *flow, int nflow, double short_gap, double tol,
                      MxR4Out *out, char *err, int errn);
void mx_r4_out_free(MxR4Out *o);

/* Regeneration of a stored op: always refused (the cutter-location engines are NOT PORTED); err = the reason with the sources. */
int mx_r4_regen(const uint8_t *rec, uint32_t n, char *err, int errn);
#endif
