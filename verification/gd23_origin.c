/* Extend the sealed GD22 spelling review with token-origin transfers. */
#define main old_source_main
#include "gd18_source.c"
#undef main
#include <stdint.h>

static const char *subject22(const char *file) {
    static char buffer[4000000];
    FILE *fp = fopen(file,"rb");
    if (!fp) exit(4);
    size_t n = fread(buffer,1,sizeof buffer,fp);
    if (!n || n == sizeof buffer || memchr(buffer,0,n) || ferror(fp) || fclose(fp)) exit(4);
    buffer[n] = 0;
    return buffer;
}

static void source(void) {
    const char *s = subject22("build/gd20/common/span.i");
    const char *p = locate(s,"if (sm->count + 1 >= sm->cap)",1);
    EXPECT(if(sm->count+1>=sm->cap){
        if(sm->cap>(4294967295U)/2)sc_span_oom();
        uint32_t new_cap=sm->cap*2;
        ScSourceFile *nf=realloc(sm->files,new_cap*sizeof(ScSourceFile));
        if(nf==nullptr){sc_span_oom();}
        sm->files=nf;sm->cap=new_cap;}
        ScFileId id=++sm->count;size_t path_len=strlen(path);
        char *path_copy=malloc(path_len+1);char *buf_copy=malloc(len+1);
        if(path_copy==nullptr||buf_copy==nullptr){free(path_copy);free(buf_copy);sc_span_oom();}
        memcpy(path_copy,path,path_len+1);if(len>0){memcpy(buf_copy,content,len);}
        buf_copy[len]='\0';
        sm->files[id]=(ScSourceFile){.path=path_copy,.content=buf_copy,.len=len,
            .line_starts=nullptr,.line_count=0,};
        sc_build_line_index(&sm->files[id]);return id;});
    p=locate(s,"if (id == SC_FILE_NONE || id > sm->count)",1);
    EXPECT(if(id==SC_FILE_NONE||id>sm->count){return nullptr;}return &sm->files[id];});
    s=subject22("build/gd20/front/lex.i");
    p=locate(s,"static inline ScSpan sc_span_make(",1);
    EXPECT(static inline ScSpan sc_span_make(ScFileId file_id,uint32_t offset,uint32_t len){
        return (ScSpan){.file_id=file_id,.offset=offset,.len=len,.macro_origin=0};});
    p=locate(s,"const ScSourceFile *f = sc_srcmgr_get(srcmgr, file_id);",1);
    EXPECT(const ScSourceFile *f=sc_srcmgr_get(srcmgr,file_id);
        if(f==nullptr){return false;}const char *src=f->content;size_t len=f->len;
        size_t i=0;bool at_bol=true;bool leading_space=false;while(i<len){char c=src[i];);
    p=locate(p,"ScToken tok = {",1);
    EXPECT(ScToken tok={.kind=SC_TOK_ERROR,.span=sc_span_make(file_id,(uint32_t)start,1),
        .spelling_offset_hi=(uint32_t)(start>>32),
        .at_bol=at_bol,.has_leading_space=leading_space,};
        at_bol=false;leading_space=false;
        if(sc_is_ident_start((unsigned char)c)){
            i++;while(i<len&&sc_is_ident_cont((unsigned char)src[i])){i++;}
            size_t tok_len=i-start;tok.span.len=(uint32_t)tok_len;
            tok.spelling_len_hi=(uint32_t)(tok_len>>32);
            tok.kind=sc_lookup_keyword(src+start,tok_len);
            tok.sym=sc_intern_n(intern,src+start,tok_len);
            sc_tokvec_push(out_tokens,tok);continue;});
    locate(s,"size_t start = i;\n        ScToken tok = {",1);
    locate(s,"tok.span.len = (uint32_t)(i - start);",5);
    p=locate(s,"tok.kind = SC_TOK_LIFETIME;",1);
    EXPECT(tok.kind=SC_TOK_LIFETIME;tok.span.len=(uint32_t)(i-start);
        tok.spelling_len_hi=(uint32_t)((i-start)>>32);
        tok.sym=sc_intern_n(intern,src+start+1,(i-start)-1);sc_tokvec_push(out_tokens,tok););
    s=subject22("build/gd20/front/pp.i");
    p=locate(s,"static void sc_pp_push(",1);
    EXPECT(static void sc_pp_push(ScPpTokens *tokens,ScPpToken tok){
        if(tokens->len==tokens->cap){if(tokens->cap>(18446744073709551615UL)/sizeof(ScPpToken)/2)abort();size_t cap=tokens->cap==0?16:tokens->cap*2;
          ScPpToken *data=realloc(tokens->data,cap*sizeof(*data));if(data==nullptr)abort();
          tokens->data=data;tokens->cap=cap;}
        tokens->data[tokens->len++]=tok;});
    p=locate(s,"sc_pp_push(&source,",1);
    EXPECT(sc_pp_push(&source,(ScPpToken){.token=raw[i],.spelling=raw[i].span}););
    p=locate(s,"ScPpToken replacement =",1);
    EXPECT(ScPpToken replacement={.token=tok,.spelling=tok.span,
        .paste_operator=tok.kind==SC_TOK_HASH2};replacement.token.span=call;);
    p=locate(s,"ScPpToken sub = data[j];",1);
    EXPECT(ScPpToken sub=data[j];if(j==0)sub.token.has_leading_space=tok.has_leading_space;
        if(!sc_pp_add_replacement(pp,out,sub))return false;);
    p=locate(s,"if (token->generated_spelling != SC_SYM_NONE)",1);
    EXPECT(if(token->generated_spelling!=SC_SYM_NONE){
        *len=sc_intern_len(pp->intern,token->generated_spelling);
        return sc_intern_str(pp->intern,token->generated_spelling);}
        const ScSourceFile *file=sc_srcmgr_get(pp->srcmgr,token->spelling.file_id);
        if(file!=nullptr){*len=((size_t)token->token.spelling_len_hi<<32)|token->spelling.len;
            return file->content+(((size_t)token->token.spelling_offset_hi<<32)|token->spelling.offset);}
        char number[32];
        *len=(size_t)snprintf(number,sizeof(number),"%llu",(unsigned long long)token->token.int_val);
        return sc_intern_str(pp->intern,sc_intern_n(pp->intern,number,*len));});
    locate(s,"(void)sc_pp_text(pp, &raw[i], &len);",1);
    locate(s,"const char *text = sc_pp_text(pp, tok, &len);",1);
    locate(s,".generated_spelling = sc_intern_n(pp->intern, text, a + b)",1);
    locate(s,".generated_spelling = sc_intern_n(pp->intern, spelling, spelled)",1);
    locate(s,"sc_pp_add_replacement(pp, out, optional.data[j])",1);
    locate(s,"sc_pp_push(&expanded, (ScPpToken){ .token = line[i], .spelling = line[i].span });",1);
    locate(s,"ok = sc_pp_expand_macro(pp, m, item, &input);",1);
    locate(s,"sc_pp_expand(pp, sc_pp_arg_tokens(raw, *arg), arg->count, &arg->expansion)",1);
}

/* Read three arbitrary 64-bit words (start, length, file size), low bit
 * first. Maintain carries of exact and projected additions, borrows from
 * subtracting their low prefixes from size, any high input, and any
 * differing sum bit. Ordered prefixes never stand in for ordered words.
 * Final carry and borrow decide containment over the naturals. */
static bool interval(unsigned width, unsigned initial, bool restrict_high, bool wrong) {
    uint64_t states=UINT64_C(1)<<initial;
    unsigned classes=0;
    for(unsigned i=0;i<64;i++){
        uint64_t next=0;
        for(unsigned q=0;q<64;q++){
            if(!((states>>q)&1))continue;
            for(unsigned triple=0;triple<8;triple++){
                unsigned a=triple&1,n=(triple>>1)&1,f=triple>>2;
                unsigned x=a+n+(q&1);
                unsigned y=(i<width?a+n:0)+((q>>1)&1);
                unsigned bx=f<((x&1)+((q>>2)&1));
                unsigned by=f<((y&1)+((q>>3)&1));
                unsigned high=!!((q&16)||(i>=32&&(a||n)));
                unsigned diff=!!((q&32)||((x^y)&1));
                unsigned out=(x>>1)|(y&2)|(bx<<2)|(by<<3)|(high<<4)|(diff<<5);
                next|=UINT64_C(1)<<out;
            }
        }
        states=next;
    }
    for(unsigned q=0;q<64;q++){
        if(!((states>>q)&1) || (q&5))continue;
        bool high=q&16,diff=q&32;
        if((q&10) || high!=diff || (restrict_high&&high) || (wrong&&diff))return false;
        classes|=1u<<high;
    }
    return classes==3;
}

/* Free start, current position, file size. The next position is i+1.
 * Check start<=i and i<F imply start<i+1<=F with no carry out.
 * Borrow starts at 1 for strict order and 0 for weak order. */
static bool advance(unsigned increment){
    unsigned states=1u<<(2+4*increment);
    for(unsigned bit=0;bit<64;bit++){
        unsigned next=0;
        for(unsigned q=0;q<32;q++){
            if(!((states>>q)&1))continue;
            for(unsigned bits=0;bits<8;bits++){
                unsigned a=bits&1,i=bits>>1&1,f=bits>>2;
                unsigned j=i+(q>>2&1);
                unsigned x=i<a+(q&1),y=f<i+(q>>1&1);
                unsigned z=(j&1)<a+(bit==0?1:(q>>3&1)),w=f<(j&1)+(q>>4&1);
                next|=1u<<(x+2*y+4*(j>>1)+8*z+16*w);
            }
        }
        states=next;
    }
    return (states&0x11111111u)==1;
}

#include "gd23_origin.h"

/* One arbitrary bit of each coordinate. Copying through an argument,
 * substitution or reverse stack must preserve their joint projection.
 * Under the PP frame, looking up the same file ID in a new record
 * generation recovers the original content (file_step above). A
 * successful paste or stringification instead publishes a fresh or
 * reused symbol. Its source span does not determine the spelling. */
enum { File, Generated, Numeric };
static bool origins(unsigned corrupt) {
    unsigned reachable=1u<<File | 1u<<Numeric, before;
    do {
        before=reachable;
        for (unsigned k=0;k<3;k++) if (before&(1u<<k)) {
            for (unsigned word=0;word<32;word++) {
                /* file ID, allocation generation, offset, length, symbol */
                unsigned copy=word^corrupt;
                for (unsigned generated=0;generated<=1;generated++) {
                    unsigned kind=generated ? Generated : k;
                    reachable|=1u<<kind;
                    for (unsigned replacement=0;replacement<=1;replacement++) {
                        unsigned value=generated ? replacement<<4 : copy;
                        unsigned selected=kind==File ? value&15 : kind==Generated ? value>>4 : 0;
                        unsigned required=generated ? replacement :
                            k==File ? word&15 : k==Generated ? word>>4 : 0;
                        if (selected!=required) return false;
                    }
                }
            }
        }
    } while (before!=reachable);
    /* Nonempty and empty raw slices share the same end bound.
       For arbitrary j<n, F-a-n and n-1-j imply F-1-(a+j). */
    Form inside={{0,1,-1,-1}},byte={{-1,0,0,1,-1}};
    return reachable==7 && UINT32_MAX<=SIZE_MAX/2 && sizeof(unsigned long long)==8 &&
        consequence((Form){{-1,1,-1,0,-1}},(Form[]){inside,byte},(unsigned[]){1,1},2);
}
#ifndef GD23_ORIGIN_DRIVER
#define GD23_ORIGIN_DRIVER main
#endif
int GD23_ORIGIN_DRIVER(void){
    source();
    if(!origin_review() || !origins(0))return 1;
    for(unsigned i=0;i<5;i++) if(origins(1u<<i))return 1;
    puts("T6 conditional: raw file, generated, decimal. Five origin corruptions refused.");
    puts("GD22 origin review: line ranks, file generation, token transport, 8 refusals");
    if(sizeof(size_t)!=8||sizeof(unsigned)!=4||!advance(1)||advance(0)||
       !interval(32,0,false,false)||interval(31,0,false,false)||
       interval(33,0,false,false)||interval(32,2,false,false)||
       interval(32,0,true,false)||interval(32,0,false,true))return 1;
    puts("GD22 spelling review: identifier step, low32(offset)+low32(length)<=size,"
         " exact iff both fit, 6 negative derivations refused");
    puts("Requires live matching source, original interval, successful copies and preserved owner."
         " No general PP writer, line-index or last-use proof.");
    return 0;
}
