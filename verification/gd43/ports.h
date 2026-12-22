/* A value-flow projection. No claim about arbitrary alias writes. Demand
 * ports found in the pinned text, even when deleting both proposed sets
 * at a join would produce a self-consistent smaller graph. */
enum Place43 { Line, Expression, Source, Seed, Pending, Local, Raw, Cache,
               Definition, Replacement, Body, Fold, Survivor, Selection, Places };
enum { Lex=1, Prepared=2, Builtin=4, Quoted=8, Scanned=16, Number=32, Marker=64 };
typedef struct { unsigned line,from,to,add,remove; const char *text; } Port43;
static const Port43 ports43[]={
    {89,Places,Definition,Builtin,0,"sc_pp_define(pp, (ScMacro)"},
    {155,Places,Definition,Lex,0,"sc_pp_define(pp, macro)"},
    {257,Body,Body,0,0,"sc_pp_push(out, token)"},
    {307,Body,Fold,0,0,"*out = left.token.kind == SC_TOK_EOF ? right : left"},
    {338,Places,Fold,Scanned|Number,0,"*out = (ScPpToken){ .token = lexed"},
    {408,Raw,Selection,0,0,"arg.count != 0 ? raw->data + arg.start : nullptr"},
    {414,Selection,Seed,0,0,"sc_pp_expand(pp, sc_pp_arg_tokens(raw, *arg), arg->count, &arg->expansion)"},
    {425,Pending,Local,0,0,"current = input->data[--input->len]"},
    {445,Local,Raw,0,0,"sc_pp_push(raw, current)"},
    {462,Fold,Fold,0,0,"sc_pp_paste(pp, &current, tokens->data[used - 1], tokens->data[++i], &tokens->data[used - 1])"},
    {466,Body,Fold,0,0,"tokens->data[used++] = current"},
    {480,Definition,Replacement,0,0,"replacement = { .token = tok, .spelling = tok.span,"},
    {504,Places,Replacement,Quoted,0,"sc_pp_stringize(pp, replacement.token, optional.data, optional.len, &replacement)"},
    {508,Fold,Body,0,0,"sc_pp_add_replacement(pp, out, optional.data[j])"},
    {514,Places,Replacement,Marker,0,"replacement.token.kind = SC_TOK_EOF"},
    {520,Selection,Body,0,0,"data = sc_pp_arg_tokens(raw, *arg)"},
    {523,Places,Replacement,Quoted,0,"sc_pp_stringize(pp, replacement.token, data, len, &replacement)"},
    {529,Cache,Body,0,0,"data = arg->expansion.data"},
    {536,Body,Body,0,0,"sc_pp_add_replacement(pp, out, sub)"},
    {540,Places,Replacement,Marker,0,"replacement.token.kind = SC_TOK_EOF"},
    {546,Replacement,Body,0,0,"sc_pp_add_replacement(pp, out, replacement)"},
    {570,Fold,Survivor,0,Marker,"if (sub.token.kind == SC_TOK_EOF) continue;"},
    {577,Pending,Pending,0,0,"input->data[input->len - 1].token.has_leading_space |= name.token.has_leading_space;"},
    {579,Survivor,Pending,0,0,"for (size_t i = used; i > 0; --i) sc_pp_push(input, body.data[i - 1])"},
    {590,Seed,Pending,0,0,"for (size_t i = count; i > 0; --i) sc_pp_push(&input, tokens[i - 1])"},
    {593,Pending,Local,0,0,"item = input.data[--input.len]"},
    {600,Local,Cache,0,0,"sc_pp_push(out, item)"},
    {610,Line,Source,0,0,"sc_pp_push(&source, (ScPpToken){ .token = raw[i], .spelling = raw[i].span })"},
    {612,Source,Seed,0,0,"sc_pp_expand(pp, source.data, source.len, out)"},
    {650,Places,Line,Lex,0,"sc_pp_expand_line(pp, raw, count, &expanded)"},
    {868,Expression,Line,0,0,"sc_pp_expand_line(pp, line, count, &expanded)"},
    {904,Places,Expression,Lex|Prepared,0,"sc_pp_eval_integer_expr(pp, span, prepared.data, prepared.len, &value)"},
    {927,Places,Places,0,0,"sc_pp_push(&expanded, (ScPpToken){ .token = line[i], .spelling = line[i].span })"},
    {930,Places,Line,Lex,0,"sc_pp_expand_line(pp, line, count, &expanded)"},
    {998,Places,Expression,Lex,0,"sc_pp_eval_integer_expr(pp, line[0].span, line + 2, end - 2, &value)"}
};
#define LENGTH43(a) (sizeof(a)/sizeof *(a))
static unsigned origins43(void) {
    Blob file=read_file("src/front/pp.c");
    char *p=file.data;
    size_t n=0;
    const char *calls[]={"sc_pp_push(","sc_pp_expand(","sc_pp_add_replacement(",
        "sc_pp_expand_line(","sc_pp_eval_integer_expr(","sc_pp_paste(","sc_pp_stringize(","sc_pp_define("};
    for (unsigned at=1;*p;at++) {
        char *end=strchr(p,'\n');
        bound43(end!=nullptr);
        *end=0;
        bool port=n<LENGTH43(ports43) && ports43[n].line==at;
        if (strncmp(p,"static ",7))
            for (size_t j=0;j<LENGTH43(calls);j++) if (strstr(p,calls[j])) bound43(port);
        if (port) {
            bound43(strstr(p,ports43[n].text)!=nullptr);
            value43("port",at);
            n++;
        }
        p=end+1;
    }
    free(file.data);
    bound43(n==LENGTH43(ports43));
    unsigned inv[Places+1]={},least[Places+1]={};
    for (size_t i=0;i<Places;i++) inv[i]=take43("origins");
    /* Check all transfer constraints and compute the least solution
     * independently. The latter prevents gratuitous constructor classes. */
    bool changed;
    do {
        changed=false;
        for (size_t i=0;i<n;i++) {
            Port43 e=ports43[i];
            unsigned must=(inv[e.from]|e.add)&~e.remove;
            need43(!(must&~inv[e.to]),"origin-closure");
            unsigned add=((least[e.from]|e.add)&~e.remove)&~least[e.to];
            least[e.to]|=add;
            changed|=add!=0;
        }
    } while (changed);
    need43(!memcmp(inv,least,sizeof inv),"origin-least");
    need43(inv[Raw] && !(inv[Pending]&Marker) && inv[Raw]==inv[Selection],"raw-origin");
    return inv[Pending];
}
