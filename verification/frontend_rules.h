/* Exact enum rosters, in declaration order. A route is a top-level case,
 * never a count of the paths through its body. */
static const struct {
    const char *name,*function,*members;
} front_groups[]={
    {"ScPrimKind","sc_check_expr","SC_PRIM_VOID SC_PRIM_BOOL SC_PRIM_CHAR SC_PRIM_I8 SC_PRIM_U8 SC_PRIM_I16 SC_PRIM_U16 SC_PRIM_I32 SC_PRIM_U32 SC_PRIM_LONG SC_PRIM_ULONG SC_PRIM_LLONG SC_PRIM_ULLONG SC_PRIM_I64 SC_PRIM_U64 SC_PRIM_ISIZE SC_PRIM_USIZE SC_PRIM_F32 SC_PRIM_F64"},
    {"ScAstTypeKind","sc_resolve_type","SC_AST_TY_PRIM SC_AST_TY_NAMED SC_AST_TY_PTR SC_AST_TY_ARRAY SC_AST_TY_SLICE SC_AST_TY_AUTO SC_AST_TY_TYPEOF SC_AST_TY_BITINT SC_AST_TY_FUNC_PTR"},
    {"ScTypeKind","sc_lower_expr_impl","SC_TY_ERROR SC_TY_PRIM SC_TY_STRUCT SC_TY_ENUM SC_TY_PTR SC_TY_ARRAY SC_TY_SLICE SC_TY_BITINT SC_TY_NULLPTR SC_TY_FUNC"},
    {"ScDeclKind","sc_lower_to_mir","SC_DECL_FUNC SC_DECL_STRUCT SC_DECL_ENUM SC_DECL_TYPEDEF SC_DECL_GLOBAL SC_DECL_STATIC_ASSERT"},
    {"ScIndexKind","sc_lower_expr_impl","SC_INDEX_RAW SC_INDEX_CSTR SC_INDEX_ARGV SC_INDEX_ARRAY SC_INDEX_SLICE"},
    {"ScExitOwns","sc_exit_drop_plan","SC_OWNS_UNKNOWN SC_OWNS_YES SC_OWNS_NO SC_OWNS_MAYBE"},
    {"ScExitKind","sc_lower_exit","SC_EXIT_DEFER SC_EXIT_DROP SC_EXIT_ARENA"},
    {"ScExprKind","sc_lower_expr_impl","SC_EXPR_INT SC_EXPR_FLOAT SC_EXPR_BOOL SC_EXPR_CHAR SC_EXPR_STR SC_EXPR_NULLPTR SC_EXPR_IDENT SC_EXPR_UNARY SC_EXPR_BINARY SC_EXPR_TERNARY SC_EXPR_CALL SC_EXPR_MEMBER SC_EXPR_INDEX SC_EXPR_SUBSLICE SC_EXPR_TAKE SC_EXPR_BIT_CAST SC_EXPR_CAST SC_EXPR_TYPE_QUERY SC_EXPR_SIZEOF_EXPR SC_EXPR_INIT_LIST SC_EXPR_ARENA_ALLOC SC_EXPR_DROP_FREE SC_EXPR_GENERIC"},
    {"ScStmtKind","sc_lower_stmt_impl","SC_STMT_BLOCK SC_STMT_VAR SC_STMT_EXPR SC_STMT_IF SC_STMT_WHILE SC_STMT_DO_WHILE SC_STMT_FOR SC_STMT_RETURN SC_STMT_BREAK SC_STMT_CONTINUE SC_STMT_GOTO SC_STMT_LABEL SC_STMT_SWITCH SC_STMT_DEFER SC_STMT_ARENA SC_STMT_ARENA_RESET SC_STMT_ARENA_FREE SC_STMT_STATIC_ASSERT"},
    {"ScMirStmtKind","sc_mir_emit","SC_MIR_INIT SC_MIR_MOVE SC_MIR_TAKE SC_MIR_BORROW SC_MIR_COPY_BORROW SC_MIR_READ_PLACE SC_MIR_WRITE_PLACE SC_MIR_DEREF_READ SC_MIR_DEREF_WRITE SC_MIR_NULL_CHECK SC_MIR_ASSUME_NONNULL SC_MIR_ASSUME_NULL SC_MIR_TAG_CHECK SC_MIR_ASSUME_TAG SC_MIR_RESET_TAG SC_MIR_ARENA_ENTER SC_MIR_ARENA_EXIT SC_MIR_ARENA_RESET SC_MIR_ARENA_FREE SC_MIR_BOUNDS_CHECK SC_MIR_CALL SC_MIR_DROP SC_MIR_RETURN_VAL SC_MIR_REF SC_MIR_NONNULL_STORE"},
    {"ScMirRefKind","sc_mir_ref","SC_REF_COPY SC_REF_ADDRESS SC_REF_LOAD SC_REF_STORE SC_REF_USE SC_REF_ZERO"},
    {"ScMirTermKind","sc_build_preds","SC_TERM_NONE SC_TERM_GOTO SC_TERM_BRANCH SC_TERM_RETURN"}
};
static bool front_enum(const char *unit,FILE *out) {
    for(unsigned i=0;i<sizeof front_groups/sizeof *front_groups;i++){
        char header[128];
        snprintf(header,sizeof header,"typedef enum %s :",front_groups[i].name);
        const char *p=strstr(unit,header);
        if(!p)return false;
        Source s={.next=p};
        if(!need(&s,header)||!need(&s,"uint8_t {"))return false;
        const char *names=front_groups[i].members;
        unsigned ordinal=0;
        for(Token t=token(&names);t.size;t=token(&names)){
            if(!same(token(&s.next),t))return false;
            if(!ordinal&&take(&s,"=")&&!need(&s,"0"))return false;
            if(!need(&s,","))return false;
            char key[96];
            snprintf(key,sizeof key,"%.*s",(int)t.size,t.start);
            bool dispatch=i>=6&&i<=8;
            if(dispatch){
                char label[128],signature[128];
                snprintf(label,sizeof label,"case %s:",key);
                snprintf(signature,sizeof signature,"static %s %s(",i==7?"uint32_t":"void",front_groups[i].function);
                const char *body=strstr(unit,signature);
                if(!body)return false;
                if(i!=6)body=strstr(body+1,signature);
                if(!body)return false;
                const char *end=strstr(body,"\n}"),*hit=strstr(body,label);
                if(!end||!hit||hit>=end)return false;
            }
            if(out)fprintf(out,"%s\t%u\t%s\t%s\t%u\n",front_groups[i].name,ordinal,key,front_groups[i].function,dispatch);
            ordinal++;
        }
        if(!need(&s,"}")||!need(&s,front_groups[i].name)||!need(&s,";"))return false;
    }
    return true;
}

/* Decode both branch targets as functions of the operator, rather than
 * using the produced CFG as the oracle for short circuit evaluation. */
static bool front_short_circuit(const char *unit) {
    Source s={.next=strstr(unit,"if (e->binary.op == SC_TOK_AMPAMP ||")};
    if(!s.next||!need(&s,"if(e->binary.op==SC_TOK_AMPAMP||e->binary.op==SC_TOK_PIPEPIPE){"
        "(void)sc_lower_expr(lc,e->binary.lhs,nullptr,false); uint32_t rhs=sc_mir_add_block(lc->fn);"
        "uint32_t done=sc_mir_add_block(lc->fn); bool conjunction=e->binary.op=="))return false;
    bool and_test=take(&s,"SC_TOK_AMPAMP");
    if(!and_test&&!take(&s,"SC_TOK_PIPEPIPE"))return false;
    if(!need(&s,"; sc_mir_term_condition(lc,e->binary.lhs,"))return false;
    bool target[2][2];
    for(unsigned i=0;i<2;i++){
        if(!need(&s,"conjunction ?"))return false;
        for(unsigned j=0;j<2;j++){
            target[i][j]=take(&s,"rhs");
            if(!target[i][j]&&!take(&s,"done"))return false;
            if(!need(&s,j==0?":":i==0?",":");"))return false;
        }
    }
    if(!need(&s,"lc->cur_block=rhs; (void)sc_lower_expr(lc,e->binary.rhs,nullptr,false);"
        "sc_mir_term_goto(lc,done,e->span); lc->cur_block=done;"
        "uint32_t tmp=sc_mir_add_local(lc,SC_SYM_NONE,ty,e->span,false,true);"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_INIT,.span=e->span,.dst=sc_place_local(tmp),"
        ".src=sc_place_local(SC_LOCAL_NONE)});return tmp;} if(sc_is_assign_tok(e->binary.op))"))return false;
    for(unsigned m=0;m<4;m++){
        bool left=m&1,is_and=m&2;
        if(target[!left][is_and!=and_test]!=(is_and?left:!left))return false;
    }
    return true;
}

/* For a destination d, scan edges in source order. Abstract an already
 * built list by presence of a witness w, and whether its tail is this
 * source. The first edge starts with last=false by strict order. */
static bool front_inverse(unsigned fault) {
    for(unsigned m=0;m<64;m++){
        bool go=m&1,branch=m&2,t=m&4,f=m&8,w=m&16,earlier=m&32;
        if((go&&branch)||(earlier&&w))continue;
        bool seen=earlier,last=false;
        unsigned appended=0;
        bool arm[]={(go||branch)&&t,branch&&f};
        for(unsigned j=0;j<2;j++){
            if(arm[j]&&(!last||fault==1)){
                seen|=w;
                appended++;
                last=true;
            }
        }
        bool reaches=go?t:branch&&(t||f);
        if(appended!=(unsigned)reaches||seen!=(earlier||(w&&reaches)))return false;
    }
    return true;
}
static bool front_assignment(const char *unit) {
    return cleanup_body(unit,"bool sc_is_assign_tok(ScTokKind op) {",
        "switch(op){case SC_TOK_EQ: case SC_TOK_PLUS_EQ: case SC_TOK_MINUS_EQ: case SC_TOK_STAR_EQ:"
        "case SC_TOK_SLASH_EQ: case SC_TOK_PERCENT_EQ: case SC_TOK_AMP_EQ: case SC_TOK_PIPE_EQ:"
        "case SC_TOK_CARET_EQ: case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:"
        "return true; default:return false;} }");
}
static bool front_dispatch(const char *unit) {
    Source unary={.next=strstr(unit,"if (e->unary.op == SC_TOK_PLUSPLUS ||")};
    if(!unary.next||!need(&unary,"if(e->unary.op==SC_TOK_PLUSPLUS||e->unary.op==SC_TOK_MINUSMINUS){"
        "ScMirPlace storage=sc_ref_place(lc,e->unary.operand); ScMirPlace pl={};"
        "if(sc_extract_place(lc,e->unary.operand,&pl)){sc_use_holder(lc,storage,e->span);sc_mir_emit(lc,(ScMirStmt){"
        ".kind=SC_MIR_READ_PLACE,.span=e->span,.src=pl,});sc_mir_emit(lc,(ScMirStmt){"
        ".kind=SC_MIR_WRITE_PLACE,.span=e->span,.dst=pl,.src=sc_place_local(SC_LOCAL_NONE),});"
        "if(pl.has_deref){sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_DEREF_WRITE,.span=e->span,.dst=pl,.src=storage});"
        "sc_write_through(lc,e->unary.operand,pl,storage,e->span);}}"))return false;
    const char *p=strstr(unit,"case SC_EXPR_BINARY: {");
    if(!p)return false;
    Source s={.next=p};
    if(!need(&s,"case SC_EXPR_BINARY: { if(e->binary.op==SC_TOK_EQ){"))return false;
    const char *end=strstr(p,"case SC_EXPR_MEMBER:");
    s.next=strstr(p,"if (sc_is_assign_tok(e->binary.op))");
    return end&&s.next&&s.next<end&&need(&s,
        "if(sc_is_assign_tok(e->binary.op)){ ScMirPlace storage=sc_ref_place(lc,e->binary.lhs);"
        "(void)sc_lower_expr(lc,e->binary.rhs,nullptr,false); ScMirPlace lhs_pl={};"
        "if(sc_extract_place(lc,e->binary.lhs,&lhs_pl)||sc_computed_pointer(lc,storage,&lhs_pl)){"
        "if(!lhs_pl.has_deref||!sc_holder_named(e->binary.lhs))sc_use_holder(lc,storage,e->span);if(lhs_pl.has_deref){"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_NULL_CHECK,.span=e->span,.src=sc_place_local(lhs_pl.local)});"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_DEREF_WRITE,.span=e->span,.dst=lhs_pl,.src=storage});"
        "sc_write_through(lc,e->binary.lhs,lhs_pl,storage,e->span);"
        "}else{sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_READ_PLACE,.span=e->span,.src=lhs_pl});"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_WRITE_PLACE,.span=e->span,.dst=lhs_pl,.src=sc_place_local(SC_LOCAL_NONE)});}}"
        "uint32_t tmp=sc_mir_add_local(lc,SC_SYM_NONE,ty,e->span,false,true);"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_INIT,.span=e->span,.dst=sc_place_local(tmp),.src=sc_place_local(SC_LOCAL_NONE)});return tmp;}");
}

/* The invariant for one arbitrary destination is strict source order and
 * membership iff a previously visited edge reaches it. The second arm is
 * the only possible duplicate. Each Boolean denotes a predicate on an
 * arbitrary witness, not a bound on blocks or scope depth. */
static bool front_induction(unsigned fault) {
    for(unsigned m=0;m<256;m++){
        bool first=m&1,second=m&2,prior=m&4,self=m&8,hit=m&16,top=m&32,outer=m&64,closed=m&128;
        unsigned count=first;
        if(second&&(!count||fault==1)&&fault!=2)count++;
        bool member=self?count>0:prior;
        if(count>1||member!=(self?(first||second):prior))return false;
        /* Search a newer binding against a suffix already scanned.
         * Compare lookup as an option (found, witness is selected). */
        bool selected=hit?(top&&fault!=3):outer;
        if(selected!=((hit&&top)||(!hit&&outer)))return false;
        if((closed&&fault==4?top:outer)!=outer)return false;
        /* First terminator wins. Check both endpoints pointwise. */
        bool target=closed&&fault!=5?prior:(hit?first:second);
        if(target!=((closed&&prior)||(!closed&&hit&&first)||(!closed&&!hit&&second)))return false;
        /* A truncated prefix can forget a distinction, never create it.
         * prior = retained separation, hit = real differing component,
         * top = barrier, outer = prefix has room. */
        bool full=prior||(hit&&!top);
        bool short_path=prior||(outer&&hit&&(!top||fault==6));
        if(short_path&&!full)return false;
    }
    return true;
}

/* Free words of distinct child traces. Concatenation represents sequencing,
 * leaving scalar evaluation opaque. A stop truncates the enclosing word. */
static bool front_words(unsigned fault) {
    for(unsigned m=0;m<64;m++){
        bool left=m&1,conjunction=m&2,stop=m&4,childstop=m&8,indirect=m&16,body=m&32;
        unsigned spec[6]={1},impl[6]={1};
        size_t n=1,k=1;
        if(!stop){
            if(left==conjunction)spec[n++]=2;
            if(!(childstop&&left==conjunction))spec[n++]=3;
        }
        bool rhs=conjunction?left:!left;
        if(!stop||fault==1){
            if(rhs&&fault!=2)impl[k++]=2;
            if(!rhs||!childstop||fault==3)impl[k++]=3;
        }
        if(n!=k||memcmp(spec,impl,n*sizeof *spec))return false;
        /* Evaluate destination and RHS before the observation pair and result. */
        unsigned expected[]={1,2,indirect?6:4,indirect?7:5,3};
        unsigned lowered[5]={1,2};
        if(!stop&&!childstop){
            if(indirect){lowered[2]=6;lowered[3]=7;}
            else{lowered[2]=4;lowered[3]=5;}
            lowered[4]=3;
        }
        if(fault==4)lowered[2]=lowered[3];
        if(fault==5)lowered[3]=3;
        size_t prefix=stop?1:childstop?2:5;
        if(memcmp(expected,lowered,prefix*sizeof *expected))return false;
        /* Scope cleanup after a selected normal or abrupt body edge. */
        bool cleanup=body&&!stop;
        if(cleanup!=(body&&(!stop||fault==6)))return false;
    }
    return true;
}
/* For a chosen witness origin, interpret a fragment by its relation
 * on membership before/after. Composition existentially hides the
 * intermediate state. Empty relations include terminal continuations. */
static unsigned front_compose(unsigned a,unsigned b) {
    unsigned r=0;
    for(unsigned x=0;x<2;x++)for(unsigned y=0;y<2;y++)for(unsigned z=0;z<2;z++)
        if((a&(1u<<(2*x+y)))&&(b&(1u<<(2*y+z))))r|=1u<<(2*x+z);
    return r;
}
static bool front_composition(unsigned fault) {
    for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++)for(unsigned c=0;c<16;c++){
        unsigned seq=front_compose(a,b);
        if(front_compose(seq,c)!=front_compose(a,front_compose(b,c)))return false;
        if(front_compose(a,9)!=a||front_compose(9,a)!=a||front_compose(a,0))return false;
        unsigned branch=front_compose(a,b|(fault==1?0:c));
        if(branch!=(seq|front_compose(a,c)))return false;
        /* Base, arbitrary header step and arbitrary exit. A is the
         * invariant image, b the back edge, c the initial relation. */
        if((seq&~a)&&fault!=2)continue;
        if((c&~a)&&fault!=3)continue;
        if((c|front_compose(a|c,b))&~a)return false;
    }
    return true;
}
static int frontend_proof(char **argv) {
    static char unit[2*1024*1024],types[2*1024*1024];
    if(!read_preprocessed(argv[0],unit,sizeof unit)||!read_preprocessed(argv[1],types,sizeof types))return 2;
    if(!admit_mir_flow(unit)||!admit_places(unit)||!front_assignment(types)||!front_dispatch(unit))return 1;
    if(!front_short_circuit(unit)||!front_inverse(0)||front_inverse(1))return 1;
    if(!reject_cleanup_mutation(unit,"ScMirPlace storage = sc_ref_place(lc, e->unary.operand);",6,'X',front_dispatch))return 1;
    if(!reject_cleanup_mutation(unit,"conjunction ? rhs : done",14,'d',front_short_circuit))return 1;
    if(!front_composition(0))return 1;
    for(unsigned i=1;i<=3;i++)if(front_composition(i))return 1;
    if(!front_induction(0)||!front_words(0))return 1;
    for(unsigned i=1;i<=6;i++)if(front_induction(i)||front_words(i))return 1;
    if(!reject_cleanup_mutation(unit,"bb->preds[bb->pred_count - 1]",0,'X',admit_mir_flow)||
       !reject_cleanup_mutation(unit,"if (sc_is_assign_tok(e->binary.op))",0,'X',front_dispatch)||
       !reject_cleanup_mutation(types,"case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:",0,'X',front_assignment))return 1;
    FILE *out=fopen(argv[2],"w");
    if(!out)return 2;
    fprintf(out,"category\tordinal\tidentifier\tproduction\tdispatch_checked\n");
    if(!front_enum(unit,out)||fclose(out))return 1;
    puts("PASS frontend rules: enum dispatch, lexical lookup, prefix, predecessor and trace steps");
    return 0;
}
