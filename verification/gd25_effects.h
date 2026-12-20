/* Direct-call fixed point. Infer paths, never infer general memory safety
   from a closed list of names. Join equal static spellings conservatively. */
typedef struct {char name[160]; unsigned mask;} Name25;
static Name25 names25[3000];
static unsigned nn25;
static unsigned name25(const char *n){
    for(unsigned i=0;i<nn25;i++)if(!strcmp(n,names25[i].name))return i;
    if(nn25==3000||strlen(n)>=160)exit(3);
    strcpy(names25[nn25].name,n);
    return nn25++;
}
static unsigned scope25(const char *s){return names25[name25(s)].mask;}
static bool graph25(void){
    unsigned from[5100],to[5100],n=0;
    FILE *fp=fopen("build/gd20/graph.tsv","r");
    if(!fp)exit(4);
    char a[160],b[160],row[16384];
    while(fgets(row,sizeof row,fp)){
        if(n>=5100||sscanf(row,"%*s%159s%159s",a,b)!=2)return false;
        from[n]=name25(a);
        to[n++]=name25(b);
    }
    if(ferror(fp)||fclose(fp)||n!=5017)return false;
    const char *start[]={"sc_run_bindgen","sc_pp_process_file","sc_parse","sc_bindgen_emit_type",
        "sc_srcmgr_load_file","sc_lex_file","sc_diag_error","sc_pp_expand"};
    for(unsigned i=0;i<8;i++)names25[name25(start[i])].mask|=1u<<i;
    bool more;
    do{
        more=false;
        for(unsigned i=0;i<n;i++){
            unsigned before=names25[to[i]].mask;
            names25[to[i]].mask|=names25[from[i]].mask;
            more|=before!=names25[to[i]].mask;
        }
    }while(more);
    if(scope25("sc_enter_scope") || scope25("sc_arena_reset") || scope25("sc_review_attach") ||
       scope25("sc_intern_init")!=1 || scope25("sc_intern_destroy")!=1 ||
       scope25("sc_arena_destroy")!=1 || (scope25("sc_intern_n")&(8|16|64)) ||
       (scope25("sc_intern_n")&(1|2|4|32|128))!=(1|2|4|32|128) ||
       scope25("sc_srcmgr_load_file")&(32|64|128))return false;
    for(unsigned i=0;i<nn25;i++)if(names25[i].mask&1)
        printf("reachable25\t%s\t%u\n",names25[i].name,names25[i].mask);
    unsigned seen=0,sites=0;
    for(unsigned i=0;i<refcount24;i++){
        const Reference24 *r=refs24+i;
        unsigned mask=scope25(r->caller);
        if(r->category==2){
            sites++;
            /* GD24 insertion projection numbers start at 1. */
            if(!!(mask&1)!=(sites>=8&&sites<=20))return false;
        }
        if(!(mask&1))continue;
        printf("subject25\t%s\t%u\t%s\t%s\t%u\n",r->unit,r->row,r->caller,
               r->function,r->category==2?sites:0);
        ++seen;
    }
    printf("direct25\t%u/132\tinsertion=13/40\tno-direct-MIR-scope\n",seen);
    return sites==40;
}

/* v is the by-value, unaddressed uint32_t parameter of the closed
   sc_next_pow2 grammar. No pointers, calls, other writes or globals.
   This property requires no caller memory premise, including for the
   unreachable-from-bindgen v<=16 arm and the UINT32_MAX wrap case.
   It establishes the six local writer frames, not validity of users. */
static bool writers25(void){
    FILE *fp=fopen("build/gd20/effects.tsv","r");
    if(!fp)exit(4);
    char row[16384];
    const unsigned where[]={2128,2130,2136,2142,2148,2154};
    unsigned updates=0,unknown=0,projected=0,mutations=0;
    while(fgets(row,sizeof row,fp)){
        char *r[6];
        for(unsigned i=0;i<6;i++)if(!(r[i]=strtok(i?nullptr:row,"\t")))return false;
        if(!(scope25(r[3])&1)||!strcmp(r[4],"control"))continue;
        bool call=!strcmp(r[4],"call");
        if(call && strstr(r[5]," CallExpr ->")){
            if(strcmp(r[3],"sc_diag_suggest_edit")||!strstr(r[5],"->offer_edit diag"))return false;
            ++unknown;
        }
        if(!call && strstr(r[5],"->offer_edit")){
            if(strcmp(r[3],"sc_diag_init") || strcmp(r[5]," BinaryOperator ->offer_edit diag"))return false;
            ++mutations;
        }
        if(strcmp(r[2],"src/common/intern.c") ||
           (call && !strstr(r[5]," CallExpr free ") && !strstr(r[5]," CallExpr realloc ")))continue;
        ++projected;
        bool local=!strcmp(r[3],"sc_next_pow2");
        if(local){
            if(updates>=6 || strtoul(r[1],nullptr,10)!=where[updates] ||
               strcmp(r[4],updates?"update":"increment") ||
               strcmp(r[5],updates?" CompoundAssignOperator v":" UnaryOperator v"))return false;
            updates++;
        }
        printf("writer25\t%s\t%s\t%s\t%s\t%s\n",r[0],r[1],r[3],r[5],
            local?"universal-local-frame":"universal-open");
    }
    if(ferror(fp)||fclose(fp)||updates!=6||unknown!=1||mutations!=1||projected!=52)return false;
    if(UINT_MAX!=UINT32_MAX || cap25(16)!=16 || cap25(UINT32_MAX)!=0)return false;
    for(unsigned j=1;j<=16;j*=2)if(j>=sizeof(unsigned)*CHAR_BIT)return false;
    return true;
}
