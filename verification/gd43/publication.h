/* A generated identifier after the 340 interning and 345-347 releases.
 * The entry and the spelling are different objects. Each is projected
 * to an arbitrary initialized point of its own type. */
typedef struct {
    unsigned instance,epoch;
    Linear id,count,width;
    Object31 entry,bytes;
    View31 link,reader,held;
} Lookup43;

static bool recalls43(Carrier43 raw,Lookup43 before,Lookup43 now) {
    return before.instance==now.instance && before.epoch && before.epoch==now.epoch &&
           equal(raw.sym,now.id) && equal(raw.length,now.width) &&
           equal(before.id,now.id) && le(unit,now.id) && le(now.id,now.count) &&
           le(before.count,now.count) && !access31(now.entry,now.link,false) &&
           now.link.cell.value==raw.owner && now.bytes.owner==raw.owner &&
           now.bytes.event==raw.event && !combine31(now.bytes,(View31[]){now.reader,now.held},2)
           && now.reader.cell.value==raw.meaning;
}
static Lookup43 publication43(Carrier43 raw,Lookup43 cases[3]) {
    unsigned occupied=take43("instance");
    unsigned epoch=take43("epoch");
    need43(occupied && epoch,"live-instance");
    Lookup43 in={occupied,epoch,raw.sym,plus(raw.sym,z),raw.length,
        {3,1,24,24,24,8,Entry31},{raw.owner,raw.event,1,1,1,1,Bytes31},
        {{3,1,0,24},{raw.owner,2}},
        {{raw.owner,raw.event,0,1},{raw.meaning,1}},
        {{raw.owner,raw.event,0,1},{raw.meaning,1}}};
    /* t and spare split the spelling around an arbitrary byte. */
    Linear width=term43("key.width");
    need43(equal(width,succ(plus(t,spare))) && le(succ(t),width) &&
           equal(raw.length,width),"key.width");
    need43(recalls43(raw,in,in),"key.base");
    unsigned instance=take43("recall.instance");
    unsigned after=take43("recall.epoch");
    Linear hit=term43("hit.count");
    Linear miss=term43("miss.count");
    Linear current=term43("entry.id");
    unsigned relocated=take43("entry.refresh");
    unsigned key=take43("entry.owner");
    /* Instantiate GD42's extension at the carried key. Hit after bucket
     * growth does not move entries. Entry growth is a miss-only arm. */
    for (unsigned insertion=0;insertion<2;insertion++) {
        for (unsigned move=0;move<=insertion;move++) {
            Lookup43 out=in;
            out.instance=instance;
            out.id=current;
            out.width=width;
            out.epoch=after;
            out.count=insertion?miss:hit;
            need43(equal(out.count,plus(in.count,scale((int)insertion,unit))),"lookup-count");
            if (move) {
                Ref31 roots[]={in.reader.range,in.held.range};
                need43(!replace31(&out.entry,out.link,true,2,48,roots,2) &&
                       access31(out.entry,in.link,false)==Stale31,"entry-move");
                out.link.range.event=relocated;
            }
            out.link.cell.value=key;
            need43(recalls43(raw,in,out),"current-key");
            cases[insertion+move]=out;
            Lookup43 dead=out;
            dead.epoch=0;
            need43(!recalls43(raw,in,dead),"destroy");
            dead=out;
            dead.bytes.event=0;
            need43(!recalls43(raw,in,dead),"retired-bytes");
        }
    }
    /* Separate schema, x fresh. Extension by any number of insertions. Every copy
     * carries the key but none carries an entry address. */
    prove43("later.count",plus(in.count,x));
    prove43("later.id",in.id);
    value43("copied.address",0);
    return in;
}
