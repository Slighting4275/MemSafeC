/* Independently replay GD22-24 over the actual input, including the
   term evaluator. The producer has no dependency on any checker. */
#define GD24_DRIVER gd24_driver
#include "gd24_check.c"
#include "gd25_subject.h"
#include "gd25_wire.h"
#include "gd25_entry.h"
#include "gd25_orders.h"
#include "gd25_effects.h"
#include "gd25_paths.h"
#include "gd25_lifetime.h"

static bool import25(Proof25 *p){
    Context24 *c=&p->parent;
    if(!import24(c))return false;
    inventory24(c->residual);
    if(!load_arm(c,0)||!load_arm(c,1))return false;
    read_input("build/gd24/witness.tsv");
    require("witness\tbindgen raw relocated empty generated invalid decimal miss rehash-hit\n");
    binary24("build/tests/gd24_join.cert",&p->join,sizeof p->join);
    if(!qualify24(c,&p->join,false))return false;
    /* The GD25 newline guard changes the manifest. Permit differences
       only at the manifest hash and its two transitive references. */
    Join24 old;
    binary24("verification/gd25-base/gd24_join.cert",&old,sizeof old);
    for(unsigned g=0;g<2;++g){
        Edge24 previous;
        binary24(g?"verification/gd25-base/gd24_grow.cert":"verification/gd25-base/gd24_keep.cert",
                 &previous,sizeof previous);
        U25 hash[32];
        sc_sha256((U25*)&previous,sizeof previous,hash);
        if(memcmp(hash,old.input[g],32))return false;
        memcpy(previous.inputs[0],c->hashes[0],32);
        if(memcmp(&previous,c->arms+g,sizeof previous))return false;
        memcpy(old.input[g],c->edgehash[g],32);
    }
    if(memcmp(&old,&p->join,sizeof old))return false;
    sc_sha256((U25*)&p->join,sizeof p->join,p->digest);
    decode25(&p->source);
    for(unsigned j=0;j<3;++j)if(c->src.keys[j]!=p->source.length[j])return false;
    return true;
}
#ifndef GD25_DRIVER
#define GD25_DRIVER main
#endif
int GD25_DRIVER(int argc,char **argv){
    if(argc!=2)return 4;
    Proof25 p={};
    if(!import25(&p))return 1;
    Prefix25 a;
    binary24("build/tests/gd25_prefix.cert",&a,sizeof a);
    State25 states[6];
    if(!orders25(&p,&a,states,true))return 1;
    for(size_t i=0;i<sizeof a;i++){
        Prefix25 bad=a;
        ((U25*)&bad)[i]^=255;
        if(orders25(&p,&bad,states,false)){fprintf(stderr,"unconstrained prefix %zu\n",i);return 1;}
    }
    Prefix25 dup=a;
    dup.order[1]=a.order[0];
    if(orders25(&p,&dup,states,false))return 1;
    puts("file25\topen,seek,tell => SC0005,false\tcalloc,temp,copies,lines,excess => terminal");
    puts("line25\tfirst-excess=4294967295\twrap and early-stop mutations refused");
    printf("A\torders=6/6\tconditional-on-host-services\tinternal=0\trefusals=%zu\n",sizeof a+1);
    if(!strcmp(argv[1],"prefix"))return ferror(stdout)?4:0;
    if(!strcmp(argv[1],"lifetime"))return !orders25(&p,&a,states,false)||!lifetime_replay25(&p,states,&a)||ferror(stdout);
    return 4;
}
