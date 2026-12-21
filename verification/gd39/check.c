/* GD39: an object prefix and a surviving lexical window. The byte
 * grammar and pp.c transfers are reviewed, subject-bound interpretations.
 * No production trace or proposed success bit is an inference rule. */
#define PROOF_NAME "GD39"
#include "gd38/kernel.h"
#include "frame.h"

typedef struct { Linear index,id,token,work; } Chain;

static Chain induction(void) {
    /* At rank x, lookup after all definitions (never cache a pointer
       across macro table growth). Two built-ins precede the definitions.
       Five initial symbols and "define" precede the first distinct name.
       The next line reuses the preceding RHS id. */
    Linear index=term("macro.index",plus(x,constant(2)));
    Linear id=term("name.id",plus(x,constant(7)));
    Linear token=term("definition.rank",plus(scale(4,x),constant(3)));
    Linear work=term("step.work",scale(2,succ(x)));
    check(equal(at(index,0,succ(x)),succ(index)) && equal(at(id,0,succ(x)),succ(id)));
    /* Arbitrary earlier name y, x=y+1+z. It neither shadows the
       definition nor suppresses this lookup through the hide chain. */
    Linear later=succ(plus(y,z));
    check(le(succ(at(id,0,y)),at(id,0,later)) && le(succ(at(index,0,y)),at(index,0,later)));
    check(equal(at(token,0,succ(x)),plus(token,constant(4))));
    check(equal(at(work,0,zero),constant(2)) &&
          equal(at(work,0,succ(x)),succ(succ(work))));
    /* Up to 10^6 distinct six-digit names, even on a failing prefix.
       Installed capacities advance by doubling before a dangerous
       insertion. Bucket probes have a free cell by the 7/10 test. */
    static_assert(UINT32_MAX<=SIZE_MAX/88);
    uint32_t entries=256,macros=32,buckets=512;
    while (entries<=1000011) entries*=2;
    while (macros<=1000003) macros*=2;
    while ((uint64_t)buckets*7<=10000110) {
        check(buckets<=UINT32_MAX/2);
        buckets*=2;
    }
    check(entries==1048576 && macros==entries && buckets==2*entries && 1000011<buckets);
    return (Chain){index,id,token,work};
}

static Symbols terminal(Chain c,Linear hops) {
    /* K follows the last object. x, z and the variable w...d name
       are fresh, and the parameter use is the same interned key.
       Apply an injective renaming after checking the actual ranks. */
    Linear k=at(c.id,0,hops), param=succ(k), rhs=succ(param), word=succ(rhs);
    check(equal(at(c.index,0,hops),plus(hops,constant(2))) &&
          le(succ(at(c.id,0,spare)),k) && le(succ(k),param) &&
          le(succ(param),rhs) && le(succ(rhs),word) && equal(word,plus(hops,constant(10))));
    return (Symbols){1,1,3,2};
}

/* Specialize the first step at x=0, including any emission at 600.
 * The projected prefix at return supplies the next 593. */
static Frame first_hop(Frame f,Chain c) {
    check(equal(at(f.head.parent,0,zero),zero) && equal(at(f.head.serial,0,zero),unit) &&
          equal(at(f.head.target,0,zero),at(c.id,0,unit)));
    Linear s=f.schedule.pending;
    Linear n=at(at(f.schedule.length,3,zero),4,unit);
    check(equal(n,succ(succ(s))) && equal(at(f.schedule.write,3,unit),succ(s)));
    check(!access31(f.input,f.star,false) && f.star.cell.value==4);
    /* Pop then append to distinct output. Erase only the logical
       view of the emitted slot. Physical high-water mark survives. */
    f.star=(View31){};
    check(!access31(f.input,f.top,false) && !access31(f.input,f.pending,false));
    return f;
}

/* For each remaining hop instantiate the one-slot law at the
 * current event. The old term 3 becomes the consumed name (2)
 * and is replaced by a fresh term 3 indexed by the next rank. */
static void continuing(Frame returned,Frame single) {
    check(!returned.star.range.bytes && returned.top.cell.value==3 &&
          equal(returned.head.target,at(single.head.member,0,succ(x))) &&
          equal(returned.head.serial,at(single.head.parent,0,succ(x))) &&
          equal(returned.schedule.slot,single.schedule.slot));
    check(!access31(returned.source.file,single.source.reader,false));
    check(equal(at(single.head.serial,0,succ(x)),succ(returned.head.serial)) &&
          equal(at(single.head.target,0,succ(x)),succ(returned.head.target)));
    /* Re-embed the generic fresh arena subobject away from the
       retained previous node. Keep its link in the preserved set. */
    Head h=single.head;
    h.node.owner=h.node.event=h.link.range.owner=h.link.range.event=7;
    h.node.initialized=0;
    check(!apply31(&h.node,(Action31){.op=Store31,.operand=h.link},nullptr,0,
                   &returned.head.link.range,1));
    returned.top.cell.value=2;
    Frame next=refill(returned,h);
    check(next.input.event==returned.input.event && next.input.extent==returned.input.extent &&
          next.pending.cell.value==returned.pending.cell.value &&
          !access31(returned.head.node,returned.head.link,false));
}

/* Width 1: distinct uppercase letters other than K. Width 7: M and
 * six decimal digits, pairwise distinct. A single optional '*' on
 * the first RHS is an ordinary emission at 600 before the next hop.
 * Schematic coordinates in the closed form use d=spare=hops-1. */
static void resume(Frame f,const Lexer26 *lexer,Chain c,int width,int extra) {
    Schedule s=f.schedule;
    Loan a=f.source;
    begin("grammar");
    check(number()==(unsigned)width && number()==(unsigned)extra);
    literal("\n");
    directive(false);
    Linear hops=at(f.head.serial,0,spare), bonus=constant(extra);
    check(equal(hops,succ(spare)) && equal(at(f.head.target,0,spare),at(c.id,0,hops)));
    int prefix=(int)strlen("#define ")+width+1;
    int stride=prefix+width+1;
    Linear lines=term("lines",plus(plus(scale(stride,spare),bonus),constant(prefix+2)));
    /* x complete nonfinal lines. The extra token occurs exactly once
       even when the very first line is final. */
    Linear cursor=scale(stride,x);
    check(equal(at(cursor,0,zero),zero) &&
          equal(at(cursor,0,succ(x)),plus(cursor,constant(stride))));
    Linear rhs=plus(plus(cursor,bonus),constant(prefix));
    /* For a nonfinal line RHS is the next name (width bytes).
       One LF and the next '#define ' precede its occurrence as LHS. */
    Linear lhs=plus(plus(at(cursor,0,succ(x)),bonus),constant(8));
    check(equal(lhs,plus(rhs,constant(width+1+8))));
    Linear target=term("target.byte",at(rhs,0,spare));
    Linear rank=term("target.rank",at(at(f.head.definition,1,bonus),0,spare));
    check(equal(succ(succ(target)),lines)); /* K and LF */
    Linear definitions=plus(scale(4,hops),bonus);
    Linear call=term("call.rank",plus(definitions,constant(Call)));
    check(equal(succ(rank),definitions));
    Linear span=plus(lines,constant(offsets[Call]));
    Linear first=plus(span,constant(width+1));
    check(equal(first,plus(plus(scale(stride,hops),bonus),constant(sizeof head-1))));
    Linear n=plus(first,plus(x,plus(y,plus(z,constant(3)))));
    /* 1133,51,480,482: reference the definition occurrence but
       propagate the original diagnostic span, not its spelling.
       Keys 4 and 5 below are the remaining two classes in the
       renaming in terminal(). The target is K, the call is A0. */
    Occurrence origin=emit(lexer,a,n,Name26,rank,target,unit,4);
    Occurrence invocation=emit(lexer,a,n,Name26,call,span,constant(width),5);
    check(le(succ(origin.lexeme),invocation.lexeme) && le(succ(origin.offset),invocation.offset));
    check(origin.bytes.event==invocation.bytes.event && origin.bytes.owner==invocation.bytes.owner);
    /* After the initial step (including 600 if present), all
       remaining hops use the one-slot law. At the last 593 only
       the scheduled K is above the original pending suffix. */
    Linear r=plus(x,constant(3)); /* '(', stars, word, ')' */
    Linear suffix=at(at(s.pending,1,constant(2)),0,x);
    check(equal(suffix,r));
    Linear dst=at(at(s.write,1,constant(2)),0,x);
    Linear next=at(dst,3,zero);
    Linear size=at(at(at(at(s.length,1,constant(2)),0,x),3,zero),4,zero);
    check(equal(next,r) && equal(size,succ(next)) && !f.star.range.bytes);
    check(!access31(f.input,f.top,false) && f.top.cell.value==3 &&
          !access31(f.input,f.pending,false) && f.pending.cell.value==1 &&
          !access31(f.head.node,f.head.link,false));
    /* Head of R is the lexical '('. Its slot at the guard is the
       same one at which 590 installed it. Final ')' has slot zero. */
    Linear open=plus(x,constant(2));
    check(equal(succ(at(s.slot,1,open)),r) && equal(at(s.slot,1,zero),zero));
    Occurrence paren=emit(lexer,a,n,Single26,succ(call),plus(span,constant(width)),unit,0);
    check(equal(succ(paren.offset),first) && equal(succ(paren.lexeme),succ(succ(call))));
    Linear spent=term("spent",plus(at(c.work,0,spare),bonus));
    check(equal(spent,plus(scale(2,hops),bonus)));
    Entry e={terminal(c,hops),call,span,first,plus(lines,constant(offsets[Right])),spent};
    family(a,lexer,s.slot,e);
}

/* Project the two second-push branches only after checking the reads
 * in their own generations. No slot address occurs in the consumer. */
static void same_projection(Frame a,Frame b) {
    check(a.input.event!=b.input.event && !access31(b.input,b.star,false) &&
          !access31(b.input,b.pending,false) && !access31(b.input,b.top,false));
    check(a.pending.cell.value==b.pending.cell.value && a.top.cell.value==b.top.cell.value &&
          a.star.cell.value==b.star.cell.value && equal(a.schedule.slot,b.schedule.slot) &&
          equal(a.head.definition,b.head.definition) && equal(a.head.target,b.head.target) &&
          equal(a.head.serial,b.head.serial) && equal(a.head.member,b.head.member) &&
          equal(a.head.parent,b.head.parent) && live31(b.head.node,a.head.link.range) &&
          !access31(b.source.file,a.source.reader,false) && !access31(b.source.file,a.source.retained,false));
}

int main(int argc,char **argv) {
    if (argc!=2) return 2;
    imports();
    const char *base="build/gd38/lexical.cert";
    prerequisite((const char *[]){"build/tests/gd38_check",base,nullptr},nullptr);
    /* Instantiate the accepted universal source, loan and reverse
       lemmas only. The direct-call premise is discharged anew. */
    proof=fopen(base,"rb");
    if (!proof) return 2;
    begin("GD38/1"); literal("\n");
    Object31 file=introduction();
    Lexer26 lexer=lexical();
    Loan a=borrow(file);
    Linear seed=reverse_seed();
    guarded(seed);
    if (fclose(proof)) return 2;
    proof=fopen(argv[1],"rb");
    if (!proof) { fputs("GD39 proof I/O failure\n",stderr); return 2; }
    row=0;
    begin("GD39/1"); literal("\n");
    Schedule s=schedule(seed);
    Chain c=induction();
    Returns returned=transition(a,s,c.id,c.token);
    same_projection(returned.spare_slot,returned.renewed);
    Frame fit=first_hop(returned.spare_slot,c);
    Frame grown=first_hop(returned.renewed,c);
    continuing(returned.one,returned.one);
    continuing(fit,returned.one);
    continuing(grown,returned.one);
    for (int w=1;w<=7;w+=6) {
        resume(returned.one,&lexer,c,w,0);
        resume(fit,&lexer,c,w,1);
    }
    begin("end"); literal("\n");
    check(fgetc(proof)==EOF && !ferror(proof));
    if (fclose(proof)) return 2;
    puts("import\tGD38/1\tGD26 GD31 GD36 GD37 and direct lexical replay");
    puts("universal-local\t579\treverse scheduling above pending prefix under represented, nonescaping push guards");
    puts("conditional\t577\tzero survivors may edit first pending space under full slot permission");
    puts("restricted-production\tGD39/1\th>=1 distinct names, all uppercase letters except K or all M+6 digits, terminal K, optional adjacent * on first RHS, GD38 suffix");
    puts("restricted-production\t598 593 425 445 536 546 462\tr+2h+b+4<=1000000, successful allocations, l+3<=1048576 for copies");
    puts("conditional\tservices\tGD38 host, reviewed C effects, no general child frame");
    puts("open\t03a 03b 03c P03 12b\tother substitutions, arbitrary child and prior edits");
    return fflush(stdout) || ferror(stdout) ? 2 : 0;
}
