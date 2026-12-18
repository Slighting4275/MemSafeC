/* Independent scanner and recursive descent. All offsets refer to original bytes. */
enum { LIMIT=256, DEPTH=48 };
typedef struct { unsigned at,len; } Token;
typedef struct Node Node;
struct Node {
    char rule;
    Token start,name;
    Node *a,*b,*c,*next;
    int number;
};
static char source[8192];
static unsigned pos,count,top,nfunc,nesting;
static Token tok;
static Node nodes[LIMIT],*env[LIMIT],*functions[LIMIT];
static bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
static bool digit(char c){return c>='0'&&c<='9';}
static bool is(Token t,const char *s){return strlen(s)==t.len&&!memcmp(source+t.at,s,t.len);}
static bool same(Token a,Token b){return a.len==b.len&&!memcmp(source+a.at,source+b.at,a.len);}
static void scan(void){
    while(source[pos]&&strchr(" \n\t\r",source[pos]))pos++;
    unsigned p=pos;
    char c=source[p];
    if(c)pos++;
    if(alpha(c)){while(alpha(source[pos])||digit(source[pos]))pos++;}
    else if(digit(c)){while(digit(source[pos]))pos++;}
    else if((c=='+'||c=='=')&&source[pos]=='=')pos++;
    tok=(Token){p,pos-p};
}
static bool take(const char *s){if(!is(tok,s))return false;scan();return true;}
static void need(const char *s){admit(take(s));}
static Token ident(void){
    Token t=tok;
    admit(alpha(source[t.at]));
    scan();
    return t;
}
static Node *node(char r,Token start){
    room(count+1<LIMIT);
    Node *n=nodes+(++count);
    *n=(Node){.rule=r,.start=start};
    return n;
}
static Node *lookup(Token t){
    for(unsigned i=top;i;i--)if(same(env[i-1]->name,t))return env[i-1];
    return nullptr;
}
static Node *expression(unsigned min){
    room(++nesting<=DEPTH);
    Token t=tok;
    Node *n;
    if(digit(source[t.at])){
        admit(t.len<=8&&(t.len==1||source[t.at]!='0'));
        n=node('v',t);
        for(unsigned i=0;i<t.len;i++)n->number=n->number*10+source[t.at+i]-'0';
        scan();
    }else{
        ident();
        if(take("(")){
            n=node('a',t);
            admit(!lookup(t));
            n->a=expression(0);
            if(!is(t,"sc_exit")){need(",");n->b=expression(0);}
            else n->rule='p';
            need(")");
        }else{
            n=node('r',t);
            n->a=lookup(t);
            admit(n->a);
        }
    }
    for(;;){
        unsigned prec=is(tok,"+")?3:is(tok,"<")?2:is(tok,"==")?1:0;
        if(!prec||prec<=min)break;
        scan();
        Node *op=node(prec==3?'+':prec==2?'<':'?',t);
        op->a=n;
        op->b=expression(prec);
        n=op;
    }
    nesting--;
    return n;
}
static Node *block(bool root,bool cleanup){
    room(++nesting<=DEPTH);
    Node *h=node('h',tok),**tail=&h->a;
    unsigned saved=top;
    need("{");
    while(!is(tok,"}")){
        Token t=tok;
        Node *s;
        if(take("int")){
            s=node('i',t);
            s->name=ident();
            need("=");s->a=expression(0);need(";");
            env[top++]=s;
        }else if(take("defer")){
            admit(!cleanup);
            s=node('f',t);s->a=block(false,true);
        }else if(take("if")||take("while")){
            s=node(is(t,"if")?'b':'l',t);
            need("(");s->a=expression(0);need(")");
            admit(s->a->rule=='<'||s->a->rule=='?');
            s->b=block(false,cleanup);
            if(s->rule=='b'){need("else");s->c=block(false,cleanup);}
        }else if(take("return")){
            admit(root);
            s=node('c',t);s->a=expression(0);need(";");
            admit(is(tok,"}"));h->b=s;
        }else if(is(tok,"{"))s=block(false,cleanup);
        else if(is(tok,"sc_exit")){
            admit(cleanup);
            s=expression(0);need(";");admit(is(tok,"}"));
        }else{
            ident();
            s=node(take("+=")?'u':'w',t);
            if(s->rule=='w')need("=");
            s->a=lookup(t);admit(s->a);
            s->b=expression(0);need(";");
        }
        *tail=s;tail=&s->next;
    }
    admit(!root||h->b);
    h->name=tok;
    need("}");top=saved;nesting--;
    return h;
}
static Node *find_function(Token t){
    for(unsigned i=0;i<nfunc;i++)if(same(functions[i]->name,t))return functions[i];
    return nullptr;
}
static Node *parameter(void){
    Node *p=node('i',tok);
    need("int");p->name=ident();
    env[top++]=p;
    return p;
}
static Node *parse(void){
    pos=count=top=nfunc=nesting=0;
    scan();
    Node *mainfn=nullptr;
    while(tok.len){
        Node *f=node('F',tok);
        need("int");f->name=ident();admit(!find_function(f->name));
        functions[nfunc++]=f;
        need("(");
        if(is(f->name,"main")){need("void");mainfn=f;}
        else{f->a=parameter();need(",");f->b=parameter();}
        need(")");f->c=block(true,false);top=0;
    }
    admit(mainfn);
    return mainfn;
}
