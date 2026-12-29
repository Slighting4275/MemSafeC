#ifndef MSC_STORAGE_UNITS_H
#define MSC_STORAGE_UNITS_H
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Fixed token grammar of the release .i files. Match through EOF, including
 * all wrapper operands, conversions and traps. No check is stripped. */
typedef struct {bool complement,end,advance,base,capacity,fresh,multiply,zero;} ArenaRule;

static size_t su_token(const char *s) {
    if (!*s) return 0;
    if (isalnum((unsigned char)*s) || *s == '_') {
        size_t n = 1;
        while (isalnum((unsigned char)s[n]) || s[n] == '_') ++n;
        return n;
    }
    if (*s == '"') {
        size_t n = 1;
        while (s[n] && s[n] != '"') {
            if (s[n] == '\\' && s[n+1]) ++n;
            ++n;
        }
        return n + (s[n] == '"');
    }
    if (s[1] && ((s[1]=='=' && strchr("=<>!|&^+-*/%",*s)) ||
        (s[0]==s[1] && strchr("+-><&|:",*s)) || (*s=='-' && s[1]=='>'))) return 2;
    return 1;
}

static const char *su_space(const char *s) {
    for (;;) {
        s += strspn(s," \t\r\n");
        if (s[0]!='#' || s[1]!=' ' || !isdigit((unsigned char)s[2])) return s;
        s += strcspn(s,"\n");
    }
}

static bool su_take(const char **at, const char *rule, ArenaRule *a) {
    const char *s = *at;
    while (*(rule = su_space(rule))) {
        s = su_space(s);
        size_t n = su_token(rule);
        /* Decode the eight allocator choices at their use sites. Even a
         * legible faulty alternative must fail the subsequent model. */
        if (a && !strncmp(rule,"RULE_",5)) {
            const struct { const char *name, *right, *wrong; bool *field; } sites[] = {
                {"RULE_pad", "alignment - rem", "rem", &a->complement},
                {"RULE_fit", "size", "start", &a->end},
                {"RULE_used", "p.end", "p.offset", &a->advance},
                {"RULE_base", "p.offset", "p.end", &a->base},
                {"RULE_cap", "<", ">", &a->capacity},
                {"RULE_end", "size", "0", &a->fresh},
                {"RULE_mul", "*", "+", &a->multiply},
                {"RULE_zero", "dst.len", "count", &a->zero},
            };
            size_t i = 0;
            while (i < sizeof sites/sizeof *sites && (strlen(sites[i].name)!=n ||
                   memcmp(rule,sites[i].name,n))) ++i;
            if (i == sizeof sites/sizeof *sites) return false;
            *sites[i].field = su_take(&s,sites[i].right,nullptr);
            if (!*sites[i].field && !su_take(&s,sites[i].wrong,nullptr)) return false;
        } else if (n == 10 && !memcmp(rule,"SU_STDERR_",10)) {
            if (!su_take(&s,"stderr",nullptr) && !su_take(&s,"(stderr)",nullptr)) return false;
        } else if (n == 7 && !memcmp(rule,"SU_MAX_",7)) {
            if (!su_take(&s,"(18446744073709551615UL)",nullptr) &&
                !su_take(&s,"(0xffffffffffffffffu)",nullptr) &&
                !su_take(&s,"18446744073709551615UL",nullptr) &&
                !su_take(&s,"(0xffffffffffffffffUL)",nullptr) &&
                !su_take(&s,"0xffffffffffffffffUL",nullptr)) return false;
        } else {
            if (su_token(s)!=n || memcmp(rule,s,n)) return false;
            s += n;
        }
        rule += n;
    }
    *at = s;
    return true;
}

/* Keep C23 bool, true and false as keywords. Legacy <stdbool.h> macros
 * would rewrite the expected SU_TEXT tokens before stringification. */
#define SU_RAW(...) #__VA_ARGS__
#define SU_TEXT(...) SU_RAW(__VA_ARGS__)
#define SU_ARG [[maybe_unused]]
#define SU_API [[gnu::visibility("default")]]
#define SU_CMP(x,op,y) ({ auto _sc_cmp_a = +(x); auto _sc_cmp_b = +(y); \
    typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x op _sc_cmp_y; })
#define SU_TEST(x) ((x) != 0)
#define SU_SET(x) (void)((x))
#define SU_AT(s,i) (*({ auto _sc_s = (s); size_t _sc_i = (size_t)(i); \
    if (_sc_i >= _sc_s.len) __builtin_trap(); &_sc_s.ptr[_sc_i]; }))
#define SU_DIV(x,op,y) ({ auto _sc_a = (x); auto _sc_b = (y); do { \
    __typeof__((_sc_a) / (_sc_b)) _sc_divisor = (_sc_b); if (_sc_divisor == 0) __builtin_trap(); \
    if ((__typeof__(_sc_divisor))-1 < (__typeof__(_sc_divisor))1 && _sc_divisor == (__typeof__(_sc_divisor))-1) { \
        __typeof__(_sc_divisor) _sc_neg; if (__builtin_sub_overflow((__typeof__(_sc_divisor))0, \
        (__typeof__(_sc_divisor))(_sc_a), &_sc_neg)) __builtin_trap(); } } while (0); _sc_a op _sc_b; })
#define SU_APPEND [[gnu::visibility("hidden")]] struct StoragePlan arena_append( \
    SU_ARG sc_slice_uint8_t bytes, SU_ARG size_t used, SU_ARG size_t standard, SU_ARG sc_slice_c_uint8_t text)

static bool su_types(const char *unit) {
    const char *s = strstr(unit,"enum StorageStatus :");
    return s && !strstr(s+1,"enum StorageStatus :") && su_take(&s, SU_RAW(
        enum StorageStatus : uint8_t { ST_INVALID=0, ST_OK=1, ST_SLAB=2, ST_BUCKETS=3, ST_ENTRIES=4, ST_FOUND=5, };
        struct StoragePlan; struct StorageEntry; struct StorageTables; struct StorageResult;
        typedef struct sc_slice_c_uint8_t { const uint8_t *ptr; size_t len; } sc_slice_c_uint8_t;
        typedef struct sc_slice_uint8_t { uint8_t *ptr; size_t len; } sc_slice_uint8_t;
        typedef struct sc_slice_c_struct_StorageEntry { const struct StorageEntry *ptr; size_t len; } sc_slice_c_struct_StorageEntry;
        typedef struct sc_slice_uint32_t { uint32_t *ptr; size_t len; } sc_slice_uint32_t;
        typedef struct sc_slice_c_uint32_t { const uint32_t *ptr; size_t len; } sc_slice_c_uint32_t;
        struct StoragePlan { enum StorageStatus status; size_t offset; size_t end; size_t size; size_t capacity; };
        struct StorageEntry { sc_slice_c_uint8_t text; uint64_t hash; };
        struct StorageTables { uint32_t entries; uint32_t buckets; size_t entry_bytes; size_t bucket_bytes; };
        struct StorageResult { enum StorageStatus status; uint32_t id; uint32_t slot; uint64_t hash;
                               struct StoragePlan append; struct StorageTables growth; };
    ),nullptr);
}

static bool su_arena_host(const char *unit, ArenaRule *a) {
    const char *s = strstr(unit,"[[noreturn]] void sc_storage_arena_oom(void) {");
    return s && su_types(unit) && su_take(&s, SU_RAW(
        [[noreturn]] void sc_storage_arena_oom(void) {
            fputs("safec23: fatal: out of memory in arena allocator\n", SU_STDERR_);
            abort();
        }
        void sc_storage_add_slab(ScArena *arena, size_t capacity) {
            ScArenaChunk *chunk = malloc(sizeof *chunk);
            if (!chunk) sc_storage_arena_oom();
            uint8_t *data = malloc(capacity);
            if (!data) { free(chunk); sc_storage_arena_oom(); }
            *chunk = (ScArenaChunk){ .data=data, .cap=capacity, .next=arena->head };
            arena->head = chunk;
        }
        void sc_arena_init(ScArena *arena, size_t default_chunk_size) {
            *arena = (ScArena){ .default_chunk_size=default_chunk_size < 4096 ? 4096 : default_chunk_size };
        }
        static void release(ScArenaChunk *chunk) {
            while (chunk) {
                ScArenaChunk *next = chunk->next;
                free(chunk->data); free(chunk); chunk = next;
            }
        }
        void sc_arena_reset(ScArena *arena) {
            if (!arena->head) return;
            release(arena->head->next);
            arena->head->next=nullptr; arena->head->used=0; arena->total_allocated=0;
        }
        void sc_arena_destroy(ScArena *arena) {
            release(arena->head); arena->head=nullptr; arena->total_allocated=0;
        }
        static sc_slice_uint8_t reserve(ScArena *arena, size_t count, size_t width, size_t alignment, bool terminate) {
            const ScArenaChunk *head=arena->head;
            struct StoragePlan p=storage_plan(head ? head->used : 0, head ? head->cap : 0,
                arena->default_chunk_size,count,width,alignment ? alignment : alignof(max_align_t),terminate);
            if (p.status==ST_SLAB) sc_storage_add_slab(arena,p.capacity);
            else if (p.status!=ST_OK) sc_storage_arena_oom();
            arena->head->used=RULE_used;
            arena->total_allocated+=p.size;
            return (sc_slice_uint8_t){arena->head->data + RULE_base,p.size};
        }
        void *sc_arena_alloc_aligned(ScArena *arena,size_t size,size_t align) {
            return reserve(arena,1,size,align,false).ptr;
        }
        void *sc_arena_calloc_aligned(ScArena *arena,size_t count,size_t size,size_t align) {
            sc_slice_uint8_t dst=reserve(arena,count,size,align,false);
            if (count && size) memset(dst.ptr,0,RULE_zero);
            return dst.ptr;
        }
        char *sc_arena_strndup(ScArena *arena,const char *s,size_t len) {
            sc_slice_uint8_t dst=reserve(arena,1,len,alignof(char),true);
            storage_copy(dst,(sc_slice_c_uint8_t){(const uint8_t *)s,len});
            return (char *)dst.ptr;
        }
        char *sc_arena_strdup(ScArena *arena,const char *s) { return sc_arena_strndup(arena,s,strlen(s)); }
    ),a) && !*su_space(s);
}

static bool su_arena_core(const char *unit, ArenaRule *a) {
    const char *s = strstr(unit,"[[gnu::visibility(\"hidden\")]] struct StoragePlan arena_append(");
    return s && su_types(unit) && su_take(&s, SU_TEXT(
        SU_APPEND;
        SU_API struct StoragePlan storage_plan(SU_ARG size_t used, SU_ARG size_t capacity, SU_ARG size_t standard,
                SU_ARG size_t count, SU_ARG size_t width, SU_ARG size_t alignment, SU_ARG bool terminate) {
            struct StoragePlan p={.status=ST_INVALID};
            if SU_TEST((SU_CMP(count,!=,0) && SU_CMP(width,>,SU_DIV(18446744073709551615UL,/,count)))) return p;
            size_t size=(count RULE_mul width);
            if SU_TEST(terminate) {
                if SU_TEST(SU_CMP(size,==,18446744073709551615UL)) return p;
                SU_SET(++size);
            }
            if SU_TEST(SU_CMP(size,==,0)) SU_SET(size=1);
            size_t rem=(SU_TEST(SU_CMP(alignment,>,1)) ? (SU_DIV(used,%,alignment)) : (0));
            size_t pad=(SU_TEST(SU_CMP(rem,==,0)) ? (0) : ((RULE_pad)));
            if SU_TEST(SU_CMP(pad,>,(18446744073709551615UL-used))) return p;
            size_t start=(used+pad);
            SU_SET(p.size=size);
            if SU_TEST((SU_CMP(start,<=,capacity) && SU_CMP(RULE_fit,<=,(capacity-start)))) {
                SU_SET(p.status=ST_OK); SU_SET(p.offset=start); SU_SET(p.end=(start+size)); SU_SET(p.capacity=capacity);
            } else {
                SU_SET(p.status=ST_SLAB); SU_SET(p.end=RULE_end);
                SU_SET(p.capacity=(SU_TEST(SU_CMP(standard,RULE_cap,size)) ? (size) : (standard)));
            }
            return p;
        }
        SU_API void storage_copy(SU_ARG sc_slice_uint8_t dst, SU_ARG sc_slice_c_uint8_t text) {
            for (size_t i=0; (SU_CMP(i,<,text.len))!=0; SU_SET(++i)) SU_SET(SU_AT(dst,i)=text.ptr[i]);
            SU_SET(SU_AT(dst,text.len)=0);
        }
        SU_APPEND {
            struct StoragePlan p=storage_plan(used,bytes.len,standard,1,text.len,1,true);
            if SU_TEST(SU_CMP(p.status,==,ST_OK))
                (void)(storage_copy(({size_t _sc_lo=(size_t)(p.offset); size_t _sc_hi=(size_t)(p.end);
                    auto _sc_b=(bytes); if (_sc_lo>_sc_hi || _sc_hi>_sc_b.len) __builtin_trap();
                    (sc_slice_uint8_t){.ptr=_sc_b.ptr+_sc_lo,.len=_sc_hi-_sc_lo};}),text));
            return p;
        }
    ),a) && !*su_space(s);
}

static bool su_decode_arena(const char *host, const char *core, ArenaRule *a) {
    *a = (ArenaRule){};
    return su_arena_host(host,a) && su_arena_core(core,a);
}

#ifdef SU_OWNERSHIP
/* The stride covers two disjoint arrays. Reconstruct every view after
 * realloc. A retry retains no alias into a replaced table. */
static bool su_intern_host(const char *unit) {
    const char *s = strstr(unit,"[[noreturn]] static void oom(void) {");
    return s && su_types(unit) && su_take(&s, SU_RAW(
        [[noreturn]] static void oom(void) {
            fputs("safec23: fatal: out of memory in string interner\n", SU_STDERR_); abort();
        }
        static constexpr size_t STRIDE=sizeof(ScInternEntry)+sizeof(struct StorageEntry);
        static_assert(sizeof(ScInternEntry)%alignof(struct StorageEntry)==0);
        static struct StorageEntry *views(const ScInterner *t) {
            return (struct StorageEntry *)(t->entries+t->entry_cap);
        }
        static sc_slice_c_struct_StorageEntry live(const ScInterner *t) {
            return (sc_slice_c_struct_StorageEntry){views(t),(size_t)t->count+1};
        }
        static struct StorageEntry view(ScInternEntry entry) {
            return (struct StorageEntry){{(const uint8_t *)entry.str,entry.len},entry.hash};
        }
        void sc_intern_init(ScInterner *t,ScArena *arena,uint32_t initial_cap) {
            struct StorageTables sizes=storage_init(initial_cap,STRIDE);
            if (!sizes.entry_bytes || !sizes.bucket_bytes) oom();
            ScInternEntry *entries=calloc(1,sizes.entry_bytes);
            ScSymId *buckets=calloc(1,sizes.bucket_bytes);
            if (!entries || !buckets) {free(entries);free(buckets);oom();}
            *t=(ScInterner){.arena=arena,.entries=entries,.entry_cap=sizes.entries,
                            .buckets=buckets,.bucket_cap=sizes.buckets};
        }
        void sc_intern_destroy(ScInterner *t) {free(t->entries);free(t->buckets);*t=(ScInterner){};}
        static void rehash(ScInterner *t,struct StorageTables sizes) {
            ScSymId *fresh=calloc(1,sizes.bucket_bytes);
            if (!fresh) oom();
            if (!storage_rehash(live(t),(sc_slice_uint32_t){fresh,sizes.buckets})) {free(fresh);oom();}
            free(t->buckets); t->buckets=fresh; t->bucket_cap=sizes.buckets;
        }
        static void grow_entries(ScInterner *t,struct StorageTables sizes) {
            ScInternEntry *fresh=realloc(t->entries,sizes.entry_bytes);
            if (!fresh) oom();
            t->entries=fresh; t->entry_cap=sizes.entries;
            for (uint32_t id=1;id<=t->count;++id) views(t)[id]=view(fresh[id]);
        }
        static struct StorageResult attempt(const ScInterner *t,const char *s,size_t len,const ScArenaChunk *head) {
            return storage_intern(live(t),t->count,t->entry_cap,STRIDE,
                (sc_slice_c_uint32_t){t->buckets,t->bucket_cap},
                (sc_slice_uint8_t){head ? head->data : nullptr,head ? head->cap : 0},
                head ? head->used : 0,t->arena->default_chunk_size,
                (sc_slice_c_uint8_t){(const uint8_t *)s,len});
        }
        ScSymId sc_intern_n(ScInterner *t,const char *s,size_t len) {
            if (!t->entries || !t->buckets || !t->arena || t->count>=t->entry_cap) oom();
            for (;;) {
                const ScArenaChunk *slab=t->arena->head;
                struct StorageResult r=attempt(t,s,len,slab);
                switch (r.status) {
                    case ST_FOUND: return r.id;
                    case ST_BUCKETS: rehash(t,r.growth); continue;
                    case ST_ENTRIES: grow_entries(t,r.growth); continue;
                    case ST_SLAB: sc_storage_add_slab(t->arena,r.append.capacity); continue;
                    case ST_INVALID: if (len==SU_MAX_) sc_storage_arena_oom(); oom();
                    case ST_OK: break;
                }
                ScArenaChunk *head=t->arena->head;
                head->used=r.append.end; t->arena->total_allocated+=r.append.size;
                const char *copy=(const char *)(head->data+r.append.offset);
                t->entries[r.id]=(ScInternEntry){copy,len,r.hash};
                views(t)[r.id]=view(t->entries[r.id]);
                t->buckets[r.slot]=r.id;
                t->count=r.id;
                return r.id;
            }
        }
        ScSymId sc_intern(ScInterner *t,const char *s) {return sc_intern_n(t,s,strlen(s));}
        const char *sc_intern_str(const ScInterner *t,ScSymId id) {return id && id<=t->count ? t->entries[id].str : "";}
        size_t sc_intern_len(const ScInterner *t,ScSymId id) {return id && id<=t->count ? t->entries[id].len : 0;}
    ),nullptr) && !*su_space(s);
}

/* Canonical private identities in src/common/intern.sc. Each call must
 * resolve to the same definition, including both probing paths. */
#define SU_PRIVATE(name) msc11_tu_7372632f636f6d6d6f6e2f696e7465726e2e7363_n_##name
#define SU_INITIAL SU_PRIVATE(4d41585f494e495449414c)
#define SU_TABLE SU_PRIVATE(4d41585f5441424c45)
#define SU_POWER SU_PRIVATE(706f7765725f6f665f74776f)
#define SU_ALLOC SU_PRIVATE(616c6c6f636174696f6e)
#define SU_HASH SU_PRIVATE(7370656c6c696e675f68617368)
#define SU_EQUAL SU_PRIVATE(73616d655f74657874)
#define SU_UPDATE(x,t,op,y) (void)(({ auto _sc_p=&(x); auto _sc_b=+(y); (*_sc_p)=(t)((*_sc_p) op _sc_b); }))
#define SU_STEP SU_SET(slot=((slot+1)&mask))

static bool su_intern_core(const char *unit) {
    const char *s = strstr(unit,"[[gnu::visibility(\"hidden\")]] struct StoragePlan arena_append(");
    return s && su_types(unit) && su_take(&s, SU_TEXT(
        SU_APPEND;
        SU_ARG static const uint32_t SU_INITIAL=1073741824U;
        SU_ARG static const uint32_t SU_TABLE=2147483648U;
        SU_ARG static bool SU_POWER(SU_ARG size_t n) {
            return ((SU_CMP(n,!=,0) && SU_CMP(n,<=,SU_TABLE)) && SU_CMP((n&(n-1)),==,0));
        }
        SU_ARG static size_t SU_ALLOC(SU_ARG size_t count,SU_ARG size_t width) {
            if SU_TEST((SU_CMP(width,==,0) || SU_CMP(count,>,SU_DIV(18446744073709551615UL,/,width)))) return 0;
            return (count*width);
        }
        SU_API struct StorageTables storage_init(SU_ARG uint32_t requested,SU_ARG size_t stride) {
            struct StorageTables sizes={};
            if SU_TEST(SU_CMP(requested,>,SU_INITIAL)) return sizes;
            uint32_t cap=16;
            while SU_TEST(SU_CMP(cap,<,requested)) SU_UPDATE(cap,uint32_t,*,2);
            SU_SET(sizes.entries=cap);
            SU_SET(sizes.buckets=(cap*2));
            SU_SET(sizes.entry_bytes=SU_ALLOC(cap,stride));
            SU_SET(sizes.bucket_bytes=SU_ALLOC(sizes.buckets,sizeof(uint32_t)));
            return sizes;
        }
        SU_ARG static uint64_t SU_HASH(SU_ARG sc_slice_c_uint8_t text) {
            uint64_t hash=14695981039346656037ULL;
            for (size_t i=0; (SU_CMP(i,<,text.len))!=0; SU_SET(++i)) {
                SU_UPDATE(hash,uint64_t,^,text.ptr[i]);
                SU_UPDATE(hash,uint64_t,*,1099511628211ULL);
            }
            return hash;
        }
        SU_ARG static bool SU_EQUAL(SU_ARG sc_slice_c_uint8_t a,SU_ARG sc_slice_c_uint8_t b) {
            if SU_TEST(SU_CMP(a.len,!=,b.len)) return false;
            for (size_t i=0; (SU_CMP(i,<,a.len))!=0; SU_SET(++i)) {
                if SU_TEST(SU_CMP(a.ptr[i],!=,b.ptr[i])) return false;
            }
            return true;
        }
        SU_API bool storage_rehash(SU_ARG sc_slice_c_struct_StorageEntry live,SU_ARG sc_slice_uint32_t fresh) {
            if SU_TEST((((!SU_POWER(fresh.len)) || SU_CMP(live.len,==,0)) || SU_CMP(live.len,>,fresh.len))) return false;
            uint32_t mask=(((uint32_t)(fresh.len))-1);
            for (uint32_t id=1; (SU_CMP(id,<,live.len))!=0; SU_SET(++id)) {
                uint32_t slot=(((uint32_t)(live.ptr[id].hash))&mask);
                size_t steps=0;
                while SU_TEST(SU_CMP(SU_AT(fresh,slot),!=,0)) {
                    if SU_TEST(SU_CMP(({(++steps);}),==,fresh.len)) return false;
                    SU_STEP;
                }
                SU_SET(SU_AT(fresh,slot)=id);
            }
            return true;
        }
    ),nullptr) && su_take(&s, SU_TEXT(
        SU_API struct StorageResult storage_intern(SU_ARG sc_slice_c_struct_StorageEntry live, SU_ARG uint32_t count,
                SU_ARG size_t capacity, SU_ARG size_t stride, SU_ARG sc_slice_c_uint32_t buckets,
                SU_ARG sc_slice_uint8_t bytes, SU_ARG size_t used, SU_ARG size_t standard, SU_ARG sc_slice_c_uint8_t text) {
            struct StorageResult r={.status=ST_INVALID};
            uint64_t next=(((uint64_t)(count))+1ULL);
            if SU_TEST(((!SU_POWER(buckets.len)) || (!SU_POWER(capacity)))) return r;
            if SU_TEST(SU_CMP((next*10ULL),>=,(((uint64_t)(buckets.len))*7ULL))) {
                if SU_TEST(SU_CMP(buckets.len,>,SU_DIV(SU_TABLE,/,2))) return r;
                SU_SET(r.growth.buckets=(((uint32_t)(buckets.len))*2));
                if SU_TEST(SU_CMP(r.growth.buckets,<=,count)) return r;
                SU_SET(r.growth.bucket_bytes=SU_ALLOC(r.growth.buckets,sizeof(uint32_t)));
                if SU_TEST(SU_CMP(r.growth.bucket_bytes,!=,0)) SU_SET(r.status=ST_BUCKETS);
                return r;
            }
            if SU_TEST((SU_CMP(live.len,!=,next) || SU_CMP(count,>=,capacity))) return r;
            SU_SET(r.hash=SU_HASH(text));
            uint32_t mask=(((uint32_t)(buckets.len))-1);
            uint32_t slot=(((uint32_t)(r.hash))&mask);
            size_t steps=0;
            while SU_TEST(SU_CMP(SU_AT(buckets,slot),!=,0)) {
                uint32_t id=SU_AT(buckets,slot);
                if SU_TEST((SU_CMP(id,>,count) || SU_CMP(({(++steps);}),>,count))) return r;
                if SU_TEST((SU_CMP(SU_AT(live,id).hash,==,r.hash) && SU_EQUAL(SU_AT(live,id).text,text))) {
                    SU_SET(r.status=ST_FOUND); SU_SET(r.id=id); return r;
                }
                SU_STEP;
            }
            if SU_TEST(SU_CMP(next,>=,capacity)) {
                if SU_TEST(SU_CMP(capacity,>,SU_DIV(SU_TABLE,/,2))) return r;
                SU_SET(r.growth.entries=(((uint32_t)(capacity))*2));
                if SU_TEST(SU_CMP(next,>=,r.growth.entries)) return r;
                SU_SET(r.growth.entry_bytes=SU_ALLOC(r.growth.entries,stride));
                if SU_TEST(SU_CMP(r.growth.entry_bytes,!=,0)) SU_SET(r.status=ST_ENTRIES);
                return r;
            }
            SU_SET(r.id=((uint32_t)(next))); SU_SET(r.slot=slot);
            SU_SET(r.append=arena_append(bytes,used,standard,text));
            SU_SET(r.status=r.append.status);
            return r;
        }
    ),nullptr) && !*su_space(s);
}

/* A successful comparison loop bounds both raw text reads by equal
 * lengths. Rehash reads live[id] only for 1 <= id < live.len. All
 * other table reads and both destination writes require SU_AT. */
static bool su_admit(const char *const u[4]) {
    ArenaRule r;
    return su_intern_host(u[0]) && su_intern_core(u[1]) && su_decode_arena(u[2],u[3],&r) &&
           r.complement && r.end && r.advance && r.base && r.capacity && r.fresh && r.multiply && r.zero;
}

static bool su_controls(const char *const u[4], const char *intern, const char *arena) {
    if (!su_admit(u) || !strstr(intern,"ScSymId sc_intern_n(ScInterner *intern,") ||
        !strstr(arena,"static void sc_arena_oom(void) {")) return false;
    /* Exercise both libc expansions on either host, including the closing
     * delimiter so a matching prefix cannot hide an extra operand. */
    static const struct { const char *text; bool valid; } limits[] = {
        {"if (len == (18446744073709551615UL))",true},
        {"if (len == (0xffffffffffffffffu))",true},
        {"if (len == (18446744073709551614UL))",false},
        {"if (len == (0xfffffffffffffffeu))",false},
        {"if (len == (0xffffffffffffffffull))",false},
        {"if (len == 0xffffffffffffffffu)",false},
        {"if (len == (0xffffffffffffffffu) - 1)",false},
    };
    for (size_t i=0;i<sizeof limits/sizeof *limits;++i) {
        const char *s=limits[i].text;
        bool accepted=su_take(&s,"if (len == SU_MAX_)",nullptr) && !*su_space(s);
        if (accepted!=limits[i].valid) {
            fprintf(stderr,"REJECT storage limit control '%s'\n",limits[i].text);
            return false;
        }
    }
    const char *trial[4] = {u[0],u[1],u[2],u[3]};
    for (unsigned i=0;i<4;i++) {
        trial[i]=i<2 ? intern : arena;
        if (su_admit(trial)) return false;
        trial[i]=u[i];
    }
    /* Substitute each occurrence separately, including all eight checked
     * subscripts and both probe steps. No vacuous successful controls. */
    static const struct { unsigned unit; const char *from,*to; unsigned sites; } changes[] = {
        {0,"sizeof(ScInternEntry) + sizeof(struct StorageEntry)","sizeof(ScInternEntry)",1},
        {0,"t->entries + t->entry_cap","t->entries + t->count",1},
        {0,"(size_t)t->count + 1","(size_t)t->count",1},
        {0,"entry.str, entry.len","entry.str, 0",1},
        {0,"calloc(1, sizes.entry_bytes)","calloc(1, sizes.entries)",1},
        {0,"calloc(1, sizes.bucket_bytes)","calloc(1, sizes.buckets)",2},
        {0,"if (!storage_rehash","if (storage_rehash",1},
        {0,"free(t->buckets);","free(t->entries);",2},
        {0,"realloc(t->entries, sizes.entry_bytes)","realloc(t->entries, sizes.entries)",1},
        {0,"views(t)[id] = view(fresh[id])","views(t)[id] = view(fresh[0])",1},
        {0,"head ? head->cap : 0","head ? head->used : 0",1},
        {0,"t->buckets, t->bucket_cap","t->buckets, t->entry_cap",1},
        {0,"case ST_FOUND: return r.id;","case ST_FOUND: break;",1},
        {0,"rehash(t, r.growth); continue;","rehash(t, r.growth); break;",1},
        {0,"grow_entries(t, r.growth); continue;","grow_entries(t, r.growth); break;",1},
        {0,"sc_storage_add_slab(t->arena, r.append.capacity);","break;",1},
        {0,"head->used = r.append.end","head->used = r.append.offset",1},
        {0,"head->data + r.append.offset","head->data + r.append.end",1},
        {0,"t->entries[r.id] =","t->count = r.id; t->entries[r.id] =",1},
        {0,"views(t)[r.id] = view(t->entries[r.id]);","",1},
        {0,"t->buckets[r.slot] = r.id;","t->buckets[0] = r.id;",1},
        {0,"t->count = r.id;","t->count = r.slot;",1},
        {0,"id <= t->count","id < t->count",3},
        {1,"if (_sc_i >= _sc_s.len) __builtin_trap();","if (_sc_i > _sc_s.len) __builtin_trap();",6},
        {1,"static bool msc11_tu_","static _Bool msc11_tu_",2},
        {1,"return true;","return 1;",2},
        {1,"return false;","return 0;",4},
        {1,"1073741824U;","1073741825U;",1},
        {1,"2147483648U;","2147483649U;",1},
        {1,"(n & (n - 1))","(n & (n + 1))",1},
        {1,"(count * width)","(count + width)",1},
        {1,"14695981039346656037ULL","14695981039346656036ULL",1},
        {1,"1099511628211ULL","1099511628210ULL",1},
        {1,"+(b.ptr[i])","+(a.ptr[i])",1},
        {1,"live.ptr[id].hash","live.ptr[0].hash",1},
        {1,"((slot + 1) & mask)","((slot + 2) & mask)",2},
        {1,"})) = id","})) = 0",1},
        {1,"(next * 10ULL)","(next * 9ULL)",1},
        {1,"(buckets.len)) * 7ULL","(buckets.len)) * 8ULL",1},
        {1,"r.growth.entries, stride","r.growth.entries, 1",1},
        {1,"r.growth.buckets, sizeof(uint32_t)","r.growth.buckets, 1",1},
        {1,"r.append = arena_append(bytes, used","r.append = arena_append(bytes, 0",1},
        {1,"r.status = r.append.status","r.status = ST_OK",1},
        {2,"malloc(capacity)","malloc(capacity - 1)",1},
        {2,".cap = capacity",".cap = 0",1},
        {2,"sc_storage_add_slab(arena, p.capacity)","sc_storage_add_slab(arena, p.size)",1},
        {2,"arena->head->used = p.end","arena->head->used = p.offset",1},
        {2,"arena->head->data + p.offset","arena->head->data + p.end",1},
        {2,"memset(dst.ptr, 0, dst.len)","memset(dst.ptr, 0, count)",1},
        {3,"count * width","count + width",1},
        {3,"alignment - rem","rem",1},
        {3,"+(size); auto _sc_cmp_b = +((capacity - start))","+(start); auto _sc_cmp_b = +((capacity - start))",1},
        {3,"p.end = size","p.end = 0",1},
        {3,"_sc_cmp_x < _sc_cmp_y; })) != 0) ? (size)","_sc_cmp_x > _sc_cmp_y; })) != 0) ? (size)",1},
        {3,"if (_sc_i >= _sc_s.len) __builtin_trap();","",2},
        {3,"text.len, 1, true","text.len, 1, false",1},
        {3,"text.len, 1, true","text.len, 1, 1",1},
        {3,"+(ST_OK)","+(ST_SLAB)",1},
        {3,"_sc_lo > _sc_hi || _sc_hi > _sc_b.len","false",1},
        {3,"_sc_b.ptr + _sc_lo","_sc_b.ptr + _sc_hi",1},
    };
    static char changed[BU_RAW+128];
    unsigned total=0;
    for (size_t i=0;i<sizeof changes/sizeof *changes;++i) {
        unsigned k=changes[i].unit, hits=0;
        const char *from=changes[i].from,*to=changes[i].to;
        for (const char *p=strstr(u[k],from);p;p=strstr(p+1,from)) {
            size_t start=(size_t)(p-u[k]);
            if (strlen(u[k])+strlen(to)>=sizeof changed) return false;
            memcpy(changed,u[k],start);
            strcpy(changed+start,to);
            strcpy(changed+start+strlen(to),p+strlen(from));
            trial[k]=changed;
            if (su_admit(trial)) return false;
            trial[k]=u[k];
            ++hits;
        }
        if (hits!=changes[i].sites) {
            fprintf(stderr,"REJECT storage control '%s' hit %u sites\n",from,hits);
            return false;
        }
        total+=hits;
    }
    printf("PASS storage composition: %u mutations and 4 Stage 0 substitutions rejected\n",total);
    return su_admit(u);
}
#endif
#endif
