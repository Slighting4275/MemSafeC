/* Stable bytes for the observed headers. A lifetime here is scoped to
   one active line with no file removal or arena reset. A table entry
   address is never saved across a possible growth or rehash. */
typedef struct {
    const void *service;
    const char *base;
    size_t extent,start,length,line;
    unsigned key;
    bool generated;
} Spelling35;

static Spelling35 spelling35(ScPpState *p,ScPpToken t){
    CHECK(line35);
    if(t.generated_spelling){
        ScSymId k=t.generated_spelling;
        CHECK(k<=p->intern->count && k<p->intern->entry_cap);
        const ScInternEntry *e=p->intern->entries+k;
        CHECK(e->str && e->len<SIZE_MAX && !e->str[e->len]);
        return (Spelling35){p->intern,e->str,e->len+1,0,e->len,lineEvent35,k,true};
    }
    /* Formatting a built-in requires a different producer proof. */
    CHECK(t.spelling.file_id!=SC_FILE_NONE);
    const ScSourceFile *f=sc_srcmgr_get(p->srcmgr,t.spelling.file_id);
    size_t off=((size_t)t.token.spelling_offset_hi<<32)|t.spelling.offset;
    size_t n=((size_t)t.token.spelling_len_hi<<32)|t.spelling.len;
    CHECK(f && f->content && off<=f->len && n<=f->len-off);
    return (Spelling35){p->srcmgr,f->content,f->len,off,n,lineEvent35,t.spelling.file_id,false};
}
static void current35(ScPpState *p,Atom33 token,Spelling35 saved){
    Spelling35 now=spelling35(p,token.value);
    CHECK(saved.service==now.service && saved.generated==now.generated && saved.key==now.key);
    /* Owner numbers are local to this service and key comparison. */
    Object31 o={now.key,now.line,now.extent,now.extent,1,1,Bytes31};
    View31 bytes={{saved.key,saved.line,saved.start,saved.length},{1,1}};
    enum Error31 result=access31(o,bytes,false);
    if(result==Stale31){
        fputs("pp.c:462 stale spelling event\n",stderr);
        exit(80);
    }
    CHECK(result==Good31 && saved.base==now.base && saved.extent==now.extent);
    CHECK(saved.start==now.start && saved.length==now.length && now.length==token.text.n);
    CHECK(!memcmp(now.base+now.start,token.text.s,now.length));
    check_hide33(p->arena,token.value.hide);
}
