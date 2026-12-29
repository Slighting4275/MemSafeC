#ifndef SC_DRIVER_LIBRARY_H
#define SC_DRIVER_LIBRARY_H

/*
 * emit-c --lib: a checked program as a C23 unit without main, to be linked into
 * another C program. The bootstrap uses it to build the compiler's own Safe C23
 * modules.
 */

#include "driver/frontend.h"
#include "driver/options.h"

/* Writes the unit to options->output_path, or stdout, and its C header to
 * options->library_header_path if set. Reports SC0006 for an output that cannot
 * be written and SC0016 for a program that has a main. fe must have reached
 * SC_STAGE_CHECKED with emit_library enabled, or emission fails with SC0016.
 * An optional export list is read only then, before either output opens.
 * It selects header declarations without changing the checked program.
 * library_split_dir selects staged, content-preserving partition output. */
[[nodiscard]] bool sc_library_emit(ScFrontend *fe, const ScDriverOptions *options);

#endif /* SC_DRIVER_LIBRARY_H */
