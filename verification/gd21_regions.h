/* Offsets are local to the enclosing object, never converted to addresses.
 * Every equation is over mathematical integers. Coefficients below are
 * bounded by 255 times the largest checked stride. */
typedef unsigned char Octet;
static unsigned half(const Octet *p) {return p[0]+256u*p[1];}
enum Type21 { FE, PARSER, TAG, DECL, INTERN, UNIT, ARENA, CHUNK, STMT,
              PTR, BUCKET, ENTRY, CHAR21 };
typedef struct {
    unsigned parent,extent,base_align,start,width,alignment;
} Member;
#define MEMBER(P,T,m) {P,sizeof(T),alignof(T),offsetof(T,m),sizeof(((T *)0)->m),alignof(typeof(((T *)0)->m))}
static const Member fields[]={
    MEMBER(FE,ScFrontend,arena), MEMBER(FE,ScFrontend,intern), MEMBER(FE,ScFrontend,tu),
    MEMBER(PARSER,ScParser,arena), MEMBER(PARSER,ScParser,intern), MEMBER(PARSER,ScParser,local_tags),
    MEMBER(PARSER,ScParser,all_local_tags), MEMBER(PARSER,ScParser,local_tag_count),
    MEMBER(TAG,ScLocalTag,name), MEMBER(TAG,ScLocalTag,decl), MEMBER(TAG,ScLocalTag,in_scope),
    MEMBER(TAG,ScLocalTag,all), MEMBER(DECL,ScDecl,record.is_forward), MEMBER(DECL,ScDecl,record.is_union),
    MEMBER(INTERN,ScInterner,arena), MEMBER(INTERN,ScInterner,entries), MEMBER(INTERN,ScInterner,count),
    MEMBER(INTERN,ScInterner,entry_cap), MEMBER(INTERN,ScInterner,buckets), MEMBER(INTERN,ScInterner,bucket_cap),
    MEMBER(UNIT,ScTranslationUnit,decls), MEMBER(UNIT,ScTranslationUnit,decl_count),
    MEMBER(ARENA,ScArena,head), MEMBER(ARENA,ScArena,total_allocated), MEMBER(CHUNK,ScArenaChunk,used),
    MEMBER(CHUNK,ScArenaChunk,data), MEMBER(CHUNK,ScArenaChunk,next), MEMBER(CHUNK,ScArenaChunk,cap),
    MEMBER(STMT,ScStmt,kind), MEMBER(STMT,ScStmt,span)
};
enum { NF=sizeof fields/sizeof *fields, NA=8 };
static bool separated(Member a, Member b) {
    return a.start+a.width<=b.start || b.start+b.width<=a.start;
}
static bool layout21(const Octet *p) {
    for(unsigned i=0;i<NF;i++,p+=4){
        Member a=fields[i];
        if(half(p)!=a.start||half(p+2)!=a.width||!a.width||
           a.start+a.width>a.extent||a.base_align%a.alignment||a.start%a.alignment)return false;
        for(unsigned j=0;j<i;j++)
            if(fields[j].parent==a.parent&&!separated(a,fields[j]))return false;
    }
    const unsigned sizes[]={sizeof(ScDecl),sizeof(ScLocalTag),sizeof(ScStmt),sizeof(ScDecl *),
        sizeof(ScSymId),sizeof(ScInternEntry),sizeof(ScTranslationUnit),1};
    const unsigned alignment[]={alignof(ScDecl),alignof(ScLocalTag),alignof(ScStmt),alignof(ScDecl *),
        alignof(ScSymId),alignof(ScInternEntry),alignof(ScTranslationUnit),alignof(char)};
    for(unsigned i=0;i<NA;i++,p+=4){
        unsigned w=half(p),a=half(p+2);
        if(w!=sizes[i]||a!=alignment[i]||!a||a&(a-1)||alignof(max_align_t)%a||w%a)return false;
        /* i<n, j in [0,w). w*n-1-(w*i+j) = w*(n-i-1)+(w-1-j).
         * At i=n only formation is permitted. No bytes in the selection. */
        Form f[]={{{-1,1,-1}},{{(int)w-1,0,0,-1}}};
        if(!consequence((Form){{-1,(int)w,-(int)w,-1}},f,(unsigned[]){w,1},2))return false;
    }
    return sizeof(size_t)==8 && sizeof(ScFileId)==4 && sizeof(ScDecl *)==8 &&
           fields[0].width==sizeof(ScArena)&&fields[1].width==sizeof(ScInterner)&&
           fields[2].width==sizeof(ScTranslationUnit);
}
/* One arbitrary selected slot of one allocation instance. A defined byte
 * pattern is weaker than an initialized pointer. A read observes a typed
 * value only following a typed store (or a complete typed copy). */
enum { ABSENT=0,LIVE=1,RESERVED=3,FILLED=7,TYPED=15,PUBLISHED=31 };
static bool slot21(const Octet *inv) {
    if(!inv[ABSENT])return false;
    for(unsigned x=0;x<32;x++){
        if(inv[x]>1)return false;
        if(!inv[x])continue;
        if((x&2 && !(x&1))||(x&4 && !(x&2))||(x&8 && !(x&4))||(x&16 && !(x&8)))return false;
        /* Each constructor must preserve the proposed invariant. The free
         * case requires last-use authority and invalidates every old alias. */
        if(!inv[x] || (x==ABSENT&&!inv[LIVE]) || (x==LIVE&&!inv[RESERVED]) ||
           (x==RESERVED&&!inv[FILLED]) || (x==FILLED&&!inv[TYPED]) ||
           (x==TYPED&&!inv[PUBLISHED]) || (x==PUBLISHED&&!inv[ABSENT]))return false;
    }
    return true;
}
/* Regions denote symbolic roots. Distinct names may be bound to the same
 * actual. A different root proves separation ONLY in this environment:
 * caller disjoint stack/FE, independent live service allocations, or ordered
 * arena slices (GD20 extent and frame). Old is a universally selected
 * occupied slice, including old declarations, tags and strings. */
enum Root { Front,Parser,Old,Entries,Buckets,Replacement,NewDecl,NewString,NewTag,
            EmptyStmt,Vector,Merged,Temporary,Unique,Headers,Roots };
typedef struct {
    unsigned root, generation, instance, type, state;
} Ref;
typedef struct {
    Ref root[Roots];
    unsigned serial;
} World;
static Ref create(World *w,unsigned r,unsigned type,unsigned state) {
    unsigned generation=++w->serial;
    return w->root[r]=(Ref){r,generation,generation,type,state};
}
static bool same_ref(Ref a,Ref b){
    return a.root==b.root&&a.generation==b.generation&&a.instance==b.instance&&a.type==b.type;
}
static Ref substitute(Ref a,const Octet *map) {
    unsigned parts[]={a.root,a.generation,a.instance};
    for(unsigned j=0;j<3;j++)if(map[j]>2)return (Ref){.root=Roots};
    return (Ref){parts[map[0]],parts[map[1]],parts[map[2]],a.type,a.state};
}
static bool transfers(const Octet *maps) {
    /* Basis vectors prove equality of the three independent projections
     * even when the numeric encodings used for examples coincide. */
    for(unsigned i=0;i<8;i++)
        for(unsigned k=0;k<3;k++){
            Ref a={k==0,k==1,k==2,PTR,TYPED};
            if(!same_ref(a,substitute(a,maps+3*i)))return false;
        }
    return true;
}
static bool live_ref(const World *w,Ref a) {
    return a.root<Roots && same_ref(w->root[a.root],a)&&w->root[a.root].state!=ABSENT;
}
static bool store21(World *w,Ref target,unsigned member,Ref protect,unsigned guard) {
    if(!live_ref(w,target)||!live_ref(w,protect))return false;
    Ref *dest=&w->root[target.root];
    if(member<NF&&fields[member].parent!=dest->type)return false;
    if(guard<NF&&fields[guard].parent!=protect.type)return false;
    if(same_ref(target,protect) &&
        (member>=NF||guard>=NF||!separated(fields[member],fields[guard])))return false;
    if(dest->state==PUBLISHED || dest->state<RESERVED)return false;
    if(member==NF)dest->state=TYPED;
    return true;
}
/* Apply the decoded interner effects to a parser environment. Each return
 * path must reestablish the frame. Rehash may occur on a hit too. */
static bool insertion(World w,const Octet *args,const Octet *maps,unsigned path) {
    Ref p=w.root[Parser],old=w.root[Old],fe=w.root[Front];
    Ref a=substitute(p,maps+6);
    if(!same_ref(p,a)||!store21(&w,a,7,p,6)||!store21(&w,a,7,p,5))return false;
    Ref unique=create(&w,Unique,CHAR21,RESERVED);
    if(!store21(&w,unique,NF,old,NF))return false;
    /* Bind formal pointer arguments via the parser fields. The parser's
       arena and intern->arena must both resolve to &fe->arena. */
    if(args[0]!=4||args[1]!=14||args[2]!=3||
       fields[args[0]].parent!=p.type||fields[args[1]].parent!=INTERN||
       fields[args[2]].parent!=p.type)return false;
    Ref decl=create(&w,NewDecl,DECL,FILLED);
    Ref in=substitute(fe,maps+6);
    if(!same_ref(in,fe)||!store21(&w,in,1,fe,0)||!store21(&w,in,1,fe,2))return false;
    Ref buckets=w.root[Buckets],entries=w.root[Entries];
    if(path&1){
        Ref fresh=create(&w,Replacement,BUCKET,TYPED);
        if(!store21(&w,fresh,NF,buckets,NF))return false;
        w.root[Buckets].state=ABSENT;
        if(live_ref(&w,buckets))return false;
        buckets=fresh;
    }
    if(path&2){
        if(path&4){
            Ref stale=entries;
            entries=create(&w,Entries,ENTRY,TYPED);
            if(live_ref(&w,stale))return false;
        }
        Ref str=create(&w,NewString,CHAR21,RESERVED);
        if(!store21(&w,str,NF,decl,NF)||!store21(&w,entries,NF,old,NF)||
           !store21(&w,buckets,NF,old,NF))return false;
        w.root[NewString].state=PUBLISHED;
    }
    if(!store21(&w,substitute(decl,maps+9),NF,old,NF))return false;
    Ref tag=create(&w,NewTag,TAG,FILLED);
    if(args[3]!=9||fields[args[3]].parent!=tag.type||
       !store21(&w,tag,NF,decl,NF)||!store21(&w,tag,NF,old,NF))return false;
    Ref saved=substitute(w.root[NewDecl],maps+21);
    if(!live_ref(&w,saved)||saved.state!=TYPED||!same_ref(saved,decl)||
       w.root[NewTag].state!=TYPED||args[4]!=6||args[5]!=5||
       !store21(&w,p,args[4],p,7)||!store21(&w,p,args[5],p,6))return false;
    w.root[NewTag].state=w.root[NewDecl].state=PUBLISHED;
    Ref empty=create(&w,EmptyStmt,STMT,FILLED);
    return store21(&w,empty,28,tag,NF)&&store21(&w,empty,29,decl,NF)&&
        live_ref(&w,old)&&w.root[Old].state==PUBLISHED&&live_ref(&w,saved);
}
static bool frames21(const Octet *args,const Octet *maps) {
    World w={};
    create(&w,Front,FE,TYPED);Ref p=create(&w,Parser,PARSER,TYPED);
    create(&w,Old,TAG,PUBLISHED);
    create(&w,Entries,ENTRY,TYPED);create(&w,Buckets,BUCKET,TYPED);
    for(unsigned i=0;i<8;i++)if(!insertion(w,args,maps,i))return false;
    /* Same actual, different spelling must not prove a frame. */
    if(store21(&w,substitute(p,maps),7,p,7))return false;
    Ref v=create(&w,Vector,PTR,FILLED),d=create(&w,Temporary,PTR,TYPED);
    if(!store21(&w,v,NF,d,NF)||!store21(&w,v,NF,w.root[Old],NF))return false;
    w.root[Vector].state=PUBLISHED;
    Ref m=create(&w,Merged,PTR,FILLED);
    return store21(&w,m,NF,v,NF)&&!store21(&w,v,NF,m,NF);
}
