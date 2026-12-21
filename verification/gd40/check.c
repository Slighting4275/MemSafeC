/* GD40 independent acceptance, under the reviewed GD37..39 C transfers. */
#define PROOF_NAME "GD40"
#include "gd38/kernel.h"
static unsigned scalar(const char *name) {
    begin(name);
    unsigned v=number();
    literal("\n");
    return v;
}
#include "retire.h"
/* The first user symbol follows five predefined keys and define.
   The parameter list has one initial name plus x fresh disjoint names.
   Re-interning any body parameter leaves the next free rank unchanged. */
static Linear environment(Loan a,const Lexer26 *lexer) {
    Linear k=term("key.K",plus(constant(9),x));
    Linear param=term("last.formal",plus(constant(8),x));
    check(equal(succ(param),k) && equal(at(k,0,succ(x)),succ(k)));
    check(le(succ(at(param,0,t)),at(param,0,succ(plus(t,y)))));
    const char *identity="#define M(a) a\n";
    check(strlen(identity)==15 && identity[9]=='(' && identity[10]==identity[13]);
    Occurrence use=emit(lexer,a,constant(15),Name26,constant(6),constant(13),unit,8);
    check(equal(constant(use.symbol),at(param,0,zero)) && le(succ(constant(use.symbol)),k));
    /* Body use selects 520 without adjacent paste. K is first
       introduced by the following definition in this branch. */
    check(scalar("parameter.use")==use.symbol && equal(constant(scalar("child.key")),at(k,0,zero)));
    check(scalar("definition.arm")==546 && scalar("cache.arm")==536);
    /* The initial lexical K and subsequent invocation differ in origin
       even for two equal wid tokens. Each matched close is a strict cut. */
    Linear first=term("first.wid",constant(37)), second=term("second.wid",constant(42));
    check(equal(plus(first,constant(5)),second) && le(plus(first,constant(3)),second));
    return k;
}

static bool invokes(bool defined,bool hidden,unsigned unread,char next) {
    return defined && !hidden && unread && next=='(';
}
static void guards(void) {
    check(scalar("M.eligible")==invokes(true,false,1,'('));
    check(scalar("child.invoke")==invokes(true,false,0,'('));
    check(scalar("K.eligible")==invokes(true,false,1,'('));
    check(scalar("plus.invoke")==invokes(true,false,1,'+'));
    /* No path recurses twice. Zero residual level cannot call 414
       again since its input has exactly one token, then none. */
    Linear rank=term("child.measure",unit), parent=term("parent.measure",succ(succ(x)));
    check(le(succ(rank),parent));
    Linear fuel=term("child.remaining",zero);
    check(equal(succ(fuel),rank));
    Linear close=term("continuation.next",succ(x));
    check(equal(at(close,0,succ(x)),succ(close)));
}

/* 425 partitions tokens by kind and depth. The row proposes the next
   depth, index, total raw length and terminal action. Index is y,
   raw length is z. Depth is either zero or x+1. */
enum Control { Data, Separator, Matched };
static Linear parsing(void) {
    const char *names[]={"open","close","comma","ordinary",
                         "nested.open","nested.close","nested.comma","nested.data"};
    Linear consumed=term("interior",plus(y,z));
    Linear length=term("unread",succ(plus(t,spare)));
    Linear window=term("loop.input",plus(consumed,length));
    check(equal(at(window,3,succ(t)),at(window,2,succ(z))) &&
          equal(at(window,3,succ(t)),at(window,1,succ(y))) &&
          equal(at(window,3,zero),succ(plus(consumed,spare))));
    check(equal(at(at(consumed,1,zero),2,zero),zero));
    for (unsigned j=0;j<8;j++) {
        begin(names[j]);
        unsigned kind=j%4;
        Linear depth=j<4?zero:succ(x);
        bool outer=equal(depth,zero);
        enum Control action=outer && kind==1?Matched:outer && kind==2?Separator:Data;
        check(number()==(unsigned)action);
        Linear after=kind==0?succ(depth):kind==1 && !outer?x:depth;
        unsigned slope=number(),constant_part=number(),split=number(),append=number();
        literal("\n");
        check(slope<=1 && constant_part<=2 && append<=1 && split<=1);
        check(equal(after,plus(scale((int)slope,x),constant((int)constant_part))));
        Linear next=plus(y,constant((int)split)),raw=plus(z,constant((int)append));
        check(equal(next,action==Separator?succ(y):y) && equal(raw,action==Data?succ(z):z));
        if (action==Matched) {
            check(outer && equal(plus(next,raw),consumed) && equal(at(length,3,zero),succ(spare)));
        } else {
            check(equal(plus(next,raw),succ(consumed)) &&
                  equal(at(length,3,succ(t)),succ(length)));
        }
    }
    /* m=y+1+t parameters and y separators. The successful closing
       and too-few guards are complementary. A final extra separator
       is diagnosed before writing the new record. */
    Linear count=term("arity",succ(plus(y,t)));
    check(equal(at(count,3,zero),succ(y)) && le(succ(succ(y)),at(count,3,succ(t))));
    Linear start=term("split.start",z);
    check(equal(start,at(consumed,1,zero)));
    /* s=spare lower slots. idx ranges over every still pending token.
       A lookahead is a read of the last initialized slot. */
    Linear before=term("seed.length",plus(constant(3),plus(consumed,spare)));
    Linear after_name=term("inspect.length",plus(constant(2),plus(consumed,spare)));
    Linear after_open=term("consume.length",succ(plus(consumed,spare)));
    check(equal(before,succ(after_name)) && equal(after_name,succ(after_open)) &&
          equal(after_open,at(length,3,consumed)));
    Linear position=term("pending.position",t);
    Linear suffix=succ(plus(t,x));
    check(le(succ(position),suffix) && le(succ(suffix),at(after_open,4,suffix)));
    Linear write=term("schedule.slot",spare);
    check(equal(at(write,4,suffix),suffix) && le(succ(write),before));
    check(equal(at(length,3,zero),succ(write)));
    Linear data=term("data.slot",succ(plus(spare,t)));
    check(le(succ(write),data) && le(succ(data),at(after_open,2,succ(t))));
    return write;
}

/* x extra parameters, y data tokens, z extra parameter bytes,
   t extra interior bytes. Nonvariadic, pairwise distinct approved
   identifiers. Each additional parameter costs comma + at least one
   byte. Every depth-zero comma contributes one rank and one byte. */
typedef struct { Return empty,raw,moved,child; } Returns;
static void embed(Returns r,const Lexer26 *lexer,Linear seed,Linear write,Linear key) {
    directive(false);
    Loan a=r.raw.loan;
    Linear tail=plus(x,constant(3));
    check(equal(at(write,4,tail),tail) && equal(succ(tail),plus(x,constant(4))));
    check(equal(r.empty.ancestor,r.raw.ancestor) && equal(r.moved.ancestor,r.raw.ancestor));
    check(!access31(a.file,r.empty.loan.reader,false) && !access31(a.file,r.moved.loan.reader,false) &&
          !access31(a.file,r.child.loan.reader,false));
    const char def[]="#define M(a) K\n";
    check(def[8]=='M' && def[9]=='(' && def[10]=='a' && def[11]==')' && def[13]=='K');
    Linear bytes=term("definition.bytes",plus(constant(sizeof def-1),plus(scale(2,x),z)));
    Linear ranks=term("definition.tokens",plus(constant(7),scale(2,x)));
    Linear target=term("definition.last",plus(constant(6),scale(2,x)));
    check(equal(succ(target),ranks) && equal(at(ranks,0,succ(x)),succ(succ(ranks))) &&
          equal(at(bytes,0,succ(x)),succ(succ(bytes))));
    Linear m=term("invocation.rank",plus(ranks,constant(Call)));
    Linear span=term("invocation.byte",plus(bytes,constant(offsets[Call])));
    Linear interior=plus(x,y);
    Linear close=term("matched.rank",plus(succ(succ(m)),interior));
    Linear end=term("matched.byte",plus(succ(succ(span)),plus(interior,t)));
    Linear open=term("pending.rank",succ(close)), offset=term("pending.byte",succ(end));
    Linear rhs=term("definition.z",plus(bytes,constant(offsets[Right])));
    Linear rhs_rank=plus(ranks,constant(Right));
    check(equal(succ(rhs_rank),m) && le(succ(rhs),span) && le(succ(m),close));
    /* Translate from the GD38 consumer coordinates on two disjoint
       intervals. No rule reads the virtual head as a lexical name. */
    Linear delta=plus(ranks,succ(succ(interior)));
    Linear shift=plus(bytes,succ(succ(plus(interior,t))));
    check(equal(open,plus(delta,constant(Arg))) &&
          equal(succ(offset),plus(shift,constant(sizeof head-1))));
    Linear total=plus(offset,plus(spare,constant(4)));
    Occurrence name=emit(lexer,a,total,Name26,m,span,unit,7);
    Occurrence paren=emit(lexer,a,total,Single26,succ(name.lexeme),succ(span),unit,0);
    Occurrence pending=emit(lexer,a,total,Single26,open,offset,unit,0);
    check(le(succ(paren.offset),end) && le(succ(paren.lexeme),close) &&
          equal(succ(pending.offset),plus(shift,constant(22))));
    Linear body=term("definition.spelling",plus(constant(13),plus(scale(2,x),z)));
    /* Project live keys after parameter selection. All names in the
       omitted interval [8,8+x] precede K. Shift [9+x,...] down by x
       on the remaining keys only. M stays 7. No parameter lookup
       is done in this quotient. Keep the unshifted key for rescan. */
    Linear lookup=term("resumed.key",key);
    check(equal(r.raw.key,lookup) && equal(r.empty.key,lookup) && equal(r.moved.key,lookup));
    check(le(succ(plus(constant(8),x)),lookup) && equal(at(lookup,0,zero),r.child.key));
    check(equal(term("resumed.origin",r.raw.ancestor),target));
    Occurrence k=emit(lexer,a,total,Name26,target,body,unit,9);
    check(equal(succ(succ(k.offset)),bytes) && le(succ(k.lexeme),rhs_rank));
    /* Arbitrary suffix point spare past its opening. The interval end
       and rank advance in lockstep with their unshifted counterparts. */
    Linear translated=term("suffix.byte",plus(offset,spare));
    check(equal(at(translated,4,zero),offset) && equal(at(translated,4,succ(spare)),succ(translated)));
    check(equal(at(seed,1,spare),spare));
    /* Single-parameter child: read lexical K from the first argument.
       Equal text in the next invocation never identifies this ancestor. */
    Linear call=at(at(m,0,zero),2,zero);
    Linear byte=at(at(span,0,zero),2,zero);
    Linear single=at(at(at(at(total,0,zero),1,unit),2,zero),3,zero);
    Occurrence child=emit(lexer,r.child.loan,single,Name26,succ(succ(call)),succ(succ(byte)),unit,9);
    check(equal(term("child.origin",child.lexeme),constant(18)));
    check(equal(term("child.byte",child.offset),constant(37)));
    check(equal(child.length,unit) && child.bytes.event==k.bytes.event && name.symbol!=child.symbol);
    Linear single_slot=at(seed,1,zero);
    check(equal(succ(single_slot),unit) && equal(constant(scalar("child.unread")),single_slot));
    check(equal(constant(scalar("child.emitted")),succ(single_slot)));
    check(equal(constant(scalar("cache.parent")),child.lexeme) && equal(r.child.ancestor,child.lexeme));
    check(equal(constant(scalar("body.parent")),at(target,0,zero)) && equal(r.raw.ancestor,target));
    check(scalar("intersection")==0 && scalar("hide.member")==name.symbol);
    check(r.child.member==r.raw.member && r.raw.member==name.symbol);
    check(equal(constant(scalar("lookup")),at(lookup,0,zero)) && k.symbol==child.symbol);
    check(le(succ(constant(r.raw.member)),lookup) && le(succ(constant(r.child.member)),r.child.key));
    check(scalar("suppressed")==equal(lookup,constant(r.raw.member)));
    /* 593 pops K, guard reads plus in place. 600 preserves the length. */
    Linear plus_top=at(seed,1,x);
    check(equal(term("noninvocation.length",succ(plus_top)),succ(x)) && !invokes(true,false,1,'+'));
    check(equal(at(tail,0,zero),constant(3)));
    /* Suffix word and paste RHS have different coordinate shifts. */
    Linear first=succ(offset);
    check(equal(plus(first,spare),plus(shift,plus(constant(22),spare))) &&
          equal(plus(first,plus(spare,constant(3))),total) &&
          equal(plus(succ(open),spare),plus(delta,plus(constant(11),spare))));
    Linear charged=term("predecessor.work",succ(unit));
    family(a,lexer,seed,(Entry){{1,1,3,2},constant(Call),constant(offsets[Call]),
                                constant(sizeof head-1),constant(offsets[Right]),charged});
}

static Returns branches(Loan a,Plan p) {
    /* Exhaust the private shapes on each returning predecessor path.
       A failed child entry precedes cache construction. A refused
       publication can follow a completed (marked) cache. */
    unsigned covered=0;
    Returns returned={};
    for (unsigned i=Charge;i<=Scheduled;i++) {
        static const char *const label[]={"charge.failure","partial.raw","enter.failure",
                                          "publish.failure","scheduled"};
        begin(label[i]);
        unsigned shapes=0;
        for (unsigned j=0;j<3;j++) {
            if ((i==Charge && j) || (i==Enter && j!=1) || (i==Parsing && j==2)) continue;
            Return v=cleanup(a,&p,j!=0,j==2,(enum Exit)i,false);
            if (i==Scheduled) {
                if (!j) returned.empty=v;
                if (j==1) returned.raw=v;
                if (j==2) returned.child=v;
            }
            if (j==1 && i!=Enter) {
                Return moved=cleanup(a,&p,true,false,(enum Exit)i,true);
                if (i==Scheduled) returned.moved=moved;
            }
            shapes|=BIT(j);
        }
        check(number()==shapes && number()==(i==Scheduled));
        literal("\n");
        covered|=BIT(i);
    }
    check(scalar("exits")==covered);
    check(covered==(BIT(Scheduled+1)-1));
    return returned;
}

/* Demand is computed after replay. */
/* A derivation covers a set of activation shapes. A residual remains
 * whenever the consumer includes an unproved shape. No success rule
 * for an arbitrary 414 child or generated spelling is imported. */
enum Domain { Unused=1, Singleton=2, Recursive=4, Generated=8 };
static unsigned domain(Returns r) {
    unsigned covered=0;
    if (equal(r.empty.ancestor,r.raw.ancestor) && equal(r.moved.ancestor,r.raw.ancestor) &&
        equal(r.raw.ancestor,plus(constant(6),scale(2,x)))) covered|=Unused;
    if (equal(r.child.ancestor,constant(18)) && r.child.member==r.raw.member) covered|=Singleton;
    check(scalar("discharged")==covered && (covered&(Unused|Singleton))==(Unused|Singleton));
    return covered;
}
int main(int argc,char **argv) {
    if (argc<2 || argc>3) return 2;
    const char *base="build/gd38/lexical.cert";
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
    if (!proof) { fputs("GD40 proof I/O failure\n",stderr); return 2; }
    row=0;
    begin("GD40/1"); literal("\n");
    begin("subject"); literal(" ");
    literal("c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f\n");
    Linear key=environment(a,&lexer);
    guards();
    Linear write=parsing();
    indexed();
    Plan p=strategy(a);
    frame_step(&p);
    Returns returned=branches(a,p);
    embed(returned,&lexer,seed,write,key);
    unsigned covered=domain(returned);
    begin("end"); literal("\n");
    check(fgetc(proof)==EOF && !ferror(proof));
    if (fclose(proof)) return 2;
    imports();
    prerequisite((const char *[]){"build/tests/gd39_check","build/gd39/suffix.cert",nullptr},nullptr);
    if (argc==3 && strcmp(argv[2],"--restricted")) {
        if (!strcmp(argv[2],"--original")) {
            unsigned missing=(Unused|Singleton|Recursive|Generated) & ~covered;
            if (!(missing & Recursive)) return 87;
            fputs("GD40 unresolved\t05c\t414 arbitrary child roots\n",stderr);
            return 86;
        }
        fputs("GD40 unsupported demand\n",stderr);
        return 87;
    }
    puts("conditional\t581-584\tindexed cache retirement under private event separation and last reads");
    puts("restricted-production\t420-445 579-598\tunused nonvariadic list or single K cache, GD38 suffix");
    puts("restricted-production\t536 546 462\tresumed K, successful guards and r+6<=1000000");
    puts("open\t03a 03b 03c 05c 12b\tarbitrary child roots, services, continuation");
    return fflush(stdout) || ferror(stdout)?2:0;
}
