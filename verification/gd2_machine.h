/* Product of the syntax machine and a read-only production cursor. Static
 * mode checks both successors, dynamic mode follows only source values. */
typedef struct {
    const ScMirFunc *fn;
    unsigned bb,pc,activation;
    unsigned local[LIMIT];
    bool live[LIMIT],seen[LIMIT],made[LIMIT];
    int value[LIMIT],result;
    ScMoveState *entry[2],row[2][LIMIT];
} Frame;
typedef struct { unsigned local; int number; } Value;
static ScFrontend fe;
static unsigned frames,serial,steps,events,branches,cleanups;
static bool running,halted;
static int status;
static unsigned key(Node *n){return n?(unsigned)(n-nodes):0;}
static void available(Frame *f,unsigned j){
    check(j<f->fn->local_count&&f->row[0][j]==SC_MV_INIT&&f->row[1][j]==SC_MV_INIT);
}
static void invariant(Frame *f){
    for(unsigned i=1;i<=count;i++)if(f->live[i])available(f,f->local[i]);
}
static void enter(Frame *f,unsigned bb){
    unsigned n=f->fn->local_count;
    check(bb<f->fn->block_count&&(running||!f->seen[bb]));
    f->seen[bb]=true;
    f->bb=bb;f->pc=0;
    for(unsigned m=0;m<2;m++)memcpy(f->row[m],f->entry[m]+n*bb,n*sizeof(ScMoveState));
    invariant(f);
}
static ScMirTerm end(Frame *f,ScMirTermKind k){
    const ScMirBlock *b=f->fn->blocks+f->bb;
    check(b->stmt_count==f->pc&&b->term.kind==k);
    invariant(f);
    return b->term;
}
static bool direct(ScMirPlace p){
    return !p.field_depth&&!p.has_deref&&!p.has_index&&!p.ref_path&&!p.overlap_at;
}
static const ScMirStmt *consume(Frame *f,Node *n,ScMirStmtKind k,unsigned src){
    const ScMirBlock *b=f->fn->blocks+f->bb;
    check(f->pc<b->stmt_count);
    const ScMirStmt *s=b->stmts+f->pc++;
    record("event %u %u %u %u %u %u %u %u\n",f->activation,f->bb,f->pc,key(n),
           s->kind,s->span.offset,s->src.local,s->dst.local);
    if(s->kind!=k||s->span.offset!=n->start.at)
        fprintf(stderr,"expected kind %u at %u, got %u at %u\n",k,n->start.at,s->kind,s->span.offset);
    check(s->kind==k&&s->span.offset==n->start.at&&!s->in_unsafe);
    if(src!=SC_LOCAL_NONE||k==SC_MIR_INIT||k==SC_MIR_WRITE_PLACE){
        check(direct(s->src)&&s->src.local==src);
        if(src!=SC_LOCAL_NONE)available(f,src);
    }
    invariant(f);
    for(unsigned m=0;m<2;m++)sc_transfer_stmt(f->fn,s,f->row[m],nullptr);
    invariant(f);
    events++;
    return s;
}
static unsigned produce(Frame *f,Node *n,const ScMirStmt *s){
    unsigned j=s->dst.local;
    check(direct(s->dst)&&j<f->fn->local_count&&(running||!f->made[j]));
    f->made[j]=true;
    const ScMirLocal *l=f->fn->locals+j;
    check(l->is_temp==(n->rule!='i')&&!l->is_static&&l->span.offset==n->start.at);
    if(!l->is_temp){
        check(l->decl&&l->is_param==!n->a);
        check(l->type&&l->type->kind==SC_TY_PRIM&&l->type->prim==SC_PRIM_I32);
        if(l->is_param)check(is(n->name,sc_intern_str(&fe.intern,l->name)));
        else{
            const ScStmt *d=l->decl;
            check(d->kind==SC_STMT_VAR&&d->var.name==l->name);
            check(d->var.renamed_for_defer||is(n->name,sc_intern_str(&fe.intern,l->name)));
        }
        ScSpan span=l->is_param?((const ScParam *)l->decl)->span:((const ScStmt *)l->decl)->span;
        check(span.offset==n->start.at&&!f->live[key(n)]);
        f->live[key(n)]=true;
        f->local[key(n)]=j;
    }
    available(f,j);
    return j;
}
static int invoke(Node *,int,int);
static int add_value(int a,int b){
    admit(a>=0&&b>=0&&a<=INT_MAX-b);
    return a+b;
}
static Value eval(Frame *f,Node *n){
    unsigned none=SC_LOCAL_NONE;
    if(n->rule=='r'){
        unsigned i=key(n->a);
        check(f->live[i]);
        consume(f,n,SC_MIR_READ_PLACE,f->local[i]);
        return (Value){f->local[i],f->value[i]};
    }
    int x=n->number;
    if(n->rule!='v'){
        Value a=eval(f,n->a);
        Value b=n->b?eval(f,n->b):(Value){};
        if(n->rule=='a'||n->rule=='p'){
            bool stop=n->rule=='p';
            const ScMirStmt *s=consume(f,n,SC_MIR_CALL,none);
            check(is(n->start,sc_intern_str(&fe.intern,s->callee_name))&&s->call_arg_count==(stop?1u:2u));
            for(unsigned j=0;j<s->call_arg_count;j++){
                unsigned id=j?b.local:a.local;
                check(s->call_args&&s->ref_args&&s->call_args[j]==id&&s->ref_args[j]==id);
                available(f,id);
            }
            if(stop){halted=true;status=a.number;return (Value){};}
            Node *callee=find_function(n->start);
            admit(callee&&callee->a);
            unsigned id=produce(f,n,s);
            if(running)x=invoke(callee,a.number,b.number);
            return (Value){id,x};
        }
        admit(n->rule=='+'||n->rule=='<'||n->rule=='?');
        if(running)x=n->rule=='+'?add_value(a.number,b.number):
                     n->rule=='<'?a.number<b.number:a.number==b.number;
    }
    return (Value){produce(f,n,consume(f,n,SC_MIR_INIT,none)),x};
}
static void bind(Frame *f,Node *n,Value v){
    unsigned id=produce(f,n,consume(f,n,SC_MIR_INIT,v.local));
    f->value[key(n)]=v.number;
    record("bind %u %u %u %d\n",f->activation,key(n),id,v.number);
}
static void execute(Frame *,Node *);
static void control(Frame *f,Node *n){
    bool loop=n->rule=='l';
    if(loop)enter(f,end(f,SC_TERM_GOTO).target);
    unsigned head=f->bb;
    for(;;){
        room(++steps<50000);
        Value v=eval(f,n->a);
        ScMirTerm t=end(f,SC_TERM_BRANCH);
        check(t.target!=t.false_target&&t.span.offset==n->a->start.at);
        unsigned dest=v.number?t.target:t.false_target;
        record("branch %u %u %u %u %u %d %u\n",f->activation,head,key(n->a),t.target,t.false_target,v.number,dest);
        branches++;
        if(running){
            enter(f,dest);
            if(loop&&!v.number)return;
            execute(f,v.number?n->b:n->c);
            if(halted)return;
            enter(f,end(f,SC_TERM_GOTO).target);
            if(!loop)return;
            check(f->bb==head);
        }else{
            enter(f,t.target);execute(f,n->b);admit(!halted);
            unsigned dest1=end(f,SC_TERM_GOTO).target;
            enter(f,t.false_target);
            if(loop){check(dest1==head);return;}
            execute(f,n->c);admit(!halted);
            check(end(f,SC_TERM_GOTO).target==dest1);
            enter(f,dest1);
            return;
        }
    }
}
static void execute(Frame *f,Node *h){
    Node *pending[LIMIT];
    unsigned depth=0;
    record("scope %u %u\n",f->activation,key(h));
    for(Node *n=h->a;n&&!halted;n=n->next){
        switch(n->rule){
        case 'h':execute(f,n);break;
        case 'b':case 'l':control(f,n);break;
        case 'f':pending[depth++]=n;break;
        case 'i':bind(f,n,eval(f,n->a));break;
        case 'p':(void)eval(f,n);break;
        case 'c':{
            Value v=eval(f,n->a);
            consume(f,n,SC_MIR_RETURN_VAL,v.local);f->result=v.number;
            break;
        }
        case 'w':case 'u':{
            unsigned i=key(n->a),id=f->local[i];
            check(f->live[i]);
            Value v=eval(f,n->b);
            bool plus=n->rule=='u';
            if(plus)consume(f,n,SC_MIR_READ_PLACE,id);
            const ScMirStmt *s=consume(f,n,SC_MIR_WRITE_PLACE,plus?SC_LOCAL_NONE:v.local);
            check(direct(s->dst)&&s->dst.local==id);
            if(plus)produce(f,n,consume(f,n,SC_MIR_INIT,SC_LOCAL_NONE));
            else{
                s=consume(f,n,SC_MIR_RESET_TAG,SC_LOCAL_NONE);
                check(direct(s->dst)&&s->dst.local==id);
            }
            if(running)f->value[i]=plus?add_value(f->value[i],v.number):v.number;
            record("write %u %u %u %d\n",f->activation,i,id,f->value[i]);
            break;
        }
        default:admit(false);
        }
    }
    while(depth&&!halted){
        Node *d=pending[--depth];
        record("cleanup %u %u %u\n",f->activation,key(h),key(d));
        cleanups++;execute(f,d->a);
    }
    if(!halted){
        for(Node *n=h->a;n;n=n->next)if(n->rule=='i')f->live[key(n)]=false;
        record("leave %u %u\n",f->activation,key(h));
    }
}
static int invoke(Node *fn,int a,int b){
    room(++frames<DEPTH);
    Frame state={},*f=&state;
    f->activation=++serial;
    for(unsigned i=0;i<fe.mir.func_count;i++){
        const ScMirFunc *m=fe.mir.funcs+i;
        if(is(fn->name,sc_intern_str(&fe.intern,m->name))){check(!f->fn);f->fn=m;}
    }
    check(f->fn&&!f->fn->is_unsafe);
    unsigned n=f->fn->local_count,k=f->fn->block_count;
    room(n&&n<LIMIT&&k&&k<LIMIT);
    for(unsigned i=0;i<2;i++){
        ScMoveState *out=calloc(n*k,sizeof *out);
        f->entry[i]=calloc(n*k,sizeof *out);
        room(out&&f->entry[i]);
        sc_moves_fixpoint(f->fn,i?sc_mv_join_may:sc_mv_join,f->entry[i],out,f->row[i]);
        free(out);
    }
    record("frame %u %u %u %u %d %d\n",running,f->activation,key(fn),frames,a,b);
    enter(f,0);
    if(fn->a){bind(f,fn->a,(Value){SC_LOCAL_NONE,a});bind(f,fn->b,(Value){SC_LOCAL_NONE,b});}
    execute(f,fn->c);
    if(!halted)end(f,SC_TERM_RETURN);
    if(!running&&!halted){
        for(unsigned j=0;j<n;j++)check(f->made[j]);
        for(unsigned j=0;j<k;j++)check(f->seen[j]||(!f->fn->blocks[j].stmt_count&&f->fn->blocks[j].term.kind==SC_TERM_RETURN));
    }
    record("outcome %u %u %d\n",f->activation,halted,halted?status:f->result);
    free(f->entry[0]);free(f->entry[1]);frames--;
    return f->result;
}
