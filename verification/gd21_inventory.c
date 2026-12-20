/* Keep the GD20 slice predicate unchanged. A theorem match means a local
 * write instance under its input relation. No other site is excluded. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { const char *fn,*expr,*type,*region,*rule; } Binding;
static const Binding bindings[]={
    {"sc_arena_new_chunk","BinaryOperator ->data chunk","uint8_t *","fresh header.data","extent"},
    {"sc_arena_new_chunk","BinaryOperator ->cap chunk","size_t","fresh header.cap","extent"},
    {"sc_arena_new_chunk","BinaryOperator ->used chunk","size_t","fresh header.used","extent"},
    {"sc_arena_new_chunk","BinaryOperator ->next chunk","ScArenaChunk *","fresh header.next","extent"},
    {"sc_arena_alloc_aligned","BinaryOperator ->head arena","ScArenaChunk *","arena.head","chain"},
    {"sc_arena_alloc_aligned","BinaryOperator ->next chunk","ScArenaChunk *","new header.next","chain"},
    {"sc_arena_alloc_aligned","BinaryOperator ->used chunk","size_t","new header.used","extent"},
    {"sc_arena_alloc_aligned","BinaryOperator ->used ->head arena","size_t","head.used","extent"},
    {"sc_arena_calloc_aligned","CallExpr memset ptr","bytes","new slice","typed-frame"},
    {"sc_arena_strndup","CallExpr memcpy dst","char[]","new string prefix","typed-frame"},
    {"sc_arena_strndup","BinaryOperator [] dst len","char","new string end","typed-frame"},
    {"sc_intern_rehash","BinaryOperator [] new_buckets slot","ScSymId","calloc replacement[slot]","probe"},
    {"sc_intern_n","BinaryOperator [] ->entries intern id","ScInternEntry","entries[id]","interner"},
    {"sc_intern_n","BinaryOperator [] ->buckets intern slot","ScSymId","buckets[slot]","interner"},
    {"sc_intern_n","UnaryOperator ->count intern","uint32_t","fe.intern.count","probe"},
    {"sc_parse_block_item","UnaryOperator ->local_tag_count p","size_t","parser.count","insert"},
    {"sc_parse_block_item","BinaryOperator * decl","ScDecl","fresh arena decl","insert"},
    {"sc_parse_block_item","BinaryOperator * tag","ScLocalTag","fresh arena tag","insert"},
    {"sc_parse_block_item","BinaryOperator ->all_local_tags p","const ScLocalTag *","parser.all","history"},
    {"sc_parse_block_item","BinaryOperator ->local_tags p","const ScLocalTag *","parser.local","history"},
    {"sc_parse","BinaryOperator [] decls count","ScDecl *","realloc prefix[count]","copy"},
    {"sc_parse","BinaryOperator ->decl_count out_tu","size_t","units[i].decl_count","suffix"},
    {"sc_parse","BinaryOperator [] ->decls out_tu index","ScDecl *","unit[remaining-1]","suffix"},
    {"sc_parse","CallExpr memcpy ->decls out_tu .local_tag_count p","ScDecl *[]","unit[T,N)","copy"},
    {"frontend_parse","CompoundAssignOperator total","size_t","total","copy"},
    {"frontend_parse","CompoundAssignOperator at","size_t","at","copy"},
    {"frontend_parse","CallExpr memcpy .decls ->tu fe at","ScDecl *[]","merged[at,at+n)","copy"}
};
static char names[2048][160];
static unsigned used;
static bool inside(const char *s){
    for(unsigned i=0;i<used;i++)if(!strcmp(s,names[i]))return true;
    return false;
}
static bool memcall(const char *s) {
    const char *targets[]={"memcpy","memset","memmove","free","realloc"};
    char f[160];
    if(sscanf(s," CallExpr %159s",f)!=1)return false;
    for(unsigned i=0;i<5;i++)if(!strcmp(f,targets[i]))return true;
    return false;
}
int main(int argc,char **argv){
    if(argc!=5)return 4;
    FILE *result=fopen(argv[1],"r"),*effects=fopen(argv[2],"r"),*writes=fopen(argv[3],"w"),
         *calls=fopen(argv[4],"w");
    if(!result||!effects||!writes||!calls)return 4;
    char line[8192],kind[160],name[160];
    unsigned denominator=0;
    while(fgets(line,sizeof line,result)){
        if(sscanf(line,"slice callers=%*u write candidates=%u",&denominator)==1)continue;
        if(sscanf(line,"%159s %159s",kind,name)!=2)continue;
        if(strcmp(kind,"reachable")&&strcmp(kind,"caller"))continue;
        if(used>=2048)return 3;
        if(!inside(name))strcpy(names[used++],name);
    }
    if(ferror(result)||fclose(result)||denominator!=6723)return 2;
    unsigned total=0,bound=0,other=0,unresolved=0;
    bool seen[sizeof bindings/sizeof *bindings]={};
    fputs("unit\trow\tfile\tfunction\tkind\tprojection\tstatus\ttype\tregion\trule\tapplicability\n",writes);
    fputs("unit\trow\tfile\tcaller\tprojection\tcontract\n",calls);
    while(fgets(line,sizeof line,effects)){
        char *a[8];
        if(!strchr(line,'\n'))return 3;
        for(unsigned i=0;i<8;i++)if(!(a[i]=strtok(i?nullptr:line,"\t\n")))return 5;
        if(!inside(a[3])||!strcmp(a[4],"control"))continue;
        char *expr=a[5]+strspn(a[5]," ");
        if(!strcmp(a[4],"call")){
            fprintf(calls,"%s\t%s\t%s\t%s\t%s\t%s\n",a[0],a[1],a[2],a[3],expr,
                    strstr(expr,"sc_arena_")||strstr(expr,"sc_intern")?"inspect shared owner":"open");
            if(!memcall(expr))continue;
        }
        total++;
        fprintf(writes,"%s\t%s\t%s\t%s\t%s\t%s\t",a[0],a[1],a[2],a[3],a[4],expr);
        const Binding *match=nullptr;
        for(unsigned i=0;i<sizeof bindings/sizeof *bindings;i++)
            if(!strcmp(a[3],bindings[i].fn)&&!strcmp(expr,bindings[i].expr)){
                if(seen[i])return 2;
                seen[i]=true;match=&bindings[i];
            }
        if(match){
            bound++;
            fprintf(writes,"conditional\t%s\t%s\t%s\tcaller owns live layout, aliases respect frame and input invariant\n",
                    match->type,match->region,match->rule);
        }else{
            bool relevant=strcmp(a[6],"open")||!strcmp(a[3],"sc_parse")||
                !strcmp(a[3],"sc_parse_block_item")||!strcmp(a[3],"frontend_parse")||
                !strncmp(a[3],"sc_intern",9)||!strncmp(a[3],"sc_arena_",9);
            if(relevant)unresolved++;else other++;
            fprintf(writes,"%s\t?\t?\t-\talias, extent, lifetime or relevance open\n",
                    relevant?"unresolved":"unclassified");
        }
    }
    if(ferror(effects)||fclose(effects)||fclose(writes)||fclose(calls))return 4;
    printf("writes\t%u\tconditional=%u\tunresolved=%u\tunclassified=%u\n",total,bound,unresolved,other);
    return total!=denominator||bound!=sizeof bindings/sizeof *bindings;
}
