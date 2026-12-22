/* Reverse carriers. x and y split the pending word, z and t the survivor
 * word, spare counts earlier completed steps. No valuation is selected. */
static void scheduling43(void) {
    Linear old=succ(plus(x,y)), survivors=succ(plus(z,t));
    Linear length=plus(old,survivors);
    Linear tail=term43("suffix.slot");
    need43(equal(succ(plus(x,tail)),old) &&
           equal(succ(plus(plus(survivors,x),tail)),length),"suffix.slot");
    Linear put=term43("survivor.slot");
    need43(equal(put,plus(old,t)) && equal(succ(plus(z,put)),length),"survivor.slot");
    prove43("empty.slot",t);
    /* With i already pushed, a retained physical slot at y has
     * logical rank x+i at both the loop head and its successor. */
    Linear rank=term43("retained.rank");
    need43(equal(succ(plus(rank,tail)),plus(old,spare)) &&
           equal(succ(plus(succ(rank),tail)),succ(plus(old,spare))),"retained.rank");
    prove43("seed.capture",z);
    prove43("seed.count",survivors);
    prove43("append.slot",plus(old,spare));
    prove43("append.end",succ(plus(old,spare)));
    /* Survivor compaction reads i=used+discarded before overwriting
     * used. The next unread index is strictly beyond that store. */
    Linear write=term43("compact.write");
    need43(equal(write,x) && le(succ(write),succ(plus(x,y))),"compact.write");
    unsigned spacing=take43("spacing");
    unsigned edit=take43("empty.edit");
    for (unsigned a=0;a<8;a++) {
        bool first=a&4, name=a&2, gap=a&1;
        need43(((spacing>>a)&1u)==(first?name:gap),"spacing");
        need43(((edit>>a)&1u)==(name||gap),"empty.edit");
    }
    need43(spacing<256 && edit<256,"spacing-width");
    /* Arbitrary watched slot after x predecessors have been popped.
     * If any remain, the top is strictly above it. */
    Linear slot=term43("top425");
    need43(equal(slot,y) && equal(plus(succ(slot),x),old) &&
           le(succ(slot),plus(succ(spare),y)),"top425");
    prove43("after425",y);
    prove43("append445",plus(z,t));
    prove43("collected.end",succ(plus(z,t)));
    prove43("raw.after",plus(succ(plus(z,t)),spare));
    prove43("consumer408",plus(z,t));
    prove43("consumer520",plus(z,t));
    Linear byte=term43("consumer.units"); /* one unit is one token */
    need43(equal(scale(88,byte),plus(scale(88,z),scale(88,t))),"consumer.units");
    prove43("prefix.ih",spare);
    prove43("prefix.step",succ(spare));
}

/* Columns are open, close, comma, other. Classes partition all possible
 * comparisons of index and fixed count. Modes 0/1 zero fixed nonvariadic
 * without/with data, 2 strictly before last, 3 last, 4 variadic tail.
 * Variadic last has a different split successor (mode 5). */
static void read_args43(void) {
    unsigned nested=take43("nested");
    for (unsigned mode=0;mode<6;mode++) {
        unsigned action=take43("zero-depth");
        for (unsigned var=0;var<2;var++) {
            if ((mode<2 || mode==3) && var) continue;
            if ((mode==4 || mode==5) && !var) continue;
            bool fixed=mode>=2 && mode!=4;
            bool tooFew=mode==2;
            bool hasNext=tooFew||mode==5;
            for (unsigned deep=0;deep<2;deep++) {
                unsigned digits=deep?nested:action;
                for (unsigned kind=0;kind<4;kind++,digits/=10) {
                    unsigned disposition;
                    if (!deep && kind==1) disposition=(!var&&!fixed&&mode==1)||tooFew?2:1;
                    else if (!deep && kind==2 && (!var||fixed)) disposition=hasNext?3:4;
                    else disposition=kind==0?6:kind==1?7:5;
                    need43(digits%10==disposition,deep?"nested":"zero-depth");
                }
                need43(!digits,"branch-width");
            }
        }
    }
    /* N = raw + separators + remaining after opener. A pending increment
     * is NOT a published element. On exhaustion no further pop is enabled. */
    Linear before=succ(plus(plus(x,y),z));
    Linear data=term43("raw.next"), sep=term43("separator.next");
    need43(equal(data,succ(x)) && equal(plus(plus(data,y),z),before),"raw.next");
    need43(equal(sep,succ(y)) && equal(plus(plus(x,sep),z),before),"separator.next");
    prove43("separator.start",x);
    prove43("pending444",succ(t));
    prove43("start445",z);
    prove43("committed445",plus(z,succ(t)));
    /* Null family can collect provisionally. It cannot return a nonempty
     * accepted slice. Empty or omitted records select no pointer. */
    value43("null.accepted.data",0);
    value43("empty.pointer",0);
    value43("exhausted.success",0);
    value43("failed.push.successor",0);
}
