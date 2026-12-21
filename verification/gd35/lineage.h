/* Executed only in the witness. Track publications by descriptor lifetime.
   The suffix is compared to original captures, never to a post-fold copy. */
#include "spelling.h"
/* Keep the constructor's return ID through compaction, independently
   of the occurrence presented by the token at the next selection. */
typedef struct Slot35 {
    Atom33 atom;
    size_t first,last,site;
    Spelling35 spelling;
    size_t copied_from,constructor;
} Slot35;
/* Indexed by fresh occurrence, never by a mutable compacted slot. */
typedef struct {size_t parent,owner;} Origin35;
static Origin35 *history35;
static size_t expectedSource35;
typedef struct Word35 {
    struct Word35 *parent;
    const ScPpTokens *v;
    Slot35 *slots;
    size_t length,cursor,used;
    Object31 storage;
} Word35;
static Word35 *words35;
static size_t paste35,origin35,via536,via546,via508;
static Word35 *lookup35(const ScPpTokens *v){
    for(Word35 *w=words35;w;w=w->parent)if(w->v==v)return w;
    return nullptr;
}
static size_t fresh35(const Word35 *w,size_t parent){
    CHECK(origin35<SIZE_MAX/sizeof *history35 && parent<=origin35);
    history35=realloc(history35,(origin35+1)*sizeof *history35);
    CHECK(history35);
    history35[origin35]=(Origin35){parent,w->storage.owner};
    return ++origin35;
}
static void provenance35(const Word35 *w,const Slot35 *s){
    CHECK(s->atom.occurrence && s->atom.occurrence<=origin35);
    Origin35 expected=history35[s->atom.occurrence-1];
    CHECK(expected.owner==w->storage.owner);
    if(s->atom.occurrence!=s->constructor || s->copied_from!=expected.parent ||
       (s->site==508)!=(expected.parent!=0)){
        fputs("pp.c:508 wrong source occurrence\n",stderr);
        exit(82);
    }
}
static void recordSlot35(const Word35 *w,size_t i){
    Slot35 s=w->slots[i];
    Spelling35 t=s.spelling;
    TRACE35("slot %zu %zu %zu %zu %zu %zu %zu %zu %zu %zu %u %u %zu %zu\n",
            active35->id,w->storage.owner,w->storage.event,w->v->cap,w->length,i,
            s.site,s.atom.occurrence,s.copied_from,t.line,(unsigned)t.generated,t.key,t.start,t.length);
    if(evidence35){
        CHECK(t.length==s.atom.text.n && strlen(s.atom.text.s)==t.length);
        TRACE35("text %s\n",s.atom.text.s);
    }
}
static Back34 *backing35(const Word35 *w){
    const ScPpTokens *v=w->v;
    Back34 *b=back34(v);
    CHECK(b && b->base==v->data && b->o.owner==w->storage.owner && b->o.event==w->storage.event);
    CHECK(b->o.extent==w->storage.extent && b->o.extent/sizeof *v->data==v->cap);
    CHECK(w->length<=v->cap && w->storage.initialized==w->length*sizeof *v->data);
    return b;
}
static void verify35(ScPpState *p,Word35 *w){
    const ScPpTokens *v=w->v;
    Back34 *b=backing35(w);
    for(Back34 *other=live34;other;other=other->next)if(other!=b)
        CHECK(other->v!=v && other->base!=b->base && other->o.owner!=b->o.owner);
    CHECK(w->length==v->len && v->len<=v->cap && w->used<=w->cursor && w->cursor<=w->length);
    size_t next=0;
    for(size_t i=0;i<w->length;i++){
        if(i>=w->used && i<w->cursor)continue;
        Slot35 s=w->slots[i];
        provenance35(w,&s);
        if(i<w->used){
            CHECK(s.first==next && s.last>=s.first && s.last<w->cursor);
            next=s.last+1;
        }else CHECK(s.first==i && s.last==i);
        compare33(p,s.atom,v->data[i]);
        current35(p,s.atom,s.spelling);
        check_hide33(p->arena,v->data[i].hide);
    }
    CHECK(next==w->cursor);
}
static void publishFrom35(ScPpState *p,ScPpTokens *v,ScPpToken t,size_t site,const Slot35 *src){
    CHECK((site==508)==(src!=nullptr) && (src!=nullptr)==(expectedSource35!=0));
    Word35 *w=lookup35(v);
    Back34 *b=back34(v);
    CHECK(b && v->len && v->len<=SIZE_MAX/sizeof(Slot35));
    if(!w){
        CHECK(v->len==1 && v->cap==16 && b->o.event==1 && !b->o.initialized);
        w=malloc(sizeof *w);CHECK(w);
        *w=(Word35){.parent=words35,.v=v,.storage=b->o};
        words35=w;
    }
    size_t i=w->length;
    CHECK(!w->cursor && i+1==v->len);
    Object31 *o=&w->storage;
    if(o->initialized==o->extent){
        CHECK(o->extent<=SIZE_MAX/2 && o->event<SIZE_MAX);
        View31 all={{o->owner,o->event,0,o->extent},{0,2}};
        CHECK(replace31(o,all,true,o->event+1,2*o->extent,nullptr,0)==Good31);
    }
    View31 tail={{o->owner,o->event,o->initialized,sizeof t},{0,2}};
    CHECK(apply31(o,(Action31){.op=Store31,.operand=tail},nullptr,0,nullptr,0)==Good31);
    w->slots=realloc(w->slots,v->len*sizeof *w->slots);CHECK(w->slots);
    size_t id=fresh35(w,expectedSource35);
    expectedSource35=0;
    w->slots[i]=(Slot35){atom33(p,t,id),i,i,site,
                         src?src->spelling:spelling35(p,t),src?src->atom.occurrence:0,id};
    if(src && fault35==WrongParent35){
        CHECK(src->atom.occurrence>1);
        w->slots[i].copied_from=1;
    }
    w->length++;
    verify35(p,w);
    recordSlot35(w,i);
}
static void published35(ScPpState *p,ScPpTokens *v,ScPpToken t,size_t site){
    publishFrom35(p,v,t,site,nullptr);
}
#include "access.h"
/* The completed optional fold shortens len but leaves the backing and
   initialized extent intact. Only the first token's spacing may change. */
static Slot35 optionalSource35(ScPpState *p,const ScPpTokens *v,const ScPpTokens *out,
                               size_t j,bool leading){
    Word35 *w=lookup35(v);
    CHECK(w && v!=out && w->used==v->len && w->cursor==w->length && j<w->used);
    backing35(w);
    CHECK(access31(w->storage,cell35(w,j),false)==Good31);
    if(fault35==WrongSource35)w->slots[j].atom.occurrence=2;
    Slot35 src=w->slots[j];
    provenance35(w,&src);
    CHECK(!expectedSource35);
    expectedSource35=src.constructor;
    if(!j)src.atom.value.token.has_leading_space=leading;
    if(src.spelling.line!=lineEvent35){
        fputs("pp.c:508 stale optional spelling event\n",stderr);
        exit(81);
    }
    current35(p,src.atom,src.spelling);
    compare33(p,src.atom,v->data[j]);
    TRACE35("source %zu %zu %zu %zu %zu %zu\n",w->storage.owner,w->storage.event,
            w->used,j,expectedSource35,src.spelling.line);
    return src;
}
static void operands35(ScPpState *p,ScPpTokens *v,size_t i,size_t used){
    Word35 *w=lookup35(v);
    CHECK(w && w->cursor==i && w->used==used && used && i+1<v->len);
    if(fault35==LateParent35 && w->slots[used-1].site==508)w->slots[used-1].copied_from=1;
    verify35(p,w);
    Slot35 a=w->slots[used-1],op=w->slots[i],b=w->slots[i+1];
    CHECK(a.last+1==i && op.atom.value.paste_operator && !b.atom.value.paste_operator);
    CHECK(a.atom.occurrence!=b.atom.occurrence);
    CHECK(op.site==546);
    guard35(p,w,used-1,i+1);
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
        dst->constructor=fresh35(w,0);
        dst->atom=atom33(p,v->data[used-1],dst->constructor);
        dst->spelling=spelling35(p,v->data[used-1]);
        dst->last=i;
        dst->site=462;
        dst->copied_from=0;
    }else if(used-1!=i){
        free(dst->atom.text.s);
        *dst=w->slots[i];
        w->slots[i].atom.text.s=nullptr;
    }
    w->cursor=i+1;w->used=used;
    verify35(p,w);
    if(paste)recordSlot35(w,used-1);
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
