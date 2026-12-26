/* Ranges use allocation-relative bytes. Empty intervals allow one-past. */
typedef struct {
    const void *root;
    uint64_t generation,epoch,offset,count,stride,width,alignment,extent;
    bool writable;
} ExView;
static ExStatus ex_slice(ExView v,uint64_t lo,uint64_t hi,ExView *out){
    if(!v.root||!v.width||v.stride<v.width||!v.alignment||v.stride%v.alignment||
       v.offset%v.alignment||v.offset>v.extent||v.count>(v.extent-v.offset)/v.stride)return EX_INVALID;
    if(lo>hi||hi>v.count)return EX_TRAP;
    v.offset+=lo*v.stride;
    v.count=hi-lo;
    *out=v;
    return EX_OK;
}
static unsigned ex_ranges(void){
    unsigned cases=0;
    int root=0;
    for(unsigned stride=1;stride<=16;stride*=2)for(unsigned n=0;n<=12;n++){
        ExView v={&root,41,9,0,n,stride,stride,stride,n*stride,true},a,b;
        for(unsigned l=0;l<=n;l++)for(unsigned h=l;h<=n;h++){
            REQUIRE(ex_slice(v,l,h,&a)==EX_OK);
            for(unsigned i=0;i<=h-l;i++)for(unsigned j=i;j<=h-l;j++){
                REQUIRE(ex_slice(a,i,j,&b)==EX_OK);
                REQUIRE(b.offset==(l+i)*stride&&b.count==j-i&&b.root==&root&&b.generation==41&&
                        b.epoch==9&&b.writable&&b.offset+b.count*b.stride<=v.extent);
                cases++;
            }
        }
        REQUIRE(ex_slice(v,n+1,n,&a)==EX_TRAP&&ex_slice(v,0,n+1,&a)==EX_TRAP);
    }
    ExView v={&root,1,2,UINT64_MAX-8,1,8,8,1,UINT64_MAX,false},a;
    REQUIRE(ex_slice(v,1,1,&a)==EX_OK&&a.offset==UINT64_MAX&&!a.count);
    v.count++;
    REQUIRE(ex_slice(v,0,1,&a)==EX_INVALID);
    v.stride=0;
    REQUIRE(ex_slice(v,0,0,&a)==EX_INVALID);
    return cases;
}
static const ScMirFunc *ex_mir(const ScFrontend *fe,const ScDecl *d){
    for(size_t i=0;i<fe->mir.func_count;i++)if(fe->mir.funcs[i].name==d->name)return fe->mir.funcs+i;
    return nullptr;
}
static bool ex_range_events(const ScMirFunc *fn,const ScMirStmt *s,const ScExpr *e,
                            uint32_t backing,bool nested){
    if(!e||e->kind!=SC_EXPR_SUBSLICE||e->ty->kind!=SC_TY_SLICE||e->ty->slice.is_owned)return false;
    const ScExpr *args[]={e->subslice.lo,e->subslice.hi};
    for(unsigned k=0;k<2;k++){
        const ScExpr *x=args[k];
        const ScMirStmt *call=s+3*k+2;
        if(x->kind!=SC_EXPR_CALL||x->call.arg_count!=2||call->kind!=SC_MIR_CALL||
           call->callee_name!=x->call.callee->ident||call->call_arg_count!=2||
           call->span.offset!=x->span.offset||!call->call_args)return false;
        for(unsigned j=0;j<2;j++){
            const ScMirStmt *arg=s+3*k+j;
            if(arg->kind!=SC_MIR_INIT||arg->span.offset!=x->call.args[j]->span.offset||
               arg->dst.local!=call->call_args[j])return false;
        }
    }
    const ScMirStmt *guard=s+6,*bind=s+7,*addr=s+8;
    if(guard->kind!=SC_MIR_BOUNDS_CHECK||guard->span.offset!=e->span.offset||
       bind->kind!=SC_MIR_BORROW||bind->dst.local>=fn->local_count||
       !fn->locals[bind->dst.local].is_temp||!bind->is_mut||bind->src.local!=backing||bind->src.has_deref!=nested)return false;
    return addr->kind==SC_MIR_REF&&addr->ref_kind==SC_REF_ADDRESS&&addr->src.local==backing&&
           addr->src.has_deref==nested&&addr->dst.local==bind->dst.local&&addr->span.offset==e->span.offset;
}
static bool ex_install(const ScMirFunc *fn,const ScMirStmt *s,const ScStmt *owner,const ScExpr *assign){
    if(assign->kind!=SC_EXPR_BINARY||assign->binary.op!=SC_TOK_EQ||!assign->binary.overwrite||
       assign->binary.lhs->kind!=SC_EXPR_IDENT||assign->binary.lhs->ident!=owner->var.name)return false;
    uint32_t local=s[2].dst.local;
    return local<fn->local_count&&fn->locals[local].decl==owner&&s[2].kind==SC_MIR_MOVE&&
        s[0].kind==SC_MIR_INIT&&s[0].dst.local==s[2].src.local&&s[1].kind==SC_MIR_INIT&&
        s[3].kind==SC_MIR_INIT&&s[3].span.offset==assign->binary.rhs->span.offset&&
        s[3].dst.local!=local&&s[4].kind==SC_MIR_INIT&&
        s[5].kind==SC_MIR_DROP&&s[5].exit_action==assign->binary.overwrite&&
        s[5].src.local==local&&s[5].dst.local==local&&s[6].kind==SC_MIR_WRITE_PLACE&&
        s[6].origin==assign&&s[6].dst.local==local&&s[6].src.local==s[3].dst.local&&
        s[7].kind==SC_MIR_RESET_TAG&&s[8].kind==SC_MIR_READ_PLACE&&s[8].src.local==local&&
        s[8].src.field_depth==1&&s[8].src.fields[0]==0&&s[9].kind==SC_MIR_INIT&&
        s[10].kind==SC_MIR_CALL&&s[11].kind==SC_MIR_DROP&&s[11].dst.local==local&&
        s[11].exit_action&&s[11].exit_action->decl==owner;
}
static unsigned ex_literal(const ScExpr *e){
    REQUIRE(e&&e->kind==SC_EXPR_INT&&e->int_lit.val<=INT32_MAX);
    return (unsigned)e->int_lit.val;
}
static unsigned ex_record(const ScExpr *e){
    REQUIRE(e->kind==SC_EXPR_INIT_LIST&&e->init_list.count==1);
    return ex_literal(e->init_list.items[0].value);
}
static void ex_views(ScTargetInfo *target,FILE *out){
    ScFrontend fe;
    const char *path="verification/expression.sc";
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    const ScDecl *entry=nullptr,*replace=nullptr;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body)continue;
        if(d->func.param_count==2&&d->func.params[1].resolved_type->kind==SC_TY_PTR)entry=d;
        if(!d->func.param_count&&d->func.body->block.count&&d->func.body->block.stmts[0]->kind==SC_STMT_VAR)replace=d;
    }
    REQUIRE(entry&&replace&&entry->func.body->block.count==7&&replace->func.body->block.count==3);
    const ScStmt *array=entry->func.body->block.stmts[0],*view=entry->func.body->block.stmts[2];
    REQUIRE(array->kind==SC_STMT_VAR&&array->var.resolved_type->kind==SC_TY_ARRAY&&view->kind==SC_STMT_VAR);
    const ScExpr *outer=view->var.init;
    REQUIRE(outer->kind==SC_EXPR_SUBSLICE&&outer->subslice.base->kind==SC_EXPR_SUBSLICE);
    const ScExpr *inner=outer->subslice.base;
    REQUIRE(inner->subslice.base->kind==SC_EXPR_IDENT&&inner->subslice.base->ident==array->var.name);
    const ScMirFunc *f=ex_mir(&fe,entry),*g=ex_mir(&fe,replace);
    REQUIRE(f&&g&&g->block_count==1&&g->blocks[0].stmt_count==12);
    const ScMirStmt *s=nullptr;
    for(uint32_t i=0;i<f->block_count;i++){
        const ScMirBlock *b=f->blocks+i;
        if(b->stmt_count>=39&&b->stmts[0].span.offset==inner->subslice.lo->call.args[0]->span.offset)s=b->stmts;
    }
    REQUIRE(s&&s[7].src.local<f->local_count&&f->locals[s[7].src.local].decl==array);
    REQUIRE(ex_range_events(f,s,inner,s[7].src.local,false)&&ex_range_events(f,s+9,outer,s[7].dst.local,true));
    uint32_t holder=s[18].dst.local;
    REQUIRE(holder<f->local_count&&f->locals[holder].decl==view&&s[18].kind==SC_MIR_INIT&&
        s[18].src.local==s[16].dst.local&&s[19].kind==SC_MIR_COPY_BORROW&&s[19].dst.local==holder&&
        s[19].src.local==s[16].dst.local&&s[20].kind==SC_MIR_REF&&s[20].ref_kind==SC_REF_STORE&&
        s[20].dst.local==holder&&s[20].src.local==s[16].dst.local);
    ScMirStmt copy[12];
    for(unsigned i=0;i<9;i++){
        memcpy(copy,s,9*sizeof *s);
        copy[i].kind=SC_MIR_DROP;
        REQUIRE(!ex_range_events(f,copy,inner,s[7].src.local,false));
    }
    REQUIRE(!ex_range_events(f,s+9,outer,SC_LOCAL_NONE,true));
    ExView v={array,1,1,0,array->var.resolved_type->array.len,4,4,4,20,true};
    unsigned values[9]={};
    for(unsigned i=0;i<2;i++){
        const ScExpr *e=i?outer:inner;
        const ScExpr *lo=e->subslice.lo,*hi=e->subslice.hi;
        values[i*2]=ex_literal(lo->call.args[0]);
        values[i*2+1]=ex_literal(hi->call.args[0]);
        REQUIRE(ex_slice(v,ex_literal(lo->call.args[1]),ex_literal(hi->call.args[1]),&v)==EX_OK);
        fprintf(out,"slice %u %llu %llu %u %u\n",e->span.offset,(unsigned long long)v.offset,
            (unsigned long long)v.count,s[9*i+8].src.local,s[9*i+8].dst.local);
    }
    for(unsigned i=0;i<2;i++){
        const ScMirStmt *p=s+21+9*i;
        const ScExpr *index=entry->func.body->block.stmts[3+i]->expr.expr->call.args[0];
        REQUIRE(index->kind==SC_EXPR_INDEX&&index->index.base->ident==view->var.name);
        unsigned n=ex_literal(index->index.index);
        REQUIRE(n<v.count&&v.offset/v.stride+n<array->var.init->init_list.count);
        values[4+i]=ex_literal(array->var.init->init_list.items[v.offset/v.stride+n].value);
        REQUIRE(p[0].kind==SC_MIR_READ_PLACE&&p[0].src.local==holder&&p[1].kind==SC_MIR_REF&&
          p[1].ref_kind==SC_REF_USE&&p[1].src.local==holder&&p[2].kind==SC_MIR_READ_PLACE&&
          p[3].kind==SC_MIR_REF&&p[3].ref_kind==SC_REF_COPY&&p[3].src.local==holder&&
          p[4].kind==SC_MIR_INIT&&p[5].kind==SC_MIR_BOUNDS_CHECK&&p[6].kind==SC_MIR_DEREF_READ&&
          p[6].src.local==holder&&p[7].kind==SC_MIR_INIT&&p[8].kind==SC_MIR_CALL);
    }
    const ScStmt *owner=replace->func.body->block.stmts[0];
    const ScExpr *assign=replace->func.body->block.stmts[1]->expr.expr;
    const ScMirStmt *r=g->blocks[0].stmts;
    REQUIRE(ex_install(g,r,owner,assign));
    for(unsigned i=0;i<12;i++){
        memcpy(copy,r,sizeof copy);
        copy[i].kind=SC_MIR_TAG_CHECK;
        REQUIRE(!ex_install(g,copy,owner,assign));
    }
    unsigned current=ex_record(owner->var.init),saved=current;
    current=ex_record(assign->binary.rhs);
    values[6]=saved;values[7]=current;values[8]=current;
    char word[128];
    int len=snprintf(word,sizeof word,"%u%u%u%u%u%u%u%u%u",values[0],values[1],values[2],values[3],
        values[4],values[5],values[6],values[7],values[8]);
    REQUIRE(len>0&&(size_t)len<sizeof word);
    fprintf(out,"install %u %u %u %s\n",r[5].src.local,r[6].src.local,r[6].dst.local,word);
    ex_execute(path,"expression-view",0,word);
    for(unsigned i=0;i<2;i++){
        Result t=run_command((const char *[]){i?"build/tests/expression-view-c":"build/tests/expression-view-native",
            "terminal",nullptr});
        REQUIRE(t.status==37&&t.out.size==1&&t.out.data[0]=='8'&&!t.err.size);
        free_result(t);
    }
    sc_frontend_destroy(&fe);
    printf("PASS slice and replacement: %u ranges, 39 view and 12 replacement statements, 22 rejected mutations\n",ex_ranges());
}
static void ex_indirect(ScTargetInfo *target,FILE *out){
    const char *path="verification/expression_order.sc";
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    const ScDecl *d=nullptr;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *x=fe.tu.decls[i];
        if(x->kind==SC_DECL_FUNC&&x->func.body&&!x->func.param_count)d=x;
    }
    REQUIRE(d&&d->func.body->block.count==4);
    const ScExpr *e=d->func.body->block.stmts[1]->expr.expr;
    REQUIRE(e->kind==SC_EXPR_BINARY&&e->binary.overwrite&&e->binary.lhs->kind==SC_EXPR_UNARY);
    const ScExpr *p=e->binary.lhs->unary.operand,*v=e->binary.rhs;
    REQUIRE(p->kind==SC_EXPR_CALL&&v->kind==SC_EXPR_CALL);
    const ScMirFunc *f=ex_mir(&fe,d);
    REQUIRE(f&&f->block_count&&f->blocks[0].stmt_count>=14);
    const ScMirStmt *s=f->blocks[0].stmts;
    uint32_t ptr=s[9].dst.local;
    REQUIRE(s[4].kind==SC_MIR_CALL&&s[4].callee_name==v->call.callee->ident&&
        s[9].kind==SC_MIR_CALL&&s[9].callee_name==p->call.callee->ident&&ptr<f->local_count&&
        s[10].kind==SC_MIR_DROP&&s[10].src.local==ptr&&s[10].src.has_deref&&
        s[10].exit_action==e->binary.overwrite&&s[11].kind==SC_MIR_DEREF_READ&&s[11].src.local==ptr&&
        s[12].kind==SC_MIR_NULL_CHECK&&s[12].src.local==ptr&&
        s[13].kind==SC_MIR_DEREF_WRITE&&s[13].dst.local==ptr&&s[13].src.local==ptr&&s[13].dst.has_deref);
    fprintf(out,"indirect %u %u %u\n",v->span.offset,p->span.offset,ptr);
    ex_execute(path,"expression-order",0,"12344");
    sc_frontend_destroy(&fe);
}
static void ex_pairs(void){
    for(unsigned i=0;i<12;i++){
        char path[80];
        snprintf(path,sizeof path,"build/tests/expression-pair-%u.sc",i);
        FILE *fp=fopen(path,"w");
        REQUIRE(fp);
        fprintf(fp,"int main(void){int a[6]={1,2,3,4,5,6}; int[_Slice] s=a[0..6]; "
            "int[_Slice] t=s[0..%u]; %s return x;}\n",i/2+1,
            i%2?"a[0]=3; int x=t[0];":"int x=t[0]; a[0]=3;");
        REQUIRE(!fclose(fp));
        Result t=run_command((const char *[]){"build/safec23","check",path,nullptr});
        REQUIRE(i%2?(t.status==1&&strstr(t.err.data,"SC0401")):!t.status);
        free_result(t);
    }
    uint32_t r;
    REQUIRE(ex_op(SC_TOK_SLASH,1,0,false,&r)==EX_TRAP);
    REQUIRE(ex_op(SC_TOK_PERCENT,0x80000000,UINT32_MAX,false,&r)==EX_TRAP);
    REQUIRE(ex_op(SC_TOK_LSHIFT,1,32,true,&r)==EX_TRAP);
    REQUIRE(ex_op(SC_TOK_RSHIFT,0x80000000,31,false,&r)==EX_OK&&r==UINT32_MAX);
    REQUIRE(ex_op(SC_TOK_PLUS,UINT32_MAX,1,true,&r)==EX_OK&&!r);
    puts("PASS expression pairs: 6 accepted and 6 SC0401 decisions, 5 arithmetic boundaries");
}
