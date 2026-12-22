#ifndef GD43_MARKERS_H
#define GD43_MARKERS_H
#include <string.h>
static bool proof43_complete(const char *text) {
    static const char *const expected[]={
        "GD43 direct\tconstructor flow and hide pointer classes",
        "GD43 inductive\tpending word and outstanding reads under compatible steps",
        "GD43 origins\tconstructor mask upper bound\t63",
        "GD43 rejected 101 alterations and eight diagnostic controls",
        "GD43 conditional\t590 579 425 445 408 520\tcurrent carrier and compatible service steps",
        "GD43 restricted\tmixed body and suffix\tarbitrary occurrence through raw selection"
    };
    size_t seen=0;
    while (*text) {
        const char *end=strchr(text,'\n');
        if (!end) return false;
        if (!strncmp(text,"GD43 ",5)) {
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
