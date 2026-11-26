/* mcam_grp.h - the toolpath group block that follows the DB_ID sub 0xF record in a part file (X9 / 2017): u32 count, then per group its
 * 0x1ae0-byte op_group record followed by (record +0x110, i32) member entries of 0x17 bytes each. TpGrpList::WriteFileGroups (mccore
 * 0x180901d40, decomp/mccore_sections.c 1934-2190: the record SysFile::Write(.., 0x1ae0), then _Src[0x44] entries of 0x17 bytes for the
 * current version) / TpGrpList::RetrieveFileGroups (0x1808ff7c0, l.1636-1639 of the same file: SysFile::Read(.., 0x17) per entry). A
 * group with members makes the block longer than count * 0x1ae0 (16 of the 2017 corpus parts: the memory table's DB_ID sub 0xE record
 * follows the members). Header only (ours). */
#ifndef MCAM_GRP_H
#define MCAM_GRP_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define MCAM_GRP_REC 0x1ae0
#define MCAM_GRP_REC_2020 0x2ab8    /* ours, measured: file major 0x16 and up (2019+ ... 2025 samples): the op_group record is 0x2ab8, no members in the samples */
extern size_t *mcam_fr_end; extern size_t mcam_fr_n;   /* the end offsets (in the unwrapped stream) of the frames kept by mcam_unwrap_2020: a solid's tail ends at one */
extern size_t mcam_mt_hdr;        /* the memory table entry header: 0x28, 0x30 in 2019+ parts (measured: the terminator block of the 2025 samples) */
extern size_t mcam_grp_rec;         /* the record size of the part being read: MCAM_GRP_REC, or MCAM_GRP_REC_2020 (set by mcw_open / the loader from the header major) */
#define MCAM_GRP_MEMBER 0x17

/* the block at P (AVAIL bytes from there): its length, 0 when it does not fit; *NRECS (NRECS may be NULL) = the group count, RECS (may be
   NULL) the first MAXRECS group records */
static inline size_t mcam_grp_block(const uint8_t *p, size_t avail, const uint8_t **recs, int maxrecs, int *nrecs) {
    if (nrecs) *nrecs = 0;
    if (avail < 4) return 0;
    uint32_t ng; memcpy(&ng, p, 4);
    size_t off = 4;
    for (uint32_t k = 0; k < ng; k++) {
        if (avail - off < mcam_grp_rec) return 0;
        const uint8_t *g = p + off; int32_t nm; memcpy(&nm, g + 0x110, 4);
        if (nrecs) { if (recs && *nrecs < maxrecs) recs[*nrecs] = g; (*nrecs)++; }
        off += mcam_grp_rec;
        if (nm < 0 || (size_t)nm > (avail - off) / MCAM_GRP_MEMBER) return 0;
        off += (size_t)nm * MCAM_GRP_MEMBER;
    }
    return off;
}
/* Part files newer than Mastercam 2017 (decision FV-1): refused, with Mastercam's own message. The file major is the header entity's
 * +0x6a byte (get_file_version -> FUN_18006f890, decomp/mccore_dbread.c:8-110: u32 0x98, class 0x200, +0x68 == 8; l.80 returns +0x6a),
 * reported by GetMastercamFileVersion(M) (decomp/mccore_fileio.c:2105-2206). Mastercam's own is current_version[2] (DAT_18143d54a,
 * set to 0x13 - minor 0x45 - by FUN_1808c4ce0, decomp/units/core_units.c:834). A larger file major is refused:
 *   DoFileOpen (mccore 0x1803475b0, decomp/mastercam_filedlg.c:850-857): post_warning(mccoreres 5280) and returns failure; nothing
 *     was read (get_db is not called), the current part stays;
 *   the Open dialog (DoFileDialog 0x180342110 with the open flag, called by OpenFile l.2818 / PromptForFileToOpen l.2408; l.413-424):
 *     MCMessageBox(5280 + "\n" + 5301, MB_OK) and the dialog opens again (its loop), so another file or Cancel.
 * Nothing else is offered (no conversion; the Save As dialog's "newer release" prompt 5515 / 5517, l.381-395, is for overwriting).
 * The threshold here is FV-1's "file major 0x16 and up" (formats/user_decisions.md), not Mastercam's 0x13: the 2018 parts (major
 * 0x14, read with their measured layout - formats/transform_toolpath.md, the drafting corpus tests) keep opening; Mastercam 2017
 * itself refuses them too (MCAM_CUR_MAJOR). Header only (ours): every reader that opens a part file by its path checks it. */
#include <stdlib.h>
#define MCAM_CUR_MAJOR 0x13         /* Mastercam 2017's own file major (current_version[2]) */
#define MCAM_REFUSE_MAJOR 0x16      /* FV-1: refused from this file major up */
#define MCAM_NEWER_MSG "The part file cannot be loaded because it is from a newer release of Mastercam. A new part file will be opened instead."   /* mccoreres 5280 */
#define MCAM_NEWER_SELECT "Please select a different file."                                                                                       /* mccoreres 5301 */
/* A part from Mastercam 2019+ (file major 0x16 and up; samples: 2025, major 0x1e): after the 0x9c-byte header record the file is a sequence of frames - u32 1,
 * u32 header size (0x28 for the first ones, 0x34 after), u32 0, u32 payload length, u32 0, "Mark" + 16 bytes, then the payload. The payloads are the 2017-style records
 * (and the out-of-band blocks) back to back, so the frames only have to be removed. Not records, dropped: the first frame (8 bytes, 1b 00 00 00 da 00 00 00 - the
 * real version), every 8-byte frame, and a block whose second word is 0x24 with a GUID string (a metadata chunk). Ours, measured on 17 files of the 2025 Signature
 * Parts (2026-11-23, formats/mcam_2020.md); user: "if we can get it to open that would be desired" (FV-1 relaxed for these). Returns a new buffer or NULL. */
static inline uint8_t *mcam_unwrap_2020(const uint8_t *d, size_t len, size_t *outn) {
    if (len < 0x9c + 0x28) return NULL;
    uint32_t v, hs; memcpy(&v, d + 0x9c, 4); memcpy(&hs, d + 0x9c + 4, 4);
    if (v != 1 || hs < 0x18 || hs > 0x100 || memcmp(d + 0x9c + 0x14, "Mark", 4)) return NULL;
    uint8_t *o = (uint8_t *)malloc(len); if (!o) return NULL;
    size_t on = 0, off = 0x9c; int first = 1;
    free(mcam_fr_end); mcam_fr_end = (size_t *)malloc(sizeof(size_t) * (len / 16 + 2)); mcam_fr_n = 0;
    while (off + 0x14 <= len) {
        uint32_t ver, h, z, pl; memcpy(&ver, d + off, 4); memcpy(&h, d + off + 4, 4); memcpy(&z, d + off + 8, 4); memcpy(&pl, d + off + 12, 4);
        if (ver != 1 || h < 0x18 || h > 0x100 || off + h + pl > len) break;
        const uint8_t *p = d + off + h; uint32_t L = 0, c = 0;
        if (pl >= 4) memcpy(&L, p, 4);
        if (pl >= 8) memcpy(&c, p + 4, 4);
        int meta = pl == 8 || (pl >= 8 && c == 0x24 && (size_t)L + 4 != pl);
        if (!first && !meta) { memcpy(o + on, p, pl); on += pl; if (mcam_fr_end) mcam_fr_end[mcam_fr_n++] = on; }
        first = 0; off += h + pl;
    }
    if (off != len || on < 0x9c) { free(o); return NULL; }
    *outn = on; return o;
}
/* the end of the frame that holds offset AT of the unwrapped stream (0 = none known) */
static inline size_t mcam_frame_end(size_t at) {
    size_t lo = 0, hi = mcam_fr_n;
    while (lo < hi) { size_t mid = (lo + hi) / 2; if (mcam_fr_end[mid] > at) hi = mid; else lo = mid + 1; }
    return lo < mcam_fr_n ? mcam_fr_end[lo] : 0;
}
static inline int mcam_part_newer(const uint8_t *d, size_t len) {     /* 1 = a part header whose file major is refused (FV-1) */
    if (len < 4 + 0x6c) return 0;
    uint32_t hl, cls; uint16_t sub; memcpy(&hl, d, 4); memcpy(&cls, d + 4, 4); memcpy(&sub, d + 4 + 0x68, 2);
    return hl == 0x98 && cls == 0x200 && sub == 8 && d[4 + 0x6a] >= MCAM_REFUSE_MAJOR;
}
#endif
