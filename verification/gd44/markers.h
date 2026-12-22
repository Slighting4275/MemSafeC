#ifndef GD44_MARKERS_H
#define GD44_MARKERS_H
#include <string.h>
static bool proof44_complete(const char *text) {
    static const char *const expected[]={
        "GD44 induction\tforward backward difference and forward recheck",
        "GD44 rejected 44 alterations and seven diagnostics",
        "GD44 MSC-024 projected private\t363 364 388 389 390 391\tquery loans and release",
        "GD44 MSC-024 projected fold\t502 561 462\tprivate destination and indexed handoff",
        "GD44 conditional\tpaired indices and quoted length\t03a open"
    };
    size_t seen=0;
    while (*text) {
        const char *end=strchr(text,'\n');
        if (!end) return false;
        if (!strncmp(text,"GD44 ",5)) {
            if (seen>=sizeof expected/sizeof *expected ||
                strlen(expected[seen])!=(size_t)(end-text) ||
                memcmp(expected[seen],text,(size_t)(end-text))) return false;
            seen++;
        }
        text=end+1;
    }
    return seen==sizeof expected/sizeof *expected;
}
#endif
