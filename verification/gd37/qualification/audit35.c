#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MUST(x) do{if(!(x)){fprintf(stderr,"audit failed line %d\n",__LINE__);exit(1);}}while(0)
static char buf[65536],pairs[321][160];
static int compare(const void *x,const void *y){return strcmp(x,y);}
static void fuzz(const char *reference){
    unsigned ok=0,bad=0,stage[3]={};
    while(fgets(buf,sizeof buf,stdin)){
        char name[64],target[64],mode[64];unsigned k;
        if(!strncmp(buf,"PASS [fuzz replay] ",19)){ok++;continue;}
        if(strncmp(buf,"FAIL ",5))continue;
        char *p=strstr(buf,", stage ");
        MUST(p && sscanf(p,", stage %u",&k)==1 && k<3);
        MUST(sscanf(buf,"FAIL [fuzz replay] %63s %63s %63s",name,target,mode)==3);
        MUST(bad<60 && snprintf(pairs[bad],sizeof pairs[bad],"%s %s\n",name,target)>0);
        stage[k]++;bad++;
    }
    MUST(!ferror(stdin) && ok==261 && bad==60 && stage[0]==33 && stage[1]==24 && stage[2]==3);
    qsort(pairs,bad,sizeof pairs[0],compare);
    FILE *f=fopen(reference,"r");MUST(f);
    for(unsigned i=0;i<bad;i++)MUST(fgets(buf,sizeof buf,f) && !strcmp(pairs[i],buf));
    MUST(feof(f)==0 && fgetc(f)==EOF && !ferror(f) && !fclose(f));
    printf("resolved\t%u\nexact exclusions\t%u\nstages\t%u\t%u\t%u\n",ok,bad,stage[0],stage[1],stage[2]);
}
static void raw(void){
    unsigned count=0,objects=0,executables=0,ast=0;
    while(fgets(buf,sizeof buf,stdin)){
        unsigned m;char path[1024];
        if(!strncmp(buf,"TOTAL",5))continue;
        MUST(sscanf(buf,"gd35 %u %1023s",&m,path)==2 && m<8);
        if(m==7)continue;
        for(char r='A';r<='C';r++){
            char q[1100];MUST(snprintf(q,sizeof q,"%c/%s",r,path)>0);
            FILE *f=fopen(q,"rb");MUST(f);
            unsigned char h[18];MUST(fread(h,1,sizeof h,f)==sizeof h && !fclose(f));
            if(!strcmp(path,"build/gd20/front/pp.ast"))ast++;
            else{
                MUST(!memcmp(h,"\177ELF",4) && h[5]==1 && !h[17]);
                if(h[16]==1)objects++;
                else{MUST(h[16]==2 || h[16]==3);executables++;}
            }
            puts(q);count++;
        }
    }
    MUST(!ferror(stdin)&&!ferror(stdout));
    fprintf(stderr,"instances\t%u\nobjects\t%u\nexecutables\t%u\nAST\t%u\n",count,objects,executables,ast);
}
int main(int argc,char **argv){
    if(argc==2)fuzz(argv[1]);
    else if(argc==1)raw();
    else return 2;
    return 0;
}
