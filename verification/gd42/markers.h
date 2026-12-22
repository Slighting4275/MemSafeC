#ifndef GD42_MARKERS_H
#define GD42_MARKERS_H
/* Check the captured proof stream independently of the proposal and reader.
 * Parallel Make may interleave other recipes between these complete lines. */
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static bool proof42_complete(const char *output) {
    static const char *const lines[]={
        "GD42 rejected ",
        "GD42 restricted generated spelling\tidentifier concatenation inside unary loans\t345-347 600 414 529 534 581",
        "conditional\tsame epoch and classified service actions\tprior ID and current spelling through 520",
        "open\t03a 03b 03c 05c 06a 06b 12b\tarbitrary scheduled payloads, stores and roots"
    };
    static const char suffix[]=" altered derivations and source, malformed, missing, I/O, unsupported, unresolved controls";
    size_t expected=0;
    for (const char *line=output; *line;) {
        const char *end=strchr(line,'\n');
        if (!end) return false;
        for (size_t i=0;i<sizeof lines/sizeof *lines;i++) {
            size_t n=strlen(lines[i]);
            if (strncmp(line,lines[i],n)) continue;
            if (i!=expected) return false;
            const char *p=line+n;
            if (i==0) {
                if (strncmp(p,"367 ",4)) return false;
                p+=strspn(p,"0123456789");
                if (strncmp(p,suffix,sizeof suffix-1)) return false;
                p+=sizeof suffix-1;
            }
            if (p!=end) return false;
            expected++;
            break;
        }
        line=end+1;
    }
    return expected==sizeof lines/sizeof *lines;
}
#endif
