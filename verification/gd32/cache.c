#include "relation.h"
/* Check each derivation against actual rule instances independently of
   search order. Also check the converse: no enabled conclusion omitted. */
static unsigned rank32[Limit+1],seen[Limit],features,sites;
static bool invariant(State s){
    if(s.in>Ready)return false;
    if(s.q==Start)return !s.w&&s.in==s.c;
    if(s.c>=BadEmpty&&s.q!=No)return false;
    switch(s.f){
        case X:return s.c==Virgin&&s.in==Virgin&&(s.q==Loop||s.q>=Yes);
        case M:return !s.w&&s.c==Virgin&&s.in==Virgin&&
                      (s.q==Loop||s.q==Finish||s.q>=Yes);
        case S:return s.q!=Finish&&(s.in==Virgin||s.c==s.in);
        case Other:return s.q>=Yes&&!s.w&&s.c==s.in;
        case Arg:
            if(s.w||s.q<Yes)return false;
            if(s.in!=Virgin)return s.q==Yes&&s.c==s.in;
            if(s.q==Yes)return s.c==Empty||s.c==Ready;
            return s.c==Virgin||(s.q==No&&s.c>=BadEmpty);
        default:return false;
    }
}
static Clause steps[Limit];
static bool missing;
static void check(Clause c){
    if(!rank32[c.x]||!rank32[c.y])return;
    if(!rank32[c.z]){missing=true;return;}
    Clause w=steps[c.z];
    if(c.x==w.x&&c.y==w.y&&w.line==c.line)seen[c.z]=1;
    if(!invariant(decode(c.z)))missing=true;
    if(c.y==Limit){
        if(c.line==536||c.line==508||c.line==546){
            State a=decode(c.x),b=decode(c.z);
            unsigned site=a.q==Raw?0:a.q==Cached?1:a.q==Optional?2:3;
            if(b.c!=a.c||((b.q==No||b.q==Stop)?b.w!=a.w:!b.w))missing=true;
            sites|=1u<<(3*site+(b.q==No?1:b.q==Stop?2:0));
        }
        return;
    }
    State x=decode(c.x),y=decode(c.y),z=decode(c.z);
    if(x.f==Arg&&x.c==Virgin&&y.f==X){
        if(y.q==Yes){
            if(z.q!=Yes||z.c!=(y.w?Ready:Empty))missing=true;
            features|=1u<<y.w;
        }else if(y.q==No){
            if(z.q!=No||z.c!=(y.w?BadPrefix:BadEmpty))missing=true;
            features|=4u<<y.w;
        }else if(z.q!=Stop)missing=true;
        else features|=16;
    }
    if(x.f==Other&&z.c!=x.c)missing=true;
    if(x.f==X&&y.f==M){
        if(z.w!=x.w||z.q!=(y.q==Yes?Loop:y.q))missing=true;
        features|=32u<<(y.q-Yes);
    }
    if(x.f==S&&y.f==Arg){
        if(y.q!=Yes&&z.q!=y.q)missing=true;
        if(z.q==Cached&&z.c!=Ready)missing=true;
        if(z.q==Descend&&z.c!=Ready)missing=true;
    }
}
static bool closed(enum Fault fault){
    missing=false;features=0;sites=0;memset(seen,0,sizeof seen);
    clauses(check,fault);
    for(unsigned i=0;i<Limit;i++)if(rank32[i]&&!seen[i])return false;
    return !missing&&features==255&&sites==4095;
}
static bool before(Clause w,unsigned n){
    return w.x<=Limit&&w.y<=Limit&&w.z<Limit&&!rank32[w.z]&&
           rank32[w.x]&&rank32[w.x]<n&&rank32[w.y]&&rank32[w.y]<n;
}
bool cache32(void){
    FILE *f=fopen("build/gd32/joint.cert","rb");
    if(!f)return false;
    rank32[Limit]=1;
    unsigned n=1,live=0,failed=0,paths=0;
    Clause w;
    char row[128];
    while(fgets(row,sizeof row,f)){
        char e;
        if(sscanf(row,"%5u %5u %5u %5u%c",&w.x,&w.y,&w.z,&w.line,&e)!=5||
           e!='\n'||!before(w,++n))return false;
        State s=decode(w.z);
        if(s.c>=BadEmpty){
            if(s.q!=No||(s.f!=S&&s.f!=Arg))return false;
            failed++;
        }
        if(s.f==S&&s.q==Loop)live|=1u<<s.c;
        if(s.f==Arg&&s.q>=Yes){
            unsigned j=s.in!=Virgin?0:s.q==Stop?4:s.q==Yes?2:s.c==Virgin?1:3;
            paths|=1u<<j;
        }
        rank32[w.z]=n;steps[w.z]=w;
    }
    if(ferror(f)||fclose(f)||live!=7||!failed||paths!=31||!closed(Clean))return false;
    printf("induction\t%u facts\t%u poisoned exits\t5 child classes\n",n-1,failed);
    if(before((Clause){Limit-1,Limit,Limit-1,0},n+1))return false;
    puts("reject\tsame-step hypothesis");
    for(enum Fault m=PoisonHit;m<=NoPop;m++){
        if(closed(m))return false;
        printf("reject\t%s\n",((const char *[]){"","failure resumes","rollback","sibling write",
            "omitted child failure","rescan bypass"})[m]);
    }
    unsigned k=key((State){S,Virgin,Start,Virgin,0});
    rank32[k]=0;
    if(closed(Clean))return false;
    puts("reject\tmissing substitution entry");
    return true;
}
