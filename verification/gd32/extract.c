/* Verification-only cuts. Each insertion must occur at a unique site. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char unit[2000000];
static const char *cursor;
static void insert(const char *at,const char *extra){
    const char *q=strstr(cursor,at);
    if(!q||strstr(q+1,at))exit(2);
    fwrite(cursor,1,q-cursor,stdout);
    puts(extra);
    cursor=q;
}
int main(void){
    FILE *f=fopen("build/gd30/trace.inc","rb");
    if(!f||fread(unit,1,sizeof unit,f)>=sizeof unit||!feof(f)||ferror(f)||fclose(f))return 2;
    cursor=unit;
    insert("    if (arg->expanded) return true;",
        "    if(arg->expanded) printf(\"hit %zu\\n\",arg->expansion.len);");
    insert("    return ok;\n}\n\nstatic bool sc_pp_read_args",
        "    CHECK(arg->expanded); printf(\"child %d %zu\\n\",ok,arg->expansion.len);");
    insert("                        if (!sc_pp_add_replacement(pp, out, sub))",
        "                        struct Watch32 w32=before32(pp,raw,arg,out,adjacent_paste,j,tok.has_leading_space);");
    insert("                    }\n                    continue;\n                }\n                replacement.token.kind",
        "                        after32(pp,out,w32);");
    insert("    for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);",
        "    printf(\"dispose %d %zu\\n\",ok,count);");
    fputs(cursor,stdout);
    return ferror(stdout);
}
