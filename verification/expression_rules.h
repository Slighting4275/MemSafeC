/* Certificates for half-open interval nesting. Coordinates are parent
 * length n, lower l, upper h, child lower i, child upper j, unit 1.
 * Use the same cone after multiplying the first five variables by stride. */
static bool ex_cone(unsigned fault){
    Form premises[]={{.term={0,1}}, {.term={0,-1,1}}, {.term={1,0,-1}},
        {.term={0,0,0,1}}, {.term={0,0,0,-1,1}}, {.term={0,-1,1,0,-1}}};
    const Form goals[]={{.term={0,1,0,1}}, {.term={0,0,0,-1,1}},
        {.term={1,-1,0,0,-1}}, {.term={0,0,0,1}}, {.term={0,-1,1,0,-1}},
        {.term={1,-1}}, {.term={0,-1,1}}};
    const unsigned coefficients[][6]={{1,0,0,1},{0,0,0,0,1},{0,0,1,0,0,1},
        {0,0,0,1},{0,0,0,0,0,1},{0,1,1},{0,1}};
    if(fault&&fault<=6)premises[fault-1]=(Form){};
    for(unsigned k=0;k<7;k++)if(!consequence(goals[k],premises,coefficients[k],6))return false;
    /* Element end fits within stride, composed offset and length agree.
     * Basis: base, l*s, i*s, j*s, s, width. */
    for(unsigned k=0;k<6;k++){
        int base=k==0,l=k==1,i=k==2,j=k==3;
        int start=(base+l)+(fault==7?0:i),end=start+j-i;
        if(start!=base+(l+i)||end!=base+l+j)return false;
    }
    Form room[]={{.term={1,-1,-1,0,-1}}, {.term={0,0,0,0,1,-1}}};
    return consequence((Form){.term={1,-1,-1,0,0,-1}},room,(unsigned[]){1,fault==8?0:1},2);
}

/* A correlated path is a whole row, never a product of marginal unions.
 * Row bits describe initialization, ownership, live origin and authority.
 * Test the singleton introduction and union steps at an arbitrary witness. */
static bool ex_joint(unsigned fault){
    for(unsigned row=0;row<16;row++)for(unsigned other=0;other<16;other++){
        bool init=row&1,own=row&2,origin=row&4,auth=row&8;
        if((own&&!init)||(origin&&!init)||(auth&&!origin))continue;
        unsigned image=(1u<<row)|(1u<<other);
        if(fault==1)image=1u<<(row|other);
        if(!(image&(1u<<row)))return false;
        for(unsigned m=0;m<64;m++){
            bool eligible=m&1,old=m&2,next=m&4,external=m&8,write=m&16;
            bool same=m&32;
            /* Arbitrary key membership at each phase. A valid capture
             * transfers the old token to a pending receiver. */
            if(eligible!=own)continue;
            bool place=old;
            bool receiver=fault==2?next:place;
            if(fault!=3)place=next;
            bool pending=fault==4?init:own;
            bool demand=pending&&receiver;
            if(pending!=eligible||demand!=(own&&old)||place!=next)return false;
            /* A surviving write may have the destination itself as target.
             * Exact observation reads the installed image through that alias. */
            bool read=same?(fault==5?old:place):external;
            if(read!=(same?next:external))return false;
            bool concrete=eligible&&write?receiver:read;
            bool may=read||(eligible&&write&&receiver&&fault!=6);
            if(concrete&&!may)return false;
            unsigned moved=init&&fault==7?row:0;
            if(moved&2)return false;
        }
    }
    return true;
}

/* For arbitrary source/target states and two child edges, a violation
 * of the relational cut rule must be impossible even at a terminal cut. */
static bool ex_cut(unsigned fault){
    for(unsigned mask=0;mask<1024;mask++){
        bool start=mask&1,first=mask&2,second=mask&4,p=mask&8,q=mask&16;
        bool edge=mask&32,rest=mask&64,stop=mask&128,selected=mask&256,post=mask&512;
        if(!start||!first)continue;
        if(fault!=1&&(!edge||(!stop&&!p)))continue;
        if(fault!=2&&!stop&&selected&&second&&p&&(!rest||!q))continue;
        if(fault!=3&&!stop&&(!selected||second)&&(selected?q:p)&&!post)continue;
        if(!edge)return false;
        if(stop)continue;
        if(!p)return false;
        if(selected&&!second)continue;
        if((selected&&(!rest||!q))||!post)return false;
    }
    return true;
}

/* Map append, nonnull store and reference snapshots to a pointwise
 * observation. No event is inserted into a closed or failed block. */
static bool ex_helpers(unsigned fault){
    for(unsigned m=0;m<1024;m++){
        bool failed=m&1,closed=m&2,valid=m&4,ptr=m&8,nullable=m&16;
        bool temp=m&32,refs=m&64,old=m&128,source=m&256,changed=m&512;
        bool open=!failed&&!closed;
        bool append=!(failed||(closed&&fault!=1));
        bool store=append&&valid&&ptr&&(!nullable||fault==2);
        if(append!=open||store!=(open&&valid&&ptr&&!nullable))return false;
        bool copy=valid&&!temp&&refs;
        bool after=copy&&open&&fault!=3?source:changed;
        if(open&&valid&&refs&&!temp&&after!=source)return false;
        /* A new index is distinct from all existing indices. */
        bool retained=(append&&fault==4)?source:old;
        if(retained!=old)return false;
        bool first=old?changed:(valid&&source);
        if(first!=((old&&changed)||(!old&&valid&&source)))return false;
    }
    return true;
}
static bool ex_emit_source(const char *u){
    return cleanup_body(u,"static void sc_mir_emit(ScLowerCtx *lc, ScMirStmt st) {",
        "if(lc->diag->recursion_limit_exceeded)return; ScMirBlock *bb=&lc->fn->blocks[lc->cur_block];"
        "if(bb->term.kind!=SC_TERM_NONE){return;} st.in_unsafe=lc->in_unsafe;"
        "if(bb->stmt_count>=bb->stmt_cap){size_t nc=bb->stmt_cap==0?16:bb->stmt_cap*2;"
        "ScMirStmt *ns=realloc(bb->stmts,nc*sizeof(ScMirStmt)); if(ns==nullptr)abort();"
        "bb->stmts=ns;bb->stmt_cap=nc;}bb->stmts[bb->stmt_count++]=st;}");
}
static bool ex_capture_source(const char *u){
    return cleanup_body(u,"bool sc_subslice_capture_first(const ScExpr *e) {",
        "const ScExpr *base=e->subslice.base;"
        "if(base->kind==SC_EXPR_IDENT&&base->ty->kind==SC_TY_ARRAY)return false;"
        "const ScExpr *parts[]={base,e->subslice.lo,e->subslice.hi};"
        "for(size_t i=0;i<3;++i){const ScExpr *p=parts[i];"
        "while(p->kind==SC_EXPR_MEMBER){if(p->ty->is_volatile)return true;p=p->member.base;}"
        "if(p->ty->is_volatile)return true;"
        "if(p->kind!=SC_EXPR_IDENT&&p->kind!=SC_EXPR_INT)return true;}return false;}");
}
static bool ex_view_source(const char *u){
    Source s={.next=strstr(u,"case SC_EXPR_SUBSLICE: {")};
    return s.next&&need(&s,"case SC_EXPR_SUBSLICE:{const ScExpr *base=e->subslice.base;"
        "ScMirPlace base_pl={};bool has_pl=sc_extract_place(lc,base,&base_pl);ScMirPlace storage;"
        "if(base->ty->kind!=SC_TY_ARRAY){storage=sc_ref_indirect(lc,base);}"
        "else if(has_pl&&base_pl.has_deref&&!base_pl.has_index&&base->kind==SC_EXPR_MEMBER){"
        "storage=sc_ref_projected_place(lc,base,&base_pl);}else{storage=sc_ref_array(lc,base);}"
        "(void)sc_lower_expr(lc,e->subslice.lo,nullptr,false);"
        "(void)sc_lower_expr(lc,e->subslice.hi,nullptr,false);"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_BOUNDS_CHECK,.span=e->span});"
        "uint32_t tmp=sc_mir_add_local(lc,SC_SYM_NONE,ty,e->span,false,true);"
        "bool want_mut=(ty->kind==SC_TY_SLICE&&!ty->slice.is_const_elem);"
        "if(expected_ty!=nullptr&&expected_ty->kind==SC_TY_SLICE&&expected_ty->slice.is_const_elem){want_mut=false;}"
        "if(has_pl){if(base->ty->kind==SC_TY_SLICE&&!sc_type_is_owned(base->ty))base_pl=storage;"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_BORROW,.span=e->span,.dst=sc_place_local(tmp),"
        ".src=base_pl,.is_mut=want_mut,.through=sc_borrow_through(lc,base,base_pl,storage),});}"
        "else{sc_borrow_computed(lc,storage,tmp,want_mut,e->span);}"
        "sc_mir_ref(lc,SC_REF_ADDRESS,e->span,sc_place_local(tmp),storage);return tmp;}");
}
static bool ex_replacement_source(const char *u){
    Source s={.next=strstr(u,"bool indexed_drop =")};
    return s.next&&need(&s,"bool indexed_drop=e->binary.overwrite!=nullptr&&sc_place_has_index(e->binary.lhs);"
        "ScMirPlace storage={};if(e->binary.overwrite==nullptr)storage=sc_ref_place(lc,e->binary.lhs);"
        "uint32_t rhs_loc=sc_lower_expr(lc,e->binary.rhs,e->binary.lhs->ty,true);"
        "sc_mir_store(lc,rhs_loc,e->binary.lhs->ty,e->binary.rhs->span);"
        "if(e->binary.overwrite!=nullptr)storage=sc_ref_place(lc,e->binary.lhs);"
        "ScMirPlace lhs_pl={};bool has_place=sc_extract_place(lc,e->binary.lhs,&lhs_pl)||"
        "sc_computed_pointer(lc,storage,&lhs_pl);"
        "if(indexed_drop&&has_place){sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_READ_PLACE,"
        ".span=e->binary.lhs->span,.src=lhs_pl,});}"
        "uint32_t captured=SC_LOCAL_NONE;"
        "if(e->binary.overwrite!=nullptr){bool tracked=has_place&&!lhs_pl.has_deref&&!lhs_pl.has_index;"
        "if(is_ref){captured=sc_mir_add_local(lc,SC_SYM_NONE,e->binary.lhs->ty,e->span,false,true);"
        "sc_mir_ref(lc,SC_REF_LOAD,e->span,sc_place_local(captured),storage);}"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_DROP,.span=e->span,.dst=tracked?lhs_pl:sc_place_local(SC_LOCAL_NONE),"
        ".src=storage,.exit_action=e->binary.overwrite,"
        ".drop_phase=is_ref?SC_MIR_DROP_CHECK_OLD:SC_MIR_DROP_COMPLETE,});}"
        "if(has_place){if(!lhs_pl.has_deref||!sc_holder_named(e->binary.lhs))sc_use_holder(lc,storage,e->span);"
        "if(lhs_pl.has_deref){sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_NULL_CHECK,"
        ".span=e->binary.lhs->span,.src=sc_place_local(lhs_pl.local),});"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_DEREF_WRITE,.span=e->span,.dst=lhs_pl,.src=storage,});") &&
        cleanup_body(s.next, "sc_mir_ref(lc, SC_REF_STORE, e->span, storage, sc_place_local(rhs_loc));",
            "} if(captured!=SC_LOCAL_NONE){sc_mir_emit(lc,(ScMirStmt){"
            ".kind=SC_MIR_DROP,.span=e->span,.dst=sc_place_local(SC_LOCAL_NONE),"
            ".src=sc_place_local(captured),.exit_action=e->binary.overwrite,"
            ".drop_phase=SC_MIR_DROP_CAPTURED,});}return rhs_loc;}");
}
static bool ex_lowering(const char *lir,const char *emit){
    Source a={.next=strstr(lir,"bool capture = sc_subslice_capture_first(ae);")};
    Source b={.next=strstr(emit,"bool capture = sc_subslice_capture_first(e);")};
    return a.next&&b.next&&need(&a,"bool capture=sc_subslice_capture_first(ae);"
        "uint32_t lo=SC_VREG_NONE,hi=SC_VREG_NONE;if(!capture){lo=lir_lower_expr(lc,ae->subslice.lo);"
        "hi=lir_lower_expr(lc,ae->subslice.hi);}uint32_t base_ptr=SC_VREG_NONE;uint32_t base_len=SC_VREG_NONE;"
        "uint64_t elem_sz=sc_layout_of(lc->target,ae->ty->slice.elem).size;"
        "if(ae->subslice.base->ty->kind==SC_TY_ARRAY){base_ptr=lir_lower_lvalue_addr(lc,ae->subslice.base);"
        "base_len=lir_new_vreg(lc->fn);lir_emit(lc,(ScLirInst){.op=LIR_CONST,.dst=base_len,"
        ".imm=(int64_t)ae->subslice.base->ty->array.len});}else{lir_lower_slice_pair(lc,ae->subslice.base,&base_ptr,&base_len);}"
        "if(capture){lo=lir_lower_expr(lc,ae->subslice.lo);hi=lir_lower_expr(lc,ae->subslice.hi);}")&&
        need(&b,"bool capture=sc_subslice_capture_first(e);if(capture){fputs(\"({ auto _sc_base = (\",em->out);"
        "sc_emit_expr(em,e->subslice.base,false,nullptr);fputs(bty->kind==SC_TY_ARRAY?\") + 0; \":\"); \",em->out);"
        "}else fputs(\"({ \",em->out);fputs(\"size_t _sc_lo = (size_t)(\",em->out);"
        "sc_emit_expr(em,e->subslice.lo,false,nullptr);fputs(\"); size_t _sc_hi = (size_t)(\",em->out);"
        "sc_emit_expr(em,e->subslice.hi,false,nullptr);");
}
static bool ex_token(Token t,const char *name){return same(t,token(&name));}
static bool ex_routes(const char *u,FILE *out){
    const char *p=strstr(u,"static uint32_t sc_lower_expr_impl(ScLowerCtx *lc, const ScExpr *e, ScType *expected_ty, bool allow_move) {");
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
            if(label.size<9||memcmp(label.start,"SC_EXPR_",8))return false;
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
    printf("Expression dispatch: %u labels and %u internal decisions\n",outer,decisions);
    return outer==23&&decisions==97&&!ferror(out);
}
static int expression_proof(char **argv){
    static char units[4][2*1024*1024];
    for(unsigned i=0;i<4;i++)if(!read_preprocessed(argv[i],units[i],sizeof units[i]))return 2;
    char *u=units[0];
    if(!admit_places(u)||!admit_mir_flow(u)||!ex_emit_source(u)||!ex_view_source(u))return 3;
    if(!cleanup_body(u,"static bool sc_computed_pointer(const ScLowerCtx *lc, ScMirPlace storage, ScMirPlace *out) {",
        "if (!storage.has_deref || storage.local >= lc->fn->local_count) return false; "
        "const ScType *holder = lc->fn->locals[storage.local].type; "
        "if (holder->kind != SC_TY_PTR && !(holder->kind == SC_TY_SLICE && !sc_type_is_owned(holder))) return false; "
        "*out = sc_place_local(storage.local); out->has_deref = true; out->has_index = storage.has_index; "
        "return true; }"))return 4;
    if(!ex_replacement_source(u))return 4;
    if(!ex_capture_source(units[1])||!ex_lowering(units[2],units[3]))return 5;
    if(!ex_cone(0)||!ex_joint(0)||!ex_cut(0)||!ex_helpers(0))return 6;
    for(unsigned i=1;i<=8;i++)if(ex_cone(i))return 7;
    for(unsigned i=1;i<=7;i++)if(ex_joint(i))return 8;
    for(unsigned i=1;i<=3;i++)if(ex_cut(i))return 9;
    for(unsigned i=1;i<=4;i++)if(ex_helpers(i))return 10;
    if(!reject_cleanup_mutation(u,"bb->stmts[bb->stmt_count++] = st;",0,'X',ex_emit_source)||
       !reject_cleanup_mutation(u,"e->subslice.lo, nullptr, false",12,'X',ex_view_source)||
       !reject_cleanup_mutation(u,"sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(tmp), storage);\n            return tmp;\n        }\n        case SC_EXPR_TERNARY",16,'X',ex_view_source)||
       !reject_cleanup_mutation(u,"if (e->binary.overwrite != nullptr) storage",0,'X',ex_replacement_source)||
       !reject_cleanup_mutation(u,".drop_phase = SC_MIR_DROP_CAPTURED,",0,'X',ex_replacement_source)||
       !reject_cleanup_mutation(units[1],"p->ty->is_volatile",0,'X',ex_capture_source))return 11;
    FILE *out=fopen(argv[4],"w");
    if(!out||!ex_routes(u,out)||fclose(out))return 12;
    puts("PASS expression rules: nested affine ranges, joint state and child cuts, 28 rejections");
    return 0;
}
