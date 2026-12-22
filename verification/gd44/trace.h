/* Finite witnesses only. All borrowed pointers retained by this observer
 * designate canonical bytes or registered source in this one live world. */
#define EXPECT(c) do { if (!(c)) { fprintf(stderr,"GD44 %s %u %s\n",     example,(unsigned)__LINE__,#c); exit(1); } } while (0)
static const char *example;
typedef struct { ScSymId id; size_t n; const char *canonical; char bytes[128]; } Key;
static struct {
    Key quote[8],value[8];
    unsigned count,before,pastes,origin;
    size_t last;
    const ScPpHide *birth[32],*collected,*other;
    unsigned nodes,created,raw;
    uint32_t call[4];
} trace;

static size_t offset44(const ScPpState *pp,const char *base,size_t n) {
    EXPECT(pp->arena==pp->intern->arena);
    /* These small examples use one live chunk. Equality only, no ordering
     * or subtraction across allocations. Include the arena terminator. */
    ScArenaChunk *chunk=pp->arena->head;
    EXPECT(chunk && !chunk->next && chunk->used<=chunk->cap);
    for (size_t j=0;j<chunk->used;j++) if ((const char *)chunk->data+j==base) {
        EXPECT(n<chunk->used-j && !base[n]);
        return j;
    }
    EXPECT(false);
    return 0;
}
static Key key44(const ScPpState *pp,ScSymId id,const char *temp,size_t n) {
    const char *s=sc_intern_str(pp->intern,id);
    Key k={.id=id,.n=n,.canonical=s};
    EXPECT(id && id<=pp->intern->count && n<sizeof k.bytes && s!=temp &&
           sc_intern_len(pp->intern,id)==n && !memcmp(temp,s,n));
    memcpy(k.bytes,temp,n);
    printf("\t%u/%zu@%zu",id,n,offset44(pp,s,n));
    return k;
}
static void current44(const ScPpState *pp,Key k) {
    EXPECT(k.id<=pp->intern->count && sc_intern_str(pp->intern,k.id)==k.canonical &&
           sc_intern_len(pp->intern,k.id)==k.n && !memcmp(k.bytes,k.canonical,k.n+1));
}
static void install44(const ScPpState *pp,ScPpToken result,const char *v,size_t n,
                      const char *s,size_t m) {
    EXPECT(trace.count<8 && result.token.kind==SC_TOK_STR_LIT && !result.hide &&
           !result.paste_operator && !result.spelling.file_id && !result.spelling.len &&
           !result.spelling.offset && v!=s && m>=2 && s[0]=='"');
    size_t q=1;
    for (size_t j=0;j<n;j++) {
        if (v[j]=='"' || v[j]=='\\') { EXPECT(q<m && s[q]=='\\'); q++; }
        EXPECT(q<m && s[q]==v[j]);
        q++;
    }
    EXPECT(q+1==m && s[q]=='"');
    unsigned i=trace.count++;
    printf("%s\t389\t%u\t%u",example,trace.before,pp->intern->count);
    trace.value[i]=key44(pp,result.token.sym,v,n);
    trace.quote[i]=key44(pp,result.generated_spelling,s,m);
    EXPECT(trace.value[i].id!=trace.quote[i].id &&
           trace.value[i].canonical!=s && trace.quote[i].canonical!=v);
    puts("");
}
static void check44(const ScPpState *pp,unsigned site) {
    for (unsigned i=0;i<trace.count;i++) {
        current44(pp,trace.value[i]);
        current44(pp,trace.quote[i]);
    }
    if (trace.count) printf("%s\t%u\tretained\t%u\n",example,site,trace.count);
}
static bool paired44(void) {
    return !strcmp(example,"F") || !strcmp(example,"G");
}
static void cons44(const ScPpHide *h) {
    EXPECT(trace.nodes<32);
    for (unsigned i=0;i<trace.nodes;i++) EXPECT(h!=trace.birth[i]);
    trace.birth[trace.nodes++]=h;
}
static void produced44(ScPpToken item) {
    EXPECT(trace.created<4 && item.generated_spelling && !item.hide &&
           item.token.kind==SC_TOK_IDENT && item.token.sym==item.generated_spelling);
    trace.call[trace.created++]=item.token.span.offset;
}
static void event44(const ScPpState *pp,unsigned site,ScPpToken tok) {
    if (tok.generated_spelling) EXPECT(tok.token.kind==(trace.count ? SC_TOK_STR_LIT : SC_TOK_IDENT));
    if (paired44() && tok.generated_spelling) {
        if (site==445) {
            trace.raw++;
            trace.collected=tok.hide;
            EXPECT(tok.hide && tok.hide->next && trace.nodes>=3);
        }
        if (site==536 && trace.created && tok.hide && tok.hide->next &&
            tok.hide!=trace.collected) trace.other=tok.hide;
    }
    if (!tok.generated_spelling && tok.token.kind!=SC_TOK_IDENT) return;
    printf("%s\t%u\t%u/%u\t%u+%u\t%u\n",example,site,tok.token.sym,
           tok.generated_spelling,tok.spelling.offset,tok.spelling.len,tok.hide!=nullptr);
    if (tok.generated_spelling) check44(pp,site);
}
static void operand44(const ScPpState *pp,ScPpToken tok,const char *s,size_t n) {
    trace.pastes++;
    if (paired44() && tok.generated_spelling) {
        bool twin=!strcmp(example,"G");
        EXPECT(trace.raw==(twin?2u:1u) && trace.created==(twin?1u:2u) && trace.nodes==4);
        EXPECT(tok.token.span.offset==trace.call[0] && (twin || trace.call[1]!=trace.call[0]));
        EXPECT(tok.hide==trace.collected && tok.hide==trace.birth[twin?3:2] &&
               trace.other==trace.birth[twin?2:3] && trace.other!=tok.hide &&
               trace.other->name==tok.hide->name && trace.other->next==tok.hide->next);
    }
    event44(pp,313,tok);
    if (tok.generated_spelling) {
        EXPECT(s==sc_intern_str(pp->intern,tok.generated_spelling) &&
               n==sc_intern_len(pp->intern,tok.generated_spelling));
        printf("%s\tcanonical\t%zu+%zu\n",example,offset44(pp,s,n),n);
    } else {
        const ScSourceFile *f=sc_srcmgr_get(pp->srcmgr,tok.spelling.file_id);
        size_t i=tok.spelling.offset;
        EXPECT(f && tok.spelling.file_id==1 && !tok.token.spelling_offset_hi &&
               !tok.token.spelling_len_hi && i<f->len && n<=f->len-i && s==f->content+i);
        trace.last=i;
        trace.origin=tok.hide!=nullptr;
        printf("%s\tfile\t%zu+%zu\n",example,i,n);
    }
}
