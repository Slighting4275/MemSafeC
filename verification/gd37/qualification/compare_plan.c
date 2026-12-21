#define _POSIX_C_SOURCE 200809L
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Evidence-only. Require exact agreement with previously launched jobs.
   Keep private invocation paths out of distributable status tables. */
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"plan comparison failed at %d in %s row %u\n", __LINE__, name, n); exit(1); } } while (0)
static void inspect(const char *name,unsigned count, const int *expected, size_t length, bool private_log) {
    unsigned n=0;
    char file[128], planned[16384], seen[16384];
    CHECK(snprintf(file,sizeof file,"%s.plan",name)>0);
    FILE *a=fopen(file,"r");
    CHECK(snprintf(file,sizeof file,"%s.status",name)>0);
    FILE *b=fopen(file,"r");
    CHECK(a && b && count<=length);
    while (fgets(planned,sizeof planned,a)) {
        n++;
        CHECK(n<=count && fgets(seen,sizeof seen,b));
        char *command=strchr(planned,'\t'), *code=strchr(seen,'\t');
        CHECK(command && code && strchr(command,'\n'));
        *command++=0;
        *code++=0;
        CHECK(!strcmp(planned,seen));
        char *actual;
        long value=strtol(code,&actual,10);
        CHECK(actual!=code && *actual++==' ' && !strcmp(command,actual));
        CHECK(value==expected[n-1]);
        char prefix[4096];
        CHECK(getcwd(prefix,sizeof prefix) && strlen(prefix)+1<sizeof prefix);
        strcat(prefix,"/");
        const char *log=planned;
        if (!strncmp(log,prefix,strlen(prefix))) log+=strlen(prefix);
        if (!strncmp(log,"../",3)) log+=3;
        CHECK(!strchr(log,'\t') && !strstr(log,"..") && *log!='/');
        FILE *f=fopen(log,"rb"); CHECK(f && !fclose(f));
        printf("%s\t%ld\t%s",log,value,private_log?"build/tests/gd30_private [restricted inputs]\n":command);
    }
    CHECK(feof(a) && !ferror(a) && n==count && fgetc(b)==EOF && !ferror(b));
    CHECK(!fclose(a) && !fclose(b));
}
int main(void) {
    const int main_runs[13]={[11]=2}, extracts[32]={[20]=86,[29]=86},
        legacy[3]={2,2,0}, aliases[10]={}, older[4]={1,1,1,1}, corrected[4]={0,0,1,1};
    puts("record\texit\tcommand");
    inspect("B",32,extracts,32,false);
    inspect("C",32,extracts,32,false);
    inspect("alias",10,aliases,10,false);
    inspect("legacy",3,legacy,3,false);
    inspect("private",4,older,4,true);
    inspect("post",4,corrected,4,true);
    inspect("main",13,main_runs,13,false);
    inspect("test",1,legacy,3,false);
    return fflush(stdout)!=0;
}
