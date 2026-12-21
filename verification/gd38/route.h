/* Substitution on free natural variables. No solving or sampling.
 * The symbolic raw ordinal, byte offset and current physical slot are
 * different functions. In particular a reversed slot is NOT a raw ordinal. */
static Linear at(Linear a,unsigned coordinate,Linear value) {
    int c=a.a[coordinate];
    a.a[coordinate]=0;
    return plus(a,scale(c,value));
}
static const Linear zero;
static Linear reverse_seed(void) {
    /* N=x+1+y. After y pushes the suffix occupies [0,y). The
       next push takes x. z further pushes, x=z+t, leave it there. */
    Linear n=succ(plus(x,y));
    Linear slot=term("seed.slot",y);
    Linear prefix=read_term("seed.prefix");
    check(equal(at(prefix,2,zero),succ(slot)) &&
          equal(at(prefix,2,succ(z)),succ(prefix)) &&
          equal(plus(prefix,t),at(n,0,plus(z,t))) && le(succ(slot),prefix));
    check(equal(at(slot,1,zero),zero) &&
          equal(at(slot,1,succ(y)),succ(slot)));
    return slot;
}

/* A second specialization, independent of the concrete K grammar.
 * E M ( P watched S. x=|S|, y=|E|, z=|P|. Only 600 emissions
 * before M. In read_args, t counts raw appends, spare counts top-level
 * separators. An early exit has no premise permitting the watched pop. */
static void guarded(Linear seed) {
    Linear idx=plus(y,succ(succ(z)));
    Linear n=term("guarded.window",succ(plus(idx,x)));
    Linear top=term("guarded.top",x);
    check(equal(at(seed,1,x),top) && equal(n,plus(idx,succ(top))));
    /* Consume e ordinary tokens and retain y-e. In particular both
       prefix kinds advance the same stack rank but only data advances q. */
    check(equal(at(n,1,succ(y)),succ(n)) && equal(at(n,2,succ(z)),succ(n)));
    Linear consumed=plus(t,spare);
    Linear length=at(at(n,1,zero),2,consumed);
    check(equal(length,plus(succ(succ(consumed)),succ(top))));
    Linear q=term("guarded.raw",t);
    check(equal(at(q,3,zero),zero) && equal(at(q,4,succ(spare)),q) &&
          equal(at(q,3,succ(t)),succ(q)) && le(succ(q),length));
}
/* Exact fixed part of the input language. Derive token boundaries and
 * parameter equality from source bytes. Identifier congruence follows
 * from interning, independent of probe positions and initializer order. */
static const char head[]="#define K(x) x ## z\nK(";
enum { Hash, Define, Macro, Open, Param, Close, Use, Paste, Right, Call, Arg, Stars };
static int offsets[Stars];
static void directive(bool direct) {
    static const char *const words[]={"#","define","K","(","x",")","x","##","z","K","("};
    int i=0;
    for (int j=0;j<Stars;j++) {
        while (head[i]==' ') i++;
        if (j==Call) check(head[i++]=='\n');
        offsets[j]=i;
        size_t width=strlen(words[j]);
        check(!strncmp(head+i,words[j],width));
        i+=(int)width;
        check((j!=Open || offsets[Open]==offsets[Macro]+1) &&
              (j!=Hash || head[i]!='#'));
    }
    check(!head[i] && (!direct || !strcmp(words[Macro],words[Call])) &&
          !strcmp(words[Param],words[Use]) && strcmp(words[Right],words[Param]) &&
          Paste==Use+1 && Right==Paste+1 && Right+1==Call);
}

/* Interning maintains earlier logical inverses, including after a
 * collision. The three initializer names in six orders occupy 1..3 in some
 * permutation, then the two object macros occupy 4,5. Only equality
 * among later keys is needed. */
typedef struct {unsigned parameter,use,word,right;} Symbols;
static inline Symbols symbols(void) {
    const char *keys[]={"defined","__VA_ARGS__","__VA_OPT__","__SAFEC23__","__STDC_VERSION__",
                        "define","K","x","x","z","K","w"};
    unsigned id[12]={},used=0;
    begin("symbols");
    for (unsigned i=0;i<12;i++) {
        unsigned j=0;
        for (;j<i;j++) if (!strcmp(keys[i],keys[j])) break;
        if (i==11) {
            /* 'w' denotes the entire variable name. No earlier key
               starts with w, irrespective of p, l, or the hash. */
            for (unsigned h=0;h<i;h++) check(keys[h][0]!='w');
        }
        id[i]=j<i ? id[j] : ++used;
        if (i>=5) check(number()==id[i]);
    }
    literal("\n");
    check(used==10 && id[6]>5 && id[6]==id[10] && id[7]==id[8] && id[9]!=id[7]);
    check(used+1<256 && (used+1)*10<512*7);
    return (Symbols){id[7],id[8],id[11],id[9]};
}

typedef struct {
    Linear lexeme,offset,length;
    Ref31 bytes;
    unsigned symbol;
} Occurrence;
static void spelling(Loan a,Occurrence b,Linear size) {
    check(live31(a.file,b.bytes) && !access31(a.file,(View31){b.bytes,a.reader.cell},false));
    check(le(unit,b.length) && le(plus(b.offset,b.length),size));
}
static Occurrence emit(const Lexer26 *lexer,Loan a,Linear size,unsigned edge,
                       Linear lexeme,Linear offset,Linear width,unsigned symbol) {
    Edge26 e=lexer->path[edge];
    check(e.append && e.successor==1 && le(constant(e.minimum),width));
    check(edge==Name26 ? e.query==9 && symbol!=0 : edge==Single26 && !symbol && equal(width,unit));
    Occurrence b={lexeme,offset,width,a.reader.range,symbol};
    spelling(a,b,size);
    return b;
}

/* Instantiate the 610/612/590 lemma at one particular 425. For the
 * watched token 593 and 422 are LENGTH changes only. q is both number
 * of preceding data tokens and raw length here (one nonvariadic arg,
 * depth zero, no separators). A replacement renews the vector event,
 * never the imported file event. */
static Occurrence collect(Loan a,Occurrence b,Linear call,Linear n,Linear window,Linear q,
                           Linear top,Linear before,Linear seed,Ref31 readback) {
    Linear relative=succ(succ(q));
    check(equal(b.lexeme,plus(call,relative)));
    check(equal(window,plus(succ(relative),top)));
    Linear slot=plus(scale(seed.a[0],relative),scale(seed.a[1],top));
    check(equal(slot,top) && equal(succ(slot),before));
    check(equal(window,plus(relative,before)));
    spelling(a,b,n);
    /* GD37 A[k].start=0, count=q before 444. With q earlier
       publications, 520 selects the same raw view, 534 reads j=q,
       and 536 appends at q. 535 edits only the first spacing bit. */
    check(readback.owner==b.bytes.owner && readback.event==b.bytes.event);
    b.bytes=readback;
    spelling(a,b,n);
    return b;
}

/* Prefix of 534 on the adjacent-paste arm. Each completed iteration
 * reads exactly one raw entry and appends once. Since no earlier body
 * element exists, j is both the read and initialization coordinate.
 * The work guard is checked BEFORE the write. */
static Linear publish(Occurrence b,Linear stars,Linear length,Linear j,Linear spent,Linear total) {
    check(equal(b.lexeme,plus(stars,j)) && le(succ(j),length));
    check(le(plus(spent,succ(succ(j))),total)); /* 558 plus iterations 0..j */
    return j;
}
static void limit(Linear cost,int maximum) {
    /* cost=a+c, a natural. Exhaustive split at a=maximum-c.
       Both slopes are one, and all arithmetic is in representable
       size_t on the previously checked source domain. */
    int c=cost.a[5];
    check(c>0 && c<=maximum);
    Linear boundary=constant(maximum-c);
    unsigned axis=cost.a[0] ? 0 : 2;
    check(equal(at(cost,axis,boundary),constant(maximum)) &&
          equal(at(cost,axis,succ(boundary)),constant(maximum+1)));
}

/* r=x stars, p=y spaces, w i^z d and ')'. In each run the next byte
 * remains in the same class until its explicit delimiter. '*' never
 * sees '='. No keyword starts wd/wi. No BOM or splice in this language. */
typedef struct { Symbols ids; Linear call,span,first,rhs,spent; } Entry;

/* Simultaneous substitution for a watched star: x=t+1+spare,
 * old spare (the forwarding parameter, if any) becomes free x. */
static Linear split_star(Linear v) {
    int hops=v.a[4];
    v.a[4]=0;
    return plus(at(v,0,succ(plus(t,spare))),scale(hops,x));
}
static void family(Loan a,const Lexer26 *lexer,Linear seed,Entry entry) {
    Symbols ids=entry.ids;
    Linear first=entry.first,call=entry.call,stars=succ(succ(call));
    Linear n=read_term("source.bytes");
    Linear star=term("star.offset",plus(first,t));
    Linear start=term("word.offset",plus(plus(first,x),y));
    Linear width=term("word.bytes",succ(succ(z)));
    check(equal(n,succ(plus(start,width))) && le(succ(plus(x,z)),n));
    /* Strip one star, space or interior i. End positions advance by
       one. The closing paren and EOF are separate successors. */
    check(equal(at(star,3,zero),first) && equal(at(star,3,succ(t)),succ(star)) &&
          equal(at(start,1,zero),at(star,3,x)) && equal(at(start,1,succ(y)),succ(start)) &&
          equal(at(width,2,succ(z)),succ(width)));
    Linear window=term("window",plus(x,constant(4)));
    check(le(plus(call,window),n));
    /* x=k+1+s before a star. K and '(' have already been removed.
       Before the word x=k. A pop removes the last initialized slot,
       and cannot change any saved lower slot. */
    Linear split=succ(plus(t,spare));
    Linear before=term("before.star",plus(spare,constant(3)));
    Linear raw=term("raw.slot",t);
    Linear count=term("argument.count",succ(x));
    check(equal(at(raw,3,zero),zero) && equal(at(raw,3,succ(t)),succ(raw)));
    check(equal(plus(succ(succ(raw)),before),at(window,0,split)) &&
          equal(at(before,4,succ(spare)),succ(before)) &&
          equal(at(before,4,zero),constant(3)));
    check(equal(succ(at(raw,3,x)),count) && equal(succ(plus(constant(2),count)),window));
    /* Each arbitrary previous star has a distinct lexical index and
       a stable raw position through both spare and replacement pushes.
       The next pop consumes a data token at depth zero, never a comma. */
    Occurrence prior=emit(lexer,a,split_star(n),Single26,plus(split_star(stars),t),split_star(star),unit,0);
    spelling(a,prior,split_star(n));
    check(le(succ(raw),split_star(count)) && le(succ(split_star(star)),split_star(start)));
    Linear index=term("word.index",plus(stars,x));
    check(equal(succ(succ(index)),plus(call,window)) &&
          le(succ(prior.lexeme),split_star(index)));
    Occurrence word=emit(lexer,a,n,Name26,index,start,width,ids.word);
    begin("collected");
    Ref31 readback=a.reader.range;
    readback.owner=number();
    readback.event=number();
    literal("\n");
    check(live31(a.file,readback));
    Linear top=term("word.top",unit);
    prior=collect(a,prior,split_star(call),split_star(n),split_star(window),raw,succ(succ(spare)),before,seed,readback);
    word=collect(a,word,call,n,window,at(raw,3,x),top,constant(2),seed,readback);
    check(prior.symbol==0 && word.symbol==ids.word && ids.word!=ids.right);
    /* No 414 child. # # is one adjacent HASH2. 534 takes start=0,
       j=0..count-1. First-space edit leaves the spelling untouched.
       Charge once for 558 and once per successful publication. */
    check(ids.parameter==ids.use && Use+1==Paste && ids.right!=ids.parameter);
    Linear body=term("body.size",succ(succ(count)));
    Linear charge=term("charge",plus(entry.spent,succ(body)));
    check(equal(charge,plus(entry.spent,window)) && equal(at(charge,0,succ(x)),succ(charge)));
    /* Apply the unit-slope threshold to x + coefficient*spare. */
    check(equal(charge,plus(plus(x,scale(charge.a[4],spare)),constant(charge.a[5]))));
    limit(at(charge,4,zero),1000000);
    Linear last=publish(word,stars,count,x,entry.spent,charge);
    Linear firstSlots=publish(prior,split_star(stars),split_star(count),t,split_star(entry.spent),split_star(charge));
    check(le(succ(firstSlots),split_star(last)));
    Linear left=term("left",last), right=term("right",succ(count));
    check(equal(succ(left),count) && equal(succ(count),right) && equal(succ(right),body));
    /* Before HASH2 all outputs are nonoperators. used=i by base and
       successor, so 466 stores to self and the first 462 selects left as destination. */
    check(equal(left,at(raw,3,x)) && le(unit,count) && le(succ(left),right));
    Linear rhsIndex=read_term("right.index");
    check(equal(succ(rhsIndex),call));
    Linear rhsStart=term("right.offset",entry.rhs);
    Occurrence rhs=emit(lexer,a,n,Name26,rhsIndex,rhsStart,unit,ids.right);
    /* 1133 via 155 and 51 copied z, 480 keeps its spelling separate from the call
       span at 482. 546 publishes it after HASH2. File arms 313,314. */
    check(le(succ(rhs.offset),entry.span) && rhs.symbol!=word.symbol);
    spelling(a,word,n);
    spelling(a,rhs,n);
    check(le(succ(rhs.offset),word.offset) && le(succ(rhs.lexeme),word.lexeme));
    limit(term("concat",plus(word.length,rhs.length)),1048576);
    check(le(succ(plus(word.length,rhs.length)),n));
    restore(a);
}
