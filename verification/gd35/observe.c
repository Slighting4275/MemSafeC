#define main original35
#include "gd34/derive.c"
#undef main
static_assert(sizeof(ScPpTokens)==24 && offsetof(ScPpTokens,data)==0);
static_assert(offsetof(ScPpTokens,len)==8 && offsetof(ScPpTokens,cap)==16);
static_assert(sizeof(ScPpToken)==88 && offsetof(ScMacroArg,expansion)==16);
#ifdef ORDER34
int main(int argc,char **argv){
    if(argc==3){evidence35=fopen(argv[2],"wbx");CHECK(evidence35);argc--;}
    int code=original35(argc,argv);
#else
int main(int argc,char **argv){
    if(argc>=3 && !strcmp(argv[1],"--record")){
        evidence35=fopen(argv[2],"wbx");CHECK(evidence35);
        argc-=2;argv+=2;
    }else if(argc>1 && !strncmp(argv[1],"--",2)){
        if(!strcmp(argv[1],"--omit-output"))fault35=OmitOutput35;
        else if(!strcmp(argv[1],"--duplicate-output"))fault35=DuplicateOutput35;
        else if(!strcmp(argv[1],"--loan"))fault35=Loan35;
        else if(!strcmp(argv[1],"--readonly"))fault35=ReadOnly35;
        else if(!strcmp(argv[1],"--stale"))fault35=StaleText35;
        else if(!strcmp(argv[1],"--stale-copy"))fault35=StaleCopy35;
        else if(!strcmp(argv[1],"--wrong-parent"))fault35=WrongParent35;
        else if(!strcmp(argv[1],"--late-parent"))fault35=LateParent35;
        else if(!strcmp(argv[1],"--wrong-source"))fault35=WrongSource35;
        else if(!strcmp(argv[1],"--false-growth"))fault35=FalseGrowth35;
        else return 2;
        argc--;argv++;
    }
    CHECK(argc==1 || (argc==2 && !strcmp(argv[1],"min")));
    minimal35=argc==2;
    int code=0;
    if(minimal35){
        proof33=stdout;
        FILE *f=tmpfile();
        CHECK(f && sc_run_bindgen("verification/gd35/min.h",f));
        forget_hides33();
        char text[1024]={};
        CHECK(!fflush(f)&&!fseek(f,0,SEEK_SET)&&fread(text,1,sizeof text-1,f)&&feof(f)&&!ferror(f)&&!fclose(f));
        printf("draft\n%s",text);
    }else code=original35();
#endif
    CHECK(!code && !active35 && !scope34 && !services34 && !live34 && !current33);
    CHECK(cuts35==(minimal35?1:15) && pops35==(minimal35?1:2));
    CHECK(!words35 && !call35.word && paste35==(minimal35?0:3));
    if(!minimal35)CHECK(via536==2 && via546==1 && via508==1);
    const unsigned expected[]={0,1,2,3,0,1,2,3,0,1,2,0,1,2,3};
    if(!minimal35)for(size_t i=0;i<cuts35;i++)CHECK(sites35[i]==expected[i]);
    CHECK(!misses35 || misses35==cuts35);
    CHECK(!line35 && resumed35==1 && embedded35==(minimal35?0:7) && withBacking35==(minimal35?0:3));
    if(outer35!=cuts35)return 76;
    CHECK(fault35==Normal35);
    CHECK(!expectedSource35);
    free(history35);
    TRACE35("end %zu %zu %zu\n",cuts35,pops35,paste35);
    if(evidence35)CHECK(!fclose(evidence35));
    return misses35?74:ferror(stdout);
}
