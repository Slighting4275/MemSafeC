/* GD21 only runs after the GD20 replay. Source pins bind the precise
 * subjects; independent operand checks below establish local lemmas. */
#define main earlier18
#include "gd18_source.c"
#undef main
#include "affine_consequence.h"
#include "driver/frontend.h"
#include "front/parse.c"
#include "backend/sha256.h"
#include "gd21_source.h"
#include "gd21_private.h"
#include "gd21_regions.h"
#include "gd21_induction.h"

enum { Layout=5, Slots=Layout+4*(NF+NA), Maps=Slots+32, Linear=Maps+24,
       Tables=Linear+13, Arguments=Tables+5, List=Arguments+6, Actions=List+9, Pending=Actions+20, Ranges=Pending+6, Edges=Ranges+9, Length=Edges+34 };
static const char *subject21(const char *path,const char *digest) {
    static char buf[4000000];
    FILE *f=fopen(path,"rb");
    if(!f)exit(4);
    size_t n=fread(buf,1,sizeof buf,f);
    if(ferror(f)||fclose(f))exit(4);
    if(!n||n==sizeof buf)exit(3);
    uint8_t hash[32];char hex[65];
    sc_sha256((uint8_t *)buf,n,hash);
    for(unsigned i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",hash[i]);
    if(strcmp(hex,digest)){fprintf(stderr,"unrecognized subject %s\n",path);exit(2);}
    buf[n]=0;return buf;
}
static bool compose(const Octet *b,bool report){
    enum { Base,LayoutRule,Frame,Probe,Call,Insert,History,Suffix,Copy,Merge,Prior,Nested,Control,Consumer,H,Replay };
    const char *names[]={"GD20","layout","typed-frame","probe","interner","insert","history","suffix","copy",
        "merge","prior","nested","control","consumer","h","replay"};
    unsigned direct=0,pairs=0,reach[16]={},open[16]={};
    const unsigned need[]={0,1<<Base,(1<<Base)|(1<<LayoutRule),(1<<LayoutRule)|(1<<Frame),
        (1<<LayoutRule)|(1<<Frame)|(1<<Probe),(1<<LayoutRule)|(1<<Frame)|(1<<Call),
        (1<<Call)|(1<<Insert),1<<History,1<<Suffix,1<<Copy,1<<Merge,1<<Base,(1<<Prior)|(1<<Nested),
        1<<Control,1<<Consumer,1<<H};
    for(unsigned i=0;i<16;i++){
        unsigned mask=half(b+2*i);
        if(mask>=(1u<<i)||mask!=need[i])return false;
        reach[i]=mask;
        if(i>=Merge&&i<=Consumer)open[i]=1u<<(i-Merge);
        for(unsigned j=0;j<i;j++)if(mask&(1u<<j)){
            reach[i]|=reach[j];open[i]|=open[j];direct++;
            if(report)printf("requires\t%s\t%s\n",names[i],names[j]);
        }
        for(unsigned j=0;j<i;j++)pairs+=(reach[i]>>j)&1;
        if(report)printf("rule\t%s\t%s\t%u\n",names[i],open[i]?"incomplete":"local",open[i]);
    }
    if(report)printf("support\tdirect=%u\tpairs=%u\topen-mask=%u\tuniversal=%u\n",direct,pairs,open[H],!open[H]);
    return b[32]==open[Replay]&&b[33]==!open[Replay];
}
static bool proof(const Octet *b,size_t n,Transfer op,bool report){
    return n==Length&&!memcmp(b,"GD21h",5)&&layout21(b+Layout)&&slot21(b+Slots)&&transfers(b+Maps)&&
        tables21(b+Tables,op)&&frames21(b+Arguments,b+Maps)&&induction21(b+Linear,b+List,op)&&
        actions21(b+Actions)&&pending21(b+Pending,op)&&ranges21(b+Ranges,op)&&compose(b+Edges,report);
}
int main(int argc,char **argv){
    if(argc!=6)return 4;
    Transfer op={};
    const char *parser=subject21(argv[1],"93b225fa1494aa34bb6eecf4be65a98a96273feeca9799b203216c6985da6504");
    parse_source(parser,&op);private21(parser);
    interner_source(subject21(argv[2],"c8f97de9a03801ed91eb87945915d410f4cfb39d2a8648677c10ef0d36d5890c"),&op);
    merge_source(subject21(argv[3],"c89ce76d43ba772ee39b3b8b270bcfad4723deef5c3815550f20912f43ceada6"),&op);
    subject21(argv[4],"5bdf68fa42b9af7334ef1f2399162d42db997df87c1a18526a70b786e5e88fdd");
    Octet b[Length+1];FILE *f=fopen(argv[5],"rb");
    if(!f)return 4;
    size_t n=fread(b,1,sizeof b,f);
    if(ferror(f)||fclose(f))return 4;
    if(!proof(b,n,op,true))return 1;
    for(unsigned i=0;i<n;i++){
        if(proof(b,i,op,false))return 1;
        b[i]^=255;
        if(proof(b,n,op,false)){fprintf(stderr,"unconstrained %u\n",i);return 1;}
        b[i]^=255;
    }
    for(unsigned i=1;i<16;i++){
        Transfer wrong=op;
        if(i&1)wrong.count=-1;
        if(i&2)wrong.link=5;
        if(i&4)wrong.decrement=0;
        if(i&8)wrong.step=10;
        if(proof(b,n,wrong,false))return 1;
    }
    for(unsigned i=Layout;i<n;i++){
        b[i]^=1;
        if(proof(b,n,op,false)){fprintf(stderr,"weak operand %u\n",i);return 1;}
        b[i]^=1;
    }
    printf("GD21\tconditional replay\t%zu bytes\t%zu refusals\tproduction correspondence incomplete\n",n,3*n-Layout+15);
    return ferror(stdout)?4:0;
}
