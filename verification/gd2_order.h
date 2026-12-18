/* Auxiliary sublanguage for the three evaluation order fixtures. */
static unsigned offsets[16],calls,digits;
static char output[32];
static void print_digit(int v){
    admit(v>=0&&v<=9);room(digits+1<sizeof output);
    output[digits++]=(char)('0'+v);output[digits]=0;
}
static int number(void){
    admit(tok.len==1&&digit(source[tok.at]));
    int d=source[tok.at]-'0';scan();return d;
}
static int mark(bool enabled){
    unsigned at=tok.at;
    need("mark");need("(");int a=number();need(",");int b=number();need(")");
    if(enabled){room(calls<16);offsets[calls++]=at;print_digit(a);}
    return b;
}
static void order_source(void){
    const char *prefix="int mark(int a, int b) { sc_print_i64(a); return b; }\n";
    admit(!strncmp(source,prefix,strlen(prefix)));
    pos=strlen(prefix);scan();calls=digits=0;
    if(take("struct")){
        need("Cell");need("{");need("int");need("value");need(";");need("}");need(";");
    }
    need("int");need("main");need("(");need("void");need(")");need("{");
    need("int");need("a");need("[");need("2");need("]");need("=");need("{");
    int cells[2][2]={},i=-1;
    cells[0][0]=number();need(",");cells[0][1]=number();need("}");need(";");
    while(!take("return")){
        if(take("struct")){
            need("Cell");need("cells");need("[");need("2");need("]");need("=");need("{");
            need("{");need("0");need("}");need(",");need("{");need("0");need("}");need("}");need(";");
            continue;
        }
        if(take("int")){need("i");need("=");i=number();need(";");continue;}
        bool print=take("sc_print_i64");
        if(print)need("(");
        int field=take("cells");
        if(!field)need("a");
        need("[");
        int idx;
        if(print)idx=number();
        else{
            need("(");need("size_t");need(")");
            if(take("(")){
                if(take("i")){
                    admit(i>=0);need("?");int a=mark(i!=0);need(":");int b=mark(i==0);
                    idx=i?a:b;
                }else{idx=mark(true);need("+");idx+=number();}
                need(")");
            }else if(take("sc_bit_cast")){
                need("(");need("uint32_t");need(",");idx=mark(true);need(")");
            }else idx=mark(true);
        }
        admit(idx>=0&&idx<2);need("]");
        if(field){need(".");need("value");}
        if(print){print_digit(cells[field][idx]);need(")");}
        else{
            bool plus=take("+=");
            if(!plus)need("=");
            int v=mark(true);
            cells[field][idx]=plus?cells[field][idx]+v:v;
        }
        need(";");
    }
    need("0");need(";");need("}");admit(!tok.len);
}
static void backend(const char *path,int expected,const char *out){
    const char *file="build/tests/gd2-run";
    for(unsigned i=0;i<2;i++){
        Result r=run_command((const char *[]){"build/safec23","build",i?"--backend=filcc":"--backend=native","--no-review","-o",file,path,nullptr});
        if(r.status)fprintf(stderr,"%s\n",r.err.data);
        check(!r.status);free_result(r);
        r=run_command((const char *[]){file,nullptr});
        check(r.status==expected&&!strcmp(r.out.data,out));free_result(r);
    }
}
static void order(const char *path,bool run){
    load(path);order_source();frontend(path);
    unsigned found=0;
    for(unsigned i=0;i<fe.mir.func_count;i++){
        const ScMirFunc *f=fe.mir.funcs+i;
        if(strcmp(sc_intern_str(&fe.intern,f->name),"main"))continue;
        unsigned b=0,k=0;
        for(unsigned j=0;;j++){
            check(j<f->block_count&&b<f->block_count);
            const ScMirBlock *bb=f->blocks+b;
            for(unsigned z=0;z<bb->stmt_count;z++){
                const ScMirStmt *s=bb->stmts+z;
                if(s->kind==SC_MIR_CALL&&!strcmp(sc_intern_str(&fe.intern,s->callee_name),"mark")){
                    check(k<calls&&offsets[k++]==s->span.offset);
                    record("mark %u %u %u\n",b,z,s->span.offset);
                }
            }
            ScMirTerm t=bb->term;
            if(t.kind==SC_TERM_RETURN)break;
            check(t.kind==SC_TERM_GOTO||t.kind==SC_TERM_BRANCH);
            /* The sole conditional fixture has i=1. */
            if(t.kind==SC_TERM_BRANCH)check(strstr(source,"int i=1;")&&source[t.span.offset]=='i');
            b=t.target;
        }
        check(k==calls);found++;
    }
    check(found==1);sc_frontend_destroy(&fe);
    record("print %s\n",output);
    if(run)backend(path,0,output);
    printf("%s order %s\n",path,output);
}
