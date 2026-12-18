// planes_write - the part's MastercamPlanes archive (ASSOC 36, formats/planes_archive.md) written again with planes added
#ifndef PLANES_WRITE_H
#define PLANES_WRITE_H
#include "mcam_load.h"
/* B / N: the archive (record +0x68). ADD: planes made here (McamPlaneInfo: id, name, matrix, origin, ptype), appended to the map; COLOR = Plane +0x344.
   STRIP: the archive is a new part's template: its named planes (class 2, id > 7, not reserved: PlaneBase +0x118 0) are left out, as a new part has none.
   1 = *O (malloc) / *ON; 0 = ERR: not read to its end, or an id in use */
int planes_write_add(const uint8_t *b, size_t n, const McamPlaneInfo *add, int nadd, int color, int strip, uint8_t **o, size_t *on, char *err, size_t errn);
#endif
