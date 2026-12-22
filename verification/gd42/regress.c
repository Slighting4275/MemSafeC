#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static const char reader[]="build/tests/gd42_check",proof[]="build/gd42/service.cert";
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
    char path[]="build/gd42/rejected.XXXXXX";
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
        int n=snprintf(expect,sizeof expect,"GD42 reject\t%u\t%s\n",row,name);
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
            if (fields!=6 || !strcmp(name,"release") || p==first || q==end) {
                n=snprintf(replacement,sizeof replacement,"%lu",!strcmp(name,"base")?1ul:v^1ul);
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
    const char *variants[]={"domain 511","B.copy 2","B.hole 0 0 0 0 0 16","miss.second 1 1 0 0 0 1",
        "actions 0 0 1 8 2 4 3 16 4 32 5 112 6 64 7 128 9 240",
        "actions 0 0 1 8 2 4 3 16 4 32 5 112 6 64 7 128 7 128",
        "actions 0 0 1 1 2 4 3 16 4 32 5 112 6 64 7 128 8 240",
        "probe.hit 136","recall.address 1","join.old.bytes 2",
        "origin.left 7 0 0 0 0 15","origin.right 9 0 0 0 0 20",
        "survivor.owner 2","survivor.read 2","entry.edges 3","token.pointers 2",
        "release 2 3 1 1 5 6","release 1 3 2 4 5 6","active.roots 384",
        "IH.size 1 1 0 0 0 1","older.share 1","field.byte 0 48 0 0 0 40",
        "consumer.slot 1 1 0 0 0 1","failed.access 1","service.count 1 1 1 0 1 1"};
    for (size_t j=0;j<sizeof variants/sizeof *variants;j++) {
        char name[60],pattern[70],expect[128];
        REQUIRE(sscanf(variants[j],"%59s",name)==1);
        snprintf(pattern,sizeof pattern,"\n%s ",name);
        const char *p=strstr(b.data,pattern);
        REQUIRE(p && !strstr(p+1,pattern));
        unsigned at=1;
        for (const char *l=b.data;l<=p;l++) at+=*l=='\n';
        snprintf(expect,sizeof expect,"GD42 reject\t%u\t%s\n",at,name);
        reject(b,p+1,strchr(p+1,'\n'),variants[j],1,expect);
        changed++;
    }
    const char *subject=strstr(b.data,"subject ");
    REQUIRE(subject);
    reject(b,subject+8,subject+9,"f",5,"GD42 invalid source binding\n");
    reject(b,b.data,b.data+1,"?",3,"GD42 malformed\t1\n");
    reject(b,strstr(b.data,"\nend\n")+1,b.data+b.size,"",4,"GD42 missing end\n");
    free(b.data);
    demand("build/gd42",nullptr,2,"GD42 proof I/O failure\n");
    demand(proof,"--unsupported",87,"GD42 unsupported demand\n");
    demand(proof,"--original",86,"GD42 unresolved\t03a\t425 arbitrary scheduled TokenRep\n");
    printf("GD42 rejected %u altered derivations and source, malformed, missing, I/O, unsupported, unresolved controls\n",changed);
}
