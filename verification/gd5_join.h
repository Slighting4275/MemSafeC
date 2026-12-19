/* Interpreter for the complete two pure enum-return functions. Evaluate
 * inactive arms too for syntax; no side effects in the accepted grammar. */
#include <ctype.h>
typedef struct {const char *s; unsigned a,b,low; bool valid;} Reader;
static bool eat(Reader *r,const char *word){
    while(isspace((unsigned char)*r->s))r->s++;
    size_t n=strlen(word);
    if(strncmp(r->s,word,n))return false;
    if(isalnum((unsigned char)word[n-1])&&(isalnum((unsigned char)r->s[n])||r->s[n]=='_'))return false;
    r->s+=n;return true;
}
static void need(Reader *r,const char *word){if(!eat(r,word))r->valid=false;}
static unsigned value(Reader *r){
    const char *states[]={"SC_MV_UNREACHABLE","SC_MV_UNINIT","SC_MV_INIT","SC_MV_MOVED",
                          "SC_MV_DROPPED","SC_MV_MAYBE_UNINIT"};
    if(eat(r,"a"))return r->a;
    if(eat(r,"b"))return r->b;
    for(unsigned i=0;i<6;i++)if(eat(r,states[i]))return i;
    r->valid=false;return 0;
}
static bool predicate(Reader *r,unsigned depth){
    if(depth>4){r->valid=false;return false;}
    bool result=false;
    do{
        bool term=true;
        do{
            bool atom;
            if(eat(r,"(")){atom=predicate(r,depth+1);need(r,")");}
            else{unsigned x=value(r);need(r,"==");atom=x==value(r);}
            term&=atom;
        }while(eat(r,"&&"));
        result|=term;
    }while(eat(r,"||"));
    return result;
}
static unsigned join_body(Reader *r,bool may){
    unsigned selected=6;
    need(r,"(ScMoveState a, ScMoveState b) {");
    while(eat(r,"if")){
        need(r,"(");
        bool take=predicate(r,0);
        need(r,")");
        bool block=eat(r,"{");
        need(r,"return");
        unsigned v=value(r);
        if(take&&selected==6)selected=v;
        need(r,";");
        if(block)need(r,"}");
    }
    need(r,"return");
    unsigned other;
    if(may&&eat(r,"sc_mv_join(a, b)"))other=r->low;
    else other=value(r);
    need(r,";");need(r,"}");
    return selected==6?other:selected;
}
static bool joins(const char *unit){
    if(!strstr(unit,"typedef enum ScMoveState : uint8_t {\n    SC_MV_UNREACHABLE = 0,\n"
        "    SC_MV_UNINIT,\n    SC_MV_INIT,\n    SC_MV_MOVED,\n    SC_MV_DROPPED,\n"
        "    SC_MV_MAYBE_UNINIT,\n} ScMoveState;"))return false;
    const char *lo=strstr(unit,"static ScMoveState sc_mv_join(");
    const char *hi=strstr(unit,"static ScMoveState sc_mv_join_may(");
    if(!lo||!hi)return false;
    for(unsigned a=0;a<6;a++)for(unsigned b=0;b<6;b++){
        Reader r={lo,a,b,0,true};
        need(&r,"static ScMoveState sc_mv_join");
        unsigned low=join_body(&r,false);
        r.low=low;r.s=hi;
        need(&r,"static ScMoveState sc_mv_join_may");
        unsigned high=join_body(&r,true);
        unsigned ref=!a?b:!b||a==b?a:(a==2&&b==3)||(a==3&&b==2)?3:5;
        if(!r.valid||low!=ref||high!=((a==2||b==2)?2:ref))return false;
        if((low==2)!=((a||b)&&(!a||a==2)&&(!b||b==2)))return false;
    }
    return true;
}
