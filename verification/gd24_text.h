#include "front/token.h"

/* Symbolic cases for uint32_t id against the current initialized count.
 * There is no test of the manager on the generated path. Zero and a
 * future ID both take the default in each accessor. */
enum Id24 { Zero24, Within24, Beyond24 };
enum Origin24 { Empty24, Published24, File24, Decimal24 };
typedef struct {
    enum Origin24 length, pointer;
    unsigned branch, effect, lookup;
} Text24;
static bool slot24(const Octet *w,size_t stride,size_t alignment) {
    /* 1,id,count,capacity. In the nonzero, !greater arm id>=1. */
    return stride%alignment==0 && UINT32_MAX<=SIZE_MAX/stride &&
        consequence(F(-1,-1,0,1),(Form[]){F(0,-1,1),F(-1,0,-1,1)},
                    (unsigned[]){w[0],w[1]},2);
}
static bool slice24(const Octet *w) {
    /* 1,F,a,n,j. Origin supplies a+n<=F. There is no j for
       the empty slice, but pointer formation still needs a<=F. */
    Form whole=F(0,1,-1,-1), n=F(0,0,0,1), j=F(-1,0,0,1,-1);
    return UINT32_MAX<=SIZE_MAX/2 && FIELD(ScSourceFile,content) &&
        consequence(F(0,1,-1),(Form[]){whole,n},(unsigned[]){w[2],w[3]},2) &&
        consequence(F(-1,1,-1,0,-1),(Form[]){whole,j},(unsigned[]){w[2],w[3]},2);
}

/* For every normal outcome the decimal call consumes an initialized
 * nonempty stack prefix. Rebind to the CURRENT entry array before the
 * outer sc_intern_str. Earlier or later evaluation of pp->intern gives
 * the same pointer to I. Its fields may have changed. */
static bool decimal24(const Context24 *c,const Join24 *w) {
    const Octet *fmt=w->decimal;
    if (fmt[0]!=10 || fmt[2]!=c->src.fmt_capacity || ULLONG_MAX!=UINT64_MAX ||
        !_Generic(((ScToken*)0)->int_val,uint64_t:1,default:0)) return false;
    unsigned digits=1;
    for (uint64_t top=ULLONG_MAX;top>=fmt[0];top/=fmt[0]) digits++;
    if (digits!=fmt[1] || digits>=fmt[2] || digits>INT_MAX) return false;
    for (unsigned g=0;g<2;g++) for (unsigned path=0;path<3;path++) {
        const Octet *post=w->continuation[g][path];
        if (!continuation24(c->arms+g,c->lemma+g,post,path,path==0)) return false;
        unsigned id=post[3]; /* term K or C+1 */
        View exported={1,post[1]==1?4:18,post[1],ElementK,id,31};
        View read={1,path==2?18:4,1+(path==2),ElementK,path?2:1,31};
        if (!supplies(exported,read)) return false;
        /* Free bit at j<digits. On hit, nonzero length forces memcmp.
           On insertion, the stored byte is the one read by memcpy. */
        for (unsigned bits=0;bits<4;bits++) {
            unsigned key=bits&1,old=bits>>1;
            if (!path && key!=old) continue;
            unsigned returned=id==1?old:key;
            if (returned!=key) return false;
        }
    }
    return true;
}

/* len is a writable scalar, separated from the live read set and
 * mutations required on the selected path. Overlap with unrelated
 * storage is allowed. For the two lookups, arbitrary predecessor count
 * and array epoch are instantiated independently for each container. */
#include "gd24_spelling.h"
static bool text24(const Context24 *c,const Join24 *w) {
    Code24 code=decode_text();
    if (!interpretation24(&code,w)) return false;
    const Octet *x=w->extent;
    if (!slot24(x,sizeof(ScSourceFile),alignof(ScSourceFile)) ||
        !slot24(x,sizeof(ScInternEntry),alignof(ScInternEntry)) ||
        !slice24(x) || !decimal24(c,w) || SC_FILE_NONE || SC_SYM_NONE ||
        !_Generic(((ScSpan*)0)->len,uint32_t:1,default:0) ||
        !_Generic(((ScSpan*)0)->offset,uint32_t:1,default:0)) return false;
    unsigned cover=0;
    for (unsigned k=Zero24;k<=Beyond24;k++) for (unsigned file=Zero24;file<=Beyond24;file++) {
        Text24 t={};
        if (k!=Zero24) {
            t.branch=1;
            t.length=k>Within24?Empty24:Published24;
            t.pointer=k==Within24?Published24:Empty24;
        } else {
            bool missing=file==Zero24 || file==Beyond24;
            if (!missing) {
                t.branch=2;t.lookup=1;
                t.length=File24;
                /* A copied file record preserves the content pointer
                   even if its containing allocation is retired. */
                for (unsigned moved=0;moved<2;moved++) {
                    for (unsigned bits=0;bits<4;bits++) {
                        unsigned content=bits&1,record=bits>>1;
                        unsigned selected=w->origin[bits+4];
                        if (selected!=content || w->origin[bits]!=record) return false;
                        View supplied={1,selected,1,File24,1,15};
                        View required={1,content,1,File24,1,Live|Readable|Initialized};
                        if (moved && record!=content && selected==record) return false;
                        if (!supplies(supplied,required)) return false;
                    }
                }
                t.pointer=File24;
            } else {
                t.branch=3;t.lookup=2;
                t.length=Decimal24;
                t.effect=1;
                t.pointer=Decimal24;
            }
        }
        const Octet *row=w->spell[k][file];
        if (row[0]!=t.branch || row[1]!=t.length || row[1]!=t.pointer ||
            row[2]!=t.lookup || row[3]!=t.effect) return false;
        cover|=1u<<t.pointer;
    }
    return cover==15;
}

/* Selected argument interval. At a comma the preceding interval is
 * frozen and the next count is zero from calloc. A token extends only
 * the current interval and the raw prefix by one. Previous intervals
 * weaken monotonically. Empty omitted variadic argument uses nullptr.
 * Variables 1,start,count,raw.len,j. */
static bool arguments24(const Join24 *w) {
    const Octet *r=w->ranges;
    Form inside=F(0,-1,-1,1), member=F(-1,0,1,0,-1);
    if (!consequence(F(-1,-1,0,1,-1),(Form[]){inside,member},
                     (unsigned[]){r[0],r[1]},2)) return false;
    /* Substitute start'=raw.len, count'=0. */
    Form initial=F(0,0,0,1-(int)r[2]);
    if (!consequence(initial,(Form[]){F(0)},(unsigned[]){1},1)) return false;
    for (int current=0;current<2;current++) {
        Form after=F(1-current*r[3],-1,-1,1);
        if (!consequence(after,(Form[]){inside,F(1-current)},(unsigned[]){r[4],r[5]},2))
            return false;
    }
    /* At the recursive cut assume the transport property only for a
       strict subtree. Its height h is less than parent height H.
       Compose the prefix rebase with a child relative index j. */
    return consequence(F(-1,0,1),(Form[]){F(-1,-1,1),F(0,1)},(unsigned[]){1,1},2);
}
