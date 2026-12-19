/* Induct over a head insertion, an arbitrary alias of the old head,
 * and the owner's two destruction events. A class-level closure covers
 * every alias without requiring unique nodes. The scratch bucket holds
 * symbolic paths and summaries, never the exported cells. */
static bool publish(const Exports *g,const unsigned char *closure){
    for(unsigned type=0;type<TYPES;type++){
        unsigned head=1u<<type;
        unsigned required=closure[type];
        for(unsigned old=0;old<(1u<<TYPES);old++){
            if(old&~required)continue;
            for(unsigned child=0;child<TYPES;child++){
                if(!(g->links[type]&(1u<<child)))continue;
                unsigned after=old|head|closure[child];
                if(after&~required)return false;
                if(after&~g->persistent)return false;
                /* Region scratch and the flat origins allocation have
                 * distinct lifetime classes even after address reuse. */
                for(unsigned dying=TYPES;dying<TYPES+2;dying++)
                    if((after&~(1u<<dying))!=after)return false;
            }
            if((head|old)&~g->persistent)return false;
        }
    }
    return true;
}

static void domain(const char *s){
    const char *p=locate(s,"SC_MIR_INIT = 0,",1);
    EXPECT(SC_MIR_INIT=0, SC_MIR_MOVE, SC_MIR_TAKE, SC_MIR_BORROW, SC_MIR_COPY_BORROW,
        SC_MIR_READ_PLACE, SC_MIR_WRITE_PLACE, SC_MIR_DEREF_READ, SC_MIR_DEREF_WRITE,
        SC_MIR_NULL_CHECK, SC_MIR_ASSUME_NONNULL, SC_MIR_ASSUME_NULL, SC_MIR_TAG_CHECK,
        SC_MIR_ASSUME_TAG, SC_MIR_RESET_TAG, SC_MIR_ARENA_ENTER, SC_MIR_ARENA_EXIT,
        SC_MIR_ARENA_RESET, SC_MIR_ARENA_FREE, SC_MIR_BOUNDS_CHECK, SC_MIR_CALL,
        SC_MIR_DROP, SC_MIR_RETURN_VAL, SC_MIR_REF, SC_MIR_NONNULL_STORE, }ScMirStmtKind;
        typedef enum ScMirRefKind : uint8_t {SC_REF_COPY, SC_REF_ADDRESS, SC_REF_LOAD,
        SC_REF_STORE, SC_REF_USE, SC_REF_ZERO,}ScMirRefKind;);
    locate(s,"*row = (ScDropTransfer){from, to, stmt->drop_transfers};",1);
    locate(s,"event->drop_reads = nullptr; event->drop_transfers = nullptr;",1);
    locate(s,"sc_region_drop_reads(check, state, event,",2);
    locate(s,"sc_region_drop_reads(check, state, stmt, sc_region_child(view,",2);
}

/* The four coordinates of a copy key may coincide arbitrarily.
 * Prove the single-step insertion for a query equal to the new key
 * and for a distinct query, including an empty list. */
static bool copies(Collector c){
    for(unsigned mask=0;mask<512;mask++){
        bool valid=mask&16,head=mask&32,tail=mask&64,same=mask&128,old=mask&256;
        bool present=head&&((mask&15)==15||tail);
        bool insert=valid&&!present;
        bool kept=same?present:old;
        bool after=kept||(insert&&same&&c.member&&c.leaf);
        if(after!=(kept||(valid&&same)))return false;
    }
    return true;
}

static bool mutations(Collector c,const unsigned char *cert){
#define REMOVE(field) do { Collector bad=c;bad.field=false; if(collect18(bad,cert))return false; }while(0)
    REMOVE(path_and);REMOVE(tail);REMOVE(member);REMOVE(leaf);REMOVE(seed);
    REMOVE(again);REMOVE(load);REMOVE(store);REMOVE(call);REMOVE(actual);
    REMOVE(target);REMOVE(append);REMOVE(ret);REMOVE(write);REMOVE(any_return);
    REMOVE(any_write);REMOVE(all_paths);
#undef REMOVE
    return true;
}
