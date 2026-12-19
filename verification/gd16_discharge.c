#define main check_capacity
#include "gd11_alloc.c"
#undef main
#define main audit
#include "gd15_graph.c"
#undef main
#include "alignment_rules.h"

/* For every low prefix of slack - pad, borrow remains zero. On the
 * initial consecutive ones of slack, addition cancels the address bits. */
static bool bound(bool mask){
    if(!check_padding_induction())return false;
    for(unsigned bit=0;bit<=1;bit++)for(unsigned carry=0;carry<=1;carry++)
    for(unsigned slack=0;slack<=1;slack++){
        unsigned neg=(1-bit+carry)&1;
        unsigned pad=mask?(neg&slack):(neg|slack);
        unsigned borrow=0;
        sub(slack,pad,&borrow);
        if(borrow||(slack&&pad!=neg))return false;
    }
    return true;
}
static bool padding(const char *file){
    FILE *fp=fopen(file,"rb");
    if(!fp)exit(4);
    static char buf[1048576];
    size_t n=fread(buf,1,sizeof buf,fp);
    if(ferror(fp)||fclose(fp))exit(4);
    if(n==sizeof buf)exit(3);
    const char *sig="static inline size_t sc_rt_arena_padding(";
    const char *p=strstr(buf,sig);
    if(memchr(buf,0,n)||!p||strstr(p+1,sig)||
       !take(&p,"static inline size_t sc_rt_arena_padding(const uint8_t *base, size_t used, size_t align) {\n\n\n"
                "    return (size_t)(0 - ((uintptr_t)base + used)) "))exit(2);
    bool mask=take(&p,"&");
    if((!mask&&!take(&p,"|"))||!take(&p," (align - 1);\n}\n"))exit(2);
    return bound(mask)&&!bound(!mask);
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    if(check_capacity(argc,argv)||!padding(argv[1])||audit())return 1;
    unsigned c=node("capacity"),p=node("padding");
    if(!direct[c][p])return 1;
    for(unsigned i=0;i<count;i++)if(direct[p][i]||(i!=c&&direct[i][p]))return 1;
    direct[c][p]=false;
    memcpy(reach,direct,sizeof reach);
    for(unsigned k=0;k<count;k++)for(unsigned i=0;i<count;i++)
        for(unsigned j=0;j<count;j++)reach[i][j]|=reach[i][k]&&reach[k][j];
    unsigned edges=0,pairs=0;
    for(unsigned i=0;i<count;i++)for(unsigned j=0;j<count;j++){
        if(reach[i][j]!=(saved[i][j]&&j!=p))return 1;
        edges+=direct[i][j];
        pairs+=reach[i][j];
        if(saved[i][j])printf("GD16\t%s\t%s\t%s\n",names[i],names[j],
            reach[i][j]?(direct[i][j]?"direct":"indirect"):"proved-by-padding-induction");
    }
    fprintf(stderr,"GD16 capacity padding discharged, residual %u edges %u pairs\n",edges,pairs);
    return ferror(stdout)!=0;
}
