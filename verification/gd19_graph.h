/* Check both inherited directed graphs and the exact difference.
 * An induction annotation is a tombstone, never an extra edge. */
enum { MAX19=192 };
static char names19[MAX19][96];
static unsigned count19;
static unsigned index19(const char *s){
    for(unsigned i=0;i<count19;i++)if(!strcmp(s,names19[i]))return i;
    if(count19>=MAX19||strlen(s)>=sizeof names19[0])exit(3);
    strcpy(names19[count19],s);
    return count19++;
}
static unsigned char edge19[2][MAX19][MAX19];
static void dependencies19(const char *path,unsigned strict){
    FILE *f=fopen(path,"r");
    if(!f)exit(4);
    char line[512];
    if(!fgets(line,sizeof line,f)||strcmp(line,"milestone\tconsumer\trequires\tstatus\n"))exit(5);
    bool reach[MAX19][MAX19]={};
    while(fgets(line,sizeof line,f)){
        char from[96],to[96],kind[40],extra;
        if(sscanf(line,"%*s %95s %95s %39s %c",from,to,kind,&extra)!=3)exit(5);
        unsigned a=index19(from),b=index19(to);
        if(edge19[strict][a][b])exit(1);
        unsigned t=!strcmp(kind,"direct")?1:!strcmp(kind,"indirect")?2:3;
        if(t==3){
            const char *rule=!strcmp(to,"padding")?(strict?"proved-by-padding-induction":"padding-induction"):
                strict?"":!strcmp(to,"helper-union")?"word-induction":
                !strcmp(to,"helper-assign")?"diagnostic-induction":"";
            if(strcmp(rule,kind))exit(1);
        }
        reach[a][b]=t==1;
        edge19[strict][a][b]=t;
    }
    if(ferror(f)||fclose(f))exit(4);
    for(unsigned k=0;k<count19;k++)for(unsigned i=0;i<count19;i++)if(reach[i][k])
        for(unsigned j=0;j<count19;j++)reach[i][j]|=reach[k][j];
    unsigned leaves=0,direct=0,pairs=0,helpers=0;
    for(unsigned i=0;i<count19;i++){
        bool in=false,out=false;
        if(reach[i][i])exit(1);
        for(unsigned j=0;j<count19;j++){
            unsigned t=edge19[strict][i][j];
            if(reach[i][j]!=(t==1||t==2))exit(1);
            in|=reach[j][i];out|=reach[i][j];
            direct+=t==1;pairs+=reach[i][j];
            if(strict&&t!=edge19[0][i][j]&&
              (edge19[0][i][j]!=3||!reach[i][j]||!strcmp(names19[j],"padding")))exit(1);
        }
        if(in&&!out){
            leaves++;
            helpers+=!strcmp(names19[i],"helper-union")||!strcmp(names19[i],"helper-assign");
        }
    }
    if(leaves!=25+2*strict||direct!=151+2*strict||pairs!=988+30*strict||helpers!=2*strict)exit(1);
    printf("%s\t%u\t%u\t%u\t%u\n",strict?"strict":"local",leaves,direct,pairs,helpers);
}
