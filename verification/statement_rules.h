static bool st_routes(const char *u,FILE *out){
    const char *p=strstr(u,"static void sc_lower_stmt_impl(ScLowerCtx *lc, const ScStmt *s) {");
    if(!p)return false;
    const char *end=strstr(p,"\n}");
    if(!end)return false;
    Token label={};
    unsigned outer=0,decisions=0;
    fprintf(out,"owner\tordinal\tselector\tcondition_or_callee\n");
    while(p<end){
        Token t=token(&p);
        if(!t.size)return false;
        if(ex_token(t,"case")){
            label=token(&p);
            if(label.size<9||memcmp(label.start,"SC_STMT_",8))return false;
            fprintf(out,"%.*s\t%u\tcase\touter\n",(int)label.size,label.start,++outer);
        }else if(label.size&&(ex_token(t,"if")||ex_token(t,"for")||ex_token(t,"while")||ex_token(t,"?"))){
            const char *start=p;
            if(ex_token(t,"?")){
                start=t.start;
                while(start>u&&start[-1]!='\n')start--;
            }else{
                if(!ex_token(token(&p),"("))return false;
                for(unsigned depth=1;depth;){
                    Token x=token(&p);
                    if(!x.size||p>end)return false;
                    if(ex_token(x,"("))depth++;
                    if(ex_token(x,")"))depth--;
                }
            }
            fprintf(out,"%.*s\t%u\t%.*s\t",(int)label.size,label.start,++decisions,(int)t.size,t.start);
            for(;start<p;start++)fputc(isspace((unsigned char)*start)?' ':*start,out);
            fputc('\n',out);
        }else if(label.size&&t.size>3&&!memcmp(t.start,"sc_",3)){
            const char *look=p;
            if(ex_token(token(&look),"("))
                fprintf(out,"%.*s\t0\tcall\t%.*s\n",(int)label.size,label.start,(int)t.size,t.start);
        }
    }
    printf("Statement dispatch: %u labels and %u internal decisions\n",outer,decisions);
    return outer==18&&decisions==31&&!ferror(out);
}

static bool st_wrapper(const char *u){
    return cleanup_body(u,"static void sc_lower_stmt(ScLowerCtx *lc, const ScStmt *s) {",
        "if(s==nullptr||!sc_recursion_enter(lc->diag,s->span))return;"
        "sc_lower_stmt_impl(lc,s);sc_recursion_leave(lc->diag);}");
}
static bool st_scope(const char *u){
    return cleanup_body(u,"static void sc_check_stmt(ScTypeChecker *tc, ScStmt *s) {",
        "if(s==nullptr)return;ScDiagEngine *diag=tc->ctx->diag;if(!sc_recursion_enter(diag,s->span))return;"
        "const ScJumpScope *parent=tc->jump_scope;"
        "if(s->kind==SC_STMT_BLOCK||s->kind==SC_STMT_FOR||s->kind==SC_STMT_SWITCH){"
        "ScJumpScope *scope=((ScJumpScope *)sc_arena_calloc_aligned((tc->ctx->arena),1,sizeof(ScJumpScope),alignof(ScJumpScope)));"
        "*scope=(ScJumpScope){.parent=parent,.depth=tc->scope_depth+1};tc->jump_scope=scope;}"
        "sc_check_stmt_impl(tc,s);tc->jump_scope=parent;sc_recursion_leave(diag);}");
}
/* Arbitrary continuation membership. False and true arms may coincide.
 * At a terminal cut the concrete continuation set is empty. */
static bool st_edges(unsigned fault){
    enum {NEXT,BRK,CONT,RET,JUMP,HALT};
    enum {WH,DO,FOR,SW};
    for(unsigned m=0;m<256;m++){
        bool yes=m&1,no=m&2,guard=m&4,literal=m&8,open=m&16,old=m&32;
        bool go=m&64,outer=m&128;
        for(unsigned kind=0;kind<3;kind++){
            bool selected=kind==0?go:kind==1?(guard?yes:no):false;
            bool emitted=kind==0?go:kind==1?(literal?(guard?yes:no):yes||no):fault==1;
            bool after=open||fault==2?emitted:old;
            if((!open&&after!=old)||(open&&selected&&!after)||
               (open&&(kind!=1||literal)&&after!=selected))return false;
        }
        for(unsigned k=WH;k<=SW;k++)for(unsigned out=NEXT;out<=HALT;out++){
            /* yes=condition, no=increment, go=join, outer=inherited continue.
             * old denotes the case successor, return continuation or label. */
            bool resume=k==SW?outer:k==FOR?no:yes;
            bool expected=out==HALT?false:out==BRK?go:out==CONT?resume:
                          out==NEXT?(k==SW?old:resume):old;
            bool dest=old;
            if(out==HALT)dest=fault==3;
            if(out==BRK)dest=fault==4?outer:go;
            if(out==CONT)dest=k==SW&&fault!=5?outer:k==FOR&&fault!=6?no:yes;
            if(out==NEXT&&k!=SW)dest=k==FOR?no:fault==7?go:yes;
            if(out==JUMP&&fault==8)dest=go;
            if(dest!=expected)return false;
        }
        /* Cons step for dispatch, with global fallback threaded through
         * the suffix. yes=head body, no=tail match, old=fallback. */
        bool head=guard&&!literal,tail=open;
        bool choice=head?yes:tail?no:old;
        bool suffix=tail?no:old;
        bool chain=(guard&&(!literal||fault==9))?yes:suffix;
        if(chain!=choice)return false;
        bool fact=head&&(!go||outer); /* go: fall path, outer: same tag there */
        if(fact!=(head&&(!go||outer||fault==10)))return false;
        /* Label map extension for one arbitrary key, under freshness. */
        if(!open&&(guard?yes:old)!=(guard||fault==11?yes:old))return false;
    }
    return true;
}
/* Pointwise proof over an arbitrary registration and a concrete witness.
 * aboveMid implies aboveTarget. Each selected token occurs in one part. */
static bool st_cut(unsigned fault){
    for(unsigned m=0;m<512;m++){
        bool mid=m&1,target=m&2,live=m&4,terminal=m&8,arena=m&16,release=m&32;
        bool before=m&64,child=m&128,same=m&256;
        if(mid&&!target)continue;
        bool applicable=live&&!terminal&&(!arena||release);
        bool now=applicable&&(fault==1?target:mid);
        bool later=applicable&&target&&(!mid||fault==2);
        if((now&&later)||(now||later)!=(applicable&&target))return false;
        /* A concrete observation in either fragment must occur in the
         * composed projection. The endpoint of the first must witness
         * the initial state of the second whenever it runs. */
        bool run=!terminal;
        bool present=(before&&fault!=3)||(run&&child);
        bool valid=!run||same||fault==4;
        if(valid&&((before&&!present)||(run&&!same)))return false;
        bool joined=before||(fault!=5&&child);
        if((before||child)&&!joined)return false;
    }
    return true;
}
/* Production token correspondence only. Check the consecutive arms from
 * do through static_assert without permitting intervening fragments. */
static bool st_control(const char *u){
    const char *impl=strstr(u,"static void sc_lower_stmt_impl(ScLowerCtx *lc, const ScStmt *s) {");
    if(!impl)return false;
    Source seq={.next=strstr(impl,"case SC_STMT_DO_WHILE: {")};
    if(!seq.next)return false;
    return need(&seq,
        "case SC_STMT_DO_WHILE: { "
        "uint32_t body_bb = sc_mir_add_block(lc->fn); "
        "uint32_t cond_bb = sc_mir_add_block(lc->fn); "
        "uint32_t exit_bb = sc_mir_add_block(lc->fn); "
        "sc_mir_term_goto(lc, body_bb, s->span); "
        "ScMirJumpTarget old_brk = lc->break_target; "
        "ScMirJumpTarget old_cnt = lc->continue_target; "
        "lc->break_target = (ScMirJumpTarget){ exit_bb }; "
        "lc->continue_target = (ScMirJumpTarget){ cond_bb }; "
        "lc->cur_block = body_bb; "
        "sc_lower_stmt(lc, s->while_s.body); "
        "sc_mir_term_goto(lc, cond_bb, s->span); "
        "lc->cur_block = cond_bb; "
        "(void)sc_lower_expr(lc, s->while_s.cond, nullptr, false); "
        "sc_mir_term_condition(lc, s->while_s.cond, body_bb, exit_bb); "
        "lc->break_target = old_brk; "
        "lc->continue_target = old_cnt; "
        "lc->cur_block = exit_bb; "
        "break; "
        "} "
        "case SC_STMT_WHILE: { "
        "uint32_t cond_bb = sc_mir_add_block(lc->fn); "
        "uint32_t body_bb = sc_mir_add_block(lc->fn); "
        "uint32_t exit_bb = sc_mir_add_block(lc->fn); "
        "sc_mir_term_goto(lc, cond_bb, s->span); "
        "lc->cur_block = cond_bb; "
        "(void)sc_lower_expr(lc, s->while_s.cond, nullptr, false); "
        "sc_mir_term_condition(lc, s->while_s.cond, body_bb, exit_bb); "
        "ScMirJumpTarget old_brk = lc->break_target; "
        "ScMirJumpTarget old_cnt = lc->continue_target; "
        "lc->break_target = (ScMirJumpTarget){ exit_bb }; "
        "lc->continue_target = (ScMirJumpTarget){ cond_bb }; "
        "lc->cur_block = body_bb; "
        "sc_lower_stmt(lc, s->while_s.body); "
        "sc_mir_term_goto(lc, cond_bb, s->span); "
        "lc->break_target = old_brk; "
        "lc->continue_target = old_cnt; "
        "lc->cur_block = exit_bb; "
        "break; "
        "} "
    ) && need(&seq,
        "case SC_STMT_FOR: { "
        "sc_enter_scope(lc); "
        "if (s->for_s.init != nullptr) { "
        "sc_lower_stmt(lc, s->for_s.init); "
        "} "
        "uint32_t cond_bb = sc_mir_add_block(lc->fn); "
        "uint32_t body_bb = sc_mir_add_block(lc->fn); "
        "uint32_t step_bb = sc_mir_add_block(lc->fn); "
        "uint32_t exit_bb = sc_mir_add_block(lc->fn); "
        "sc_mir_term_goto(lc, cond_bb, s->span); "
        "lc->cur_block = cond_bb; "
        "if (s->for_s.cond != nullptr) { "
        "(void)sc_lower_expr(lc, s->for_s.cond, nullptr, false); "
        "sc_mir_term_condition(lc, s->for_s.cond, body_bb, exit_bb); "
        "} else { "
        "sc_mir_term_goto(lc, body_bb, s->span); "
        "} "
        "ScMirJumpTarget old_brk = lc->break_target; "
        "ScMirJumpTarget old_cnt = lc->continue_target; "
        "lc->break_target = (ScMirJumpTarget){ exit_bb }; "
        "lc->continue_target = (ScMirJumpTarget){ step_bb }; "
        "lc->cur_block = body_bb; "
        "sc_lower_stmt(lc, s->for_s.body); "
        "sc_mir_term_goto(lc, step_bb, s->span); "
        "lc->cur_block = step_bb; "
        "if (s->for_s.step != nullptr) { "
        "(void)sc_lower_expr(lc, s->for_s.step, nullptr, false); "
        "} "
        "sc_mir_term_goto(lc, cond_bb, s->span); "
        "lc->break_target = old_brk; "
        "lc->continue_target = old_cnt; "
        "lc->cur_block = exit_bb; "
        "sc_lower_exit(lc, &s->exit, s->span); "
        "sc_leave_scope(lc); "
        "break; "
        "} "
    ) && need(&seq,
        "case SC_STMT_RETURN: { "
        "uint32_t ret_loc = SC_LOCAL_NONE; "
        "if (s->ret.expr != nullptr) { "
        "ret_loc = sc_lower_expr(lc, s->ret.expr, lc->fn->ret_type, true); "
        "sc_mir_store(lc, ret_loc, lc->fn->ret_type, s->ret.expr->span); "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = SC_MIR_RETURN_VAL, "
        ".span = s->span, "
        ".src = sc_place_local(ret_loc), "
        "}); "
        "} "
        "sc_lower_exit(lc, &s->exit, s->span); "
        "sc_mir_term_return(lc, s->span); "
        "break; "
        "} "
        "case SC_STMT_BREAK: "
        "case SC_STMT_CONTINUE: { "
        "ScMirJumpTarget target = s->kind == SC_STMT_BREAK ? lc->break_target : lc->continue_target; "
        "if (target.block != SC_BLOCK_NONE) { "
        "sc_lower_exit(lc, &s->exit, s->span); "
        "sc_mir_term_goto(lc, target.block, s->span); "
        "} "
        "break; "
        "} "
        "case SC_STMT_LABEL: { "
        "uint32_t block = sc_mir_label_block(lc, s->label_s.label); "
        "sc_mir_term_goto(lc, block, s->span); "
        "lc->cur_block = block; "
        "sc_lower_stmt(lc, s->label_s.stmt); "
        "break; "
        "} "
        "case SC_STMT_GOTO: "
        "sc_lower_exit(lc, &s->exit, s->span); "
        "sc_mir_term_goto(lc, sc_mir_label_block(lc, s->goto_s.label), s->span); "
        "break; "
        "case SC_STMT_ARENA: "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = SC_MIR_ARENA_ENTER, "
        ".span = s->span, "
        ".arena_region = s, "
        ".arena_scope = lc->scope, "
        "}); "
        "lc->arena_region = s; "
        "sc_lower_stmt(lc, s->arena_s.body); "
        "sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_ARENA_EXIT, .span = s->span, .arena_region = s }); "
        "lc->arena_region = s->arena_s.parent_arena; "
        "break; "
        "case SC_STMT_ARENA_RESET: "
        "case SC_STMT_ARENA_FREE: "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = s->kind == SC_STMT_ARENA_RESET ? SC_MIR_ARENA_RESET : SC_MIR_ARENA_FREE, "
        ".span = s->span, "
        ".arena_region = s->arena_op.region, "
        "}); "
        "break; "
    ) && need(&seq,
        "case SC_STMT_SWITCH: { "
        "(void)sc_lower_expr(lc, s->switch_s.cond, nullptr, false); "
        "uint32_t tag_u = sc_tag_test_subject(lc, s->switch_s.cond); "
        "uint32_t join_bb = sc_mir_add_block(lc->fn); "
        "ScMirJumpTarget old_brk = lc->break_target; "
        "lc->break_target = (ScMirJumpTarget){ join_bb }; "
        "sc_enter_scope(lc); "
        "size_t count = s->switch_s.case_count; "
        "uint32_t *entries = count ? ((uint32_t *)sc_arena_calloc_aligned((lc->arena), (count), sizeof(uint32_t), alignof(uint32_t))) : nullptr; "
        "uint32_t fallback = join_bb; "
        "for (size_t ci = 0; ci < count; ++ci) { "
        "entries[ci] = sc_mir_add_block(lc->fn); "
        "if (s->switch_s.cases[ci].is_default) fallback = entries[ci]; "
        "} "
        "for (size_t ci = 0; ci < count; ++ci) { "
        "const ScSwitchCase *c = &s->switch_s.cases[ci]; "
        "if (c->is_default) continue; "
        "uint32_t next = sc_mir_add_block(lc->fn); "
        "uint32_t match = tag_u == SC_LOCAL_NONE ? entries[ci] : sc_mir_add_block(lc->fn); "
        "sc_mir_term_branch(lc, match, next, c->span); "
        "if (tag_u != SC_LOCAL_NONE) { "
        "lc->cur_block = match; "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = SC_MIR_ASSUME_TAG, "
        ".span = c->span, "
        ".src = sc_place_local(tag_u), "
        ".tag_val = c->value, "
        "}); "
        "sc_mir_term_goto(lc, entries[ci], c->span); "
        "} "
        "lc->cur_block = next; "
        "} "
        "sc_mir_term_goto(lc, fallback, s->span); "
        "for (size_t ci = 0; ci < count; ++ci) { "
        "const ScSwitchCase *c = &s->switch_s.cases[ci]; "
        "lc->cur_block = entries[ci]; "
        "for (size_t si = 0; si < c->stmt_count; ++si) { "
        "sc_lower_stmt(lc, c->stmts[si]); "
        "} "
        "if (ci + 1 < count && c->stmt_count != 0 && !c->fallthrough && "
        "lc->fn->blocks[lc->cur_block].term.kind == SC_TERM_NONE) { "
        "ScUnmarkedCase *site = ((ScUnmarkedCase *)sc_arena_calloc_aligned((lc->arena), 1, sizeof(ScUnmarkedCase), alignof(ScUnmarkedCase))); "
        "*site = (ScUnmarkedCase){ .next = lc->unmarked_cases, .span = c->span, "
        ".exit_block = lc->cur_block }; "
        "lc->unmarked_cases = site; "
        "} "
        "sc_mir_term_goto(lc, ci + 1 < count ? entries[ci + 1] : join_bb, c->span); "
        "} "
        "sc_leave_scope(lc); "
        "lc->break_target = old_brk; "
        "lc->cur_block = join_bb; "
        "break; "
        "} "
        "case SC_STMT_DEFER: "
        "break; "
        "case SC_STMT_STATIC_ASSERT: "
        "break; "
        "} "
        "} "
    );
}

static int statement_proof(char **argv){
    static char u[2*1024*1024],t[sizeof u];
    if(!read_preprocessed(argv[0],u,sizeof u)||!read_preprocessed(argv[1],t,sizeof t))return 2;
    if(!st_control(u)||!admit_mir_flow(u)||!st_wrapper(u)||!st_scope(t)||!verify_cleanup_edges(t))return 3;
    if(!st_edges(0)||!st_cut(0))return 4;
    for(unsigned i=1;i<=11;i++)if(st_edges(i))return 5;
    for(unsigned i=1;i<=5;i++)if(st_cut(i))return 6;
    if(!reject_cleanup_mutation(u,"(ScMirJumpTarget){ step_bb }",20,'X',st_control)||
       !reject_cleanup_mutation(u,"sc_mir_term_branch(lc, match, next",0,'X',st_control)||
       !reject_cleanup_mutation(u,"entries[ci + 1] : join_bb",0,'X',st_control)||
       !reject_cleanup_mutation(u,"sc_lower_stmt_impl(lc, s);",0,'X',st_wrapper)||
       !reject_cleanup_mutation(t,"tc->jump_scope = parent;",0,'X',st_scope)||
       !reject_cleanup_mutation(t,"scope != label->scope",0,'X',verify_cleanup_edges))return 7;
    FILE *out=fopen(argv[2],"w");
    if(!out||!st_routes(u,out)||fclose(out))return 8;
    puts("PASS statement rules: continuation membership, cleanup partition, path composition, 22 rejections");
    return 0;
}
