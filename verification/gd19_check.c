#include <stdint.h>
#include "backend/sha256.h"
#define main replay18_main
#include "gd18_source.c"
#undef main
#include "gd19_scope.h"
#include "gd19_walk.h"
#include "gd19_graph.h"

static bool exact19(const char **s,const char *t){
    if(strncmp(*s,t,strlen(t)))return false;
    *s+=strlen(t);return true;
}
static bool alt(const char **s,const char *x,const char *y,bool *flag){
    *flag=exact19(s,x);
    return *flag||exact19(s,y);
}
#define GD19_ALLOCATOR_ONLY
#define take exact19
#include "gd17_storage.h"
#undef take

/* Sum the per-bit equality after multiplication by 2^i. Interior
 * carries cancel. Overflow iff the positive carry survives every bit.
 * The negative recurrence recovers the parent on a nonempty stack. */
static bool arithmetic19(const unsigned char *w){
    for(int k=0;k<2;k++){
        int sign=k?-1:1;
        for(int a=0;a<2;a++)for(int x=0;x<2;x++){
            int r=w[4*k+2*a+x];
            if(r>3||x+sign*a!=(r&1)+sign*2*(r>>1))return false;
            if((r>>1)!=(a&&(k?!x:x)))return false;
        }
    }
    return true;
}

/* A symbolic stack is nil or a fresh allocation consed onto an arbitrary
 * earlier stack. Free query classes are new, parent and strict prefix.
 * The field equations are interpreted before abstracting back to depth. */
static bool stack19(const unsigned char *nodes,Scope19 op){
    unsigned covered=0;
    for(unsigned step=0;step<4;step++){
        unsigned rule=nodes[3*step],in=nodes[3*step+1],out=nodes[3*step+2];
        if(rule>3||(covered&(1u<<rule))||in>step)return false;
        unsigned shape=in?nodes[3*in-1]:0;
        if(in&&!shape)return false;
        if(rule==0){
            if(in||out!=1)return false; /* nil satisfies generic chain */
        }else if(rule==1){
            if(shape!=1||out!=2)return false;
            /* Names are distinct by arena separation. Nil and non-nil
             * have different parent witnesses. Depth d is symbolic. */
            for(unsigned nil=0;nil<2;nil++){
                unsigned top=nil?0:1,child=2;
                unsigned parent=op.parent?top:0,depth_delta=op.pre?1:0;
                unsigned root=op.publish?child:0;
                if(parent!=top||depth_delta!=1||root!=child)return false;
                for(unsigned q=1;q<=3;q++){
                    bool old=q==top||(q==3&&!nil);
                    bool post=q==root||(parent&&old);
                    if(post!=(old||q==child))return false;
                }
            }
        }else if(rule==2){
            if(shape!=2||out!=1||!op.pop)return false;
            /* Restoring the saved link and subtracting one is the
             * inverse of cons. The suffix loop changes only var_count. */
        }else if(shape!=1||out||!op.guard)return false;
        covered|=1u<<rule;
    }
    return covered==15;
}

static bool projections19(const unsigned char *step){
    for(unsigned k=0;k<8;k++)if(step[k]>3)return false;
    /* Representatives 0,1,2,3+n. Check both the base transition and
     * zero slope of the saturated class under every constructor. */
    for(unsigned i=0;i<4;i++)for(unsigned append=0;append<2;append++){
        unsigned result=step[2*i+append];
        if(result>3||result!=(i==3?3:i+append))return false;
        for(unsigned j=0;j<4;j++){
            unsigned l=i,r=j;
            for(unsigned t=0;t<j;t++)l=step[2*l+1];
            for(unsigned t=0;t<i;t++)r=step[2*r+1];
            if(l!=r)return false;
        }
    }
    return true;
}
static bool obligations19(unsigned inv){
    /* State of an arbitrary leaf: initialized, represented may, owed.
     * Conditional stores and joins preserve correlation per predecessor. */
    if(!(inv&1))return false;
    for(unsigned i=0;i<8;i++)if(inv&(1u<<i)){
        bool live=i&1,may=i&2,due=i&4;
        if(live!=due||(live&&!may))return false;
        for(unsigned action=0;action<6;action++){
            bool install=action==1||action==2,remove=action==3||action==4;
            bool old_drop=due&&(install||action==4);
            bool moved=live&&action==3;
            bool next=install||(live&&!remove);
            bool abstract=install||(may&&!remove)||action==5||(action==3&&may);
            unsigned after=next+2*abstract+4*next;
            if(!(inv&(1u<<after))||due+install!=old_drop+moved+next)return false;
        }
    }
    return true;
}
static bool proof19(const unsigned char *w,Scope19 op){
    return arithmetic19(w)&&stack19(w+8,op)&&projections19(w+20)&&obligations19(w[28])&&
           w[29]==op.entries&&w[30]==op.literals&&w[31]==0;
}
static unsigned char digests[160];
static const char *input19(const char *file,unsigned i){
    static char data[8000000];
    FILE *f=fopen(file,"rb");
    if(!f)exit(4);
    size_t n=fread(data,1,sizeof data,f);
    if(ferror(f)||fclose(f))exit(4);
    if(!n||n==sizeof data)exit(3);
    if(memchr(data,0,n))exit(5);
    data[n]=0;sc_sha256((const uint8_t *)data,n,digests+32*i);
    return data;
}
static bool verify19(const unsigned char *b,size_t n,Scope19 op){
    return n==197&&!memcmp(b,"GD19h",5)&&!memcmp(b+5,digests,160)&&proof19(b+165,op);
}
#ifdef GD20_REPLAY
#define main gd19_replay
#endif
int main(int argc,char **argv){
    if(argc!=7)return 4;
    const char *lower=input19(argv[1],0);
    Scope19 op=scope19(lower);
    const char *a=input19(argv[2],1);
    ArenaRule ar={};
    const char *p=locate(a,"void sc_arena_init(ScArena *arena, size_t default_chunk_size) {",1);
    EXPECT(void sc_arena_init(ScArena *arena,size_t default_chunk_size){
        arena->head=nullptr;arena->default_chunk_size=default_chunk_size>=SC_ARENA_MIN_CHUNK?default_chunk_size:SC_ARENA_MIN_CHUNK;
        arena->total_allocated=0;}
        void sc_arena_destroy(ScArena *arena){ScArenaChunk *cur=arena->head;
        while(cur!=nullptr){ScArenaChunk *next=cur->next;free(cur->data);free(cur);cur=next;}
        arena->head=nullptr;arena->total_allocated=0;});
    if(!cursor(locate(a,"static void sc_arena_oom(void) {",1),&ar)||
       !allocate(locate(a,"void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align) {",1),&ar)||
       !storage(ar))return 1;
    const char *registry=input19(argv[3],2);
    locate(registry,"\nh\tscope entry\tscope\tvalid parent\tstorage available\tpush child\tlink parent\tempty\tsc_enter_scope\t4,8,9\tarena allocation and depth\n",1);
    const char *front=input19(argv[4],3);
    locate(front,"return sc_lower_to_mir(&fe->arena, &fe->intern, &fe->diag, &fe->sema, &fe->tu, &fe->mir);",1);
    locate(front,"sc_arena_init(&fe->arena, 64 * 1024);",1);
    locate(front,"sc_arena_destroy(&fe->arena);",1);
    locate(front,"sc_arena_reset(&fe->arena",0);
    const char *region=input19(argv[5],4);
    locate(region,"static bool sc_region_store(",1);
    if(!closure19(walk19(region)))return 1;
    for(unsigned f=0;f<63;f++)if(closure19((Walk19){f&1,f&2,f&4,f&8,f&16,f&32}))return 1;
    FILE *f=fopen(argv[6],"rb");
    if(!f)return 4;
    unsigned char b[198];
    size_t n=fread(b,1,sizeof b,f);
    if(ferror(f)||fclose(f))return 4;
    if(n!=197)return 5;
    if(!verify19(b,n,op))return 1;
    for(size_t i=0;i<n;i++){
        if(verify19(b,i,op))return 1;
        b[i]^=255;
        if(verify19(b,n,op))return 1;
        b[i]^=255;
    }
    for(unsigned m=0;m<31;m++){
        Scope19 bad={op.entries,op.literals,m&1,m&2,m&4,m&8,m&16};
        if(verify19(b,n,bad))return 1;
    }
    puts("domain\tleaves\tdirect\tpairs\topen-helpers");
    dependencies19("docs/verification/gd18/local.tsv",0);
    dependencies19("docs/verification/gd18/strict.tsv",1);
    printf("GD19 scope induction %u entries, %u MIR initializers, %zu bytes, %zu refusals\n",
        op.entries,op.literals,n,2*n+31);
    return 0;
}
