/* Horn clauses for the returning and terminal projections of pp.c.
   A state observes one arbitrary descriptor of this macro invocation.
   X and M introduce a new scope. S and optional S share the array.
   Flags represent nonempty *initialized* words, including placemarkers.
   A blocked call has no result. No greatest-fixed-point returns. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum Cache { Virgin, Empty, Ready, BadEmpty, BadPrefix, NC };
enum Proc { X, M, S, Arg, Other, NP };
enum Point { Start, Loop, Raw, Cached, Descend, Optional, Single, Finish, Yes, No, Stop, NQ };
typedef struct {unsigned f,in,q,c,w;} State;
enum { Limit=NP*NC*NQ*NC*2 };
static unsigned key(State a){return ((((a.f*NC+a.in)*NQ+a.q)*NC+a.c)*2+a.w);}
static State decode(unsigned k){
    State s;
    s.w=k%2;k/=2;s.c=k%NC;k/=NC;s.q=k%NQ;k/=NQ;s.in=k%NC;s.f=k/NC;
    return s;
}
typedef struct {unsigned x,y,z,line;} Clause;
typedef void Emit(Clause);
enum Fault { Clean, PoisonHit, Rollback, Sibling, OmitFailure, NoPop };
static void clauses(Emit *emit,enum Fault mutation){
    /* x,y are strictly earlier derivations. Limit denotes truth. */
    for(unsigned k=0;k<Limit;k++){
        State a=decode(k);
        unsigned f=a.f,c=a.c,w=a.w;
        if(a.in>Ready||((f==X||f==M)&&a.in!=Virgin))continue;
        unsigned sub=Limit;
#define EDGE(L,Q,C,W) emit((Clause){k,sub,key((State){f,a.in,Q,C,W}),L})
#define NEXT(L,Q) EDGE(L,Q,c,w)
        if(a.q==Start&&a.in==c&&!w){
            emit((Clause){Limit,Limit,k,0});
            if(f==X||f==M||f==S){
                NEXT(f==X?590:f==M?554:475,Loop);
                if(f!=S)NEXT(f==X?590:555,Stop);
            }
            if(f==M)NEXT(559,No); /* charge or malformed invocation */
            if(f==Arg&&c!=Virgin)NEXT(412,Yes);
            if((f==Arg&&c==Virgin)||f==Other){
                NEXT(413,No);
                if(f==Other)NEXT(412,Yes);
            }
        }
        if(a.q==Loop&&f==X){
            NEXT(604,Yes);
            EDGE(600,Loop,c,1);
            NEXT(600,Stop);
        }
        if(a.q==Loop&&f==S){
            NEXT(548,Yes);
            NEXT(478,No); /* malformed marker, VA_OPT delimiter, stringize */
            NEXT(523,Stop);
            NEXT(545,Single);
            NEXT(520,Raw); /* nonempty raw adjacent */
            NEXT(540,Single); /* empty adjacent */
        }
        if(f==S&&(a.q==Raw||a.q==Cached||a.q==Optional||a.q==Single)){
            unsigned line=a.q==Single?546:a.q==Optional?508:536;
            NEXT(line,No);
            NEXT(line,Stop);
            EDGE(line,Loop,c,1);
            if(a.q!=Single)EDGE(line,a.q,c,1); /* another member */
        }
        if(f==M&&a.q==Finish){
            NEXT(561,No);
            NEXT(579,Stop);
            NEXT(585,Yes);
        }
        if(f==S&&a.q==Descend){
            for(unsigned z=Yes;z<=Stop;z++)for(unsigned e=0;e<NC;e++)
            for(unsigned b=0;b<2;b++){
                sub=key((State){S,c,z,e,b});
                if(z!=Yes){EDGE(501,z,e,w);continue;}
                EDGE(502,No,e,w);
                EDGE(502,Stop,e,w);
                EDGE(504,Single,e,w);
                if(b)EDGE(506,Optional,e,w);
            }
        }
        if(!((a.q==Start&&(f==Arg||f==Other))||a.q==Loop))continue;
        for(unsigned g=0;g<NP;g++){
            bool child=(f==X&&g==M)||(f==M&&g==S)||
                (f==S&&(g==Arg||g==Other))||
                ((f==Other||(f==Arg&&c==Virgin))&&g==X);
            if(!child)continue;
            unsigned start=(g==X||g==M)?Virgin:c;
            for(unsigned t=Yes;t<=Stop;t++)for(unsigned d=0;d<NC;d++)for(unsigned v=0;v<2;v++){
                sub=key((State){g,start,t,d,v});
                unsigned line=f==X?598:f==M?560:f==S?528:414;
                if(t==Stop){NEXT(line,Stop);continue;}
                if(f==X){
                    if(t==No)NEXT(604,No);
                    else NEXT(592,mutation==NoPop?Yes:Loop);
                }else if(f==M){
                    /* dispose even poisoned caches at 581, no caller sees them */
                    NEXT(581,t==No?No:Finish);
                }else if(f==S){
                    if(t==No){EDGE(528,No,d,w);EDGE(498,No,d,w);continue;}
                    if(g==Other||d==Ready)EDGE(529,Cached,d,w);
                    if(g==Other||d==Empty)EDGE(540,Single,d,w);
                    EDGE(500,Single,d,w); /* empty optional or stringized */
                    /* A nonempty optional call has the same descriptors.
                       Its destination starts empty, never the outer output. */
                    if(g==Other||d==Ready)EDGE(501,Descend,d,w);
                }else{
                    if(t==No&&mutation==OmitFailure)continue;
                    unsigned after=t==Yes?(v?Ready:Empty):(v?BadPrefix:BadEmpty);
                    if(f==Other&&mutation!=Sibling)after=c;
                    if(mutation==Rollback&&t==No&&f==Arg)after=Virgin;
                    EDGE(416,t==No&&mutation==PoisonHit?Yes:t,after,0);
                }
            }
        }
#undef NEXT
#undef EDGE
    }
}
