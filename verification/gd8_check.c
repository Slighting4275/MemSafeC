/* Offline GD8 translation validator. Only the wire layout is shared.
 * Row numbers are the explicit administrative alignment witness. */
#include "gd8_wire.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const unsigned char source[]={
#embed "gd8.sc"
};
enum { N=229,H=86 };
static Image8 image;
static const unsigned start[]={0,55,59,82,101,112,113,165,175,176,193,203,204,208,218,219,N};
static const unsigned edges[][2]={{1},{2,3},{4,5},{0},{7,8},{6},{10,11},{9},{9},{6},{1},{12},{13,14},{3},{15},{1}};
typedef struct { unsigned bits; bool bad; } Value;
static Value state[N][H];
static bool use[N][H],kill[N][H],live[N][H],edge[N][N];
static Range8 in[N],out[N][2],drop[N];
static unsigned issue[N],local[N],origin[N];
static bool noisy=true;
#define check(x) do {if(!(x)){if(noisy)fprintf(stderr,"GD8 premise line %d\n",__LINE__);return false;}}while(0)
static void move(unsigned i,unsigned dst,unsigned src,unsigned width,bool weak,bool summary){
    if(src)in[i]=(Range8){src,width,summary,0};
    out[i][0]=(Range8){dst,width,weak,0};
}
static void rules(void){
    /* Set has a scalar leaf followed by one summary lane for both
       indexed cells. Aggregate literals initialize in source order. */
    move(16,75,0,2,false,false);
    move(18,77,0,1,false,false);
    move(26,77,13,1,false,false);
    move(27,75,77,1,false,false);
    move(29,78,0,1,false,false);
    move(31,79,0,1,false,false);
    move(39,79,17,1,false,false);
    move(40,78,79,1,true,false);
    move(42,80,0,1,false,false);
    move(50,80,20,1,false,false);
    move(51,78,80,1,true,false);
    move(52,76,78,1,false,false);
    move(54,73,75,2,false,false);
    move(68,73,24,1,false,false);
    move(74,27,73,1,false,false);
    move(78,74,27,1,true,false);
    move(86,70,74,1,false,true);
    move(125,43,73,1,false,false);
    move(133,82,0,1,false,false);
    move(141,82,48,1,false,false);
    move(142,81,82,1,false,false);
    move(143,81,82,1,false,false);
    move(147,84,0,1,false,false);
    move(151,52,74,1,false,true);
    move(154,84,52,1,false,false);
    move(155,83,84,1,false,false);
    move(156,83,84,1,false,false);
    move(186,74,36,1,true,false);
    out[186][1]=(Range8){73,1,1,0};
    move(196,57,73,1,false,false);
    move(211,62,73,1,false,false);
    move(222,65,73,1,false,false);
    drop[144]=(Range8){81,1,0,0};
    drop[202]=drop[217]=drop[228]=(Range8){83,1,0,0};
    unsigned loans[][2]={{9,8},{23,13},{36,17},{47,20},{64,24},{103,30},{115,41},{138,48},{168,34},{181,36}};
    for(unsigned j=0;j<10;j++){
        unsigned i=loans[j][0];
        /* Bit 7 is the object that arena_alloc returned in an earlier run. */
        issue[i]=1u<<(j+(j>6));
        local[i]=loans[j][1];
        if((j>=1&&j<=4)||j==7)use[i][j==7?40:7]=true;
    }
    unsigned copies[][3]={{13,7,8},{21,12,7},{34,16,7},{45,19,7},{62,23,7},{94,72,7},
        {107,29,30},{118,40,41},{122,42,40},{136,47,40},{173,29,34},{179,35,29}};
    for(unsigned j=0;j<sizeof copies/sizeof *copies;j++){
        unsigned i=copies[j][0];
        local[i]=copies[j][1];origin[i]=copies[j][2];
        use[i][origin[i]]=true;
    }
    use[89][70]=use[97][7]=use[128][43]=use[131][40]=use[185][29]=true;
    use[199][57]=use[214][62]=use[225][65]=true;
    for(unsigned b=0;b<16;b++){
        unsigned last=start[b+1]-1;
        for(unsigned i=start[b];i<last;i++)edge[i][i+1]=true;
        for(unsigned j=0;j<2;j++)if(edges[b][j])edge[last][start[edges[b][j]]]=true;
    }
    for(unsigned i=0;i<N;i++){
        if(local[i])kill[i][local[i]]=true;
        if(drop[i].width)use[i][drop[i].first]=true;
        for(unsigned j=0;j<in[i].width;j++)use[i][in[i].first+j]=true;
        Range8 r=out[i][0];
        if(!r.weak)for(unsigned j=0;j<r.width;j++)kill[i][r.first+j]=true;
    }
}
static bool layout(void){
    unsigned roots[]={3,7,7,7,7,9,UINT32_MAX,UINT32_MAX,40,9,5};
    unsigned parents[]={0,1,1,1,1,0,0,0,192,0,0};
    check(image.locals==73&&image.slots==13&&image.blocks==16&&image.count==N&&image.sites==11);
    for(unsigned j=0;j<11;j++)check(image.root[j]==roots[j]&&image.parent[j]==parents[j]&&image.ancestor[j]==parents[j]);
    for(unsigned b=0;b<16;b++)for(unsigned i=start[b];i<start[b+1];i++){
        Cut8 *r=image.row+i;
        check(r->block==b);
        check(r->width==out[i][0].width);
        if(i==start[b]){
            check(r->kind==(b==3?103:edges[b][1]?102:101)&&r->src==edges[b][0]&&r->dst==edges[b][1]);
        }else check(r->kind<100);
        if(local[i])check(r->dst==local[i]&&(issue[i]?r->kind==3:r->src==origin[i]));
        if(drop[i].width)check(r->kind==21&&r->dst==(i==144?45:49));
        if(out[i][0].width)check(r->kind==(i==142||i==155?1:23));
        for(unsigned j=0;j<Fan;j++){
            Range8 zero={0},a=j?zero:in[i],d=j?zero:drop[i],o=j<2?out[i][j]:zero;
            if(noisy&&(memcmp(&r->input[j],&a,sizeof a)||memcmp(&r->output[j],&o,sizeof o)||memcmp(&r->drop[j],&d,sizeof d)))
                fprintf(stderr,"alignment %u %u writes %u %u %u\n",i,j,r->input[j].writes,r->output[j].writes,r->drop[j].writes);
            check(!memcmp(&r->input[j],&a,sizeof a)&&!memcmp(&r->output[j],&o,sizeof o)&&!memcmp(&r->drop[j],&d,sizeof d));
        }
    }
    return true;
}
static void solve(void){
    bool change;
    do{
        change=false;
        for(unsigned i=0;i<N;i++){
            Value tmp[H]={0};
            for(unsigned p=0;p<N;p++)if(edge[p][i])for(unsigned h=0;h<H;h++){
                tmp[h].bits|=state[p][h].bits;
                tmp[h].bad|=state[p][h].bad;
            }
            if(i==115)for(unsigned h=0;h<H;h++)if(tmp[h].bits&64)tmp[h].bits=(tmp[h].bits&~64u)|128;
            if(local[i])tmp[local[i]]=issue[i]?(Value){issue[i],false}:tmp[origin[i]];
            for(unsigned k=0;k<2;k++){
                Range8 r=out[i][k];
                for(unsigned j=0;j<r.width;j++){
                    Value a=in[i].width?tmp[in[i].first+j]:(Value){0};
                    Value *dest=tmp+r.first+j;
                    if(r.weak){a.bits|=dest->bits;a.bad|=dest->bad;}
                    *dest=a;
                }
            }
            unsigned conflict=i==97?30:i==98?31:i==145?448:i==123?32:i==149?512:0;
            for(unsigned h=0;h<H;h++){
                if(tmp[h].bits&conflict)tmp[h].bad=true;
                Value old=state[i][h];
                change|=old.bits!=tmp[h].bits||old.bad!=tmp[h].bad;
                state[i][h]=tmp[h];
            }
        }
    }while(change);
    do{
        change=false;
        for(unsigned i=N;i-->0;)for(unsigned j=0;j<N;j++)if(edge[i][j])
            for(unsigned h=0;h<H;h++)if(!live[i][h]&&(use[j][h]||(live[j][h]&&!kill[j][h])))
                live[i][h]=change=true;
    }while(change);
}
static bool inclusion(void){
    for(unsigned i=0;i<N;i++)for(unsigned h=0;h<H;h++){
        Value a=state[i][h];
        Cut8 *r=image.row+i;
        if(noisy&&(a.bits!=r->origins[h]||a.bad!=r->invalid[h]||(live[i][h]&&a.bad)))
            fprintf(stderr,"cut %u lane %u expected %x/%d got %x/%d live %d\n",i,h,a.bits,a.bad,r->origins[h],r->invalid[h],live[i][h]);
        check(a.bits==r->origins[h]&&a.bad==r->invalid[h]);
        check(!live[i][h]||(h==78&&i>=29&&i<40&&!use[i][h])||(a.bits&&!a.bad));
    }
    return true;
}
#include "gd8_paths.h"
int main(int argc,char **argv){
    if(argc<3)return 4;
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 4;
    if(fread(&image,sizeof image,1,f)!=1||fgetc(f)!=EOF)return ferror(f)?4:1;
    fclose(f);
    if(image.version!=8)return 2;
    if(image.count>Limit||image.sites>Sites||image.locals>Lanes||image.slots>Lanes-image.locals)return 3;
    f=fopen(argv[2],"rb");
    if(!f)return 4;
    for(size_t j=0;j<sizeof source;j++)if(fgetc(f)!=source[j])return 1;
    if(fgetc(f)!=EOF||ferror(f))return 1;
    fclose(f);
    rules();
    if(!layout())return 1;
    solve();
    if(!inclusion()||!paths()||!step()||!demand())return 1;
    if(argc>3&&(argc!=4||strcmp(argv[3],"--mutations")||!mutations()))return 1;
    puts("PASS GD8 alias inclusion 229 boundaries");
}
