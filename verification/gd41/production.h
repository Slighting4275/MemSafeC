/* Unary productions. Definition i spells "#define Ai(p) p\n" or,
 * only at the innermost ignored leaf, "#define Ai(p) K\n".
 * Distinct Ai are uppercase followed by zero or more digits (excluding K),
 * p is a or b. n=x+1, y total excess name bytes, z leading u tokens
 * inside the OUTER argument only. Width of each name is also checked
 * at the one-step split. Both claims require x>=1. Symbols are disjoint roles. */
enum Domain41 { RawKey41=1, DefinedKey41=2, Arbitrary41=4 };
/* At step i the accumulator contains the new tail and i fresh copies.
 * Project one arbitrary member of the immutable old arena prefix. */
typedef struct { Object31 cell; unsigned key,tail; } Link41;
static Link41 cons41(unsigned id,unsigned key,Link41 next) {
    if (next.key) check(next.cell.owner!=id && !access31(next.cell,full41(next.cell),false));
    Link41 h={{id,id,16,0,16,8,HideNode31},key,(unsigned)next.cell.owner};
    check(!apply31(&h.cell,(Action31){Store31,full41(h.cell),false,0,0},nullptr,0,nullptr,0));
    check(!access31(h.cell,full41(h.cell),false));
    return h;
}
static void union41(Contract c) {
    unsigned base=c.base+32;
    unsigned old_key=field("old.member",7),fresh_key=field("new.member",6);
    Link41 old=cons41(base,old_key,(Link41){});
    Link41 added=cons41(base+1,fresh_key,(Link41){});
    check(old.key!=added.key && old.key!=5 && added.key!=5);
    for (unsigned later=0;later<2;later++) {
        Link41 acc=later?cons41(base+2,8,added):added;
        Link41 next=cons41(base+3,old.key,acc);
        check(next.key==old.key && next.tail==acc.cell.owner && next.cell.owner!=old.cell.owner);
        check(!access31(old.cell,full41(old.cell),false) && !access31(added.cell,full41(added.cell),false));
        check((later?acc.tail:next.tail)==added.cell.owner);
    }
    Linear previous=term("arena.before",t);
    Linear old_index=term("old.identity",x);
    Linear fresh=term("fresh.identity",plus(succ(plus(x,y)),previous));
    Linear copied=term("copy.identity",plus(succ(fresh),z));
    Linear link=term("copy.link",plus(fresh,z));
    check(le(succ(old_index),fresh) && equal(succ(link),copied));
    check(equal(at(link,2,zero),fresh) && equal(at(link,2,succ(z)),copied));
}

/* Arbitrary prefix point. m=i+1+j. Retain this occurrence across
 * every later append, with no assumption of distinct token values. */
static void ordinary41(Loan a,Lexer26 *lexer) {
    Linear i=term("u.rank",x),m=succ(plus(i,y));
    Linear first=term("u.first",z),offset=term("u.byte",plus(first,scale(2,i)));
    Linear ord=term("u.ordinal",plus(t,i));
    Linear size=plus(first,scale(2,m));
    Occurrence original=emit(lexer,a,size,Name26,ord,offset,unit,4);
    Linear reversed=term("u.seed",plus(spare,y));
    check(equal(plus(succ(i),reversed),plus(m,spare)));
    /* Rank and parent projection. The generation cases are orthogonal
     * and quantified separately by append41 and close41. */
    Linear kept=term("u.retained",i);
    check(equal(plus(succ(kept),y),m));
    check(equal(at(offset,0,succ(x)),succ(succ(offset))));
    term("failed.origin",original.lexeme);
    term("success.origin",original.lexeme);
    spelling(a,original,size);
}
/* Two branch producers that stop before the suffix theorem. In an
 * identity M(u... J(u,v)) the first comma is nested for M but not J.
 * Exactly m ordinary pops precede J's arity error. Neither the diagnostic
 * nor a failed macro may schedule any element. */
static void branches41(Contract c) {
    Linear m=term("ordinary.count",x);
    Linear inner=term("bad.arity",constant(6));
    Linear outer=term("bad.raw",plus(m,inner));
    Linear rank=term("bad.rank",y);
    Linear left=term("bad.remaining",plus(inner,succ(z)));
    check(equal(plus(rank,left),at(outer,0,succ(plus(y,z)))));
    check(equal(at(outer,0,zero),inner) && equal(at(outer,0,succ(x)),succ(outer)));
    field("comma.depth",1);
    field("comma.index",1);
    field("bad.diagnostic",438);
    field("bad.schedule",0);
    Linear unread=term("bad.unread",constant(2));
    check(equal(plus(unread,constant(4)),inner));
    Word41 item={.source=593,.access=1};
    Word41 empty=close41(c,(Word41){},zero,zero,Failure);
    check(!empty.access && empty.dispose && equal(empty.len,at(m,0,zero)));
    Word41 first=close41(c,push41(item,zero,zero,true),zero,zero,Failure);
    check(!first.access && first.dispose && equal(first.len,at(m,0,unit)));
    for (unsigned renew=0;renew<2;renew++) {
        Word41 actual=push41(item,succ(x),succ(t),renew);
        Word41 stopped=close41(c,actual,succ(x),renew?succ(t):t,Failure);
        check(!stopped.access && stopped.dispose && equal(stopped.len,at(m,0,succ(succ(x)))));
        check(equal(stopped.rank,succ(x)) && equal(stopped.event,actual.event));
    }
    field("failed.read",empty.access);
    /* The inner identity J() pushes no input. Its marker is skipped,
     * leaving the outer argument also empty and usable. */
    Word41 inner_empty=close41(c,(Word41){.null_input=true},zero,zero,Success);
    check(inner_empty.access && inner_empty.dispose && equal(inner_empty.len,zero));
    Word41 zero_length=close41(c,(Word41){},zero,zero,Success);
    check(zero_length.access && zero_length.dispose && equal(zero_length.len,zero));
    field("empty.marker",540);
    field("empty.drop",570);
    field("empty.scheduled",0);
    field("empty.read",zero_length.access);
}

static Word41 leaf41(Loan a,const Lexer26 *lexer,Contract c,bool ignored,
                         Linear size,Linear body_rank,Linear body_byte,
                         Linear leaf_rank,Linear leaf_byte) {
    Occurrence body=emit(lexer,a,size,Name26,body_rank,body_byte,unit,ignored?5:1);
    Occurrence arg=emit(lexer,a,size,Name26,leaf_rank,leaf_byte,unit,ignored?4:5);
    bool selected=body.symbol==1;
    field(ignored?"definition.arm":"identity.arm",selected?536:546);
    field(ignored?"unused.loans":"identity.loans",selected);
    Occurrence result=selected?arg:body;
    check(result.symbol==5 && le(succ(body.offset),arg.offset));
    term(ignored?"definition.parent":"identity.parent",result.lexeme);
    term(ignored?"definition.byte":"identity.byte",result.offset);
    spelling(a,result,size);
    Linear span=term(ignored?"definition.span":"identity.span",
        ignored?plus(plus(scale(17,x),scale(2,z)),plus(plus(scale(2,spare),t),constant(35))):leaf_byte);
    if (ignored) check(equal(plus(span,succ(succ(t))),at(leaf_byte,1,plus(spare,t))));
    Word41 w={.occurrence=result,.span=span,.source=593,.access=1};
    if (selected) {
        /* Singleton leaf. With earlier ordinary output in the only
         * identity frame the outer-prefix rule below applies instead. */
        Word41 cached=close41(c,push41(w,zero,zero,true),zero,zero,Success);
        check(cached.access && cached.dispose && equal(cached.rank,zero));
        w=cached;
        w.dispose=0; /* 534 copies the value, not the backing right */
    }
    w.hide=unit;
    return w;
}

static Linear schedule41(Linear seed) {
    /* With m=x leading ordinary tokens, the K is last. Arbitrary
     * equal-valued u_i at i=y, m=y+1+z must survive at ordinal i.
     * After 579 the slot is suffix + (m-i), and rescanning u_i
     * cannot take the macro branch. */
    Linear m=term("prefix.count",x);
    Linear length=term("copied.length",succ(m));
    Linear i=term("copy.index",y);
    Linear split=succ(plus(y,z));
    Linear slot=term("copy.slot",plus(t,succ(z)));
    Linear key=term("key.slot",t);
    check(equal(plus(succ(i),slot),plus(t,at(length,0,split))));
    check(equal(at(seed,1,slot),slot) && equal(plus(i,succ(z)),split));
    check(equal(at(m,0,zero),zero) && equal(at(m,0,succ(x)),succ(m)));
    check(equal(plus(key,succ(m)),plus(t,length)));
    term("copy.next",succ(i));
    term("copy.parent",plus(spare,i));
    field("copy.generated",0);
    field("copy.spelling.event",1);
    field("copy.hidden.u",0);
    field("copy.operator",0);
    /* Inductive hide word. At entry name and matching close are
     * lexical. Each old member is distinct from this fresh name
     * and from every earlier member of the same traversal. */
    field("intersection",0);
    field("cons.site",564);
    field("union.site",285);
    Linear prior=term("history",plus(x,succ(y)));
    Linear after=term("history.next",succ(prior));
    Linear moved=term("history.slot",y);
    check(equal(plus(succ(x),moved),prior));
    check(equal(at(after,0,succ(x)),succ(after)) && le(succ(moved),prior));
    term("history.tail",prior);
    field("history.base",1);
    field("history.reuse",0);
    return length;
}

/* Lift one smaller production result through the waiting identity
 * frame. Input has no leftover '(' inside a sealed argument. */
static Word41 lift41(Contract c,Word41 inner,Linear count,Linear generations,bool full,unsigned inserted) {
    check(inner.access && !inner.dispose && inner.occurrence.symbol==5 && !inner.includes_key);
    Word41 output=push41(inner,count,full?generations:succ(generations),full);
    Word41 restored=close41(c,output,count,generations,Success);
    check(restored.access && restored.dispose && equal(restored.rank,count));
    Word41 copy=restored;
    copy.dispose=0;
    copy.hide=succ(restored.hide);
    /* Name belongs to Ai. Old K membership is preserved under
     * reverse-copy and the unique new name is not K. */
    copy.includes_key=restored.includes_key || copy.occurrence.symbol==inserted;
    return copy;
}

static Word41 with_prefix41(Word41 w,Linear count) {
    w.occurrence.lexeme=at(w.occurrence.lexeme,2,count);
    w.occurrence.offset=at(w.occurrence.offset,2,count);
    w.span=at(w.span,2,count);
    return w;
}
static bool resumed41(Word41 w,Linear len,Linear generation,Linear history,Linear below) {
    check(w.access && !w.dispose && equal(w.len,len) && equal(w.event,generation));
    check(equal(w.hide,history) && equal(succ(w.rank),len));
    /* The reverse schedule places K at the first slot above the
     * suffix. All prior u pops decrement len without scheduling. */
    Linear seeded=plus(len,below);
    check(equal(seeded,plus(w.rank,succ(below))));
    return w.occurrence.symbol==5 && !w.includes_key && le(unit,below) && head[offsets[Arg]]=='(';
}

static unsigned production41(Loan a,Lexer26 *lexer,Linear seed,Contract c) {
    directive(false);
    branches41(c);
    union41(c);
    ordinary41(a,lexer);
    const char *def="#define M(a) a\n";
    check(strlen(def)==15 && def[9]=='(' && def[10]==def[13] && def[14]=='\n');
    Linear n=term("definitions",succ(x));
    Linear bytes=term("body.end",plus(scale(15,n),y));
    Linear ord=term("body.tokens",scale(7,n));
    Linear widths=term("names",plus(n,y));
    check(equal(at(at(bytes,0,zero),1,zero),constant((int)strlen(def))));
    check(equal(at(at(bytes,0,succ(x)),1,plus(y,t)),plus(bytes,plus(constant(15),t))));
    check(equal(at(ord,0,succ(x)),plus(ord,constant(7))));
    check(equal(at(at(widths,0,succ(x)),1,plus(y,t)),plus(widths,succ(t))));
    Linear inv=term("outer.rank",plus(ord,constant(Call)));
    Linear pos=term("outer.byte",plus(bytes,constant(offsets[Call])));
    Linear prefix=term("opened",plus(plus(widths,n),scale(2,z)));
    Linear leaf=term("leaf.rank",plus(inv,plus(scale(2,n),z)));
    Linear loc=term("leaf.byte",plus(pos,prefix));
    Linear close=term("matched",plus(leaf,n));
    Linear pending=term("pending",succ(close));
    Linear start=term("pending.byte",succ(plus(loc,n)));
    Linear size=term("file.bytes",plus(start,plus(constant(4),t)));
    check(le(pending,start));
    /* Collect nested interiors by GD40's delimiter cases. At depth
     * j+1, one more pair accounts for two open-side tokens and one
     * nested close. Inside an argument there is no top-level comma. */
    Linear interior=term("inside",plus(succ(scale(3,x)),z));
    check(equal(plus(inv,succ(succ(interior))),close));
    check(equal(at(interior,0,succ(x)),plus(interior,constant(3))));
    check(equal(at(at(interior,0,zero),2,zero),unit));
    term("child.inside",at(interior,2,zero));
    term("child.closes",x);
    field("separator",0);
    field("start",0);
    field("arity",1);
    field("invoke.598",1);
    field("macro.key.equal",1);
    field("macro.hidden",0);
    field("cache.initial",0);
    field("seed.parent",590);
    /* The strict semantic IH is used only after acquisition. Here
     * even the production grammar index decreases: one matching pair
     * and its name were consumed. */
    Linear smaller=term("nested.calls",x);
    check(le(succ(smaller),n) && equal(at(n,0,succ(x)),succ(n)));
    Linear before=term("last.body",plus(scale(7,x),constant(6)));
    Linear at_byte=term("last.byte",plus(plus(scale(15,x),y),constant(13)));
    check(equal(succ(before),ord) && equal(succ(succ(at_byte)),bytes));
    Word41 raw=leaf41(a,lexer,c,false,size,before,at_byte,leaf,loc);
    Word41 defined=leaf41(a,lexer,c,true,size,before,at_byte,leaf,loc);
    Linear length=schedule41(seed);
    check(raw.occurrence.symbol==defined.occurrence.symbol &&
          le(succ(defined.occurrence.lexeme),raw.occurrence.lexeme));
    Linear h=term("IH.history",x);
    check(equal(at(h,0,unit),raw.hide) && equal(raw.hide,defined.hide));
    term("nested.domain",at(n,0,succ(x)));
    unsigned inserted=field("fresh.name",6);
    Linear below=term("suffix.below",plus(t,constant(3)));
    check(equal(succ(at(below,3,x)),plus(x,constant(4))));
    Occurrence opener=emit(lexer,a,size,Single26,pending,start,unit,0);
    check(equal(succ(opener.offset),succ(start)) && equal(opener.lexeme,succ(close)));
    Linear consumed=term("inner.consumed",plus(interior,constant(3)));
    check(equal(consumed,at(interior,0,succ(x))));
    field("child.lookahead",!equal(at(interior,0,succ(x)),consumed));
    bool invokes=true;
    for (unsigned arm=0;arm<2;arm++) {
        Word41 item=arm?defined:raw;
        item.hide=h;
        Word41 first_item=with_prefix41(item,zero);
        Word41 next=lift41(c,first_item,zero,zero,true,inserted);
        check(equal(n,next.hide) && !next.includes_key);
        check(equal(next.span,first_item.span) && equal(next.occurrence.lexeme,first_item.occurrence.lexeme));
        spelling(a,next.occurrence,at(size,2,zero));
        /* Same final K, with a nonempty prefix already owned by M.
         * Either the last push renews or a spare remains. */
        item=with_prefix41(item,succ(z));
        Word41 room=lift41(c,item,succ(z),spare,false,inserted);
        Word41 full=lift41(c,item,succ(z),succ(spare),true,inserted);
        spelling(a,room.occurrence,at(size,2,succ(z)));
        spelling(a,full.occurrence,at(size,2,succ(z)));
        check(equal(full.occurrence.offset,at(arm?at_byte:loc,2,succ(z))));
        check(equal(room.len,at(length,0,succ(z))) && equal(room.len,full.len) &&
              equal(succ(room.event),full.event));
        check(equal(full.span,item.span) && equal(room.span,full.span));
        check(equal(full.occurrence.lexeme,item.occurrence.lexeme) &&
              equal(room.occurrence.lexeme,full.occurrence.lexeme));
        check(!room.includes_key && !full.includes_key);
        invokes &= resumed41(next,at(length,0,zero),unit,n,below);
        invokes &= resumed41(room,at(length,0,succ(z)),succ(spare),n,below);
        invokes &= resumed41(full,at(length,0,succ(z)),succ(succ(spare)),n,below);
    }
    field("contains.K",raw.includes_key || defined.includes_key);
    field("suffix.lookahead",le(unit,below));
    check(field("suffix.invoke",invokes));
    /* Outer call has pending opener, intermediate calls end exactly
     * at their matching close. Maps back to GD38's local suffix
     * coordinates with different K occurrence and definition span. */
    Linear rhs=term("z.byte",plus(bytes,constant(offsets[Right])));
    Linear first=term("suffix.first",succ(start));
    check(le(succ(rhs),pos) && le(succ(first),size));
    spelling(a,raw.occurrence,size);
    spelling(a,defined.occurrence,size);
    Linear spent=term("predecessor.work",plus(scale(2,n),z));
    check(equal(at(spent,0,succ(x)),succ(succ(spent))) &&
          equal(at(spent,2,succ(z)),succ(spent)));
    Linear extra=term("additional",plus(scale(2,x),z));
    check(equal(spent,plus(constant(2),extra)));
    /* Translate the GD38 word interval by first-22, the right-hand
     * occurrence by the definition base. Suffix delta = r+p+l. */
    Linear width=term("suffix.delta",plus(x,plus(y,z)));
    check(equal(plus(succ(opener.offset),plus(constant(3),width)),at(size,3,width)));
    Linear ranks=term("shift.rank",plus(scale(10,n),z));
    Linear shift=term("shift.byte",plus(scale(18,n),scale(2,plus(y,z))));
    check(equal(pending,plus(ranks,constant(Arg))) && equal(first,plus(shift,constant(sizeof head-1))));
    check(equal(rhs,plus(bytes,constant(18))) && equal(inv,succ(plus(ord,constant(Right)))));
    Linear cost=plus(constant(2),spare);
    check(equal(at(cost,4,extra),spent));
    family(a,lexer,seed,(Entry){{1,1,3,2},constant(Call),constant(offsets[Call]),
        constant(sizeof head-1),constant(offsets[Right]),cost});
    return (equal(raw.occurrence.lexeme,leaf)?RawKey41:0)|
           (equal(defined.occurrence.lexeme,before)?DefinedKey41:0);
}
