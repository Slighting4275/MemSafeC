/* Pinning the C source and checking the key operands are distinct. */
static const char *after42(const char *s,const char *operation) {
    const char *p=strstr(s,operation);
    if (!p) { fputs("GD42 invalid source binding\n",stderr); exit(5); }
    return p+strlen(operation);
}
static void transfer42(void) {
    Blob pp=read_file("src/front/pp.c"),lex=read_file("src/front/lex.c");
    Blob file=read_file("src/common/span.c"),intern=read_file("src/common/intern.c");
    const char *src=after42(pp.data,"static bool sc_pp_paste(");
    const char *first=after42(src,"memcpy(text, first, a);");
    const char *second=after42(first,"memcpy(text + a, second, b);");
    const char *registration=after42(second,"sc_srcmgr_add_buffer(&source, \"<macro paste>\", text, a + b)");
    const char *query=after42(registration,"sc_lex_file(&source, pp->intern, &diag, file, &tokens)");
    const char *value=after42(query,".generated_spelling = sc_intern_n(pp->intern, text, a + b)");
    const char *drop=after42(value,"free(text);");
    after42(after42(drop,"sc_srcmgr_destroy(&source);"),"sc_tokvec_destroy(&tokens);");
    after42(after42(file.data,"memcpy(buf_copy, content, len);"),".content = buf_copy,");
    after42(after42(lex.data,"tok.sym = sc_intern_n(intern, src + start, tok_len);"),
            "sc_tokvec_push(out_tokens, tok);");
    after42(after42(after42(intern.data,"sc_arena_strndup(intern->arena, s, len);"),
                    ".str = copy,"),"intern->buckets[slot] = id;");
    /* L begins w but not wh. R begins z. Both have only identifier
     * continuations. Check L, R and LR including the singleton L=w. */
    const char *cursor=after42(lex.data,"static const ScKwEntry SC_KEYWORDS[] = {");
    unsigned keywords=0;
    while (strncmp(cursor,"\n};",3)) {
        cursor=after42(cursor,"{ \"");
        check(cursor[0]!='z' && (cursor[0]!='w' || cursor[1]=='h'));
        cursor=after42(cursor,"},");
        keywords++;
    }
    field("keyword.table",keywords);
    free(pp.data); free(lex.data); free(file.data); free(intern.data);
}

/* Shape projection on the concrete threshold-crossing instances. */
typedef struct { unsigned count,entries,buckets; } Shape42;
static unsigned query42(Shape42 *s,unsigned existing) {
    check(existing<=s->count && s->count<s->entries && s->count<s->buckets);
    if ((uint64_t)(s->count+1)*10>=(uint64_t)s->buckets*7) {
        check(s->buckets<=UINT32_MAX/2);
        s->buckets*=2;
    }
    if (existing) return existing;
    if (s->count+1>=s->entries) {
        check(s->entries<=UINT32_MAX/2);
        s->entries*=2;
    }
    check(s->count+1<s->entries && s->count+1<s->buckets);
    return ++s->count;
}
static void instances42(Durable d) {
    Linear n=succ(x);
    /* Three special names and two predefined macros, define, a, n
     * wrapper names, K, x, R, L, and optionally b. The new name starts w
     * and is strictly longer than L. */
    /* spare=s-1, s distinct parameters a or b. 0 <= spare <= min(1,x). */
    Linear pre=term("bare.count",plus(plus(n,constant(11)),spare));
    Linear issued=term("bare.symbol",succ(pre));
    check(SC_DEFAULT_RECURSION_LIMIT==128 && 128+13<256 && (128+14)*10<512*7);
    check(equal(at(at(issued,0,zero),4,zero),constant(13)));
    term("bare.hit",at(d.fact.id,0,pre));
    term("mixed.symbol",at(at(issued,0,unit),4,unit));
    term("pad.existing",plus(pre,constant(2)));
    /* Discriminate physical transitions, including growth on a hit.
     * These instances do not establish the arbitrary capacity lemma. */
    begin("growth");
    const unsigned counts[]={12,14,255,357,358};
    for (unsigned i=0;i<sizeof counts/sizeof *counts;i++) {
        Shape42 s={0,256,512};
        while (s.count<counts[i]) query42(&s,0);
        unsigned first=query42(&s,i==1?s.count:0);
        check(number()==first && number()==s.entries && number()==s.buckets);
        unsigned second=query42(&s,first);
        check(first==second && second==s.count && number()==s.buckets);
    }
    literal("\n");
}
