#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static const char reader[]="build/tests/gd41_check",proof[]="build/gd41/stack.cert";
static void demand(const char *path,const char *mode,int code,const char *expected) {
    Result r=run_command((const char *[]){reader,path,mode,nullptr});
    if (r.status!=code || r.out.size || r.err.size!=strlen(expected) || strcmp(expected,r.err.data)) {
        fprintf(stderr,"expected %d %sreceived %d %s%s",code,expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}
static void reject(Blob original,const char *here,const char *after,const char *replacement,
                   int code,const char *expected) {
    char path[]="build/gd41/rejected.XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"w");
    size_t before=(size_t)(here-original.data);
    REQUIRE(f && fwrite(original.data,1,before,f)==before && fputs(replacement,f)>=0 &&
            fputs(after,f)>=0 && !fclose(f));
    demand(path,nullptr,code,expected);
    REQUIRE(!unlink(path));
}
int main(void) {
    Blob b=read_file(proof);
    unsigned row=0,changed=0;
    for (char *line=b.data;*line;) {
        char *end=strchr(line,'\n');
        REQUIRE(end);
        row++;
        if (!strncmp(line,"end\n",4)) break;
        if (row<=2) { line=end+1; continue; }
        char name[60],expect[128],replacement[24];
        REQUIRE(sscanf(line,"%59s",name)==1);
        int n=snprintf(expect,sizeof expect,"GD41 reject\t%u\t%s\n",row,name);
        if (!strcmp(name,"source.bytes")) n=snprintf(expect,sizeof expect,"GD41 reject\t%u\tword.bytes\n",row+3);
        REQUIRE(n>0 && (size_t)n<sizeof expect);
        char *first=strchr(line,' ')+1;
        /* Mutate every component of finite tuples. For affine functions
         * alternate between changing a slope and a constant. */
        size_t fields=0;
        for (char *p=line;p<end;p++) fields+=*p==' ';
        for (char *p=first;p<end;) {
            char *q;
            unsigned long v=strtoul(p,&q,10);
            REQUIRE(q>p && q<=end);
            if (fields!=6 || p==first || q==end) {
                n=snprintf(replacement,sizeof replacement,"%lu",!strcmp(name,"fresh")?1ul:v^1ul);
                REQUIRE(n>0 && (size_t)n<sizeof replacement);
                reject(b,p,q,replacement,1,expect);
                changed++;
            }
            p=q+1;
        }
        line=end+1;
    }
    /* Alternate well-typed proposals at the seams, including equal-valued
     * wrong ranks, wrong live event and a nondecreasing subtree. */
    const char *variants[]={"IH.size 1 1 0 0 0 1","copy.parent 0 0 0 0 1 0",
        "return.event 0 0 0 0 1 0","failure 1 1 1 1 1","map.family 5","map.output 7",
        "selection.520 0","caller.roots 18","params.414 66","shared.links 2060",
        "value.links 76","return.child 31","return.family 29","retire.order 9 11 10 12",
        "ancestor.write 2","nested.family 25","source.older 1","return.right 0",
        "retained.event 0 0 0 1 0 1","field.dispose 1","history.reuse 1","domain 7"};
    for (size_t j=0;j<sizeof variants/sizeof *variants;j++) {
        char name[60],pattern[70],expect[128];
        REQUIRE(sscanf(variants[j],"%59s",name)==1);
        snprintf(pattern,sizeof pattern,"\n%s ",name);
        const char *p=strstr(b.data,pattern);
        REQUIRE(p && !strstr(p+1,pattern));
        unsigned at=1;
        for (const char *l=b.data;l<=p;l++) at+=*l=='\n';
        snprintf(expect,sizeof expect,"GD41 reject\t%u\t%s\n",at,name);
        reject(b,p+1,strchr(p+1,'\n'),variants[j],1,expect);
        changed++;
    }
    const char *subject=strstr(b.data,"subject ");
    REQUIRE(subject);
    reject(b,subject+8,subject+9,"f",5,"GD41 invalid source binding\n");
    reject(b,b.data,b.data+1,"?",3,"GD41 malformed\t1\n");
    reject(b,strstr(b.data,"\nend\n")+1,b.data+b.size,"",4,"GD41 missing end\n");
    free(b.data);
    demand("build/gd41",nullptr,2,"GD41 proof I/O failure\n");
    demand(proof,"--unsupported",87,"GD41 unsupported demand\n");
    demand(proof,"--original",86,"GD41 unresolved\t05c\t414 arbitrary shared stores and suspended roots\n");
    printf("GD41 rejected %u altered derivations and source, malformed, missing, I/O, unsupported, unresolved controls\n",changed);
}
