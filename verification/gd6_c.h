/* Line grammar for the emitter's closed statement-expression dialect.
 * Decode once, then execute the decoded control flow, including skips. */
enum Action { OPEN,CLOSE,LOOP,BEFORE,BREAK_IF,AFTER,ALLOC,INIT,COPY,BEGIN,CAPTURE,
    DEAD,ISSUE,TEST,DROP,ENDCAP,CALL,PUT,FREE,INC,BREAK,CONTINUE,WRITE,
    LAST,RESTORE,SAVE,SHOW,RETURN };
#define CMP(K,B,OP) K " ((({ auto _sc_cmp_a = +(x); auto _sc_cmp_b = +(" B "); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x " OP " _sc_cmp_y; })) != 0)"
static const char *const grammar[]={
    "{","}",CMP("while","end","<"),CMP("if","cut","<"),CMP("if","stop","=="),
    nullptr, /* AFTER is the same cut expression after increment */
    "int32_t *q = ((int32_t *)sc_rt_arena_alloc(&_sc_arena_A, sizeof(int32_t), alignof(int32_t)));",
    "(void)(((*q) = 4));","(void)(((*c) = (*q)));","(void)(({",
    "union { struct Pair value; unsigned char bytes[sizeof(struct Pair)]; } _sc_tmp_0;",
    "bool _sc_live__sc_tmp_0 = false;",
    "(void)(transfer(({ auto _sc_captured = ((struct Pair){ { { 1 }, (&(*c)) }, { 2 } }); __builtin_memcpy(_sc_tmp_0.bytes, &_sc_captured, sizeof _sc_captured); _sc_live__sc_tmp_0 = true; _sc_captured; }).left));",
    "if ((_sc_live__sc_tmp_0) != 0)","(void)(_sc_drop_temporary_0((&_sc_tmp_0.value)));",
    "}));","(void)(sink(owner));","(void)((owner = (struct Box){ 5 }));",
    "sc_rt_arena_free(&_sc_arena_A);","(void)((x = (x + 1)));","break;","continue;",
    "(void)(((*c) = 3));","int32_t out = (*c);","(void)(((*p) = out));",
    "{ auto _sc_ret = (*p);","show(&owner);","return _sc_ret;"
};
static unsigned code[64],end[64],length;
static int decode(char *data){
    char *p=strstr(data,"    struct Root r = { 7, { 6, 0 } };");
    const char entry[]="    struct Root r = { 7, { 6, 0 } };\n    int32_t *p = (&r.cell.n);\n    int32_t *c = (&(*p));\n    struct Box owner = { 9 };\n    {\n        ScRtArena _sc_arena_A = sc_rt_arena_new(4096);\n        {\n";
    check(p&&!strncmp(p,entry,strlen(entry)));
    p+=strlen(entry);
    unsigned stack[64],depth=0;
    while(length<63){
        p+=strspn(p," ");
        char *e=strchr(p,'\n');check(e);*e=0;
        unsigned i=0;
        while(i<=RETURN&&(!grammar[i]||strcmp(p,grammar[i])))i++;
        check(i<=RETURN);
        code[length]=i;
        if(i==OPEN||i==SAVE)stack[depth++]=length;
        if(i==CLOSE){check(depth);end[stack[--depth]]=length;}
        length++;p=e+1;
        if(i==RETURN)break;
    }
    check(length&&code[0]==LOOP&&code[length-1]==RETURN&&depth==1&&code[stack[0]]==SAVE);
    for(unsigned j=0;j<length;j++)if(code[j]>=LOOP&&code[j]<=BREAK_IF)
        check(code[j+1]==OPEN&&end[j+1]>j+1);
    return 0;
}
static int generated(State s,State expected){
    unsigned temp=0,stored=0,result=99,last=99,q=0;
    bool next=false,allocated=false,captured=false,flag=false,live=false,released=false;
    unsigned body=end[1];
    for(unsigned pc=0;pc<length;pc++){
        unsigned op=code[pc];
        switch(op){
        case LOOP:case BEFORE:case BREAK_IF:{
            check(op!=BREAK_IF||next);
            unsigned k=op==LOOP?0:op==BEFORE?(next?3:1):2;
            if(!guard(&s,k))pc=end[pc+1];
            break;
        }
        case OPEN:break;
        case CLOSE:if(pc!=body)break;
            [[fallthrough]];
        case CONTINUE:s.again=true;check(next&&!allocated&&!live&&!captured&&same(s,expected));return 0;
        case BREAK:check(next&&!allocated);pc=body;break;
        case ALLOC:check(!allocated&&!released);allocated=true;event(&s,'Q');break;
        case INIT:check(allocated);q=4;break;
        case COPY:check(allocated&&q==4);s.n=q;event(&s,'W');break;
        case BEGIN:check(!temp);temp=1;break;
        case CAPTURE:check(temp==1);temp=2;break;
        case DEAD:check(temp==2);temp=3;flag=false;break;
        case ISSUE:
            check(temp==3&&!flag);captured=true;flag=live=true;stored=2;
            s.n=2;event(&s,'T');output(&s,1);break;
        case TEST:check(code[pc+1]==DROP);if(!flag)pc++;break;
        case DROP:check(live&&captured);output(&s,stored);live=false;break;
        case ENDCAP:check(captured&&!live);captured=false;temp=0;break;
        case CALL:check(s.owner);output(&s,8);output(&s,s.owner);s.owner=0;break;
        case PUT:check(!s.owner);s.owner=5;event(&s,'R');break;
        case FREE:
            if(pc<body){check(allocated&&!live);allocated=false;event(&s,'Z');}
            else{check(!allocated&&!released);released=true;event(&s,'F');}
            break;
        case INC:check(!next&&(s.mask&1));next=true;break;
        case WRITE:s.n=3;event(&s,'V');break;
        case LAST:last=s.n;break;
        case RESTORE:check(last<=4);s.n=last;event(&s,'P');break;
        case SAVE:result=s.n;break;
        case SHOW:check(s.owner);output(&s,s.owner);s.owner=0;break;
        case RETURN:check(result==s.n&&released&&!temp&&same(s,expected));return 0;
        default:return __LINE__;
        }
    }
    return 1;
}
