#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N=192 };
static char names[N][80];
static unsigned count;
static bool direct[N][N], reach[N][N], saved[N][N];
static unsigned node(const char *s){
    for(unsigned i=0;i<count;i++)if(!strcmp(names[i],s))return i;
    if(!*s||strlen(s)>=80||count==N)exit(3);
    strcpy(names[count],s);
    return count++;
}
static void read_graph(const char *path,bool original){
    FILE *f=fopen(path,"r");
    if(!f)exit(4);
    char line[1024];
    if(!fgets(line,sizeof line,f)||strcmp(line,original?"consumer\trequires\treason\n":"consumer\trequires\n"))exit(5);
    while(fgets(line,sizeof line,f)){
        char *s=strchr(line,'\t'),*end=strchr(line,'\n');
        if(!s||!end)exit(5);
        *s++=*end=0;
        char *t=strchr(s,'\t');
        if(original!=!!t||(t&&!t[1]))exit(5);
        if(t)*t=0;
        unsigned i=node(line),j=node(s);
        bool (*g)[N]=original?direct:saved;
        if(g[i][j])exit(1);
        g[i][j]=true;
    }
    if(ferror(f)||fclose(f))exit(4);
}
int main(void){
    read_graph("docs/verification/gd13/dependencies.tsv",true);
    read_graph("docs/verification/gd13/transitive.tsv",false);
    memcpy(reach,direct,sizeof reach);
    for(unsigned k=0;k<count;k++)
        for(unsigned i=0;i<count;i++)
            for(unsigned j=0;j<count;j++)reach[i][j]|=reach[i][k]&&reach[k][j];
    unsigned edges=0,pairs=0,roots=0;
    for(unsigned i=0;i<count;i++){
        if(reach[i][i])return 1;
        bool leaf=true;
        for(unsigned j=0;j<count;j++){
            if(reach[i][j]!=saved[i][j])return 1;
            edges+=direct[i][j];
            pairs+=reach[i][j];
            leaf&=!direct[i][j];
        }
        if(!leaf)continue;
        roots++;
        for(unsigned j=0;j<count;j++)if(reach[j][i])
            printf("%s\t%s\t%s\n",names[i],names[j],direct[j][i]?"direct":"indirect");
    }
    fprintf(stderr,"GD15 historical graph %u edges %u pairs %u leaves\n",edges,pairs,roots);
    return edges!=154||pairs!=1030||roots!=28||ferror(stdout);
}
