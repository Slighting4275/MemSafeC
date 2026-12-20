/* Closed grammar for the preprocessed component. Unsupported syntax,
 * declarators, rebinding or additional side effects fail closed. */
enum Op {
    Owner, Key, Length, Hash, Sentinel, Mask, Slot, Existing, Entry, Zero, One,
    CapField, Buckets, Entries, Digest, SizeField, String, Index, Address,
    Narrow, Add, Sub, BitAnd, Equal, Different, Both, Either, Compare, Unknown
};
typedef struct { enum Op op; unsigned a,b,c; } Node;
static Node nodes[100];
static unsigned used;
typedef struct { unsigned mask,first,guard,id,ptr,condition,hit,next; } Loop;
static const char *at;
static void unsupported(void) {
    fprintf(stderr,"unsupported GD23 production operation near %.48s\n",at);
    exit(3);
}
static bool take(const char *word) {
    while (isspace((unsigned char)*at)) ++at;
    size_t n=strlen(word);
    if (strncmp(at,word,n)) return false;
    if (isalnum((unsigned char)word[n-1]) &&
        (isalnum((unsigned char)at[n]) || at[n]=='_')) return false;
    at+=n;
    return true;
}
static void need(const char *s) { if (!take(s)) unsupported(); }
static unsigned node(enum Op op,unsigned a,unsigned b,unsigned c) {
    if (used+1 >= sizeof nodes/sizeof *nodes) unsupported();
    nodes[++used]=(Node){op,a,b,c};
    return used;
}
static unsigned expr(unsigned min);
static unsigned atom(void) {
    static const char *const vars[]={
        "intern","s","len","h","SC_SYM_NONE","mask","slot","existing","e","0","1"
    };
    static const char *const fields[]={"bucket_cap","buckets","entries","hash","len","str"};
    unsigned v=0;
    if (take("&")) return node(Address,atom(),0,0);
    if (take("(")) {
        if (take("uint32_t")) { need(")"); return node(Narrow,atom(),0,0); }
        v=expr(1); need(")");
    } else if (take("memcmp")) {
        need("("); unsigned a=expr(1); need(","); unsigned b=expr(1);
        need(","); unsigned c=expr(1); need(")");
        v=node(Compare,a,b,c);
    } else {
        for (unsigned i=0;i<=One;++i)
            if (take(vars[i])) { v=node(i,0,0,0); break; }
        if (!v) unsupported();
    }
    for (;;) {
        if (take("[")) {
            unsigned sub=expr(1); need("]"); v=node(Index,v,sub,0);
        } else if (take("->")) {
            unsigned i=0;
            while (i<6 && !take(fields[i])) ++i;
            if (i==6) unsupported();
            v=node(CapField+i,v,0,0);
        } else return v;
    }
}
static unsigned expr(unsigned min) {
    static const char *const ops[]={"+","-","&","==","!=","&&","||"};
    static const unsigned prec[]={5,5,3,4,4,2,1};
    unsigned a=atom();
    for (;;) {
        unsigned i=0;
        for (;i<7;++i) {
            if (i==2 && !strncmp(at,"&&",2)) continue;
            if (prec[i]>=min && take(ops[i])) break;
        }
        if (i==7) return a;
        unsigned b=expr(prec[i]+1);
        a=node(Add+i,a,b,0);
    }
}
static unsigned rhs(void) {
    need("="); unsigned a=expr(1); need(";"); return a;
}
static Loop parse(const char *unit) {
    const char *start=strstr(unit,"ScSymId sc_intern_n(ScInterner *intern, const char *s, size_t len) {");
    if (!start || !(at=strstr(start,"uint32_t mask ="))) exit(3);
    Loop l={};
    need("uint32_t"); need("mask"); l.mask=rhs();
    need("uint32_t"); need("slot"); l.first=rhs();
    need("while"); need("("); l.guard=expr(1); need(")"); need("{");
    need("ScSymId"); need("existing"); l.id=rhs();
    need("const"); need("ScInternEntry"); need("*"); need("e"); l.ptr=rhs();
    need("if"); need("("); l.condition=expr(1); need(")"); need("{");
    need("return"); l.hit=expr(1); need(";"); need("}");
    need("slot"); l.next=rhs(); need("}");
    need("if"); need("("); need("intern"); need("->"); need("count");
    return l;
}
