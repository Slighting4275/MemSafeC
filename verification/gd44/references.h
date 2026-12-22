/* Two distinguished occupied coordinates. Physical offsets here are the
 * dense projection to these two cells, not the unbounded table indices.
 * GD42 proves the single-insertion barrier and inverse rules. Instantiate
 * preservation across BOTH calls (including rehash before either hit).
 * A point in a key stands for any initialized byte, including its NUL.
 * An abort before publication supplies no new occupied pair. */
static void current_pair(bool add,bool extend,unsigned refresh) {
    require(refresh==1+extend,"entry refresh");
    for (unsigned grow=0;grow<4;grow++) {
        if (((grow&1) && !add) || ((grow&2) && !extend)) continue;
        bool placed[]={!add,!extend};
        Object31 slots={1,1,48,48,24,8,Entry31};
        Object31 bytes[]={{2,1,1,1,1,1,Bytes31},{3,1,1,1,1,1,Bytes31}};
        View31 entry[]={{{1,1,0,24},{2,2}},{{1,1,24,24},{3,2}}};
        Ref31 roots[]={{2,1,0,1},{3,1,0,1}};
        for (unsigned step=0;step<2;step++) {
            if (grow&(1u<<step)) {
                View31 all={{1,slots.event,0,slots.extent},{1,2}};
                require(!replace31(&slots,all,true,slots.event+1,2*slots.extent,roots,2),
                        "entry transport");
                for (unsigned k=0;k<2;k++) {
                    require(access31(slots,entry[k],false)==Stale31,"old table");
                    entry[k].range.event+=step ? refresh-1 : 1;
                }
            }
            if (!placed[step]) {
                require(!access31(slots,entry[step],true),"entry install");
                placed[step]=true;
            }
            for (unsigned k=0;k<2;k++) if (placed[k]) {
                View31 at={roots[k],{k+1,1}};
                require(!access31(slots,entry[k],false) &&
                        entry[k].cell.value==at.range.owner &&
                        !access31(bytes[k],at,false),"current entry");
            }
        }
        require(placed[0] && placed[1] && !combine31(slots,entry,2),"pair separation");
    }
}
/* Apply the occupied inverse twice. A hit quantifies over ANY old
 * matching index. Two hits can be ordered either way. Partition the
 * original count around the distinguished old indices. */
static void pair(Linear value,Linear spelling) {
    require(le(succ(value),spelling),"distinct keys");
    for (unsigned form=0;form<5;form++) {
        field("inverse",form,"inverse case");
        unsigned add=number(' '),extend=number(' '),refresh=number('\n');
        bool oldValue=form<=2,oldQuote=form<=1 || form==3;
        require(add==!oldValue && extend==!oldQuote,"query decision");
        Linear low=succ(x);
        Linear high=succ(plus(low,y));
        Linear initial=oldValue && oldQuote ? plus(high,z) :
                       oldValue || oldQuote ? plus(low,z) : z;
        Linear middle=plus(initial,scale(add,unit));
        Linear final=plus(middle,scale(extend,unit));
        Linear a=oldValue ? (form==1 ? high : low) : middle;
        Linear b=oldQuote ? (form==0 ? high : low) : final;
        require(le(unit,a) && le(a,middle) && le(unit,b) && le(b,final) &&
                le(middle,final) && (le(succ(a),b) || le(succ(b),a)) &&
                (!oldQuote || le(b,initial)),"inverse indices");
        current_pair(add,extend,refresh);
    }
    /* Fresh arena copy follows all existing occupied intervals even
     * when alignment pads or when the new string is empty. */
    literal("suffix ");
    unsigned offset=number(' '),nul=number('\n');
    Linear previous=plus(x,y),aligned=plus(previous,z);
    Linear start=plus(scale(offset,previous),z);
    Linear end=plus(plus(start,t),scale(nul,unit));
    require(equal(start,aligned) && le(previous,start) &&
            equal(end,succ(plus(start,t))),"arena overlap");
}
