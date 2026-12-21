/* Field-level interpretation of the pinned call graph. Every escape
 * from a private object must first cross an assignment, argument or
 * return. Plain loads of the scalar part of a token cannot carry its
 * containing address. These are reviewed C expressions, not regex
 * approximations to the semantics of an arbitrary C translation unit. */
typedef struct { unsigned line; const char *text; } Port37;
static void bind_ports(unsigned unit,const Port37 *ports,size_t count) {
    FILE *f=fopen(unit_path[unit],"rb");
    REQUIRE(f);
    char row[1024];
    unsigned line=0;
    for (size_t i=0;i<count;i++) {
        REQUIRE(ports[i].line>line);
        while (line<ports[i].line) {
            REQUIRE(fgets(row,sizeof row,f) && strchr(row,'\n'));
            line++;
        }
        if (!strstr(row,ports[i].text)) {
            fprintf(stderr,"GD37 unmapped port %s:%u\n",unit_path[unit],line);
            exit(2);
        }
    }
    REQUIRE(!ferror(f) && !fclose(f));
}

/* Heap and automatic roots. 414 receives an R read loan and E, never
 * F as a writable family. The by-value ScMacroArg copies C but 408
 * reads only metadata. 590 and 600 cannot pass an address to a cell.
 * The pop, charge and append branches have separate effects. */
static const Port37 pp_ports[]={
    {239,"ScPpToken *data = realloc(tokens->data, cap * sizeof(*data));"},
    {241,"tokens->data = data;"},{242,"tokens->cap = cap;"},
    {244,"tokens->data[tokens->len++] = tok;"},
    {251,"pp->expansion_work += count;"},{257,"sc_pp_push(out, token);"},
    {269,"sc_arena_alloc(pp->arena, ScPpHide)"},{270,".name = name, .next = hide"},
    {292,"sc_intern_len(pp->intern, token->generated_spelling)"},
    {293,"sc_intern_str(pp->intern, token->generated_spelling)"},
    {295,"sc_srcmgr_get(pp->srcmgr, token->spelling.file_id)"},
    {298,"return file->content + "},{301,"snprintf(number, sizeof(number)"},
    {302,"sc_intern_n(pp->intern, number, *len)"},
    {320,"memcpy(text, first, a);"},{321,"memcpy(text + a, second, b);"},
    {326,"sc_srcmgr_add_buffer(&source,"},{329,"diag.srcmgr = &source;"},
    {332,"sc_lex_file(&source, pp->intern, &diag, file, &tokens)"},
    {340,"sc_intern_n(pp->intern, text, a + b)"},{341,"sc_pp_intersect(pp, left.hide, right.hide)"},
    {346,"sc_srcmgr_destroy(&source);"},{347,"sc_tokvec_destroy(&tokens);"},
    {357,"sc_pp_text(pp, &raw[i], &len)"},{370,"const ScPpToken *tok = &raw[i];"},
    {379,"sc_pp_text(pp, tok, &len)"},{388,"sc_intern_n(pp->intern, value, used)"},
    {389,"sc_intern_n(pp->intern, spelling, spelled)"},
    {398,"if (m->params[p] == token.sym) return p;"},{400,"? m->param_count : SIZE_MAX;"},
    {408,"return arg.count != 0 ? raw->data + arg.start : nullptr;"},
    {412,"if (arg->expanded) return true;"},{413,"if (!sc_recursion_enter(pp->diag, span)) return false;"},
    {414,"sc_pp_expand(pp, sc_pp_arg_tokens(raw, *arg), arg->count, &arg->expansion)"},
    {415,"sc_recursion_leave(pp->diag);"},{416,"arg->expanded = true;"},{417,"return ok;"},
    {422,"--input->len;"},{423,"size_t index = 0, depth = 0;"},
    {424,"while (input->len > 0)"},{425,"ScPpToken current = input->data[--input->len];"},
    {427,"if (depth == 0 && kind == SC_TOK_RPAREN)"},{428,"*closing_hide = current.hide;"},
    {429,"!m->variadic && m->param_count == 0 && raw->len != 0"},
    {430,"m->param_count != 0 && index + 1 < m->param_count"},{433,"return true;"},
    {435,"depth == 0 && kind == SC_TOK_COMMA && (!m->variadic || index < m->param_count)"},
    {436,"++index;"},{437,"if (!m->variadic && index >= m->param_count)"},
    {440,"args[index].start = raw->len;"},{442,"if (kind == SC_TOK_LPAREN) ++depth;"},
    {443,"if (kind == SC_TOK_RPAREN) --depth;"},
    {444,"if (args != nullptr) ++args[index].count;"},{445,"sc_pp_push(raw, current);"},
    {462,"tokens->data[++i], &tokens->data[used - 1]"},
    {497,"&args[macro->param_count]"},{498,"sc_pp_expand_arg(pp, call, raw, variadic)"},
    {499,"ScPpTokens optional = {};"},{501,"call, raw, args, &optional)"},
    {504,"optional.data, optional.len, &replacement"},{508,"sc_pp_add_replacement(pp, out, optional.data[j])"},
    {510,"free(optional.data);"},{516,"free(optional.data);"},
    {518,"p != SIZE_MAX"},{519,"ScMacroArg *arg = &args[p];"},
    {520,"const ScPpToken *data = sc_pp_arg_tokens(raw, *arg);"},{521,"size_t len = arg->count;"},
    {523,"sc_pp_stringize(pp, replacement.token, data, len, &replacement)"},
    {527,"if (!adjacent_paste)"},{528,"if (!sc_pp_expand_arg(pp, call, raw, arg)) return false;"},
    {529,"data = arg->expansion.data;"},{530,"len = arg->expansion.len;"},
    {533,"for (size_t j = 0; j < len; ++j)"},{534,"ScPpToken sub = data[j];"},
    {535,"if (j == 0) sub.token.has_leading_space = tok.has_leading_space;"},
    {536,"if (!sc_pp_add_replacement(pp, out, sub)) return false;"},
    {546,"sc_pp_add_replacement(pp, out, replacement)"},
    {553,"size_t count = macro->param_count + macro->variadic;"},
    {554,"count != 0 ? calloc(count, sizeof(*args)) : nullptr;"},{555,"count != 0 && args == nullptr"},
    {556,"ScPpTokens raw = {}, body = {};"},
    {559,"sc_pp_read_args(pp, macro, input, call, &raw, args, &closing_hide)"},
    {560,"call, &raw, args, &body)"},{561,"sc_pp_finish_pastes(pp, call, &body)"},
    {572,"sub.hide = sc_pp_union(pp, hide, sub.hide);"},{579,"sc_pp_push(input, body.data[i - 1]);"},
    {581,"for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);"},
    {582,"free(args);"},{583,"free(raw.data);"},{584,"free(body.data);"},
    {589,"ScPpTokens input = {};"},{590,"for (size_t i = count; i > 0; --i) sc_pp_push(&input, tokens[i - 1]);"},
    {592,"while (input.len > 0 && ok)"},{593,"ScPpToken item = input.data[--input.len];"},
    {597,"input.len > 0 && input.data[input.len - 1].token.kind == SC_TOK_LPAREN"},
    {598,"ok = sc_pp_expand_macro(pp, m, item, &input);"},{600,"sc_pp_push(out, item);"},
    {603,"free(input.data);"}
};

static void bind_services(void) {
    static const Port37 arena[]={
        {36,"chunk->data = malloc(cap)"},{94,"!ckd_add(&end, aligned, size) && end <= arena->head->cap"},
        {95,"arena->head->used = end;"},{97,"return arena->head->data + aligned;"},
        {106,"chunk->next = arena->head;"},{107,"arena->head = chunk;"},{108,"chunk->used = size;"},
        {120,"memset(ptr, 0, total);"},{132,"memcpy(dst, s, len);"}
    };
    static const Port37 intern[]={
        {35,"calloc(new_bucket_cap, sizeof(ScSymId))"},{45,"new_buckets[slot] = id;"},
        {47,"free(intern->buckets);"},{48,"intern->buckets = new_buckets;"},
        {78,"(uint64_t)(intern->count + 1) * 10 >= (uint64_t)intern->bucket_cap * 7"},
        {79,"if (intern->bucket_cap > UINT32_MAX / 2) sc_intern_oom();"},
        {96,"realloc(intern->entries, new_cap * sizeof(ScInternEntry))"},
        {104,"ScSymId id = ++intern->count;"},{105,"sc_arena_strndup(intern->arena, s, len)"},
        {106,"intern->entries[id] = (ScInternEntry)"},{111,"intern->buckets[slot] = id;"}
    };
    static const Port37 source[]={
        {61,"realloc(sm->files, new_cap * sizeof(ScSourceFile))"},
        {78,"memcpy(path_copy, path, path_len + 1);"},{80,"memcpy(buf_copy, content, len);"},
        {85,".path = path_copy,"},{86,".content = buf_copy,"}
    };
    bind_ports(PP,pp_ports,COUNT(pp_ports));
    bind_ports(ArenaUnit,arena,COUNT(arena));
    bind_ports(InternUnit,intern,COUNT(intern));
    bind_ports(SpanUnit,source,COUNT(source));
}
