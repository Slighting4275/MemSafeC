/* Affine vertex rule. The variables n,c range over exact mathematical
   integers with 0<=n<=c<=Q. The strict arm has n<=c-1. All inequalities
   checked at a vertex are affine *within the selected arm*. Use checked
   arithmetic even for the proof interpreter. No test-sized upper bound. */
#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {unsigned initial,scale,divisor;} Plan;
enum Reason {Valid,Scale,Width,Guard,Length,OldValue,Placement,Epoch,History,
             Owner,Escape,Release,FailedHit,Incomplete,Death,Circular,
             TypeWord,Diagnostic,Service,Route,Universal};
static const char *const reason[]={
    "valid","growth","byte extent","stop guard","length","old token","placement",
    "generation","invented history","wrong owner","escape","partial disposal","failed hit",
    "omitted output","retired read","circular descent","type output","diagnostic truncation",
    "missing service","prefix as B","B as C"
};
enum Arm {Spare,First,Double,TooLarge};
typedef struct {size_t n,c;enum Arm arm;} Vertex;
typedef struct {unsigned stride,align;} Layout;
static enum Reason arithmetic(Plan p,Layout type){
    size_t w=type.stride;
    if(!w||!type.align||alignof(max_align_t)%type.align||w%type.align)return Width;
    if(p.scale!=2||p.initial!=16)return Scale;
    if(p.divisor!=2)return Guard;
    size_t q=SIZE_MAX/w,h=q/p.divisor;
    if(h<16||q>=SIZE_MAX)return Width;
    Vertex v[]={{0,1,Spare},{0,q,Spare},{q-1,q,Spare},{0,0,First},
                {1,1,Double},{h,h,Double},{h+1,h+1,TooLarge},{q,q,TooLarge}};
    for(size_t i=0;i<sizeof v/sizeof *v;i++){
        size_t n=v[i].n,c=v[i].c,d=c,before,bytes,k,offset,end;
        if(ckd_mul(&before,w,c))return Width;
        if(n==c){
            if(c>SIZE_MAX/w/p.divisor){
                if(v[i].arm!=TooLarge)return Guard;
                continue; /* no product or access */
            }
            if(!c){
                if(v[i].arm!=First)return Guard;
                d=p.initial;
            }else if(v[i].arm!=Double||ckd_mul(&d,c,p.scale))return Scale;
        }else if(v[i].arm!=Spare)return Guard;
        if(ckd_mul(&bytes,w,d)||before>bytes||!bytes)return Width;
        if(ckd_add(&k,n,1)||k>d)return Length;
        if(ckd_mul(&offset,n,w)||ckd_add(&end,offset,w)||offset>before||end>bytes)return Width;
    }
    return Valid;
}
/* Observe an arbitrary initialized component of the old prefix or the
   new last element. Distinct names are free variables, even if two
   tokens happen to agree. Capture is by value before entering push.
   Carry through the identity on referenced objects, never their bytes.
   Replacement changes the allocation event even for equal addresses. */
enum Value {Uninit,Prior,Argument};
typedef struct {
    unsigned copies,stores,bumps;
    bool reacquire,transfer,correct_index,owns,terminal_write;
} Step;
static enum Reason single(Step rule){
    for(enum Arm arm=Spare;arm<=TooLarge;arm++){
        bool grow=arm==First||arm==Double;
        for(unsigned denied=0;denied<=(unsigned)grow;denied++)
        for(unsigned jold=0;jold<=1;jold++)
        for(unsigned increment_first=0;increment_first<=1;increment_first++){
            if(jold&&arm==First)continue;
            enum Value slot=jold?Prior:Uninit;
            unsigned owner=1,base=owner;
            if(denied||arm==TooLarge){
                if(rule.terminal_write)return Guard;
                continue;
            }
            if(grow){
                owner=2;
                if(rule.reacquire)base=owner;
                if(!rule.transfer)slot=Uninit;
            }
            if(!rule.owns)return Owner;
            if(base!=owner)return Epoch;
            /* len++ supplies the OLD subscript. There is no intervening
               observer between its side effect and the assignment. */
            unsigned delta=increment_first?rule.bumps:0;
            if(!rule.correct_index)return Placement;
            if(rule.stores!=1||rule.copies!=1)return Incomplete;
            if(!jold)slot=Argument;
            if(!increment_first)delta=rule.bumps;
            if(delta!=1)return Length;
            if(jold&&slot!=Prior)return OldValue;
            if(!jold&&slot!=Argument)return Placement;
        }
    }
    return Valid;
}
