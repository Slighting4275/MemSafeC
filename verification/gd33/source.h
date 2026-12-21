/* Replay the cuts in the actual release unit. Ignore whitespace only
   between tokens, using the GD32 digest to pin the whole translation. */
static const char *cut33(const char *p,const char *fragment){
    const char *hit=strstr(p,fragment);
    REQUIRE33(hit);return hit+strlen(fragment);
}
static void bind33(void){
    static char unit[2000000];
    FILE *f=fopen("build/gd20/front/pp.i","rb");
    REQUIRE33(f&&fread(unit,1,sizeof unit,f)<sizeof unit&&feof(f)&&!ferror(f)&&!fclose(f));
    const char *p=cut33(unit,"if (arg->expanded) return true;\n"
        "    if (!sc_recursion_enter(pp->diag, span)) return false;\n"
        "    bool ok = sc_pp_expand(pp, sc_pp_arg_tokens(raw, *arg), arg->count, &arg->expansion);\n"
        "    sc_recursion_leave(pp->diag);\n    arg->expanded = true;\n    return ok;");
    p=cut33(p,"ScPpToken current = input->data[--input->len];");
    p=cut33(p,"sc_pp_push(raw, current);");
    p=cut33(p,"sc_pp_paste(pp, &current, tokens->data[used - 1], tokens->data[++i], &tokens->data[used - 1])");
    p=cut33(p,"sc_pp_finish_pastes(pp, call, &optional)");
    p=cut33(p,"const ScPpToken *data = sc_pp_arg_tokens(raw, *arg);");
    p=cut33(p,"if (!sc_pp_expand_arg(pp, call, raw, arg)) return false;\n"
        "                    data = arg->expansion.data;\n                    len = arg->expansion.len;");
    p=cut33(p,"ScPpToken sub = data[j];\n"
        "                        if (j == 0) sub.token.has_leading_space = tok.has_leading_space;\n"
        "                        if (!sc_pp_add_replacement(pp, out, sub)) return false;");
    p=cut33(p,"sc_pp_charge_expansion(pp, call, 1)");
    p=cut33(p,"sc_pp_finish_pastes(pp, call, &body);");
    p=cut33(p,"sub.hide = sc_pp_union(pp, hide, sub.hide);");
    p=cut33(p,"body.data[used++] = sub;");
    p=cut33(p,"input->data[input->len - 1].token.has_leading_space |= name.token.has_leading_space;");
    p=cut33(p,"for (size_t i = used; i > 0; --i) sc_pp_push(input, body.data[i - 1]);\n"
        "    }\n    for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);\n"
        "    free(args);\n    free(raw.data);\n    free(body.data);\n    return ok;\n}");
    p=cut33(p,"static bool sc_pp_expand(ScPpState *pp, const ScPpToken *tokens, size_t count, ScPpTokens *out) {\n"
        "    ScPpTokens input = {};\n    for (size_t i = count; i > 0; --i) sc_pp_push(&input, tokens[i - 1]);\n"
        "    bool ok = true;\n    while (input.len > 0 && ok) {\n"
        "        ScPpToken item = input.data[--input.len];\n        ScToken tok = item.token;\n"
        "        const ScMacro *m = sc_pp_identifier(tok) ? sc_pp_find_macro(pp, tok.sym) : nullptr;\n"
        "        if (m != nullptr && !sc_pp_hidden(item.hide, m->name) &&\n"
        "            (!m->function_like || (input.len > 0 && input.data[input.len - 1].token.kind == SC_TOK_LPAREN))) {\n"
        "            ok = sc_pp_expand_macro(pp, m, item, &input);\n        } else {\n"
        "            sc_pp_push(out, item);\n        }\n    }\n    free(input.data);\n    return ok;\n}");
    REQUIRE33(!strstr(p,"sc_pp_push(out, item)"));
}
