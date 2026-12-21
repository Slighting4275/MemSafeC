#include "../gd32/events.h"
/* Scoped observers. No stale data pointer is read after replacement.
   A cache lives across an arbitrary number of uses until its owning M
   retires it. The logical head is the last slot of the shadow stack. */
typedef struct {ScPpToken value; Bytes30 text; size_t occurrence;} Atom33;
typedef struct {ScPpTokens *v; Atom33 *a; size_t n,cap,event,id;} Word33;
typedef struct Frame33 {
    struct Frame33 *up;
    Word33 stack,output;
    Atom33 selected;
    Keys30 keys;
    size_t initial;
} Frame33;
typedef struct Cache33 {
    struct Cache33 *next;
    Word33 copy;
    bool ok;
} Cache33;
static Frame33 *current33;
static Cache33 *caches33;
static size_t serial33,position33;
static FILE *proof33;

/* Observation only. Each bindgen invocation has one arena with no reset
   during preprocessing. Each list edge must go to an earlier allocation.
   Stop looking at this invocation's pointers when the invocation returns. */
typedef struct Node33 {
    const ScArena *arena;
    const ScPpHide *node;
    ScPpHide initial;
    struct Node33 *earlier;
} Node33;
static Node33 *nodes33;
static void check_hide33(const ScArena *arena,const ScPpHide *node){
    Node33 *r=nodes33;
    while(node){
        while(r && r->node!=node)r=r->earlier;
        if(!r || r->arena!=arena){
            fputs("GD33 hide node lacks an earlier allocation in the active arena\n",stderr);
            exit(73);
        }
        CHECK(r->initial.name==node->name && r->initial.next==node->next);
        node=r->initial.next;
        r=r->earlier;
    }
}
static void remember_hide33(const ScArena *arena,const ScPpHide *node){
    check_hide33(arena,node->next);
    Node33 *r=malloc(sizeof *r);
    CHECK(r);
    *r=(Node33){arena,node,*node,nodes33};
    nodes33=r;
}
static void forget_hides33(void){
    while(nodes33){
        Node33 *r=nodes33;
        nodes33=r->earlier;
        free(r);
    }
}
static void check_list33(const ScArena *arena,const ScPpTokens *v){
    CHECK(v->len<=v->cap && (!v->len || v->data));
    for(size_t i=0;i<v->len;i++)check_hide33(arena,v->data[i].hide);
}
static void check_survivors33(const ScPpState *p){
    for(Frame33 *f=current33;f;f=f->up){
        check_list33(p->arena,f->stack.v);
        check_list33(p->arena,f->output.v);
        check_hide33(p->arena,f->selected.value.hide);
    }
    for(Cache33 *c=caches33;c;c=c->next)check_list33(p->arena,c->copy.v);
}

static Atom33 atom33(ScPpState *p,ScPpToken t,size_t origin){
    return (Atom33){t,spelling30(p,t),origin};
}
static void compare33(ScPpState *p,Atom33 a,ScPpToken t){
    CHECK(equal30(a.value,t)&&a.value.hide==t.hide);
    Bytes30 b=spelling30(p,t);
    CHECK(b.n==a.text.n&&!memcmp(b.s,a.text.s,b.n));
    free(b.s);
}
static void record33(ScPpState *p,char op,Word33 *w,const Atom33 *a,size_t extra){
    unsigned mask=0;
    if(a)for(const ScPpHide *h=a->value.hide;h;h=h->next){
        const char *name=sc_intern_str(p->intern,h->name);
        CHECK(!strcmp(name,"D")||!strcmp(name,"J"));
        mask|=*name=='D'?1u:2u;
    }
    fprintf(proof33,"%c %zu %zu %zu %zu %zu %zu %u %u %s\n",op,w->id,w->event,w->n,w->cap,
        extra,a?a->occurrence:0,mask,a?a->value.generated_spelling:0,a?a->text.s:"-");
}
static void checkword33(ScPpState *p,Word33 *w){
    CHECK(w->v->len==w->n&&w->v->cap==w->cap&&w->n<=w->cap);
    for(size_t i=0;i<w->n;i++)compare33(p,w->a[i],w->v->data[i]);
}
static void checkall33(ScPpState *p){
    for(Frame33 *f=current33;f;f=f->up){
        checkword33(p,&f->stack);checkword33(p,&f->output);
        for(Frame33 *g=f;g;g=g->up){
            Word33 *x[]={&f->stack,&f->output},*y[]={&g->stack,&g->output};
            for(unsigned i=0;i<2;i++)for(unsigned j=0;j<2;j++)if(x[i]!=y[j]){
                CHECK(x[i]->v!=y[j]->v);
                if(x[i]->cap&&y[j]->cap)CHECK(x[i]->v->data!=y[j]->v->data);
            }
        }
    }
    for(Cache33 *c=caches33;c;c=c->next)checkword33(p,&c->copy);
}
static void extend33(ScPpState *p,Word33 *w,ScPpToken t,size_t id,char op){
    if(w->n==w->cap){
        CHECK(w->cap<=SIZE_MAX/sizeof(Atom33)/2);
        w->cap=w->cap?2*w->cap:16;
        w->a=realloc(w->a,w->cap*sizeof *w->a);CHECK(w->a);
        w->event++;
    }
    w->a[w->n++]=atom33(p,t,id);
    record33(p,op,w,&w->a[w->n-1],0);
}
static void clear33(Word33 *w){
    while(w->n)free(w->a[--w->n].text.s);
    free(w->a);
}
static void begin33(ScPpState *p,Frame33 *f,ScPpTokens *in,ScPpTokens *out,const ScPpToken *src,size_t n){
    checkall33(p);
    *f=(Frame33){.up=current33,.keys=keys30(p->intern),.initial=out->len};
    current33=f;
    f->stack=(Word33){.v=in,.id=++serial33};
    f->output=(Word33){.v=out,.id=++serial33,.cap=out->cap,.event=!!out->cap};
    CHECK(out->len<=out->cap&&out->cap<=SIZE_MAX/sizeof(Atom33));
    f->output.a=calloc(out->cap,sizeof(Atom33));
    CHECK(!out->cap||f->output.a);
    for(size_t i=0;i<out->len;i++)extend33(p,&f->output,out->data[i],++position33,'I');
    record33(p,'B',&f->stack,nullptr,n);
    size_t base=position33;
    position33+=n;
    for(size_t i=n;i;i--)extend33(p,&f->stack,src[i-1],base+i,'S');
}
static void arrive33(ScPpState *p,ScPpTokens *v){
    CHECK(v==current33->stack.v);checkall33(p);
}
static void take33(ScPpState *p,ScPpTokens *v){
    Frame33 *f=current33;Word33 *w=&f->stack;
    arrive33(p,v);CHECK(w->n);
    free(f->selected.text.s);f->selected=w->a[--w->n];
    record33(p,'P',w,&f->selected,0);
}
static void popped33(ScPpToken t){
    CHECK(equal30(t,current33->selected.value)&&t.hide==current33->selected.value.hide);
}
static void branch33(ScPpState *p,ScPpToken t){
    popped33(t);record33(p,'M',&current33->stack,&current33->selected,0);
}
static void plan33(ScPpState *p,ScPpTokens *in,ScPpToken *body,size_t used){
    Word33 *w=&current33->stack;
    CHECK(in==w->v&&used==top30->n&&top30->rem==w->n);
    if(!used&&w->n)w->a[w->n-1].value.token.has_leading_space|=top30->name.token.has_leading_space;
    arrive33(p,in);
    size_t base=position33;position33+=used;
    for(size_t i=used;i;i--){
        ScPpToken t=body[i-1];CHECK(equal30(t,top30->values[i-1]));
        check_hide33(p->arena,t.hide);
        extend33(p,w,t,base+i,'R');
    }
}
static void return33(ScPpState *p,bool ok){
    checkall33(p);record33(p,'T',&current33->stack,nullptr,ok);
}
static void emit33(ScPpState *p,ScPpTokens *out,ScPpToken t){
    Frame33 *f=current33;
    CHECK(f->output.v==out);compare33(p,f->selected,t);
    extend33(p,&f->output,t,f->selected.occurrence,'E');checkall33(p);
}
static Word33 last33;
static void finish33(ScPpState *p,bool ok){
    Frame33 *f=current33;
    checkall33(p);CHECK(!ok||!f->stack.n);
    stable30(p,f->keys);
    record33(p,'X',&f->output,nullptr,ok);
    clear33(&f->stack);free(f->selected.text.s);
    current33=f->up;
    if(current33){CHECK(!last33.v);last33=f->output;}
    else clear33(&f->output);
}
static Cache33 *cache33(ScMacroArg *a){
    Cache33 *c=caches33;
    while(c&&c->copy.v!=&a->expansion)c=c->next;
    return c;
}
static void guard33(ScPpState *p,ScMacroArg *a,const ScPpTokens *raw){
    Cache33 *c=cache33(a);
    CHECK(a->start<=raw->len&&a->count<=raw->len-a->start);
    CHECK((c!=nullptr)==a->expanded);
    if(c){CHECK(c->ok);checkword33(p,&c->copy);record33(p,'H',&c->copy,nullptr,0);}
}
static void mark33(ScPpState *p,ScMacroArg *a,bool ok){
    CHECK(!cache33(a)&&last33.v==&a->expansion);
    Cache33 *c=malloc(sizeof *c);CHECK(c);
    *c=(Cache33){caches33,last33,ok};caches33=c;last33=(Word33){};
    checkword33(p,&c->copy);record33(p,'C',&c->copy,nullptr,ok);
}
static void publish33(ScPpState *p,ScMacroArg *a,bool raw,size_t j,ScPpTokens *out){
    CHECK(out->len);
    if(raw)return;
    Cache33 *c=cache33(a);CHECK(c&&c->ok&&j<c->copy.n);
    Atom33 value=c->copy.a[j];ScPpToken t=out->data[out->len-1];
    if(!j)value.value.token.has_leading_space=t.token.has_leading_space;
    compare33(p,value,t);record33(p,'U',&c->copy,&value,out->len-1);
}
static void drop33(ScPpState *p,ScMacroArg *a){
    Cache33 **link=&caches33;
    while(*link&&(*link)->copy.v!=&a->expansion)link=&(*link)->next;
    if(!*link){CHECK(!a->expanded&&!a->expansion.data);return;}
    Cache33 *c=*link;checkword33(p,&c->copy);
    record33(p,'F',&c->copy,nullptr,c->ok);
    *link=c->next;clear33(&c->copy);free(c);
}
#include "physical.h"
/* Replay the actual union against constructor history newest first.
   Only missing members allocate, in source order. */
static void union34(ScPpState *p,Node33 *prior,const ScPpHide *a,const ScPpHide *b,
                    const ScPpHide *got){
    check_hide33(p->arena,got);
    size_t n=0;
    for(Node33 *r=nodes33;r!=prior;r=r->earlier){CHECK(r);n++;}
    for(;b;b=b->next){
        if(member30(a,b->name))continue;
        CHECK(n);
        Node33 *r=nodes33;
        for(size_t j=1;j<n;j++)r=r->earlier;
        CHECK(r->initial.name==b->name&&r->initial.next==a);
        a=r->node;n--;
    }
    if(n||a!=got){fputs("wrong union constructor\n",stderr);exit(73);}
}
