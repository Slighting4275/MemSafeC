#include "driver/output.h"

FILE *sc_output_open(ScDiagEngine *diag, const char *path) {
    if (path == nullptr) return stdout;
    FILE *out = fopen(path, "wb");
    if (out == nullptr) sc_diag_error(diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0), "failed to open output file");
    return out;
}

bool sc_output_close(ScDiagEngine *diag, FILE *out, bool written) {
    written &= fflush(out) == 0 && ferror(out) == 0;
    if (out != stdout) written &= fclose(out) == 0;
    if (!written) sc_diag_error(diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0), "failed to write output file");
    return written;
}
