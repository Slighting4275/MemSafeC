/* Executed only in the witness. Track publications by descriptor lifetime.
   The suffix is compared to original captures, never to a post-fold copy. */
typedef struct Slot35 { Atom33 atom; size_t first,last,site; } Slot35;
typedef struct Word35 {
    struct Word35 *parent;
    const ScPpTokens *v;
    Slot35 *slots;
    size_t length,event,owner,cursor,used;
} Word35;
static Word35 *words35;
static size_t paste35,origin35,via536,via546,via508;
static Word35 *lookup35(const ScPpTokens *v){
    for(Word35 *w=words35;w;w=w->parent)if(w->v==v)return w;
    return nullptr;
}
static void verify35(ScPpState *p,Word35 *w){
    const ScPpTokens *v=w->v;
    Back34 *b=back34(v);
    CHECK(b && b->base==v->data && b->o.owner==w->owner && b->o.event==w->event);
    CHECK(w->length==v->len && v->len<=v->cap && w->used<=w->cursor && w->cursor<=w->length);
    size_t next=0;
    for(size_t i=0;i<w->length;i++){
        if(i>=w->used && i<w->cursor)continue;
        Slot35 s=w->slots[i];
        if(i<w->used){
            CHECK(s.first==next && s.last>=s.first && s.last<w->cursor);
            next=s.last+1;
        }else CHECK(s.first==i && s.last==i);
        compare33(p,s.atom,v->data[i]);
        check_hide33(p->arena,v->data[i].hide);
    }
    CHECK(next==w->cursor);
}
static void published35(ScPpState *p,ScPpTokens *v,ScPpToken t,size_t site){
    Word35 *w=lookup35(v);
    Back34 *b=back34(v);
    CHECK(b && v->len && v->len<=SIZE_MAX/sizeof(Slot35));
    if(!w){
        CHECK(v->len==1 && b->o.event==1);
        w=malloc(sizeof *w);CHECK(w);
        *w=(Word35){.parent=words35,.v=v,.event=1,.owner=b->o.owner};
        words35=w;
    }
    size_t i=w->length;
    CHECK(!w->cursor && i+1==v->len);
    if(i && i==v->cap/2 && v->cap>16)w->event++;
    w->slots=realloc(w->slots,v->len*sizeof *w->slots);CHECK(w->slots);
    w->slots[i]=(Slot35){atom33(p,t,++origin35),i,i,site};
    w->length++;
    verify35(p,w);
}
static void operands35(ScPpState *p,ScPpTokens *v,size_t i,size_t used){
    Word35 *w=lookup35(v);
    CHECK(w && w->cursor==i && w->used==used && used && i+1<v->len);
    verify35(p,w);
    Slot35 a=w->slots[used-1],op=w->slots[i],b=w->slots[i+1];
    CHECK(a.last+1==i && op.atom.value.paste_operator && !b.atom.value.paste_operator);
    CHECK(a.atom.occurrence!=b.atom.occurrence);
    via536+=a.site==536 || b.site==536;
    via546+=a.site==546 || b.site==546;
    via508+=a.site==508 || b.site==508;
    paste35++;
}
static void compact35(ScPpState *p,ScPpTokens *v,size_t i,size_t used,bool paste){
    Word35 *w=lookup35(v);
    CHECK(w && used && i==w->cursor+(size_t)paste && used==w->used+!paste);
    Slot35 *dst=&w->slots[used-1];
    if(paste){
        free(dst->atom.text.s);
        dst->atom=atom33(p,v->data[used-1],++origin35);
        dst->last=i;
        dst->site=462;
    }else if(used-1!=i){
        free(dst->atom.text.s);
        *dst=w->slots[i];
        w->slots[i].atom.text.s=nullptr;
    }
    w->cursor=i+1;w->used=used;
    verify35(p,w);
}
static void forget35(const ScPpTokens *v){
    Word35 **pos=&words35;
    while(*pos && (*pos)->v!=v)pos=&(*pos)->parent;
    if(!*pos){CHECK(!v->len);return;}
    Word35 *w=*pos;
    *pos=w->parent;
    for(size_t i=0;i<w->length;i++)free(w->slots[i].atom.text.s);
    free(w->slots);free(w);
}
