static bool atom_generate(FILE *out){
    fputs(atom_header,out);
    for(unsigned i=0;i<N_EXTRA;i++){
        const SimClause *c=extra+i;
        fprintf(out,"%s ZA",c->name);
        for(unsigned j=0;c->premises[j];j++){
            char k=c->premises[j];
            fprintf(out,"%c%c%c%c%cC%c%c",isupper((unsigned char)k)?'I':'M',
                    'A'+j,k,'A'+j,'B'+j,'A'+2*j,'B'+2*j);
        }
        fprintf(out,"Q%c%c\n",c->result,(int)('A'+2*strlen(c->premises)));
    }
    for(unsigned i=0;i<N_ATOMS;i++){
        const SimMachine *m=atoms+i;
        unsigned rows[16]={};
        for(unsigned j=0;j<16;j++)if(m->initial&(1u<<j))rows[j]=1u<<j;
        bool grew;
        do{
            grew=false;
            for(unsigned j=0;j<16;j++)for(unsigned k=0;k<16;k++)if(rows[j]&(1u<<k))
                for(unsigned a=0;m->alphabet[a];a++){
                    int s=m->source(j,a);
                    if(s==-1)continue;
                    int t=m->target(k,a);
                    if(s<0||s>=16||t<0||t>=16)return false;
                    if(!(rows[s]&(1u<<t))){grew=true;rows[s]|=1u<<t;}
                }
        }while(grew);
        fprintf(out,"%s ",m->name);
        for(unsigned j=0;j<16;j++)fprintf(out,"%04x",rows[j]);
        fputc('\n',out);
    }
    return !ferror(out);
}
static bool atom_registry(FILE *in,FILE *out){
    char line[512];
    if(!fgets(line,sizeof line,in))return false;
    bool seen[256]={};
    unsigned n=0;
    while(fgets(line,sizeof line,in)){
        unsigned char c=line[0];
        if(!c||line[1]!='\t'||!strchr(sim_atoms,c)||seen[c]||!strchr(line,'\n'))return false;
        unsigned fields=1;
        for(char *p=line;*p;p++)if(*p=='\t'){
            if(!p[1]||p[1]=='\t'||p[1]=='\n')return false;
            fields++;
        }
        if(fields!=11)return false;
        const char *tag=line;
        for(unsigned i=0;i<9;i++)tag=strchr(tag,'\t')+1;
        for(;;){
            if(*tag<'1'||*tag>'9')return false;
            if(*++tag=='\t')break;
            if(*tag++!=',')return false;
        }
        seen[c]=true;n++;
    }
    if(n!=24||strlen(sim_atoms)!=n||ferror(in))return false;
    fputs("version\tconstructor\tsort\tpremises\tprimitive\tchildren\n",out);
    bool present[256]={};
    for(unsigned i=0;i<SIM_CASES+N_EXTRA;i++){
        const SimClause *c=i<SIM_CASES?sim_language+i:extra+(i-SIM_CASES);
        char atoms_used[SIM_MAX+1]={},children[SIM_MAX+1]={};
        unsigned x=0,y=0;
        if(strlen(c->premises)>SIM_MAX)return false;
        for(const char *p=c->premises;*p;p++){
            unsigned char k=*p;
            if(seen[k]){atoms_used[x++]=k;if(i<SIM_CASES)present[k]=true;}
            else if(strchr(sim_domain,k))children[y++]=k;
            else return false;
        }
        fprintf(out,"%s\t%s\t%c\t%s\t%s\t%s\n",i<SIM_CASES?"v1":"PR1",c->name,c->result,
            *c->premises?c->premises:"-",x?atoms_used:"-",y?children:"-");
    }
    for(unsigned i=0;i<256;i++)if(present[i]!=seen[i])return false;
    return !ferror(out);
}
static bool atom_rejections(FILE *f){
    char data[4096];
    rewind(f);
    size_t n=fread(data,1,sizeof data-1,f);
    if(!feof(f)||ferror(f)||memchr(data,0,n))return false;
    data[n]=0;
    const char *sites[]={"external-terminal-explicit","fresh-keys","direct-root","plain-store",
        "IADAB","IBEB","MCwCD","place-compound","scalar-result","MDwDE","defer-step","two-argument-summary"};
    for(unsigned j=0;j<sizeof sites/sizeof *sites;j++){
        char *p=strstr(data,sites[j]);
        if(!p)return false;
        char saved=*p;*p='?';
        FILE *bad=tmpfile();
        if(!bad)return false;
        bool ok=fwrite(data,1,n,bad)==n&&!fflush(bad);
        rewind(bad);
        bool accepted=atom_replay(bad);
        *p=saved;
        if(fclose(bad)||!ok||accepted)return false;
    }
    return true;
}
static int atom_run(char **args,bool generate){
    FILE *f=fopen(args[0],generate?"wb":"rb");
    if(!f)return 2;
    bool ok=generate?atom_generate(f):(atom_replay(f)&&atom_rejections(f));
    if(fclose(f)||!ok)return 3;
    if(generate)return 0;
    static char unit[2*1024*1024];
    if(!read_preprocessed(args[1],unit,sizeof unit)||!atom_helpers(unit))return 4;
    if(!atom_laws(0)||atom_laws(1)||atom_laws(2)||atom_laws(3))return 5;
    const char *sites[]={"2147483647u","4294967295u","var_cap > (size_t)-1","scope = lc->scope->parent"};
    for(unsigned i=0;i<4;i++)if(!reject_cleanup_mutation(unit,sites[i],0,'X',atom_helpers))return 6;
    FILE *in=fopen(args[2],"r"),*out=fopen(args[3],"w");
    if(!in||!out||!atom_registry(in,out)||fclose(in)||fclose(out))return 7;
    puts("PASS primitive contracts: 24 symbols, 70 historical and 7 additional clauses, 4 closed relations, 27 negative checks");
    return 0;
}
