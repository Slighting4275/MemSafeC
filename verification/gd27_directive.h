/* Review-only transfer from successful root raw to the expansion
   input. No extrusion of any claim about the expansion callee. */
/* Imported GD26 directive substitutions. */
bool directive_source(void);
typedef struct {
    uint32_t name;
    const ScToken *body;
    size_t len;
    const uint32_t *params;
    size_t count;
    bool function_like,variadic;
} Shape;
/* Key projection of the partial map. Split on the arbitrary observed
   key's equality with insertion, removal and last key, and presence.
   A lookup scans a prefix with no matches. On success the located
   key is unique. An absent fresh key witnesses count < 2^32 by the
   injection into unsigned 32-bit names. */
static bool dictionary(unsigned overwrite,unsigned move){
    if(sizeof(Shape)!=48||sizeof(ScToken)!=48||sizeof(uint32_t)!=4)return false;
    uint64_t bound=(uint64_t)UINT32_MAX+1;
    for(uint64_t c=32;c<=bound;c*=2){
        if(c>SIZE_MAX/sizeof(Shape)||c*2<=c)return false;
        if(c==bound&&c>UINT64_MAX/2)return false;
    }
    if(!plus25(F(0,-1,1),F(-1,-1,1),F(1)))return false;
    /* found with last==target, found with last!=target, absent.
       Observe all admitted positions of K via disjoint subsets.
       Bits name membership of K at target, last and elsewhere. */
    for(unsigned arm=0;arm<3;arm++)for(unsigned site=0;site<4;site++){
        bool at=site==0,last=site==1,elsewhere=site==2;
        if((!arm&&last)||(arm==2&&at))continue;
        bool found=arm!=2;
        bool prior=at||last||elsewhere;
        bool after_delete=found?elsewhere||(arm&&move&&last):prior;
        if(after_delete!=(prior&&!at))return false;
        for(unsigned equal=0;equal<2;equal++){
            if(found?(equal!=at):(equal&&prior))continue;
            /* For an existing key update in place without increment.
               For absence append, transporting all earlier names. */
            unsigned multiplicity=(unsigned)prior+((!found||!overwrite)&&equal);
            if(multiplicity!=(unsigned)(prior||equal))return false;
        }
    }
    return true;
}
enum { Plain, Word, Wrapped, AbsentWord, Wrong, OpenEnd, MissingClose, BadClose, Outcomes };
/* 1,i,n,m. n-i is the remaining suffix, m<=i is the prepared
   length. At a read, d<n-i. A capped lower endpoint 4 represents
   the WHOLE interval [4,infinity), since the largest read is d=3.
   No bound applies to n. The guard implies non-wrapping i+d+1. */
static bool read_at(int lo,int d){
    return d>=0&&d<lo&&plus25(F(-1-d,-1,1),F(-lo,-1,1),F(lo-1-d));
}
static bool transfer(unsigned close_guard,unsigned width,unsigned propagate){
    unsigned seen=0;
    for(int lo=1;lo<=4;lo++)
    for(unsigned flags=0;flags<16;flags++){
        bool special=flags&1,open=flags&2,id=flags&4,close=flags&8;
        int d=0;
        unsigned arm=Plain;
        if(!read_at(lo,0))return false;
        if(special){
            ++d;
            if(d==lo)arm=AbsentWord;
            else {
                if(!read_at(lo,d))return false;
                if(open)d++;
                if(d==lo)arm=OpenEnd;
                else {
                    if(!read_at(lo,d))return false;
                    if(!id)arm=Wrong;
                    else if(!open)arm=Word;
                    else if(d+1==lo&&close_guard)arm=MissingClose;
                    else {
                        if(!read_at(lo,d+1))return false;
                        if(!close)arm=BadClose;
                        else {d++;arm=Wrapped;}
                    }
                }
            }
        }
        seen|=1u<<arm;
        if(arm>=AbsentWord){
            /* SC0029, break, no append. Cleared result. No call to
               eval_integer_expr. Free current prepared generation. */
            if(!propagate)return false;
            continue;
        }
        int taken=d+1;
        if(taken!=(arm==Plain?1:arm==Word?2:(int)width))return false;
        if(!plus25(F(-taken,-1,1),F(-lo,-1,1),F(lo-taken))||
           !plus25(F(taken-1,1,0,-1),F(0,1,0,-1),F(taken-1)))return false;
        /* Next i strictly advances and stays <=n. Old m fits the
           renewed initialized prefix. A changed kind and integer
           value leave the source span and symbol fields untouched. */
        if(taken<1||lo<taken)return false;
    }
    return seen==(1u<<Outcomes)-1;
}
static bool compose(const Base26 *t,const Lexer26 *w,const Route26 *r){
    /* 1,start,end,L,j. Nonempty directive gives start+1<=end.
       A free j<end-start-1 gives start+1+j<end<=L. EOF lies at
       L-1, so even the empty operand starts within the array. */
    if(!plus25(F(-2,-1,0,1,-1),F(-2,-1,1,0,-1),F(0,0,-1,1))||
       !plus25(F(-2,-1,0,1),F(-1,-1,1),F(-1,0,-1,1)))return false;
    if(!vector26(&w->raw,false)||!vector26(&w->pp,true)||!source_run26(r))return false;
    for(unsigned k=0;k<6;k++){
        const State25 *s=t->states+k;
        unsigned a=r->fields[k][0];
        if(!lift26(&t->p,s,w,k)||a!=s->fields[0]||s->entries[a].key!=0||
           s->fields[3]==s->fields[4])return false;
    }
    /* New root arrays. No source token retains a pointer to its
       enclosing vector. Raw and prepared stay borrowed read-only
       during each next copy. Reverse-copy uses i>0 and i<=n. */
    if(!plus25(F(-1,1),F(-1,1),F(0))||
       !plus25(F(0,-1,1),F(-1,-1,1),F(1)))return false;
    for(unsigned j=0;j<4;j++){
        unsigned raw=j>>1,prepared=w->raw.retain[j];
        unsigned source=w->pp.retain[2*prepared+(j&1)];
        if(raw!=source||w->pp.retain[2*source+(j&1)]!=raw)return false;
    }
    return true;
}
static int replay_directive27(const Base26 *t,const Lexer26 *w,const Route26 *r){
    if(!directive_source()||!dictionary(1,1)||!transfer(1,4,1)||!compose(t,w,r))return 1;
    if(dictionary(0,1)||dictionary(1,0)||transfer(0,4,1)||transfer(1,3,1)||transfer(1,4,0))return 1;
    puts("directive\tkey uniqueness and growth\tguarded defined preparation to expansion input\t8 outcomes\t5 refusals");
    puts("open\tgeneric macro payload, parent effects, arbitrary expansion result and last use");
    return ferror(stdout)?4:0;
}
