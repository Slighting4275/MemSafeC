/* Independent model of Fil-C 0.687 frame placement. Values are in argument
 * then instruction order. Each has at most two components. The bit position
 * 2*v is the first (highest-numbered) component in allocation order. */
typedef struct {
    unsigned width, live_after, successors;
} FrameValue;

static unsigned frame_components(const FrameValue *v, unsigned i) {
    return ((1u << v[i].width)-1u) << (2*i);
}

/* Two independent implementations of the availability test, including
 * the initial map (an ignored component can already have index zero). */
static unsigned frame_place(const unsigned edges[8], unsigned order, unsigned initial,
                            unsigned base, unsigned result[8]) {
    unsigned assigned=initial, extent=base;
    for (unsigned i=0;i<8;i++) {
        if (!(order & (1u<<i))) continue;
        unsigned blocked=0;
        for (unsigned j=8;j--;) {
            if ((assigned & edges[i]) & (1u<<j)) blocked |= 1u<<result[j];
        }
        unsigned k=base;
        for (;;k++) {
            bool available=true;
            for (unsigned j=0;j<8;j++)
                if ((assigned & edges[i] & (1u<<j)) && result[j]==k) {
                    available=false;
                    break;
                }
            CHECK(available == !(blocked & (1u<<k)));
            if (available) break;
        }
        result[i]=k;
        assigned |= 1u<<i;
        if (extent<=k) extent=k+1;
    }
    unsigned end=base;
    for (unsigned i=0;i<8;i++) if (order & (1u<<i)) {
        CHECK(result[i]>=base);
        if (result[i]>=end) end=result[i]+1;
        for (unsigned j=0;j<8;j++) if (j!=i && (assigned & edges[i] & (1u<<j)))
            CHECK(result[i]!=result[j]);
    }
    CHECK(end==extent);
    return extent;
}

static void frame_reference(void) {
    /* Entry argument, branch to two definitions, common last definition.
     * Enumerate independent abstract live sets at each definition. */
    for (unsigned sample=0;sample<16384;sample++) {
        FrameValue v[]={{1,0,6},{1+(sample&1), (sample>>1)&13,8},
                        {1+((sample>>2)&1),(sample>>5)&11,8},{1,(sample>>9)&7,0}};
        unsigned edges[8]={}, order=0, slots[8]={}, repeat[8]={};
        for (unsigned i=0;i<4;i++) {
            CHECK(!(v[i].successors & ((2u<<i)-1)));
            unsigned components=frame_components(v,i);
            order |= components;
            for (unsigned j=0;j<4;j++) if (i==j || (v[i].live_after & (1u<<j))) {
                unsigned other=frame_components(v,j);
                for (unsigned k=0;k<8;k++) {
                    if (components & (1u<<k)) edges[k]|=other;
                    if (other & (1u<<k)) edges[k]|=components;
                }
            }
        }
        unsigned initial=(sample&16)?64:0, base=(sample>>8)&1;
        order &= ~initial;
        unsigned extent=frame_place(edges,order,initial,base,slots);
        CHECK(frame_place(edges,order,initial,base,repeat)==extent);
        CHECK(!memcmp(slots,repeat,sizeof slots));
        unsigned before=extent+((sample>>12)&1);
        unsigned aux[8]={2,1}, auxslots[8]={};
        if (!(sample&8192)) aux[0]=aux[1]=0;
        unsigned final=frame_place(aux,3,0,before,auxslots);
        CHECK(final==before+1+!!(sample&8192));
    }
    puts("PASS independent frame placement: 16384 abstract inputs");
}
