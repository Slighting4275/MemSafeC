#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

static void require(bool value) { if (!value) exit(1); }

/* The remainder of a chain is a free variable. Interpret a single
 * nonempty-head production, then check that its endpoint is the suffix
 * with all frame facts intact. A trap has no outgoing rule. */
enum Action { SAVE, DATA, HEADER, REQUEST, GUARD, ADVANCE };
static bool step(const unsigned *code, bool native, bool failure) {
    bool saved=false, data=true, header=true, issued=false, accepted=false;
    bool advanced=false, terminal=false;
    for (unsigned pc=0; pc<4; ++pc) {
        if (terminal || advanced) return false;
        switch (code[pc]) {
        case SAVE:
            if (!header || saved || !data) return false;
            saved=true;
            break;
        case DATA:
            if (native || !saved || !data) return false;
            data=false;
            break;
        case HEADER:
            if (native || data || !header) return false;
            header=false;
            break;
        case REQUEST:
            if (!native || !saved || issued) return false;
            issued=true;
            if (!failure) header=data=false;
            break;
        case GUARD:
            if (!issued || accepted) return false;
            if (failure) terminal=true;
            else accepted=true;
            break;
        case ADVANCE:
            if (!saved || data || header || (native && !accepted)) return false;
            advanced=true;
            break;
        default: return false;
        }
        if (terminal) break;
    }
    return failure ? terminal && !advanced && data && header :
                     !terminal && advanced && !data && !header;
}

static void check_drain(const char *path) {
    static char unit[1048576];
    FILE *file=fopen(path,"rb");
    if (!file) exit(4);
    size_t n=fread(unit,1,sizeof unit,file);
    if (ferror(file) || fclose(file)) exit(4);
    if (n==sizeof unit) exit(3);
    const char *head="static inline void sc_rt_arena_free(ScRtArena *a) {\n"
                     "    if (a == nullptr) abort();\n"
                     "    while (a->head != nullptr) {\n"
                     "        ScRtArenaChunk *cur = a->head;\n";
    const char *action[]={"        ScRtArenaChunk *next = cur->next;\n",
                         "        free(cur->data);\n","        free(cur);\n",
                         nullptr,nullptr,"        a->head = next;\n"};
    const char *p=strstr(unit,head);
    require(!memchr(unit,0,n) && p && !strstr(p+1,head));
    p+=strlen(head);
    unsigned code[4];
    for (unsigned i=0;i<4;++i) {
        unsigned j=0;
        while (j<6 && (!action[j] || strncmp(p,action[j],strlen(action[j])))) ++j;
        require(j<6);
        code[i]=j;
        p+=strlen(action[j]);
    }
    require(!strncmp(p,"    }\n}\n",8) && step(code,false,false));
}

static void induction(void) {
    /* A nonzero word has a nonzero bit. Close the prefix relation between
     * the decoded zero comparison and existence of such a witness. */
    for (unsigned v=0;v<4;++v) {
        bool zero=v&1, bit=v&2;
        require((zero && !bit)==!(!zero || bit));
    }
    unsigned admitted[2]={};
    for (unsigned n=0;n<1296;++n) {
        unsigned code[4], x=n;
        for (unsigned i=0;i<4;++i) { code[i]=x%6; x/=6; }
        admitted[0]+=step(code,false,false);
        admitted[1]+=step(code,true,false) && step(code,true,true);
    }
    require(admitted[0]==1 && admitted[1]==1);
    /* Arbitrary object in the live frame. A reservation is private until
     * initialization succeeds. A failed release has no ordinary successor.
     * The six input bits describe one object, not a bound on chain length. */
    for (unsigned v=0;v<64;++v) {
        bool live=v&1, owner=v&2, initialized=v&4, published=v&8;
        bool incident=v&16, current=v&32;
        if (published && !(initialized && live && owner && current)) continue;
        if (incident && !published) continue;
        for (unsigned op=0;op<4;++op) {
            bool create=op==0, release=op==1, recover=op==2;
            if ((create && (current || live || owner)) ||
                (release && (!published || incident))) continue;
            for (unsigned outcome=0;outcome<4;++outcome) {
                bool allocated=outcome&1, ready=outcome&2;
                bool done=create ? allocated && ready : allocated;
                bool terminal=!done && !recover;
                bool commit=create && done, remove=release && done;
                bool after_live=commit || (live && !remove);
                bool after_owner=commit || (owner && !remove);
                bool after_pub=commit || (published && !remove);
                bool after_init=commit || (initialized && !remove);
                bool after_current=commit || (current && !remove);
                require(!after_pub || (after_live && after_init && after_current && after_owner));
                require(!incident || after_pub);
                if (!done) require(after_live==live && after_owner==owner &&
                    after_pub==published && after_init==initialized && after_current==current);
                if (terminal) require(!commit && !remove);
                if (after_owner && !owner) require(allocated && ready && create);
            }
        }
    }
}

static char expected[4096];
static size_t used;
static void emit(const char *format,...) {
    va_list args;
    va_start(args,format);
    int n=vsnprintf(expected+used,sizeof expected-used,format,args);
    va_end(args);
    require(n>0 && (size_t)n<sizeof expected-used);
    used+=(size_t)n;
}

static unsigned serial;
static unsigned push(unsigned old,unsigned size,unsigned align) {
    emit("claim %u %u %u %u %u\n",++serial,old,size,align,size<4096?4096:size);
    return serial;
}
static void pop(unsigned id,unsigned next) {
    emit("data %u\nheader %u %u\n",id,id,next);
    if (!next) emit("empty\n");
}

static void derive(void) {
    used=serial=0;
    emit("GD11 1\n");
    for (unsigned early=0;early<2;++early) {
        unsigned outer=push(0,4,4), first=push(0,70000,1), second=push(first,90000,1);
        emit("mark D\n");
        pop(second,first);
        pop(first,0);
        if (!early) {
            emit("mark R\n");
            pop(push(0,4,4),0);
            emit("mark O\n");
        }
        pop(outer,0);
        emit("mark %c\n",early?'E':'N');
    }
    emit("exit 0\n");
    const unsigned size[]={0,90000,70000,0};
    for (unsigned mode=0;mode<2;++mode)
        for (unsigned i=0;i<4;++i)
            for (unsigned early=0;early<2;++early) {
                unsigned extent=i==3?65536:i?(size[i]+16+4095)/4096*4096:0;
                emit("native %u %u %u %d %s\n",mode,early,extent,i?-4:0,i||early?"D":"DRONDE");
            }
}

static bool valid(const char *bytes,size_t length) {
    return length==used && !memcmp(expected,bytes,length);
}

int main(int argc,char **argv) {
    if (argc<3 || argc>4) return 4;
    check_drain(argv[2]);
    FILE *file=fopen(argv[1],"rb");
    if (!file) return 4;
    char bytes[sizeof expected];
    size_t n=fread(bytes,1,sizeof bytes,file);
    if (ferror(file) || fclose(file)) return 4;
    if (n==sizeof bytes) return 3;
    induction();
    derive();
    if (!valid(bytes,n)) return 1;
    if (argc==4) {
        if (strcmp(argv[3],"--mutations")) return 2;
        clock_t start=clock();
        for (size_t i=0;i<n;++i) {
            bytes[i]^=1;
            require(!valid(bytes,n));
            bytes[i]^=1;
            require(!valid(bytes,i));
        }
        require(!valid(bytes,n+1));
        clock_t end=clock();
        for (unsigned i=0;i<10000;++i) { derive(); require(valid(bytes,n)); }
        printf("%zu refusals %.3f ms, derivation %.3f us\n",2*n+1,
            (end-start)*1000.0/CLOCKS_PER_SEC,(clock()-end)*100.0/CLOCKS_PER_SEC);
    }
    printf("GD11 %zu bytes, chain and publication rules passed\n",n);
}
