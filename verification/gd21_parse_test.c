#include "driver/frontend.h"
#include <string.h>
#include <stdio.h>
static bool run(size_t n){
    ScTargetInfo target;
    if(!sc_target_parse("x86_64-linux-gnu",&target))return false;
    char input[32000]="int f(void){struct A;struct A;{union A;}";
    size_t at=strlen(input);
    for(unsigned i=0;i<500;i++){
        int written=snprintf(input+at,sizeof input-at,"struct T%u;",i);
        if(written<1||(size_t)written>=sizeof input-at)return false;
        at+=written;
    }
    strcpy(input+at,"return 1;}\n");
    const char *last="int g(void){union B;return 2;}\n";
    ScFrontendSource sources[]={{"a.sc",input,strlen(input)},{"empty.sc","\n",1},{"b.sc",last,strlen(last)}};
    ScFrontend fe;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=sources,.source_count=n,.target=&target,.diagnostics=stderr});
    bool ok=sc_frontend_run(&fe,SC_STAGE_PARSED)==SC_STAGE_PARSED;
    if(!n)ok=ok&&!fe.tu.decl_count&&!fe.tu.decls;
    else{
        ok=ok&&fe.tu.decl_count==505&&fe.arena.head&&fe.arena.head->next&&fe.intern.bucket_cap>512;
        for(unsigned i=0;ok&&i<505;i++){
            ScDecl *d=fe.tu.decls[i];
            if(i==502||i==504)ok=d->kind==SC_DECL_FUNC&&!strcmp(sc_intern_str(&fe.intern,d->name),i==502?"f":"g");
            else{
                char name[80];
                snprintf(name,sizeof name,"_sc_local_tag_%u_%u",d->tag_input,i==503?0:i);
                ok=d->kind==SC_DECL_STRUCT&&d->record.is_forward&&d->record.is_union==(i==1||i==503)&&
                    !d->record.fields&&!d->record.field_count&&!strcmp(sc_intern_str(&fe.intern,d->name),name);
            }
        }
    }
    sc_frontend_destroy(&fe);
    return ok;
}
int main(void){return !run(0)||!run(3);}
