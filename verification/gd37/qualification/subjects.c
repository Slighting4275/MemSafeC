/* Partition the frozen 1,433-item manifest into the four historical
 * invocation lists. Keep argv order and diagnostic paths unchanged. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    FILE *out[5];
    const char *paths[]={"subjects","subjects12","subjects13","subjects919","generated.sha256"};
    const size_t expected[]={921,512,920,919,294};
    size_t count[5]={};
    for (size_t i=0;i<5;i++) {
        out[i]=fopen(paths[i],"w");
        if (!out[i]) return 2;
    }
    char line[512];
    while (fgets(line,sizeof line,stdin)) {
        if (strspn(line,"0123456789abcdef")!=64 || strncmp(line+64,"  ",2)) return 1;
        const char *path=line+66;
        if (!*path || strcmp(path+strspn(path,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-"),"\n"))
            return 1;
        bool separate=!strncmp(path,"build/final/corpus12/",21);
        bool gd14=!strcmp(path,"verification/gd14.sc\n");
        bool gd13=!strcmp(path,"verification/gd13_stream.sc\n");
        bool include[]={!separate,separate,!separate&&!gd14,!separate&&!gd14&&!gd13,
                        !strncmp(path,"build/tests/",12)};
        for (size_t i=0;i<5;i++) if (include[i]) {
            if (fputs(i==4?line:path,out[i])<0) return 2;
            count[i]++;
        }
    }
    if (ferror(stdin)) return 2;
    for (size_t i=0;i<5;i++) {
        if (fclose(out[i])) return 2;
        if (count[i]!=expected[i]) return 1;
    }
    return 0;
}
