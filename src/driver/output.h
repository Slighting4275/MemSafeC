#ifndef SC_DRIVER_OUTPUT_H
#define SC_DRIVER_OUTPUT_H

/*
 * The text files the compiler writes. A write can fail as late as the close,
 * so whoever opens one here ends it here too, and success means that every
 * byte reached the file.
 */

#include "common/diag.h"

#include <stdio.h>

/* Opens path for writing, or takes stdout if path is null. Reports SC0006 and
 * returns nullptr if it cannot be opened. */
[[nodiscard]] FILE *sc_output_open(ScDiagEngine *diag, const char *path);

/* Flushes out and closes it unless it is stdout. False, with SC0006 reported,
 * if a write failed or the caller passes written = false. */
[[nodiscard]] bool sc_output_close(ScDiagEngine *diag, FILE *out, bool written);

#endif /* SC_DRIVER_OUTPUT_H */
