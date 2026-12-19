#define _POSIX_C_SOURCE 200809L
#include "driver/frontend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The certificate includes every compiler input and the observed decision.
 * A diagnostic outside the expected class is an extraction error. */
static bool observe(const ScTargetInfo *target, unsigned id) {
    const char *first = id & 1 ? "p" : "&z";
    const char *second = id & 2 ? "p" : "&z";
    char x = id & 4 ? 'y' : 'x';
    char y = id & 8 ? 'y' : 'x';
    char use = id & 16 ? 'y' : 'x';
    const char *guard = id & 32 ? "if(c)" : "";
    const char *op = id & 64 ? "free" : "reset";
    const char *defer = id & 128 ? "defer { sc_print_i64(*h.x); }" : "";
    const char *replace = id & 256 ? "h.x=&z;" : "";
    char source[768];
    int n = snprintf(source, sizeof source,
        "struct Pair { const int *x; const int *y; }; "
        "int test(int c){arena a {int *p=arena_alloc(a,int); *p=7; int z=1; "
        "struct Pair h={%s,%s}; %s h.%c=h.%c; %s arena %s a; %s return *h.%c+c; }} "
        "int main(void){return test(0);}",first,second,guard,x,y,defer,op,replace,use);
    if (n < 0 || (size_t)n >= sizeof source) return false;
    ScFrontendSource input = {.path="authority.sc",.text=source,.length=(size_t)n};
    ScFrontend fe;
    char *diagnostics = nullptr;
    size_t size = 0;
    FILE *log = open_memstream(&diagnostics,&size);
    if (!log) return false;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,
                                             .target=target,.diagnostics=log});
    bool accepted = sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED;
    sc_frontend_destroy(&fe);
    if (fclose(log)) return false;
    bool valid = accepted ? !size : strstr(diagnostics,"error[SC0406]") != nullptr;
    for (char *s=diagnostics; (s=strstr(s,"error[")); s+=6)
        if (strncmp(s,"error[SC0406]",13)) valid=false;
    if (!valid) fprintf(stderr,"%u %s\n%s",id,source,diagnostics);
    free(diagnostics);
    return valid && printf("%s\n%d\n",source,accepted)>0;
}

int main(void) {
    ScTargetInfo target;
    if (!sc_target_parse("x86_64-linux-gnu",&target)) return 4;
    puts("GD12/1");
    for (unsigned id=0;id<512;++id)
        if (!observe(&target,id)) return 1;
    return fflush(stdout) ? 4 : 0;
}
