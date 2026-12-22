/* Closed schemas for the pinned expansion procedures. Terms range over
 * naturals subject to the production guards, never a depth chosen by the writer. */
#ifndef PROOF_NAME
#define PROOF_NAME "GD41"
#endif
#include "gd38/kernel.h"

static unsigned scalar(const char *name) {
    begin(name);
    unsigned v=number();
    literal("\n");
    return v;
}
static unsigned field(const char *name,unsigned expected) {
    unsigned v=scalar(name);
    check(v==expected);
    return v;
}
#include "stack.h"

/* Project any live slot at any level. Environment variables in this
 * rule are d (lender depth), i (record), e (sealed raw event), rank
 * and replacement count. Fresh identities are tagged by allocation
 * instance as well as depth. Reuse of depth does not reuse a tag. */
typedef struct {
    Linear lender,index,raw,field,rank,event,length;
    unsigned allocation,child,order,write,dispose;
} Frame41;

static void match41(Frame41 a,Frame41 b) {
    check(equal(a.lender,b.lender) && equal(a.index,b.index) &&
          equal(a.raw,b.raw) && equal(a.field,b.field) &&
          a.allocation==b.allocation && a.child==b.child);
}

/* Exit rules derived backwards from 528, 529 and 581. The empty
 * case has no allocated backing. An abort has no return edge. */
enum Exit41 { Hit, Refusal, Success, Failure, Terminal };
/* A schema contains the projections of one waiting frame and a
 * universally quantified last append, never a count of proved branches. */
typedef struct {
    Frame41 hole,returned;
    Linear top;
    unsigned may_read,cleanup,leave,marked,transport,base;
    Linear parent_size,child_size;
    Loan source;
} Contract;
typedef struct {
    Occurrence occurrence;
    Linear span,rank,len,event,hide;
    unsigned source,access,dispose,operation;
    bool includes_key,null_input;
} Word41;

/* The graph projection distinguishes owner and old/new. The affine
 * projection carries the unbounded generation ordinal. Reconstruct the
 * caller around this exact operation and this file, including failures. */
static void mapped41(Contract c,Word41 word,enum Exit41 k) {
    unsigned base=c.base,links=B(Source)|B(Nodes);
    check(le(succ(c.child_size),c.parent_size));
    for (unsigned prefix=0;prefix<=1;prefix++) {
        Cut h={.roots=B(Old)|B(Service)|B(Pending)};
        h.obj[Source]=c.source.file;
        for (unsigned r=Old;r<=Pending;r++) if (r!=Source) {
            h.obj[r]=(Object31){base+r,base+r,1,1,1,1,Bytes31};
            if (r!=Nodes) h.edges[r]=links;
        }
        create41(&h,Family,base);
        create41(&h,Raw,base);
        if (prefix) create41(&h,Destination,base);
        create41(&h,Input,base);
        h.edges[Input]=h.edges[Raw]=links;
        if (prefix) h.edges[Destination]=links;
        unsigned held=reachable(&h,h.roots);
        check(h.obj[Family].owner==c.hole.allocation && h.obj[Input].owner==c.hole.child);
        create41(&h,Inner,base);
        if (!word.null_input) {
            create41(&h,Collected,base);
            h.edges[Collected]=links;
            descend41(&h,links,held,Inner,Collected,Expanded,Input,word.operation);
        } else check(!word.operation && k==Success && !h.obj[Collected].owner);
        if (word.operation) {
            Object31 v=h.obj[Expanded];
            check(v.owner==base+Expanded && h.edges[Inner]==B(Expanded));
            check(v.event==(word.operation==3?base+Expanded-Destination+Count41:base+Expanded));
            check(!access31(v,full41(v),false));
            if (word.occurrence.symbol) check(live31(h.obj[Source],word.occurrence.bytes));
            if (k==Success) {
                create41(&h,Body,base);
                h.edges[Body]=h.edges[Expanded];
                h.edges[Input]|=h.edges[Body];
            }
            dispose41(&h,Expanded);
        } else {
            check(!h.edges[Inner] && equal(word.len,zero));
            if (k==Success) create41(&h,Body,base); /* marker at 540,546 */
        }
        dispose41(&h,Inner);
        if (!word.null_input) dispose41(&h,Collected);
        if (h.obj[Body].owner) dispose41(&h,Body);
        check(reachable(&h,h.roots)==held);
    }
}

static void outcomes41(Contract *c) {
    static const char *const names[]={"hit","refused","success","failure","terminal"};
    unsigned coverage=0;
    for (unsigned k=Hit;k<=Terminal;k++) {
        begin(names[k]);
        unsigned entered=number(),leave=number(),mark=number(),read=number(),drop=number();
        literal("\n");
        check(entered==(k>=Success) && leave==(entered && k!=Terminal));
        check(mark==(k==Hit || leave) && read==(k==Hit || k==Success) && drop==(k!=Terminal));
        if (leave) c->leave|=B(k);
        if (mark) c->marked|=B(k);
        if (read) c->may_read|=B(k);
        if (drop) c->cleanup|=B(k);
        coverage|=B(2*k);
        if (k!=Refusal && k!=Terminal) coverage|=B(2*k+1);
    }
    field("outcomes",coverage);
}

/* The incoming word is the exact sequence of non-invoking pops.
 * The argument 'prior' is its length before this append. A spare
 * store preserves the backing event, a full one binds a fresh event.
 * event denotes the per-vector allocation ordinal, not an address. */
static Word41 push41(Word41 item,Linear prior,Linear event,bool renew) {
    check(item.access && !item.dispose && item.source==593);
    item.rank=prior;
    item.len=succ(item.rank);
    item.event=renew?succ(event):event;
    item.operation=equal(prior,zero)?1:renew?3:2;
    check(le(unit,item.event));
    return item;
}
static Linear project41(Linear schema,Linear prior,Linear generations) {
    check(equal(schema,plus(scale(schema.a[3],t),
        plus(scale(schema.a[4],spare),constant(schema.a[5])))));
    return plus(plus(scale(schema.a[3],prior),scale(schema.a[4],generations)),constant(schema.a[5]));
}

/* Only the active child holds the field ticket. The matching context
 * retains the disposal ticket. In the nonempty branch the projections
 * must unify simultaneously with the actual last append. */
static Word41 close41(Contract c,Word41 actual,Linear prior,Linear generations,enum Exit41 k) {
    Frame41 p=c.hole,out=c.returned;
    check(c.leave&B(k) && c.marked&B(k) && c.cleanup&B(k));
    check(equal(succ(p.lender),c.top) && p.dispose==1 && !p.write && out.write==2 && !out.dispose);
    match41(p,out);
    if (equal(actual.len,zero)) {
        check(equal(actual.event,zero) && !actual.source);
    } else {
        check(c.transport&B(actual.operation));
        check(actual.source==out.order && equal(actual.event,project41(out.event,prior,generations)));
        check(equal(actual.len,project41(out.length,prior,generations)));
        check(equal(actual.rank,project41(out.rank,prior,generations)));
        check(equal(succ(actual.rank),actual.len));
    }
    Cell31 joined;
    check(join31((Cell31){1,p.write},(Cell31){1,out.write},&joined));
    p.write=joined.share;
    out.write=0;
    check(p.write==2 && !out.write);
    mapped41(c,actual,k);
    actual.access=!!(c.may_read&B(k));
    actual.dispose=p.dispose;
    return actual;
}

static Contract induction41(unsigned base,unsigned transport,Loan source) {
    Linear d=term("stack.depth",x);
    check(equal(at(d,0,zero),term("stack.base",zero)));
    Linear child=term("stack.extend",succ(d));
    Linear older=term("ancestor",z);
    Linear above=term("above",succ(plus(z,t)));
    check(le(succ(older),above) && le(succ(above),at(child,0,above)));
    check(equal(at(d,0,succ(x)),child));
    Frame41 hole={.lender=d,.index=y,.raw=succ(z),.field=plus(scale(48,y),constant(16)),
                  .allocation=base+Family,.child=base+Input,.dispose=1};
    Frame41 active=hole;
    active.write=2;
    active.dispose=0;
    active.allocation=field("loan.family",hole.allocation);
    active.child=field("loan.child",hole.child);
    active.index=term("loan.index",y);
    active.field=term("loan.byte",plus(scale(48,active.index),constant(16)));
    active.raw=term("loan.raw",succ(z));
    match41(hole,active);
    field("loan.parent",base+Family);
    field("nested.family",base+Inner);
    field("nested.backing",base+Expanded);
    field("outer.backing",base+Destination);
    field("outer.during.nested",0);
    field("nested.right",2);
    field("nested.source",1);

    /* Explicit strict subtree reference. The surrounding expansion
     * includes at least its own entry, apart from all other work. */
    Linear size=term("derivation",succ(plus(x,y)));
    field("IH.procedure",590);
    Linear sub=term("IH.size",x);
    check(le(succ(sub),size));
    Linear prefix=term("steps",x);
    check(equal(at(prefix,0,zero),zero) && equal(at(prefix,0,succ(x)),succ(prefix)));
    /* Check closure of write footprints under framing. Field stores are
     * to the current hole, never arbitrary stores in the family. Macro
     * actions use their own temporaries until they return to the pop loop. */
    unsigned allowed=B(Input)|B(Inner)|B(Collected)|B(Expanded)|B(Body);
    unsigned frozen=B(Old)|B(Source)|B(Pending)|B(Raw);
    const unsigned effects[]={B(Input),B(Input),B(Family)|B(Destination),
        allowed|B(Service)|B(Nodes),B(Input),B(Service)|B(Family)};
    const char *names[]={"seed.590","pop.593","emit.600","macro.598","drop.603","leave.415"};
    for (unsigned j=0;j<sizeof effects/sizeof *effects;j++) {
        unsigned writes=field(names[j],effects[j]);
        check(!(writes&frozen));
        if (j==3) check(!(writes&(B(Family)|B(Destination))));
        if (j==2) check(active.write==2 && !hole.write);
    }
    Linear top=term("return.top",child);
    active.lender=term("return.target",x);
    check(equal(succ(active.lender),top));
    active.allocation=field("return.family",hole.allocation);
    active.child=field("return.child",hole.child);
    active.field=term("return.byte",hole.field);
    active.raw=term("return.raw",hole.raw);
    field("return.right",hole.dispose);
    match41(hole,active);
    field("return.pending",0);
    field("return.count",1);
    active.order=field("return.parent",593);
    active.length=term("return.prefix",succ(t));
    active.event=term("return.event",succ(spare));
    active.rank=term("return.rank",t);
    field("return.consume",529);
    field("failure.consume",0);
    field("hit.requires.success",1);
    Contract c={.hole=hole,.returned=active,.top=top,.transport=transport,
                .base=base,.source=source,.parent_size=size,.child_size=sub};
    outcomes41(&c);
    for (unsigned k=Success;k<=Failure;k++) {
        Word41 empty=close41(c,(Word41){},zero,zero,(enum Exit41)k);
        check(empty.dispose && (empty.access!=0)==(k==Success));
        Word41 pop={.source=593,.access=1};
        Word41 first=push41(pop,zero,zero,true);
        Word41 grown=push41(pop,succ(x),succ(spare),true);
        Word41 same=push41(pop,succ(x),succ(spare),false);
        Word41 one=close41(c,first,zero,zero,(enum Exit41)k);
        Word41 full=close41(c,grown,succ(x),succ(spare),(enum Exit41)k);
        Word41 room=close41(c,same,succ(x),spare,(enum Exit41)k);
        check(one.dispose && full.dispose && room.dispose && equal(succ(room.event),full.event));
        check(one.access==full.access && room.access==one.access && one.access==empty.access);
    }
    return c;
}

#include "production.h"

static void format41(void) {
    char buf[240];
    unsigned n=0;
    while (fgets(buf,sizeof buf,proof)) {
        n++;
        if (n==2 && strcmp(buf,"subject c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f\n")) {
            fputs(PROOF_NAME " invalid source binding\n",stderr);
            exit(5);
        }
        if (!strchr(buf,'\n') || buf[0]=='\n' || strspn(buf,
          "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._/ \n")!=strlen(buf)) {
            fprintf(stderr,PROOF_NAME " malformed\t%u\n",n);
            exit(3);
        }
    }
    if (ferror(proof) || fseek(proof,0,SEEK_SET)) {
        fputs(PROOF_NAME " proof I/O failure\n",stderr);
        exit(2);
    }
    if (!n || strcmp(buf,"end\n")) { fputs(PROOF_NAME " missing end\n",stderr); exit(4); }
}

typedef struct { Contract frame; Lexer26 lexer; Linear seed; unsigned domain; } Checked41;
static Checked41 read41(const char *path) {
    proof=fopen("build/gd38/lexical.cert","rb");
    if (!proof) { fputs("GD41 missing lexical evidence\n",stderr); exit(4); }
    begin("GD38/1"); literal("\n");
    Object31 file=introduction();
    Lexer26 lexer=lexical();
    Loan a=borrow(file);
    Linear seed=reverse_seed();
    guarded(seed);
    if (fclose(proof)) exit(2);
    proof=fopen(path,"rb");
    if (!proof) { fputs("GD41 proof I/O failure\n",stderr); exit(2); }
    format41();
    row=0;
    begin("GD41/1"); literal("\n");
    begin("subject"); literal(" ");
    literal("c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f\n");
    unsigned base=scalar("fresh");
    check(base>1 && base<9000);
    partition41(a);
    append41();
    unsigned transport=retire41(a,base);
    Contract contract=induction41(base,transport,a);
    unsigned domain=production41(a,&lexer,seed,contract);
    field("domain",domain);
    begin("end"); literal("\n");
    check(fgetc(proof)==EOF && !ferror(proof));
    if (fclose(proof)) exit(2);
    return (Checked41){contract,lexer,seed,domain};
}
#ifndef GD42_IMPORT
int main(int argc,char **argv) {
    if (argc<2 || argc>3) return 2;
    unsigned domain=read41(argv[1]).domain;
    imports();
    prerequisite((const char *[]){"build/tests/gd40_check","build/gd40/continuation.cert","--restricted",nullptr},nullptr);
    if (argc==3 && strcmp(argv[2],"--restricted") && strcmp(argv[2],"--inductive") && strcmp(argv[2],"--local")) {
        if (!strcmp(argv[2],"--original") && !(domain&Arbitrary41)) {
            fputs("GD41 unresolved\t05c\t414 arbitrary shared stores and suspended roots\n",stderr);
            return 86;
        }
        fputs("GD41 unsupported demand\n",stderr);
        return 87;
    }
    puts("MSC-024\tconditional transfer\tpinned C effects, host success and common service history");
    puts("local\t414-417\tlinear output hole and current-event return under explicit confinement");
    if (argc!=3 || strcmp(argv[2],"--local")) puts("inductive\t590-604\tfinite framed derivations with typed stores and service extension");
    if (argc!=3 || !strcmp(argv[2],"--restricted")) puts("restricted-production\t414 536 546 581-584 462\tunary chain to raw or definition K and first paste operands");
    puts("open\t03a 03b 03c 05c 06b 09b 12b\tarbitrary roots, generated spelling and shared stores");
    return fflush(stdout) || ferror(stdout)?2:0;
}
#endif
