/* Independently consume a proposal from the production transducer. */
#define GD28_IMPORT_PASTE
#include "paste.c"
#include "gd27_directive.h"
#include "wire.h"
#include "gd27_induction.h"
bool syntax28(U25 *);
bool frames27(const Proof27 *);
enum Why { Good, WrongJoin, WideLoss, Range, Bytes28, Format, Changed, Capacity, Gap, Overlap,
    Window, Sentinel28, Expired, Alias, Generation, Reuse, Disposal, Cycle, Missing28, Early, Prefix, Universal };
static const char *const why[]={"valid","join","high-word","range","contents","decimal","changed input",
    "capacity","space","overlap","scan window","sentinel","stale scan","alias","generation","failed cache",
    "partial disposal","circular rank","omitted exit","early retirement","prefix as B","B as C"};

/* Projection of one arbitrary byte. Object and epoch are allocation
   events, not pointer values. The only authority to destroy an owner
   is separate from the read view. No end pointer in a failed guard. */
enum Backing { File28=1, Scratch28, Arena28, Number28, Scanner28, Values28, Quotes28 };
typedef struct {
    unsigned owner,object,epoch,origin,until;
    size_t base,length,extent,init;
    U25 byte;
    bool readable,terminated;
} View28;
static enum Why observe(View28 a,View28 b,bool cstring,unsigned now){
    if(!a.readable||a.owner!=b.owner||a.object!=b.object||a.origin!=b.origin)return Alias;
    if(a.epoch!=b.epoch)return Generation;
    if(now>a.until||a.until<b.until)return Early;
    if(a.init>a.extent||a.base>a.init||a.length>a.init-a.base||
       a.base!=b.base||a.length!=b.length||a.extent!=b.extent)return Range;
    if(cstring&&(!a.terminated||a.length==a.init-a.base))return Sentinel28;
    if(a.length&&a.byte!=b.byte)return Bytes28;
    return Good;
}
/* The conversion, shift and or are bitwise projections. Test the two
   valuations at each output position. No carries and no shared bit.
   Coordinates 1,s,i,E,j, with i the exclusive lexer cursor. */
static bool widths(unsigned skip){
    if(CHAR_BIT!=8||sizeof(size_t)!=8||sizeof(uint32_t)!=4||
       sizeof(ScToken)!=48||sizeof(PpLayout26)!=88||
       !_Generic(((ScToken*)0)->spelling_offset_hi,uint32_t:1,default:0)||
       !_Generic(((ScToken*)0)->spelling_len_hi,uint32_t:1,default:0))return false;
    for(unsigned bit=0;bit<64;bit++)for(size_t v=0;v<2;v++){
        size_t x=v<<bit;
        uint32_t lo=(uint32_t)x,hi=(uint32_t)(x>>32);
        if((((size_t)hi<<(32-skip))|lo)!=x)return false;
    }
    Form distance=F(0,-1,1),bound=F(0,0,-1,1);
    return plus25(F(0,-1,0,1),distance,bound)&&
        plus25(F(-1,-1,0,1,-1),F(-1,-1,1,0,-1),bound)&&
        plus25(F(0,0,-1,1),F(0,0,-1,1),F(0));
}
/* First pass at size S and length L: on acceptance S+L+1<=M.
   Second pass at credit P before a nonmarker, total S, length L.
   U<=P and Q<=1+2P. i<L. Check both stores for an arbitrary byte.
   Derivations below are coefficient identities over natural variables.
   1,S,P,L,i,U (or Q). The lower bound for P is zero. */
static bool budget(unsigned extra){
    if(SIZE_MAX/2<=1048579||INT_MAX<1048576)return false;
    Form credit=F(-1,1,-1,-1),index=F(-1,0,0,1,-1);
    Form value=F(0,0,1,0,0,-1),quoted=F(1,0,2,0,0,-1);
    /* U+space+i < S and Q+space+2i+escape < 2S+1. */
    if(!consequence(F(-2-(int)extra,1,0,0,-1,-1),(Form[]){credit,index,value},
                   (unsigned[]){1,1,1},3))return false;
    if(!consequence(F(-3,2,0,0,-2,-1),(Form[]){credit,index,quoted},
                   (unsigned[]){2,2,1},3))return false;
    /* End of token, U'<=P+1+L and Q'<=1+2(P+1+L).
       Closing quote at Q<=1+2S. Sizing comparison precedes +1. */
    return plus25(F(0,0,1,0,0,-1),value,F(0))&&
           plus25(F(2,0,2,0,0,-1),quoted,F(1))&&
           consequence(F(1,2,0,0,0,-1),(Form[]){F(0,1,-1),quoted},(unsigned[]){2,1},2)&&
           plus25(F(1048575,0,-1,-1),F(1048576,-1),credit);
}
/* Relate the decoded inner loop to concatenation of independently
   escaped words. The base has value epsilon and spelling an opening
   quote. The step consumes one input byte, so prefix equality extends
   to the first unread index. A pending gap survives any marker run. */
static enum Why words(const Witness28 *w,const U25 ops[2]){
    for(unsigned k=0;k<=255;k++){
        const U25 *r=w->emitted[k];
        unsigned copies=1+(k==ops[0]||k==ops[1]);
        bool escape=k==34||k==92;
        if(copies!=1u+escape||r[0]!=k||r[1]!=copies||r[2]!=(escape?92:k)||r[3]!=k)return Bytes28;
    }
    for(unsigned b=0;b<16;b++){
        bool gap=(b&6)!=0,marker=b&8,nonempty=b&1;
        if(w->gap[b][0]!=(gap&&!marker&&nonempty)||w->gap[b][1]!=(marker&&gap))return Gap;
    }
    if(!budget(0))return Capacity;
    return Good;
}
/* Derive the only fileless source operands from define_int. Digits are
   selected by Euclidean division, independently of snprintf. Caller
   contract for %llu is retained, including its successful return. */
static enum Why numbers(const Witness28 *w,unsigned changed){
    for(unsigned k=0;k<2;k++){
        unsigned long long n=k?202311:1;
        for(unsigned pass=0;pass<2;pass++){
            unsigned long long v=n+(pass&&changed);
            U25 reversed[20];size_t count=0;
            do{reversed[count++]=(U25)('0'+v%10);v/=10;}while(v);
            if(count>=32||count>=sizeof w->decimal[k]||w->decimal[k][count])return Sentinel28;
            for(size_t i=0;i<count;i++)
                if(w->decimal[k][i]!=reversed[count-1-i])return pass?Changed:Format;
        }
    }
    return Good;
}
/* Free j on the two sides of the paste boundary. Each source may
   alias the other. Destination and manager copy have fresh identities.
   The past-end byte belongs to both allocations separately. */
static enum Why scanner(const Witness28 *w,const Lexer26 *l){
    if(w->paste[0][1]!=0||w->paste[1][1]!=1)return Overlap;
    if(w->paste[0][0]!=1||w->paste[1][0]!=2)return Bytes28;
    if(w->scan[0]!=1||w->scan[1]!=0)return Window;
    if(!w->scan[2])return Sentinel28;
    if(w->scan[3]!=File28||w->scan[4]!=Scratch28||w->scan[5]!=Arena28)return Expired;
    /* 1,A,B,j. 0<=j<A gives j<A+B. 0<=j<B gives A+j<A+B.
       The case j=A+B belongs only to the sentinel. */
    if(!plus25(F(-1,1,1,-1),F(-1,1,0,-1),F(0,0,1))||
       !plus25(F(-1,0,1,-1),F(-1,0,1,-1),F(0)))return Range;
    for(unsigned n=0;n<Cases26;n++){
        const Edge26 *e=&l->path[n];
        /* Guarded lookahead d at i has i+d<F. For d=2 addition
           fits even on the fallback. The copied allocation is F+1. */
        if(e->look>2||1048576u+e->look>=UINT32_MAX)return Window;
        for(int d=0;d<=e->look;d++)
            if(!plus25(F(-d,-1,1),F(-1-d,-1,1),F(1)))return Window;
    }
    return Good;
}
/* Old key, arbitrary compared byte, new query byte. An occupied hit
   with unequal bytes has no transition. Migration preserves the key,
   never the entry address. Renaming permits any finite succession of
   calls, including publication before a later failing lexical step. */
static bool transport(const Base26 *t,const Lexer26 *l){
    if(!dynamic26(&t->p,l)||!close26(&t->p,&t->b,l)||!pasted(t,l,0))return false;
    for(unsigned g=0;g<2;g++)for(unsigned m=0;m<3;m++){
        const U25 *post=t->p.join.continuation[g][m];
        if(!continuation24(t->p.parent.arms+g,t->p.parent.lemma+g,post,m,!m))return false;
        for(unsigned q=0;q<256;q++)for(unsigned old=0;old<256;old++){
            if(!m&&q!=old)continue;
            unsigned result=m?q:old;
            if(result!=q||post[1]!=1+(m==2)||post[0]!=1+g)return false;
            for(int bit=0;bit<8;bit++){
                unsigned x=(old>>bit)&1,y=(q>>bit)&1;
                if(l->old_symbols[x*2+y]!=x)return false;
            }
        }
    }
    return true;
}
#include "step.h"
#include "construct.h"
#include "returns.h"
