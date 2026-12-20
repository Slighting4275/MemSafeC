/* A free observed symbol K. A node has an immutable and strictly
   older tail, or null. Duplicates, repeated heads and shared tails
   are allowed. No numerical inequality between pointers is used. */
#define GD26_DRIVER driver26
#include "gd26_check.c"
#include "gd27_origin.h"
bool syntax_paste(void);
static bool lists(unsigned bad){
    /* free K, current match, previous membership, membership in the
       other input and membership of the CURRENT name in that input.
       When the current name is K the last two agree. */
    for(int x=0;x<16;x++){
        bool hit=x&1,prior=x&2,other=x&4,contains=x&8;
        if(hit&&other!=contains)continue;
        bool scanned=prior||hit;
        bool intersection=(prior&&other)||(hit&&(bad==1?!contains:contains));
        if(intersection!=(scanned&&other))return false;
        bool accum=prior||other;
        /* In union the evolving result may already contain the next
           name, possibly from the first list or the prefix. */
        for(unsigned present=0;present<2;present++){
            if(hit&&present!=accum)continue;
            bool add=bad==2?present:!present;
            if((accum||(hit&&add))!=(scanned||other))return false;
        }
        /* A shared head returns itself on intersection. */
        if((prior&&prior)!=prior)return false;
    }
    /* 1,new,old,j. Old < new, j <= old entails j < new. Each
       traversal is a strict suffix, including a successful prepend
       to the accumulator. */
    return plus25(F(-1-(bad==3),1,0,-1),F(-1,1,-1),F(0,0,1,-1));
}
static bool pasted(const Base26 *t,const Lexer26 *w,unsigned bad){
    /* Valid first and second q under the inherited text conditions,
       a+b<=M, M=1048576 after both guards. j<a or j<b. The two
       copies fill [0,a) and [a,a+b), with sentinel at a+b. */
    if(!lists(bad)||!slices(0)||w->raw.width!=48)return false;
    Form limit=F(1048576,-1,-1);
    if(!plus25(F(1048575-(bad==4),0,-1,-1),limit,F(-1,1,0,-1))||
       !plus25(F(1048575,-1,0,-1),limit,F(-1,0,1,-1)))return false;
    if(UINT32_MAX<=1048577||SIZE_MAX/sizeof(uint32_t)<1048577||
       1048577u>SIZE_MAX/sizeof(ScToken)||!w->eof)return false;
    /* Each non-EOF append pays one byte; extra slot for EOF.
       Even the rounded capacity 2^21 is inside the raw power ladder.
       Source count 0 with cap 8 yields id 1 without relocation.
       No low-word wrap on any offset, length, line or error count. */
    if(w->raw.last_power<21||w->raw.first!=128||!w->path[Eof26].append)return false;
    for(unsigned i=0;i<Cases26;i++){
        Edge26 e=w->path[i];
        if(i!=Eof26&&(e.append||e.successor==1)&&!e.minimum)return false;
        if(e.diagnostic&&e.successor==1&&!e.minimum)return false;
    }
    unsigned seen=0;
    /* The lexical prefix may already have interned earlier IDs even
       if the scanner or number test fails. Observe one arbitrary old
       bit across both transfers. Each successful append or move can
       be composed by rebinding both current generations. */
    for(unsigned x=0;x<32;x++){
        bool lex=x&1,clear=x&2,pair=x&4,full=x&8,number=x&16;
        bool read=lex&&clear&&(bad==5||pair);
        if(read&&!pair)return false;
        bool ok=read&&full;
        bool fallback=!ok&&number;
        seen|=ok?1:fallback?2:4;
        for(unsigned order=0;order<2;order++)
        for(unsigned g=0;g<2;g++)for(unsigned m=0;m<3;m++){
            /* Independence of the two effectful initializers:
               neither may retire an older arena region. */
            enum { Text=1, File=2, Raw=4, Old=8, Entry=16, List=32 };
            unsigned live=Text|File|Raw|Old,borrow=0;
            if(ok||fallback){
                for(unsigned index=0;index<2;index++){
                    if(index==order){
                        if(!(live&Text))return false;
                        const U25 *post=t->p.join.continuation[g][m];
                        if(post[1]!=w->retained[g][m]||post[0]!=g+1||
                           !continuation24(t->p.parent.arms+g,t->p.parent.lemma+g,post,m,!m))return false;
                        live|=Entry;
                        borrow|=bad==6?Text:Entry;
                    }else{
                        if(!(live&Old))return false;
                        live|=List;borrow|=List;
                    }
                    if(index&&bad==7)live&=~Old;
                    if(!(live&Old))return false;
                }
                /* Lexed span is overwritten before the temporary
                   manager dies. Spelling is generated even on the
                   PP-number fallback. */
                if(bad==8)borrow|=File;
                if(bad==9&&ok)borrow|=Raw;
            }
            unsigned release[]={Text,File,Raw};
            for(int i=0;i<3;i++){
                if((borrow&release[i])||!(live&release[i]))return false;
                live^=release[i];
            }
            if((borrow&~live)||!(live&Old))return false;
        }
    }
    return seen==7;
}
#ifndef GD28_IMPORT_PASTE
int main(void){
    Base26 t={};Lexer26 w;Route26 r;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    if(!syntax_paste()||!base26(&t)||!decode26(&w)||lexer26(&t,&w,w.writes)||downstream26(&t,&w,&r))return 2;
    if(replay_origins27(&t,&w)||!dynamic26(&t.p,&w)||!close26(&t.p,&t.b,&w)||!pasted(&t,&w,0))return 3;
    for(unsigned i=1;i<=9;i++)if(pasted(&t,&w,i))return 4;
    puts("paste\tstrict hide tail, union, intersection\t2 initializer orders\t3 scanner outcomes\t9 refusals");
    puts("conditions\tvalid input heads, admitted spellings, nested service frame and arena preservation");
    return ferror(stdout)?5:0;
}
#endif
