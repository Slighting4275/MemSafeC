/* Additional premises for sc_pp_text. This is a frame lemma for a
 * represented source manager and the selected token transports only. */
#include "common/span.h"
#include "affine_consequence.h"

static void origin_cuts(void){
    const char *s=subject22("build/gd20/common/span.i");
    const char *p=locate(s,"typedef uint32_t ScFileId;",1);
    EXPECT(typedef uint32_t ScFileId;static constexpr ScFileId SC_FILE_NONE=0;
        typedef struct ScSpan{ScFileId file_id;uint32_t offset;uint32_t len;
        uint32_t macro_origin;}ScSpan;);
    p=locate(s,"typedef struct ScSourceFile {",1);
    EXPECT(typedef struct ScSourceFile{char *path;char *content;size_t len;
        uint32_t *line_starts;uint32_t line_count;}ScSourceFile;
        typedef struct ScSourceManager{ScSourceFile *files;uint32_t count;uint32_t cap;}ScSourceManager;);
    p=locate(s,"void sc_srcmgr_init(ScSourceManager *sm) {",1);
    EXPECT(void sc_srcmgr_init(ScSourceManager *sm){
        sm->count=0;sm->cap=8;sm->files=calloc(sm->cap,sizeof(ScSourceFile));
        if(sm->files==nullptr){sc_span_oom();}}
        void sc_srcmgr_destroy(ScSourceManager *sm){
        for(uint32_t i=1;i<=sm->count;++i){free(sm->files[i].path);
            free(sm->files[i].content);free(sm->files[i].line_starts);}
        free(sm->files);sm->files=nullptr;sm->count=0;sm->cap=0;}
        static void sc_build_line_index(ScSourceFile *f){
            uint32_t lines=1;
            for(size_t i=0;i<f->len;++i){if(f->content[i]=='\n'){if(lines==(4294967295U))sc_span_oom();lines++;}}
            f->line_starts=malloc(lines*sizeof(uint32_t));
            if(f->line_starts==nullptr){sc_span_oom();}
            uint32_t idx=0;f->line_starts[idx++]=0;
            for(size_t i=0;i<f->len;++i){
                if(f->content[i]=='\n'){f->line_starts[idx++]=(uint32_t)(i+1);}}
            f->line_count=lines;});
    p=locate(s,"long sz = ftell(fp);",1);
    EXPECT(long sz=ftell(fp);if(sz<0){fclose(fp);return SC_FILE_NONE;}
        rewind(fp);size_t len=(size_t)sz;char *buf=malloc(len+1);
        if(buf==nullptr){fclose(fp);sc_span_oom();}
        size_t nread=len>0?fread(buf,1,len,fp):0;fclose(fp);buf[nread]='\0';
        for(ScFileId id=1;id<=sm->count;++id){
            const ScSourceFile *file=&sm->files[id];
            if(file->len==nread&&strcmp(file->path,path)==0&&memcmp(file->content,buf,nread)==0){
                free(buf);return id;}}
        ScFileId id=sc_srcmgr_add_buffer(sm,path,buf,nread);
        free(buf);return id;});
    s=subject22("build/gd20/front/pp.i");
    p=locate(s,"typedef struct ScPpToken {",1);
    EXPECT(typedef struct ScPpToken{ScToken token;ScSpan spelling;ScSymId generated_spelling;
        const ScPpHide *hide;bool paste_operator;}ScPpToken;);
    p=locate(s,"static bool sc_pp_add_replacement(",1);
    EXPECT(static bool sc_pp_add_replacement(ScPpState *pp,ScPpTokens *out,ScPpToken token){
        if(!sc_pp_charge_expansion(pp,token.token.span,1))return false;
        sc_pp_push(out,token);return true;});
    p=locate(s,"ScPpToken sub = body.data[i];",1);
    EXPECT(ScPpToken sub=body.data[i];gap|=sub.token.has_leading_space;
        if(sub.token.kind==SC_TOK_EOF)continue;
        sub.token.has_leading_space=used==0?name.token.has_leading_space:gap;
        sub.hide=sc_pp_union(pp,hide,sub.hide);body.data[used++]=sub;);
    p=locate(s,"ScPpTokens input = {};",1);
    EXPECT(ScPpTokens input={};
        for(size_t i=count;i>0;--i)sc_pp_push(&input,tokens[i-1]);
        bool ok=true;while(input.len>0&&ok){
            ScPpToken item=input.data[--input.len];);
    locate(s,"sc_pp_push(out, item);",1);
    locate(s,"sc_pp_push(raw, current);",1);
    locate(s,"tokens->data[used++] = current;",1);
    locate(s,"sc_pp_push(input, body.data[i - 1]);",1);
}

/* Common rank of both line scans. k is the newline count before i, m
 * the count in the whole input. For each newline k<m. Both counters
 * must equal 1+k at corresponding cursors. Check the store and update
 * against 1+m, using one free step for an arbitrary unchanged byte. */
static bool line_rank(int first,int second,int bias){
    /* The first reserved start is zero. There is one slot for it and
       the second pass consumes that slot before examining any byte. */
    Form reserved={{1}},allocated={{first}},used={{second}};
    unsigned pair[]={1,1};
    if(!consequence(allocated,&reserved,pair,1)||
       !consequence(used,&allocated,pair,1))return false;
    for(int newline=0;newline<=1;newline++){
        Form before={{second,1}},increment={{newline}},after={{first+newline,1}};
        if(!consequence(after,(Form[]){before,increment},pair,2))return false;
        Form left={{-newline,-1,1}};
        Form bound={{first-after.term[0],-after.term[1],1}};
        if(!consequence(bound,&left,pair,1))return false;
        if(newline){
            Form index={{first-(before.term[0]+bias)-1,-before.term[1],1}};
            if(!consequence(index,&left,pair,1))return false;
        }
    }
    /* uint32_t lines=1+m is representable for m<UINT32_MAX.
       This is an explicit applicability condition, not a file limit. */
    return SIZE_MAX/sizeof(uint32_t)>=UINT32_MAX;
}

/* For a successful file load the temporary input length comes from a
 * nonnegative long, and fread's result is at most this length. Compare
 * the copied record before and after rebinding. An arbitrary member of
 * the positive prefix includes separately allocated content and length.
 * The temporary input pointer is not the content reservation. */
static bool file_step(unsigned factor,unsigned guard,bool stale,bool shallow){
    if(sizeof(long)!=8||sizeof(size_t)!=8||INT64_MAX>=SIZE_MAX||
       SC_FILE_NONE!=0||factor!=2)return false;
    for(unsigned power=3;power<=31;power++){
        uint64_t cap=UINT64_C(1)<<power;
        for(unsigned replace=0;replace<2;replace++){
            /* count+1 is monotone. The two extrema are cap-1 and cap. */
            uint64_t high=cap-2+replace,next=high+1;
            if(next>UINT32_MAX||(high+guard>=cap)!=replace)return false;
            uint64_t space=replace?cap*factor:cap;
            if(space>UINT32_MAX){
                if(power!=31||!replace)return false;
                continue; /* unproved production boundary */
            }
            if(next>=space||space>SIZE_MAX/sizeof(ScSourceFile))return false;
            for(unsigned query=0;query<4;query++){
                /* zero, old live, new, future. Evaluate one free value
                 * bit at each selection, for distinct old/copy/temp. */
                for(unsigned bits=0;bits<8;bits++){
                    unsigned old=bits&1,fresh=bits>>1&1,tmp=bits>>2;
                    unsigned before=query==1?old:2;
                    unsigned after=query==2?(shallow?tmp:fresh):before;
                    bool selects=query==1||query==2;
                    if((after!=2)!=selects)return false;
                    if(query==1&&after!=old)return false;
                    if(query==2&&after!=fresh)return false;
                    unsigned owner=replace;
                    unsigned record_owner=stale?0:owner;
                    if(selects&&record_owner!=owner)return false;
                }
            }
        }
    }
    return true;
}

/* Compare a free bit of file id, offset, length or generated spelling,
 * independently of the diagnostic token's span, hide set and spacing.
 * A live selected slot survives prefix growth, push, reversed push/pop,
 * and forward compaction on used<=i. For a later unread j>i, j-used
 * is strictly positive, hence no store aliases that unread slot. */
static bool transport(int delta,bool use_diagnostic){
    Form ordered={{0,1,-1}},later={{-1,-1,0,1}};
    Form separated={{-1-delta,0,-1,1}};
    if(!consequence(separated,(Form[]){ordered,later},(unsigned[]){1,1},2))return false;
    for(unsigned bits=0;bits<8;bits++){
        unsigned origin=bits&1,diagnostic=bits>>1&1,prior=bits>>2;
        for(unsigned at=0;at<=1;at++){
            unsigned copy=use_diagnostic?diagnostic:origin;
            unsigned write=at?copy:prior;
            if(at?write!=origin:write!=prior)return false;
        }
    }
    /* Count - i + i = count, so 0<i<=count selects i-1 in bounds.
       A push followed by pop selects the same just-stored position. */
    Form nonempty={{-1,1}},remaining={{0,-1,1}};
    return consequence((Form){{-1,0,1}},(Form[]){nonempty,remaining},(unsigned[]){1,1},2);
}

static bool origin_review(void){
    origin_cuts();
    return line_rank(1,1,0)&&!line_rank(0,1,0)&&!line_rank(1,0,0)&&!line_rank(1,1,1)&&
        file_step(2,1,false,false)&&!file_step(2,1,true,false)&&
        !file_step(2,1,false,true)&&!file_step(2,0,false,false)&&
        transport(0,false)&&!transport(1,false)&&!transport(0,true);
}
