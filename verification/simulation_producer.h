/* Untrusted proof builder. Left-fold, one cut per selected premise. */
static bool sim_generate(FILE *out){
    fprintf(out,"%s\n",sim_contract);
    for(unsigned i=0;i<SIM_CASES;i++){
        const SimClause *c=sim_language+i;
        fprintf(out,"%c%c%s ZA",'!'+i/64,'!'+i%64,c->name);
        for(unsigned j=0;c->premises[j];j++){
            char k=c->premises[j];
            fprintf(out,"%c%c%c%c%cC%c%c",isupper((unsigned char)k)?'I':'M',
                    'A'+j,k,'A'+j,'B'+j,'A'+2*j,'B'+2*j);
        }
        fprintf(out,"Q%c%c\n",c->result,(int)('A'+2*strlen(c->premises)));
    }
    for(unsigned m=0;m<SIM_MACHINES;m++){
        const SimMachine *a=sim_machines+m;
        unsigned rows[16]={};
        for(unsigned s=0;s<16;s++)if(a->initial&(1u<<s))
            rows[s]=1u<<sim_entry_image(m,s);
        bool changed;
        do{
            changed=false;
            for(unsigned s=0;s<16;s++)for(unsigned t=0;t<16;t++)if(rows[s]&(1u<<t))
                for(unsigned c=0;a->alphabet[c];c++){
                    int u=a->source(s,c),v=a->target(t,c);
                    if(u==-1)continue;
                    if(u<0||u>=16||v<0||v>=16)return false;
                    unsigned bit=1u<<(unsigned)v;
                    if(!(rows[u]&bit)){rows[u]|=bit;changed=true;}
                }
        }while(changed);
        fprintf(out,"%s ",a->name);
        for(unsigned s=0;s<16;s++)fprintf(out,"%04x",rows[s]);
        fputc('\n',out);
    }
    fprintf(out,"%s\n",sim_claim);
    return !ferror(out);
}
static bool sim_mutations(FILE *file){
    char text[16384];
    rewind(file);
    size_t n=fread(text,1,sizeof text-1,file);
    if(!feof(file)||ferror(file)||memchr(text,0,n))return false;
    text[n]=0;
    static const struct {const char *at;unsigned offset;char replace;} edits[]={
        {"prefix-zero",0,'?'},{"prefix-primitive",0,'?'},{"for-next",0,'?'},
        {"IAEAB",2,'S'},{"IAEAB",3,'B'},{"IAEAB",4,'Q'},{"QEC",1,'S'},
        {"CAB",1,'B'},{"CAB",2,'Z'},{"joint-history",0,'?'},{"typed-edges",0,'?'},
        {"QXE",1,'P'},{"MArAB",0,'Z'},{"matching fragment",0,'?'},{"MAjAB",2,'r'},
        {"IAHAB",1,'B'},{"IAKAB",2,'L'},{"MAuAB",4,'A'},{"QPA",2,'B'},
        {"IBKBC",3,'A'},{"ordered-projection",0,'?'},{"fresh-keys",1,'?'}
    };
    for(size_t i=0;i<sizeof edits/sizeof *edits;i++){
        char *p=strstr(text,edits[i].at);
        if(!p){fprintf(stderr,"missing mutation site %s\n",edits[i].at);return false;}
        p+=edits[i].offset;
        char saved=*p;
        *p=edits[i].replace;
        FILE *bad=tmpfile();
        if(!bad)return false;
        bool written=fwrite(text,1,n,bad)==n&&!fflush(bad);
        rewind(bad);
        bool accepted=sim_accept(bad);
        *p=saved;
        if(fclose(bad)||!written||accepted)return false;
    }
    return true;
}
static int sim_entry(char **args,bool generate){
    if(generate){
        FILE *out=fopen(args[0],"wb");
        if(!out||!sim_generate(out)||fclose(out))return 2;
        return 0;
    }
    FILE *in=fopen(args[0],"rb");
    if(!in||!sim_accept(in))return 3;
    if(!sim_mutations(in)||fclose(in))return 4;
    static char units[3][2*1024*1024];
    for(unsigned i=0;i<3;i++)if(!read_preprocessed(args[1+i],units[i],sizeof units[i]))return 5;
    if(!sim_source(units[0],units[1],units[2]))return 6;
    if(!sim_product(0)||!sim_stack(0)||!st_edges(0)||!st_cut(0)||!ex_joint(0)||!ex_cut(0))return 7;
    for(unsigned i=1;i<=5;i++)if(sim_product(i))return 8;
    for(unsigned i=1;i<=3;i++)if(sim_stack(i))return 9;
    printf("PASS simulation induction: %u constructors, 14 relations, 22 invalid certificates and 8 local mutations rejected, 4 inductive invariants with 8 negative checks\n",SIM_CASES);
    return 0;
}
