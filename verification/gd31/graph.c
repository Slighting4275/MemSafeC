/* Reconcile production recursion independently of the row proof order.
   An edge below names the caller actually requiring the input. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {unsigned need,use;const char *caller,*callee,*fact;} Edge31;
static const Edge31 obligations[]={
    {1,7,"sc_pp_process_file","sc_lex_file","raw prefix"},
    {2,5,"sc_pp_expand","sc_pp_expand_macro","writes"},
    {3,5,"sc_pp_expand_arg","sc_pp_expand","slices"},
    {5,3,"sc_pp_substitute","sc_pp_expand_arg","surviving descriptors"},
    {3,9,"sc_pp_substitute","sc_pp_arg_tokens","slices"},
    {5,9,"sc_pp_substitute","sc_pp_substitute","nested frame"},
    {4,9,"sc_pp_substitute","sc_pp_expand_arg","guard balance"},
    {6,12,"sc_pp_paste","sc_pp_text","borrowed bytes"},
    {12,6,"sc_pp_paste","sc_lex_file","current inverse"},
    {9,12,"sc_pp_substitute","sc_pp_finish_pastes","optional prefix"},
    {12,9,"sc_pp_substitute","sc_pp_add_replacement","fold result"},
    {5,12,"sc_pp_expand_macro","sc_pp_finish_pastes","protected remainder"},
    {12,5,"sc_pp_expand","sc_pp_expand_macro","durable tokens"},
    {5,7,"sc_pp_expand_line","sc_pp_expand","resumed stack"},
    {6,7,"sc_pp_expand_source","sc_pp_expand_line","suffix"},
    {9,7,"sc_pp_substitute","sc_pp_expand_arg","argument result"},
    {7,10,"sc_run_bindgen","sc_parse","complete stream"},
    {10,8,"sc_parse","sc_check_source_tokens","cursor budget"},
    {8,11,"sc_run_bindgen","sc_bindgen_emit_type","type graph"},
    {7,11,"sc_run_bindgen","sc_preprocess_file","partial or complete heap"}
};
#define REQUIRE(c) do{if(!(c)){fprintf(stderr,"dependency %d\n",__LINE__);exit(1);}}while(0)
static char name[128][100];
static unsigned n;
static unsigned index31(const char *s){
    for(unsigned i=0;i<n;i++)if(!strcmp(s,name[i]))return i;
    REQUIRE(n<128&&strlen(s)<100);
    strcpy(name[n],s);
    return n++;
}
static void close31(unsigned count,bool a[][128]){
    for(unsigned k=0;k<count;k++)for(unsigned i=0;i<count;i++)if(a[i][k])
        for(unsigned j=0;j<count;j++)a[i][j]|=a[k][j];
}
int main(void){
    FILE *f=fopen("build/gd20/graph.tsv","r");REQUIRE(f);
    bool linked[sizeof obligations/sizeof *obligations]={};
    char line[1024],a[100],b[100],file[256];
    while(fgets(line,sizeof line,f)){
        REQUIRE(sscanf(line,"%255s%99s%99s",file,a,b)==3);
        for(size_t i=0;i<sizeof linked;i++)if(!strcmp(a,obligations[i].caller)&&!strcmp(b,obligations[i].callee))
            linked[i]=true;
    }
    REQUIRE(!ferror(f)&&!fclose(f));
    static bool rows[13][128],calls[128][128];
    for(size_t i=0;i<sizeof linked;i++){
        Edge31 e=obligations[i];
        REQUIRE(linked[i]&&!rows[e.need][e.use]);
        rows[e.need][e.use]=true;
        printf("P%02u\tP%02u\t%s\t%s\t%s\n",e.need,e.use,e.caller,e.callee,e.fact);
    }
    close31(13,rows);
    for(int i=1;i<13;i++){
        bool mutual=i==3||i==5||i==6||i==9||i==12;
        REQUIRE(rows[i][i]==mutual&&((i==11)||rows[i][11]));
        if(mutual)REQUIRE(rows[i][12]&&rows[12][i]);
    }
    f=fopen("build/gd27/child.tsv","r");REQUIRE(f);
    unsigned pairs=0,sites=0,byvalue=0;
    while(fgets(line,sizeof line,f))if(!strncmp(line,"pair\t",5)){
        unsigned count,mask;
        char kind[80];
        REQUIRE(sscanf(line,"pair%99s%99s%u%u%79s",a,b,&count,&mask,kind)==5&&count>0);
        unsigned x=index31(a),y=index31(b);
        REQUIRE(!calls[x][y]);
        calls[x][y]=true;
        sites+=count;pairs++;byvalue+=!strcmp(kind,"by-value");
    }
    REQUIRE(!ferror(f)&&!fclose(f)&&pairs==76&&sites==101&&byvalue==3);
    close31(n,calls);
    unsigned recursive=0;
    for(unsigned i=0;i<n;i++)if(calls[i][i]){
        REQUIRE(!strcmp(name[i],"sc_pp_expand")||!strcmp(name[i],"sc_pp_expand_macro")||
                !strcmp(name[i],"sc_pp_substitute")||!strcmp(name[i],"sc_pp_expand_arg"));
        printf("recursive\t%s\n",name[i]);recursive++;
    }
    REQUIRE(recursive==4);
    puts("mutual\tP03 P05 P06 P09 P12\tjoint induction needed\tthen P07 P10 P08 P11");
    return ferror(stdout);
}
