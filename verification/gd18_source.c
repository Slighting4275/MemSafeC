#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gd16_subject.h"
#include "gd18_kernel.h"

static size_t token(const char *s){
    if(!*s)return 0;
    if(isalnum((unsigned char)*s)||*s=='_'){
        size_t i=1;
        while(isalnum((unsigned char)s[i])||s[i]=='_')++i;
        return i;
    }
    if(s[1]&&((s[1]=='='&&strchr("=<>!|&^+-*/%",*s))||
       (s[0]==s[1]&&strchr("+-><&|",*s))||(*s=='-'&&s[1]=='>')))return 2;
    return 1;
}
static bool take(const char **cursor,const char *rule){
    const char *s=*cursor;
    while(true){
        rule+=strspn(rule," \t\r\n");
        if(!*rule){*cursor=s;return true;}
        s+=strspn(s," \t\r\n");
        size_t n=token(rule);
        if(n!=token(s)||memcmp(s,rule,n))return false;
        s+=n;rule+=n;
    }
}
static void match(const char **s,const char *rule){
    if(!take(s,rule)){
        fprintf(stderr,"unsupported %.160s\nexpected %.160s\n",*s,rule);
        exit(2);
    }
}
static bool choice(const char **s,const char *a,const char *b){
    if(take(s,a))return true;
    match(s,b);return false;
}
#define EXPECT(...) match(&p,#__VA_ARGS__)
#include "gd18_collect.h"

static const char *locate(const char *s,const char *key,unsigned expected){
    const char *first=strstr(s,key);
    unsigned n=0;
    for(const char *p=first;p;p=strstr(p+strlen(key),key))n++;
    if(n!=expected){fprintf(stderr,"%s occurred %u times\n",key,n);exit(2);}
    return first;
}
static void edge(Exports *g,unsigned from,unsigned to,const char **p,const char *decl){
    match(p,decl);
    g->links[from]|=1u<<to;
}
static Exports graph(const char *s){
    Exports g={};
    const char *p=s;
    EXPECT(typedef struct ScLoanRange { uint32_t first; uint32_t width; bool weak;
        bool writes_through; uint16_t written_field; bool copied; bool derived; bool direct;
        uint32_t root; uint32_t input; uint32_t below; uint32_t object;);
    edge(&g,RANGE,RANGE,&p,"struct ScLoanRange *next;");
    EXPECT(}ScLoanRange;
        static inline uint32_t sc_loan_object(uint32_t local, bool earlier) { return 1 + 2 * local + earlier; }
        static constexpr uint32_t SC_BELOW_ANY =);
    p=locate(p,"typedef struct ScLoanEffect {",1);
    EXPECT(typedef struct ScLoanEffect {);
    edge(&g,EFFECT,RANGE,&p,"ScLoanRange *sources; ScLoanRange *destinations;");
    EXPECT(bool returned_parent; bool taken; bool issues; bool is_mut; bool may_copy;);
    edge(&g,EFFECT,EFFECT,&p,"struct ScLoanEffect *next;");
    EXPECT(}ScLoanEffect; typedef struct ScLoanCall {);
    edge(&g,CALL,VECTOR,&p,"ScLoanRange **reads;");
    g.links[VECTOR]=1u<<RANGE;
    edge(&g,CALL,FLAGS,&p,"const bool *arg_writes;");
    edge(&g,CALL,EFFECT,&p,"ScLoanEffect *effects;");
    EXPECT(bool issues_loan; uint32_t issued; }ScLoanCall; typedef struct ScLoanFlow {);
    edge(&g,FLOW,RANGE,&p,"ScLoanRange *inputs; ScLoanRange *outputs;");
    EXPECT(uint32_t width; bool age_allocation;}ScLoanFlow;
           typedef struct ScDropTransfer {uint32_t from,to;);
    edge(&g,DROP,DROP,&p,"struct ScDropTransfer *next;");
    EXPECT(}ScDropTransfer;);
    const char *types[]={"ScLoanRange","ScLoanEffect","ScLoanRange *","ScLoanCall","ScLoanFlow","ScDropTransfer","bool"};
    unsigned counts[]={3,1,2,2,2,1,1};
    locate(s,"check->export_arena",13);
    locate(s,"check->export_arena = arena;",1);
    for(unsigned i=0;i<TYPES;i++){
        char buf[256];
        if(i!=FLAGS){
            snprintf(buf,sizeof buf,"sizeof(%s)",types[i]);
            locate(s,buf,counts[i]);
        }
        snprintf(buf,sizeof buf,"sc_arena_calloc_aligned((%s), %s, sizeof(%s), alignof(%s))",
                 i==FLAGS?"storage":"check->export_arena",i==FLAGS||i==VECTOR?"(s->call_arg_count)":"1",
                 types[i],types[i]);
        locate(s,buf,counts[i]);
        g.persistent|=1u<<i;
    }
    locate(s,"sc_arena_calloc_aligned((check->export_arena), (s->call_arg_count), sizeof(bool), alignof(bool))",1);
    locate(s,"call->arg_writes = arg_writes;",1);
    locate(s,"sc_region_range(check, &fn->incoming,",1);
    locate(s,"ScLoanRange **list = &check->export_fn->incoming;",1);
    /* The slot types are in the same arena. What they name belongs to the program. */
    locate(s,"sc_region_bind_holders(ScRegionCheck *check, ScArena *arena, ScMirFunc *fn) {",1);
    locate(s,"fn->loan_types = ((const ScType * *)sc_arena_calloc_aligned((arena), (fn->loan_slots),",1);
    locate(s,"->loan_types[",2);
    locate(s,"sc_region_leaf_holder(check, &stmt->drop_reads,",2);g.roots|=1u<<RANGE;
    locate(s,"s->loan_call = call;",2);g.roots|=1u<<CALL;
    locate(s,"s->loan_flow = flow;",2);g.roots|=1u<<FLOW;
    locate(s,"stmt->drop_transfers = row;",1);g.roots|=1u<<DROP;
    locate(s,"s->return_sources = ((bool *)sc_arena_calloc_aligned((storage)",1);g.roots|=1u<<FLAGS;
    locate(s,"*tail = row;",1);
    locate(s,"while (*tail != nullptr) tail = &(*tail)->next;",1);
    locate(s,".next = *list",2);
    p=locate(s,"sc_arena_init(&arena, 4096);",1);
    p=locate(p,".scratch = &arena",1);
    p=locate(p,"sc_region_bind_holders(&program.functions[i]",1);
    EXPECT(sc_region_bind_holders(&program.functions[i],storage,&prog->funcs[i]);
        for(size_t i=0;i<program.count;++i)(void)sc_region_solve(&program.functions[i],diag);
        for(size_t i=0;i<program.count;++i)sc_region_return_sources(storage,&program,program.functions[i].fn);
        for(size_t i=0;i<program.count;++i)free(program.functions[i].origins);
        sc_arena_destroy(&arena);return !sc_diag_has_errors(diag);});
    locate(s,"sc_arena_destroy(storage",0);
    return g;
}
/* Fil-C's glibc and musl headers spell UINT32_MAX in decimal and hex.
 * Include the comma so a sentinel followed by arithmetic cannot match. */
static bool take_drop_limit(const char **p){
    return take(p,"UINT32_MAX,")||
           take(p,"(4294967295U),")||take(p,"4294967295U,")||
           take(p,"(0xffffffffu),")||take(p,"0xffffffffu,");
}
static void check_drop_limits(void){
    static const struct {const char *text; bool valid;} cases[]={
        {"UINT32_MAX,",true},{"(4294967295U),",true},{"4294967295U,",true},
        {"(0xffffffffu),",true},{"0xffffffffu,",true},
        {"(0xfffffffeu),",false},{"4294967294U,",false},{"0,",false},
        {"(0xffffffffu)-1,",false},{"4294967295UL,",false}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        const char *p=cases[i].text;
        if(take_drop_limit(&p)!=cases[i].valid||(cases[i].valid&&*p)){
            fprintf(stderr,"unexpected GD18 drop limit result for %s\n",cases[i].text);
            exit(1);
        }
    }
}
/* What the value leads to is exported by the same two bits of its input, or
 * without a summary for all of it. Its own lanes follow, unchanged. */
static void deeper_reads(const char *s){
    const char *p=locate(s,"if (!precise) sc_region_drop_below(",1);
    match(&p,"if(!precise)sc_region_drop_below(check,state,stmt,view,0,");
    if(!take_drop_limit(&p)){
        fprintf(stderr,"unsupported %.160s\nexpected UINT32_MAX\n",p);
        exit(2);
    }
    match(&p,"true,diag);");
    EXPECT(for(uint32_t j=0;precise&&j<summary->input_count;++j){
        const ScRegionInput *in=&summary->inputs[j];
        bool writes=summary->mutates.words!=nullptr&&sc_bitset_test(&summary->mutates,SC_REGION_NULL+1+j);
        if(in->deep&&(writes||sc_bitset_test(&summary->reads,SC_REGION_NULL+1+j)))
            sc_region_drop_below(check,state,stmt,view,in->member,in->end,writes,diag);}
        for(uint32_t i=0;i<width;++i){);
    p=locate(s,"static void sc_region_drop_below(",1);
    p=locate(p,"bool written = writes",1);
    EXPECT(bool written=writes&&(lane==nullptr||sc_type_is_mut_borrow(lane));
        if(written)sc_region_mutations(check,&state[memory.slot+i],0);
        if(diag&&check->export_fn){
        sc_region_leaf_holder(check,&stmt->drop_reads,memory.slot+i,false);
        stmt->drop_reads->writes_through=written;}
        (void)sc_region_read_value(check,&state[memory.slot+i],diag,stmt->span););
}
static bool reads(const char *s){
    deeper_reads(s);
    const char *p=locate(s,"bool writes = !precise",1);
    match(&p,"bool writes = !precise");
    bool either=choice(&p,"||","&&");
    EXPECT((summary->mutates.words && sc_bitset_test(&summary->mutates, first+i));
        uint16_t field=precise&&writes?summary->written_fields[first+i-(SC_REGION_NULL+1)]:0;
        if(writes)sc_region_mutations(check,&state[view.slot+i],field););
    match(&p,"if(precise&&!sc_bitset_test(&summary->reads,first+i)");
    bool both=choice(&p,"&&","||");
    match(&p,"!writes)continue; if(diag&&check->export_fn){sc_region_leaf_holder(check,&stmt->drop_reads,");
    bool index=choice(&p,"view.slot+i","view.slot");
    match(&p,",false);stmt->drop_reads->writes_through=writes;stmt->drop_reads->written_field=field;}");
    for(unsigned mask=0;mask<64;mask++){
        bool exact=mask&1,read=mask&2,mutation=mask&4,exporting=mask&8,prior=mask&16,equal=mask&32;
        bool write=either?(!exact||mutation):(!exact&&mutation);
        bool skip=both?(exact&&!read&&!write):((exact&&!read)||!write);
        bool post=prior||(exporting&&!skip&&index&&equal);
        if(post!=(prior||(exporting&&equal&&(!exact||read||mutation))))return false;
        if(write!=(!exact||mutation))return false;
    }
    return true;
}
#include "gd18_export.h"
int main(int argc,char **argv){
    if(argc!=4)return 4;
    check_drop_limits();
    const char *p=subject(argv[2],"bool regions_ok = sc_check_regions(");
    EXPECT(bool regions_ok=sc_check_regions(arena,diag,prog);
        for(size_t i=0;i<prog->func_count;++i){sc_check_borrows_func(arena,diag,&prog->funcs[i]);}
        return regions_ok&&!sc_diag_has_errors(diag);});
    const char *s=subject(argv[1],"SC_MIR_INIT = 0,");
    domain(s);
    s=locate(s,"typedef struct ScLoanRange {",1);
    Exports g=graph(s);
    unsigned char cert[64];
    int status=replay18(argv[3],&g,cert);
    if(status)return status;
    Collector c=decode18(locate(s,"static bool sc_drop_path_add(",1));
    if(!collect18(c,cert)||!reads(s)||!copies(c)||!mutations(c,cert)||!publish(&g,cert+5))return 1;
    for(unsigned i=0;i<TYPES;i++)printf("class\t%u\tlinks\t%u\tclosure\t%u\tpersistent\t%u\n",
        i,g.links[i],cert[5+i],(g.persistent>>i)&1);
    puts("collector\tconditional\nreads\tsummary-relative\nhelper-union\tlocal\tconditional\nhelper-assign\tlocal\tconditional\npadding\tdischarged\tdischarged");
    return fflush(stdout)?4:0;
}
