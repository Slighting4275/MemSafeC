/* Finite quotients for arbitrary-length histories. The supplied relation
 * need not be minimal. Check initiation, consecution and observation safety.
 * Each machine has at most 16 states. -1 denotes no such transition. */
typedef struct {
    const char *name;
    const char *alphabet;
    unsigned initial; /* bit set of possible entry rows */
    int (*source)(unsigned,unsigned);
    int (*target)(unsigned,unsigned);
    bool (*related)(unsigned,unsigned);
} SimMachine;

/* Scan oldest to newest. Input encodes name match (2), selected identity
 * (1). Target is the priority decision for a new head appended to the
 * suffix searched by a reverse scan. 0 absent, 1 other, 2 selected. */
static int sim_bind_step(unsigned q,unsigned c){
    return c&2?(c&1?2:1):(int)q;
}
static int sim_lookup_cons(unsigned q,unsigned c){
    if(c==3)return 2;
    if(c==2)return 1;
    return (int)q;
}
static bool sim_equal(unsigned s,unsigned t){return s==t;}

/* Per dynamic leaf: source flags initialized, owned, moved, pending.
 * Target flags initialized, moved, runtime drop flag. A different dynamic
 * generation is invisible to the pointwise query. */
static int sim_leaf(unsigned s,unsigned c){
    bool live=(s&1)&&!(s&4);
    switch(c){
    case 0:return live?-1:1;             /* plain init */
    case 1:return live?-1:11;            /* owned init */
    case 2:return live&&s&2?4:-1;        /* transfer out */
    case 3:return live?0:-1;             /* expire */
    case 4:return live?(int)s:-1;        /* observe */
    case 5:return (int)s;                /* other key */
    case 6:return live&&s&2?1:-1;        /* capture to another key */
    case 7:return s==1?11:-1;            /* install */
    default:return -1;
    }
}
static int sim_flags(unsigned t,unsigned c){
    if(c==0||c==6)return 1;
    if(c==1||c==7)return 5;
    if(c==2)return 2;
    if(c==3)return 0;
    return (int)t;
}
static bool sim_token(unsigned s,unsigned t){
    bool init=s&1,own=s&2,moved=s&4,pending=s&8;
    return own==pending&&(!own||(init&&!moved))&&!(init&&moved)&&
           (bool)(t&1)==init&&(bool)(t&2)==moved&&(bool)(t&4)==pending&&t<8;
}

/* Query one target along a jump's outward chain. Before reaching its
 * depth (0), pop frames. At equality decide identity (1,2); deeper
 * destinations (3) fail without popping. */
static int sim_ancestor(unsigned s,unsigned c){
    if(s)return -1;
    return c==0?0:c==1?1:2;
}
static int sim_resolve(unsigned t,unsigned c){
    if(t!=0)return -1;
    if(c==3)return 2;
    if(!c)return 0;
    return c==2?2:1;
}

/* Source and target are two independent components at one fixed query.
 * Source mask is the concrete pair. Target packs may bits and must bits.
 * Set, clear, preserve and join with a peer singleton. */
static int sim_facts(unsigned s,unsigned c){
    if(c<2)return (int)(s|(1u<<c));
    if(c<4)return (int)(s&~(1u<<(c-2)));
    return (int)s;
}
static int sim_abstract(unsigned t,unsigned c){
    unsigned may=t&3,must=t>>2;
    if(c<2){may|=1u<<c;must|=1u<<c;}
    else if(c<4){may&=~(1u<<(c-2));must&=~(1u<<(c-2));}
    else {may|=c-4;must&=c-4;}
    return (int)(may|(must<<2));
}
static bool sim_inclusion(unsigned s,unsigned t){
    return s<4&&!(s&~t)&&!((t>>2)&~s);
}
static const SimMachine sim_machines[]={
    {"binding","0123",1,sim_bind_step,sim_lookup_cons,sim_equal},
    {"ownership","pioerxcs",1|2|(1u<<11),sim_leaf,sim_flags,sim_token},
    {"ancestry","psid",1,sim_ancestor,sim_resolve,sim_equal},
    {"product","abAB0123",15,sim_facts,sim_abstract,sim_inclusion}
};
enum { SIM_MACHINES=sizeof sim_machines/sizeof *sim_machines };
static unsigned sim_entry_image(unsigned m,unsigned s){
    if(m==1&&s==11)return 5;
    return m==3?s*5:s;
}
static bool sim_invariant(unsigned m,const unsigned rows[16],unsigned fault){
    const SimMachine *a=sim_machines+m;
    for(unsigned s=0;s<16;s++){
        if(rows[s]>65535)return false;
        if((a->initial&(1u<<s))&&!(rows[s]&(1u<<sim_entry_image(m,s))))return false;
        for(unsigned t=0;t<16;t++)if(rows[s]&(1u<<t)){
            if(!a->related(s,t))return false;
            for(unsigned c=0;a->alphabet[c];c++){
                int u=a->source(s,c);
                if(u==-1)continue;
                int v=a->target(t,c);
                if(fault&&c==0)v=15;
                if(u<0||u>=16||v<0||v>=16||!(rows[u]&(1u<<(unsigned)v)))return false;
            }
        }
    }
    return true;
}
static bool sim_read_invariants(FILE *in){
    for(unsigned m=0;m<SIM_MACHINES;m++){
        unsigned rows[16]={};
        if(!sim_literal(in,sim_machines[m].name)||fgetc(in)!=' ')return false;
        for(unsigned s=0;s<16;s++)for(unsigned j=0;j<4;j++){
            const char *hex="0123456789abcdef";
            int c=fgetc(in);
            if(c<=0)return false;
            const char *p=strchr(hex,c);
            if(!p)return false;
            rows[s]=rows[s]*16+(unsigned)(p-hex);
        }
        if(fgetc(in)!='\n'||!sim_invariant(m,rows,0)||sim_invariant(m,rows,1))return false;
        unsigned first=rows[0];
        rows[0]=0;
        if(sim_invariant(m,rows,0))return false;
        rows[0]=first;
    }
    return true;
}
