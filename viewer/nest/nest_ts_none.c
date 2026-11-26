/* nest_ts_none.c - built instead of the TrueShape back-end when viewer/nest/ts/ is not part of the tree (the public repository): Geometry Nesting's
   TrueShape mode says so and does nothing; Rectangular nesting is unaffected. */
#include <stdio.h>
#include "nest_job.h"

int (*nest_ts_cancel)(void);

int nest_engine_ts(const NestJob *job, NestOut *out, char *err, int errsz) {
  (void)job; (void)out;
  snprintf(err, (size_t)errsz, "nest_ts: TrueShape nesting is not included in this build. Use Rectangular nesting.");
  return 0;
}
