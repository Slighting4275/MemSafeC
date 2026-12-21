/* boundary32 already binds both folds, the two text calls, the three
   append sites, the push guard, bucket reconstruction and entry growth.
   Extend its closed grammar through the providers of spelling bytes. */
#include "gd32/source.c"

bool services35(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"static const char *sc_pp_text(",1);
    EXPECT(static const char *sc_pp_text(ScPpState *pp,const ScPpToken *token,size_t *len){
        if(token->generated_spelling!=SC_SYM_NONE){
            *len=sc_intern_len(pp->intern,token->generated_spelling);
            return sc_intern_str(pp->intern,token->generated_spelling);}
        const ScSourceFile *file=sc_srcmgr_get(pp->srcmgr,token->spelling.file_id);
        if(file!=nullptr){
            *len=((size_t)token->token.spelling_len_hi<<32)|token->spelling.len;
            return file->content+(((size_t)token->token.spelling_offset_hi<<32)|token->spelling.offset);}
        char number[32];
        *len=(size_t)snprintf(number,sizeof(number),"%llu",(unsigned long long)token->token.int_val);
        return sc_intern_str(pp->intern,sc_intern_n(pp->intern,number,*len));});
    s=read_unit25("build/gd20/common/span.i");
    p=locate(s,"const ScSourceFile *sc_srcmgr_get(const ScSourceManager *sm, ScFileId id) {",1);
    EXPECT(const ScSourceFile *sc_srcmgr_get(const ScSourceManager *sm,ScFileId id){
        if(id==SC_FILE_NONE||id>sm->count){return nullptr;}
        return &sm->files[id];});
    s=read_unit25("build/gd20/common/intern.i");
    p=locate(s,"static uint64_t sc_fnv1a(",1);
    EXPECT(static uint64_t sc_fnv1a(const char *s,size_t len){
        uint64_t h=14695981039346656037ULL;
        for(size_t i=0;i<len;++i){h^=(uint8_t)s[i];h*=1099511628211ULL;}
        return h;});
    p=locate(s,"const char *sc_intern_str(const ScInterner *intern, ScSymId id) {",1);
    EXPECT(const char *sc_intern_str(const ScInterner *intern,ScSymId id){
        if(id==SC_SYM_NONE||id>intern->count){return "";}
        return intern->entries[id].str;}
      size_t sc_intern_len(const ScInterner *intern,ScSymId id){
        if(id==SC_SYM_NONE||id>intern->count){return 0;}
        return intern->entries[id].len;});
    s=read_unit25("build/gd20/common/arena.i");
    p=locate(s,"static size_t sc_align_up(",1);
    EXPECT(static size_t sc_align_up(size_t value,size_t align){
        if(align<=1){return value;}
        size_t rem=value%align;if(rem==0){return value;}
        size_t add=align-rem;size_t out=0;
        if(__builtin_add_overflow((value),(add),(&out))){sc_arena_oom();}
        return out;}
      static ScArenaChunk *sc_arena_new_chunk(size_t cap){
        ScArenaChunk *chunk=malloc(sizeof(ScArenaChunk));
        if(chunk==nullptr){sc_arena_oom();}
        chunk->data=malloc(cap);
        if(chunk->data==nullptr){free(chunk);sc_arena_oom();}
        chunk->next=nullptr;chunk->cap=cap;chunk->used=0;return chunk;});
    p=locate(s,"void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align) {",1);
    EXPECT(void *sc_arena_alloc_aligned(ScArena *arena,size_t size,size_t align){
        if(align==0){align=alignof(max_align_t);}
        if(size==0){size=1;}
        if(arena->head!=nullptr){
            size_t aligned=sc_align_up(arena->head->used,align);size_t end=0;
            if(!__builtin_add_overflow((aligned),(size),(&end))&&end<=arena->head->cap){
                arena->head->used=end;arena->total_allocated+=size;
                return arena->head->data+aligned;}}
        size_t chunk_cap=arena->default_chunk_size;
        if(chunk_cap<size){chunk_cap=size;}
        ScArenaChunk *chunk=sc_arena_new_chunk(chunk_cap);
        chunk->next=arena->head;arena->head=chunk;chunk->used=size;
        arena->total_allocated+=size;return chunk->data;}
      void *sc_arena_calloc_aligned(ScArena *arena,size_t count,size_t size,size_t align){
        size_t total=0;
        if(__builtin_mul_overflow((count),(size),(&total))){sc_arena_oom();}
        void *ptr=sc_arena_alloc_aligned(arena,total,align);
        if(total>0){memset(ptr,0,total);}return ptr;}
      char *sc_arena_strndup(ScArena *arena,const char *s,size_t len){
        size_t alloc_len=0;
        if(__builtin_add_overflow((len),(1),(&alloc_len))){sc_arena_oom();}
        char *dst=sc_arena_alloc_aligned(arena,alloc_len,alignof(char));
        if(len>0){memcpy(dst,s,len);}
        dst[len]='\0';return dst;});
    return true;
}
