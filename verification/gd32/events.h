#include "../gd30/events.h"
struct Watch32 {ScPpToken *prefix,t;size_t n;Keys30 keys;};
static struct Watch32 before32(ScPpState *pp,const ScPpTokens *raw,const ScMacroArg *a,
                               ScPpTokens *out,bool adjacent,size_t j,bool lead){
    CHECK(a->start<=raw->len&&a->count<=raw->len-a->start);
    const ScPpTokens *v=adjacent?raw:&a->expansion;
    CHECK(v!=out&&v->len<=v->cap&&j<(adjacent?a->count:v->len));
    CHECK(adjacent||a->expanded);
    ScPpToken t=v->data[(adjacent?a->start:0)+j];
    if(!j)t.token.has_leading_space=lead;
    Bytes30 b=spelling30(pp,t);
    printf("select %s %zu %zu %zu %zu %s %d %d\n",adjacent?"raw":"cache",
           a->start,a->count,j,out->len,b.s,!!t.generated_spelling,!!t.hide);
    free(b.s);
    return (struct Watch32){snapshot30(out),t,out->len,keys30(pp->intern)};
}
static void after32(ScPpState *pp,const ScPpTokens *out,struct Watch32 w){
    CHECK(out->len==w.n+1&&out->len<=out->cap);
    for(size_t i=0;i<=w.n;i++){
        ScPpToken a=i<w.n?w.prefix[i]:w.t,b=out->data[i];
        CHECK(equal30(a,b)&&a.hide==b.hide);
    }
    free(w.prefix);
    stable30(pp,w.keys);
}
