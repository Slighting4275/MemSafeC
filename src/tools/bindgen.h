#ifndef SC_TOOLS_BINDGEN_H
#define SC_TOOLS_BINDGEN_H

#include <stdio.h>

[[nodiscard]] bool sc_run_bindgen(const char *header_path, FILE *out);

#endif /* SC_TOOLS_BINDGEN_H */
