/* Restricted root bytes, without a final LF:
 *   "#define A K(u" (" u")^(q-1) LF "#define K(x) x ## z" LF "A" (" u")^r ")"
 * q>=1, r>=0. Use the registered byte prefix, GD38 file loan, lexical
 * cases and high-word reconstruction. Require the pinned C transfers,
 * host allocation, representability and private frame at each step.
 * No generated spelling or cache is needed before K's first pair. */
#include "gd31/frames.h"

typedef struct {
    int first, stride, call, rank, pending, prefix, start, overhead;
    unsigned symbol, hide, plain, event,selected;
    bool parameter_space;
} FamilyRules43;

/* One freely chosen u. Ordinal identifies the file occurrence even
 * when a later edit gives it exactly the same flags as another u. */
typedef struct {
    Linear ordinal, spelling, diagnostic;
    unsigned symbol, hide, birth;
    bool space;
} FamilyPoint43;

typedef struct {
    FamilyPoint43 term[2];
    Linear index;
    unsigned producer;
    Object31 carrier[3];
    View31 current[3];
} FamilySlot43;

typedef struct {
    Object31 file, node;
    View31 byte, head;
} FamilySource43;

static Linear familyNumber43(int n) { return scale(n,unit); }

static bool familySame43(FamilyPoint43 a,FamilyPoint43 b) {
    return equal(a.ordinal,b.ordinal) && equal(a.spelling,b.spelling) &&
           equal(a.diagnostic,b.diagnostic) && a.symbol==b.symbol && a.hide==b.hide &&
           a.birth==b.birth;
}

/* The GD38 copy rule at any initialized u coordinate and 270 at
 * the one fresh A hide. Tag A denotes (A,null) in this grammar.
 * Each value copy borrows the same sequential ticket. */
static FamilySource43 familySource43(unsigned name) {
    FamilySource43 s={
        {1,1,1,0,1,1,Bytes31},{2,2,16,0,16,8,HideNode31},
        {{1,1,0,1},{'u',2}},{{2,2,0,16},{name,2}}
    };
    need43(!apply31(&s.file,(Action31){.op=Store31,.operand=s.byte},
                    nullptr,0,nullptr,0),"610-family");
    need43(!apply31(&s.node,(Action31){.op=Store31,.operand=s.head},
                    nullptr,0,&s.byte.range,1),"572-family");
    s.byte.cell.share=s.head.cell.share=1;
    return s;
}

/* The carrier is projected to the watched cell and the next store.
 * Label 3 is the stack owner, 5 the raw owner. Event names are local
 * injective renamings, with the successor fresh at every replacement.
 * The file and the singleton hide node are separate retained points.
 * Only the exclusive vector ticket is used for the new store. */
static FamilySlot43 familyVector43(FamilySource43 s,FamilyPoint43 p,unsigned producer,
                                    unsigned event,Linear index,Linear tail,Linear total,
                                    const char *reason) {
    unsigned owner=producer==445?5:3;
    FamilySlot43 cell={.term={p,p},.index=index,.producer=producer};
    cell.term[1].ordinal=succ(p.ordinal);
    Linear later=producer==445?spare:t;
    Linear length=plus(succ(index),later);
    need43(le(scale(88,succ(index)),scale(88,length)) &&
           equal(plus(succ(index),succ(later)),succ(length)) &&
           equal(plus(succ(index),tail),total),reason);
    Ref31 retained[]={s.byte.range,s.head.range};
    size_t references=p.hide?2:1;
    /* Base: store the captured value. The first 579 after 593 can
     * overwrite an initialized but vacated cell. A fresh 445 or 590
     * can instead extend the initialized prefix. */
    for (unsigned overwrite=0;overwrite<=(producer==579?1u:0u);overwrite++) {
        Object31 vector={owner,event,88,88*overwrite,88,8,Token31};
        View31 watched={{owner,event,0,88},{1,2}};
        need43(!apply31(&vector,(Action31){.op=Store31,.operand=watched},
                        nullptr,0,retained,references) && vector.initialized==88,reason);
        cell.carrier[0]=vector;
        cell.current[0]=watched;
        /* Any further append. Erase whole intervening slots only
         * after proving separation for arbitrary index and later. */
        for (unsigned grow=0;grow<2;grow++) {
            Object31 current=vector;
            View31 kept=watched;
            if (grow) {
                need43(!replace31(&current,watched,true,event+1,176,retained,references) &&
                       access31(current,watched,false)==Stale31,reason);
                kept.range.event=current.event;
            } else current.extent=176; /* one spare in the incoming projection */
            View31 next={{owner,current.event,88,88},{3,2}}; /* arbitrary different slot */
            need43(!apply31(&current,(Action31){.op=Store31,.operand=next},
                            &kept,1,retained,references) &&
                   !access31(current,kept,false) && kept.cell.value==watched.cell.value &&
                   current.event==event+grow,reason);
            cell.carrier[1+grow]=current;
            cell.current[1+grow]=kept;
        }
    }
    return cell;
}

/* The alternatives are projections of the last store (base, spare,
 * growth). Each consumption uses the actual returned generation.
 * Reindexing the same step under fresh renaming covers further stores. */
static FamilyPoint43 familyRead43(FamilySource43 s,FamilySlot43 cell,
                                  unsigned producer,Linear index,const char *reason) {
    need43(cell.producer==producer && equal(cell.index,index),reason);
    unsigned selected=cell.current[0].cell.value;
    need43(selected && selected<=2,reason);
    FamilyPoint43 point=cell.term[selected-1];
    for (unsigned i=0;i<3;i++) {
        View31 v=cell.current[i];
        need43(!access31(cell.carrier[i],v,false) &&
               v.range.owner==(producer==445?5u:3u) && v.cell.value==selected,reason);
    }
    need43(!combine31(s.file,(View31[]){s.byte,s.byte},2) && s.byte.cell.value=='u',reason);
    if (point.hide)
        need43(!combine31(s.node,(View31[]){s.head,s.head},2) &&
               point.hide==s.head.cell.value,reason);
    return point;
}

/* At a successful charge prefix a count of one fits exactly when
 * prior work is below M. The visited capacities exhaust every admitted
 * power of two, including growth after an earlier replacement. */
static void familyLimits43(int overhead) {
    static_assert(SIZE_MAX/88>=16 && sizeof(ScToken)<=88);
    for (size_t cap=16;;) {
        need43(cap<=SIZE_MAX/88 && !(cap&(cap-1)),"579-family");
        if (cap>SIZE_MAX/88/2) break; /* 237 aborts before doubling */
        size_t next=cap*2;
        need43(cap+1<=next && 88*next/88==next,"579-family");
        cap=next;
    }
    /* With q=1+d the four requirements (A scheduled, K entered,
     * j published, whole K substituted) are d+4, d+5, d+j+6,
     * 2d+r+8. For each nonnegative variable part the guard has
     * unit slope. It accepts equality but no additional unit. */
    const size_t limit=1000000;
    const unsigned fixed[]={4,5,6,(unsigned)overhead+2};
    for (unsigned i=0;i<sizeof fixed/sizeof *fixed;i++) {
        size_t edge=limit-fixed[i];
        need43(edge+fixed[i]==limit && edge+1+fixed[i]>limit,"536-family");
    }
    size_t max_q=(limit-(unsigned)overhead)/2;
    need43(2*max_q+(unsigned)overhead<=limit &&
           2*(max_q+1)+(unsigned)overhead>limit,"536-family");
}

static void familyArm43(FamilyRules43 f,FamilySource43 s,bool scheduled,bool first_case) {
    /* Scheduled arm q=i+1+y, r=z, j=i, i=0 or x+1. Pending arm q=x+1,
     * r=y+1+z, j=q+y. Both include their last and first element. */
    Linear i=first_case?(Linear){}:succ(x);
    Linear q=scheduled?succ(plus(i,y)):succ(x);
    Linear r=scheduled?z:succ(plus(y,z));
    Linear count=plus(q,r), j=scheduled?i:plus(q,y);
    Linear following=scheduled?plus(y,z):z;
    Linear twice_q=scale(f.stride,q);
    Linear call=plus(twice_q,familyNumber43(f.call));
    Linear invoke=plus(q,familyNumber43(f.rank));
    Linear end=plus(call,plus(scale(f.stride,r),familyNumber43(2)));
    Linear u=scheduled?i:y;
    Linear first=scheduled?familyNumber43(f.first):succ(succ(call));
    Linear first_rank=scheduled?familyNumber43(5):succ(invoke);
    Linear byte=plus(first,scale(f.stride,u));
    Linear ordinal=plus(first_rank,u);
    /* The two source runs are separated by LF and the entire K line.
     * The low diagnostic span changes at 482, never the spelling. */
    Linear k_line=plus(familyNumber43(f.first),twice_q);
    Linear rhs=plus(k_line,familyNumber43(18));
    need43(equal(succ(succ(rhs)),call) && equal(plus(succ(j),following),count) &&
           equal(plus(first,scale(f.stride,succ(u))),succ(succ(byte))) &&
           le(succ(byte),end) && le(succ(ordinal),plus(succ(invoke),r)),"610-family");
    if (scheduled) {
        need43(equal(plus(succ(succ(byte)),scale(f.stride,y)),k_line) &&
               equal(plus(succ(ordinal),y),plus(q,familyNumber43(5))),"610-family");
    } else {
        need43(equal(plus(succ(succ(byte)),scale(f.stride,z)),end) &&
               equal(plus(succ(ordinal),z),plus(succ(invoke),r)),"610-family");
    }
    /* For u immediately following '(' the file space bit is zero.
     * The remaining scheduled u and every pending u have a space.
     * Birth zero denotes the lexer's ScToken before either wrapper. */
    FamilyPoint43 origin={ordinal,byte,byte,f.symbol,0,0,!first_case};
    FamilyPoint43 active=origin;
    if (scheduled) {
        active.diagnostic=call;
        active.birth=546;
        active.hide=f.hide; /* 563 object arm, 564 cons(A,null), 572 union with null */
    } else {
        active.birth=610;
        active.hide=f.plain;
    }
    /* After A's pop, the r u's and closing ')' occupy r+1 cells.
     * Body length q+2, no markers or operators. Reverse schedule
     * pushes y later u's before the selected scheduled one. At 590
     * a pending u had z later u's and the closing ')' below it. */
    Linear remaining=plus(r,familyNumber43(f.pending));
    Linear body=succ(succ(q));
    Linear stack=plus(remaining,body);
    Linear destination=scheduled?plus(remaining,y):succ(z);
    if (scheduled) {
        Linear body_index=succ(succ(i));
        need43(equal(plus(succ(body_index),y),body) &&
               equal(plus(succ(destination),body_index),stack),"579-family");
    } else {
        Linear seeded=succ(remaining);
        need43(equal(plus(succ(destination),succ(y)),seeded) &&
               le(succ(destination),remaining),"590-family");
    }
    /* K at count+2 and the scheduled '(' at count+1 leave count+1
     * slots. Each preceding u takes one 425 and exactly one 445.
     * The sole close occupies slot zero and is never appended. */
    Linear consumed=plus(familyNumber43(f.prefix),j);
    Linear top=succ(following),before=succ(top);
    FamilySlot43 input=familyVector43(s,active,scheduled?579:590,f.event,destination,
                                     consumed,stack,"579-family");
    for (size_t n=0;n<3;n++) input.current[n].cell.value=f.selected;
    need43(equal(plus(consumed,before),stack) &&
           equal(plus(succ(succ(count)),unit),stack) &&
           equal(plus(succ(consumed),top),stack),"425-family");
    FamilyPoint43 pop=familyRead43(s,input,scheduled?579:590,top,"425-family");
    need43(familySame43(pop,active) && pop.space==active.space,"425-family");
    Linear start=familyNumber43(f.start);
    Linear raw_index=plus(start,j);
    FamilySlot43 collected=familyVector43(s,pop,445,5,raw_index,following,count,"445-family");
    need43(equal(plus(succ(collected.index),following),count) &&
           le(scale(88,succ(collected.index)),scale(88,count)),"445-family");
    FamilyPoint43 raw=familyRead43(s,collected,445,j,"534-family");
    need43(raw.space==pop.space &&
           equal(plus(start,count),count) && familySame43(raw,pop) &&
           equal(raw.ordinal,origin.ordinal) && equal(raw.spelling,origin.spelling) &&
           equal(raw.diagnostic,scheduled?call:origin.diagnostic) &&
           raw.hide==(scheduled?f.hide:0) && raw.symbol==origin.symbol,"445-family");
    /* Once the sole close accepts, 408/520 computes a non-null view
     * and the adjacent ## bypasses 528. No raw growth after sealing.
     * The first 535 changes a local copy only. */
    FamilyPoint43 sub=raw;
    if (first_case) sub.space=f.parameter_space;
    need43((first_case?equal(j,(Linear){}):le(unit,j)) &&
           sub.space && raw.space==!first_case && familySame43(sub,raw),"534-family");
    Linear used=plus(succ(body),unit); /* 558 A, every 546 A, 558 K */
    Linear prior=plus(used,collected.index), after=succ(prior);
    Linear total=plus(used,succ(succ(count))); /* x, ##, z */
    need43(equal(used,plus(q,familyNumber43(4))) &&
           equal(plus(after,following),plus(used,count)) &&
           equal(total,plus(plus(scale(2,q),r),familyNumber43(f.overhead))) &&
           le(after,total) && le(unit,count),"536-family");
}

static void family43(void) {
    static const char a[]="#define A K(";
    static const char k[]="#define K(x) x ## z\n";
    static const char run[]=" u";
    /* Number the fixed tokens from the start of each directive. The
     * '(' in A is a body token, since the LHS is followed by space. */
    static const char *const tokens[]={"#","define","A","K","(",
        "#","define","K","(","x",")","x","##","z"};
    const char *cursor=a;
    for (unsigned i=0;i<sizeof tokens/sizeof *tokens;i++) {
        if (i==5) {
            need43(!*cursor,"610-family");
            cursor=k;
        }
        if (*cursor==' ') cursor++;
        size_t n=strlen(tokens[i]);
        need43(!strncmp(cursor,tokens[i],n),"610-family");
        cursor+=n;
    }
    need43(!strcmp(cursor,"\n") && a[9]==' ' && k[9]=='(' && k[10]==k[13] &&
           k[15]=='#' && k[16]=='#' && k[18]=='z',"610-family");
    FamilyRules43 f={};
    f.first=(int)take43("family.first");
    need43(f.first==(int)sizeof a-1,"610-family");
    f.stride=(int)take43("family.stride");
    need43(f.stride==(int)sizeof run-1,"610-family");
    f.call=(int)take43("family.call");
    need43(f.call==f.first+(int)sizeof k-1,"610-family");
    f.rank=(int)take43("family.rank");
    need43(f.rank==(int)(sizeof tokens/sizeof *tokens),"610-family");
    /* Three startup symbols in any order, two integer macros, then
     * define, A, K, u, x and z. Every subsequent u is a hit. */
    f.symbol=take43("family.u");
    static_assert(11+1<256 && 12*10<7*512);
    need43(f.symbol==5+4,"610-family");
    f.hide=take43("family.hide");
    need43(f.hide==5+2,"572-family");
    unsigned head=take43("family.head");
    need43(head==5+3 && head!=f.hide && head!=f.symbol,"596-family");
    f.plain=take43("family.pending");
    need43(!f.plain,"590-family");
    f.pending=(int)take43("family.base");
    need43(f.pending==1,"579-family");
    f.event=take43("family.event");
    need43(f.event==3,"579-family");
    f.prefix=(int)take43("family.prefix");
    need43(f.prefix==2,"425-family");
    f.start=(int)take43("family.start");
    need43(!f.start,"445-family");
    unsigned space=take43("family.copy");
    need43(space==(unsigned)(k[12]==' '),"534-family");
    f.parameter_space=space!=0;
    f.overhead=(int)take43("family.work");
    need43(f.overhead==2+2+2,"536-family");
    familyLimits43(f.overhead);
    FamilySource43 source=familySource43(f.hide);
    source.file.event=take43("file.after");
    need43(!access31(source.file,source.byte,false),"lexical-service");
    f.selected=take43("family.term");
    familyArm43(f,source,true,true);
    familyArm43(f,source,true,false);
    familyArm43(f,source,false,false);
}
