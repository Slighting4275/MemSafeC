/* Finite observations of the patched preprocessor. No rule in the
 * independent reader imports this code, its inputs or its output. */
static const char *example;
#define EXPECT(c) do { if (!(c)) { fprintf(stderr, "GD42 %s %s:%d %s\n", \
    example, __FILE__, __LINE__, #c); exit(1); } } while (0)

enum { MaxNames = 512, MaxBytes = 64, MaxRaw = 64 };
static struct {
    const char *arena;
    size_t len;
    char bytes[MaxBytes];
} history[MaxNames];
static unsigned issued, depth, scans, nodes;
static struct {
    const ScPpHide *head, *tail;
    ScSymId name;
} hides[MaxRaw];
/* Assign constructor ordinals to the observed nodes. Equal membership
 * can result from a fresh copy or reuse of an older suffix. */
static unsigned node42(const ScPpHide *h) {
    if (!h) return 0;
    for (unsigned i = 1; i <= nodes; i++) if (hides[i].head == h) return i;
    return 0;
}
static void cons42(const ScPpHide *h) {
    EXPECT(h && !node42(h) && (!h->next || node42(h->next)) && nodes+1 < MaxRaw);
    ++nodes;
    hides[nodes].head = h;
    hides[nodes].tail = h->next;
    hides[nodes].name = h->name;
}
typedef struct {
    const ScMacroArg *record;
    const ScPpTokens *raw;
    const ScPpToken *base;
    size_t start, count, length, capacity;
    size_t emitted, cache_capacity;
    ScPpToken saved[MaxRaw], prefix[MaxRaw];
} Loan42;
static Loan42 waiting[SC_MAX_RECURSION_LIMIT];
static unsigned failed_prefix_checks;

/* Keep no pointer to a bucket or entry. Reacquire every symbol from
 * the current tables, check the occupied probe path, then compare the
 * immutable arena pointer and bytes against the earlier observation. */
static void inverse42(const ScInterner *table) {
    EXPECT(issued <= table->count && table->count < MaxNames &&
           table->count < table->entry_cap && table->bucket_cap > table->count);
    unsigned populated = 0;
    for (unsigned i = 0; i < table->bucket_cap; i++) {
        EXPECT(table->buckets[i] <= table->count);
        populated += table->buckets[i] != SC_SYM_NONE;
    }
    EXPECT(populated == table->count);
    for (ScSymId id = 1; id <= table->count; id++) {
        const ScInternEntry *e = &table->entries[id];
        EXPECT(e->len < MaxBytes && e->str[e->len] == 0);
        uint64_t h = UINT64_C(14695981039346656037);
        for (size_t i = 0; i < e->len; i++) h = (h ^ (uint8_t)e->str[i]) * UINT64_C(1099511628211);
        EXPECT(h == e->hash);
        unsigned pos = h % table->bucket_cap;
        for (unsigned i = 0; table->buckets[pos] != id; i++) {
            EXPECT(i < table->count && table->buckets[pos] != SC_SYM_NONE);
            const ScInternEntry *other = &table->entries[table->buckets[pos]];
            EXPECT(other->len != e->len || memcmp(other->str, e->str, e->len));
            pos = (pos+1) % table->bucket_cap;
        }
        if (id > issued) {
            history[id].arena = e->str;
            history[id].len = e->len;
            memcpy(history[id].bytes, e->str, e->len+1);
        }
        EXPECT(history[id].arena == sc_intern_str(table,id) &&
               history[id].len == sc_intern_len(table,id) &&
               !memcmp(history[id].bytes,e->str,e->len+1));
    }
    issued = table->count;
    for (unsigned i = 1; i <= nodes; i++) {
        const ScPpHide *h = hides[i].head;
        EXPECT(h->name && h->name <= issued && h->name == hides[i].name && h->next == hides[i].tail);
    }
}

static bool span42(ScSpan a, ScSpan b) {
    return a.file_id == b.file_id && a.offset == b.offset && a.len == b.len && a.macro_origin == b.macro_origin;
}

static bool unchanged42(ScPpToken a, ScPpToken b) {
    ScToken t = a.token, u = b.token;
    if (t.kind != u.kind) return false;
    if ((t.kind == SC_TOK_INT_LIT || t.kind == SC_TOK_CHAR_LIT) && t.int_val != u.int_val) return false;
    /* A pp-number can be reclassified from either numeric arm at lex.c:510.
     * Compare the eight payload bytes without interpreting the inactive arm. */
    static_assert(sizeof t.int_val == sizeof t.float_val);
    if ((t.kind == SC_TOK_FLOAT_LIT || t.kind == SC_TOK_PP_NUMBER) &&
        memcmp(&t.float_val,&u.float_val,sizeof t.float_val)) return false;
    return span42(a.spelling,b.spelling) && a.generated_spelling == b.generated_spelling &&
           a.hide == b.hide && a.paste_operator == b.paste_operator &&
           span42(t.span,u.span) && t.sym == u.sym &&
           t.spelling_offset_hi == u.spelling_offset_hi && t.spelling_len_hi == u.spelling_len_hi &&
           t.float_is_f32 == u.float_is_f32 && t.int_is_unsigned == u.int_is_unsigned &&
           t.int_long_count == u.int_long_count && t.int_is_decimal == u.int_is_decimal &&
           t.has_leading_space == u.has_leading_space && t.at_bol == u.at_bol;
}

/* The output vector can move at each append. Save the item passed to 600
 * by value and reacquire the live vector through the suspended argument. */
static bool prefix42(const Loan42 *loan, ScPpTokens v) {
    if (v.len != loan->emitted || v.cap != loan->cache_capacity ||
        v.len > v.cap || (v.cap != 0) != (v.data != nullptr)) return false;
    for (size_t j = 0; j < v.len; j++)
        if (!unchanged42(v.data[j],loan->prefix[j])) return false;
    return true;
}

static void failed_prefix42(const Loan42 *loan, ScPpTokens v) {
    EXPECT(v.len == 1 && v.cap <= MaxRaw && v.data[0].hide && v.data[0].generated_spelling);
    ScPpToken copy[MaxRaw];
    copy[0] = v.data[0];
    v.data = copy;
    EXPECT(prefix42(loan,v));
    copy[0].hide = nullptr;
    EXPECT(!prefix42(loan,v));
    copy[0] = loan->prefix[0];
    copy[0].spelling.offset ^= 1;
    EXPECT(!prefix42(loan,v));
    copy[0] = loan->prefix[0];
    v.len = 0;
    EXPECT(!prefix42(loan,v));
    failed_prefix_checks++;
}

static void inspect42(void) {
    for (unsigned i = 0; i < depth; i++) {
        const Loan42 *loan = &waiting[i];
        const ScPpTokens *v = loan->raw;
        EXPECT(loan->record->start == loan->start && loan->record->count == loan->count);
        EXPECT(v->data == loan->base && v->len == loan->length && v->cap == loan->capacity);
        for (size_t j = 0; j < v->len; j++) EXPECT(unchanged42(v->data[j], loan->saved[j]));
        EXPECT(prefix42(loan,loan->record->expansion));
    }
}

static void enter42(const ScPpState *pp, const ScPpTokens *raw, const ScMacroArg *arg) {
    inverse42(pp->intern);
    EXPECT(depth < SC_MAX_RECURSION_LIMIT && raw->len <= MaxRaw && raw->len <= raw->cap &&
           arg->start <= raw->len && arg->count <= raw->len-arg->start && !arg->expanded &&
           !arg->expansion.data && !arg->expansion.len && !arg->expansion.cap);
    for (unsigned i = 0; i < depth; i++) EXPECT(waiting[i].record != arg && waiting[i].raw != raw);
    waiting[depth].raw = raw;
    waiting[depth].base = raw->data;
    waiting[depth].record = arg;
    waiting[depth].start = arg->start;
    waiting[depth].count = arg->count;
    waiting[depth].length = raw->len;
    waiting[depth].capacity = raw->cap;
    for (size_t i = 0; i < raw->len; i++) waiting[depth].saved[i] = raw->data[i];
    depth++;
}

static void leave42(const ScPpState *pp, const ScPpTokens *raw, const ScMacroArg *arg, bool ok) {
    EXPECT(depth && waiting[depth-1].record == arg && waiting[depth-1].raw == raw && arg->expanded);
    inspect42();
    inverse42(pp->intern);
    ScPpTokens v = arg->expansion;
    if (!ok && v.len && v.data[0].generated_spelling) failed_prefix42(&waiting[depth-1],v);
    printf("%s\treturn\t%u\t%u\t%zu+%zu\t%d\t%zu/%zu",example,depth,issued,arg->start,arg->count,ok,v.len,v.cap);
    for (size_t i = 0; i < v.len; i++) {
        ScSymId sym = v.data[i].token.sym;
        EXPECT(sym <= issued);
        printf("\t%u/%u/%s",sym,v.data[i].generated_spelling,sym ? history[sym].bytes : "-");
    }
    puts("");
    --depth;
    memset(&waiting[depth],0,sizeof waiting[depth]);
}

static void value42(const ScPpState *pp, const char *site, ScPpToken item, size_t coordinate) {
    ScSymId key = item.generated_spelling;
    if (key == SC_SYM_NONE) return;
    inverse42(pp->intern);
    EXPECT(key <= issued && !item.paste_operator);
    if (item.token.kind == SC_TOK_IDENT) EXPECT(key == item.token.sym);
    if (!strcmp(site,"query")) EXPECT(coordinate == history[key].len);
    printf("%s\t%s\t%u\t%u\t%zu\t%u/%u\t%s\t%u+%u\t%u+%u\t%d/%d",
        example,site,depth,issued,coordinate,item.token.sym,key,history[key].bytes,
        item.token.span.offset,item.token.span.len,item.spelling.offset,item.spelling.len,
        item.token.at_bol,item.token.has_leading_space);
    unsigned links = 0;
    for (const ScPpHide *h = item.hide; h; h = h->next) {
        EXPECT(node42(h) && ++links <= nodes);
        printf("\t%s@%u",history[h->name].bytes,node42(h));
    }
    puts("");
}

static void emit42(const ScPpState *pp, const ScPpTokens *out, ScPpToken item) {
    EXPECT(out->data && out->len && out->len <= out->cap && unchanged42(out->data[out->len-1],item));
    if (depth) {
        Loan42 *loan = &waiting[depth-1];
        EXPECT(out == &loan->record->expansion && loan->emitted < MaxRaw && out->len == loan->emitted+1);
        loan->prefix[loan->emitted++] = item;
        loan->cache_capacity = out->cap;
        inspect42();
    }
    value42(pp,"emit",item,out->len-1);
}

/* No macro recursion occurs inside a paste scan. Retain only copied
 * characters, scalar coordinates, the captured parent and stable arena
 * names across destruction of the temporary file and token array. */
static struct {
    char text[MaxBytes];
    size_t length;
    ScSpan operator, call;
    ScPpToken left;
    ScTokKind kind;
    ScSymId sym;
    unsigned errors;
    size_t tokens;
    unsigned count[3], entries[3], buckets[3];
} scan;

static void cut42(const ScPpState *pp, unsigned j) {
    inspect42();
    inverse42(pp->intern);
    scan.count[j] = issued;
    scan.entries[j] = pp->intern->entry_cap;
    scan.buckets[j] = pp->intern->bucket_cap;
}

static void before42(const ScPpState *pp, const ScSourceManager *source, const ScDiagEngine *diag,
                     const char *text, size_t n, ScPpToken marker, ScPpToken left) {
    EXPECT(source != pp->srcmgr && source->count == 1 && source->cap == 8);
    const ScSourceFile *file = &source->files[1];
    EXPECT(n < MaxBytes && !text[n] && file->content != text && file->len == n &&
           !memcmp(file->content,text,n+1) && file->line_count == 1 && !file->line_starts[0]);
    EXPECT(diag != pp->diag && diag->srcmgr == source && !diag->out && !diag->error_count);
    EXPECT(marker.paste_operator && marker.spelling.len == 2);
    const ScSourceFile *root = sc_srcmgr_get(pp->srcmgr,marker.spelling.file_id);
    EXPECT(root && root != file && root->content != file->content &&
           root->len >= 2 && marker.spelling.offset <= root->len-2 &&
           !memcmp(root->content+marker.spelling.offset,"##",2));
    scan.length = n;
    memcpy(scan.text,text,n+1);
    scan.operator = marker.spelling;
    scan.call = marker.token.span;
    scan.left = left;
    cut42(pp,0);
    scans++;
}

static void scanned42(const ScPpState *pp, const ScDiagEngine *diag, const ScTokenVec *v,
                      bool ok, bool number) {
    cut42(pp,1);
    scan.errors = diag->error_count;
    scan.tokens = v->len;
    EXPECT(!(ok && number) && v->cap == 128 && v->len);
    if (ok) {
        ScToken t = v->data[0];
        EXPECT(!scan.errors && v->len == 2 && v->data[1].kind == SC_TOK_EOF &&
               t.span.file_id == 1 && !t.span.offset && t.span.len == scan.length &&
               !t.spelling_offset_hi && !t.spelling_len_hi && t.at_bol && !t.has_leading_space);
        scan.kind = t.kind;
        scan.sym = t.sym;
    } else {
        scan.kind = number ? SC_TOK_PP_NUMBER : SC_TOK_ERROR;
        scan.sym = SC_SYM_NONE;
    }
}

static void after42(const ScPpState *pp, ScPpToken out, bool ok, bool number) {
    cut42(pp,2);
    printf("%s\tscan\t%u\t%s\t%s\t%zu\t%u",example,depth,scan.text,
           ok ? "full" : number ? "fallback" : "reject",scan.tokens,scan.errors);
    for (unsigned j = 0; j < 3; j++)
        printf("\t%u/%u/%u",scan.count[j],scan.entries[j],scan.buckets[j]);
    puts("");
    if (!ok && !number) {
        EXPECT(unchanged42(out,scan.left));
        EXPECT(scan.count[1] == scan.count[2]);
        return;
    }
    ScSymId key = out.generated_spelling;
    EXPECT(key && key <= issued && history[key].len == scan.length &&
           !memcmp(history[key].bytes,scan.text,scan.length+1));
    EXPECT(out.token.kind == scan.kind && out.token.sym == scan.sym &&
           out.token.has_leading_space == scan.left.token.has_leading_space &&
           span42(out.spelling,scan.operator) && span42(out.token.span,scan.call));
    if (scan.kind == SC_TOK_IDENT) EXPECT(scan.count[1] == scan.count[2]);
    value42(pp,"after-347",out,scan.length);
}
