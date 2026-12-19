#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { MAX=256 };
static char ids[MAX][64];
static bool edge[MAX][MAX];
static unsigned n;
static unsigned index_of(const char *s) {
    if (!s||!*s||strlen(s)>=sizeof ids[0])exit(4);
    for(unsigned i=0;i<n;i++)if(!strcmp(ids[i],s))return i;
    if(n==MAX)exit(3);
    strcpy(ids[n],s);
    return n++;
}
int main(void) {
    char line[512];
    if(!fgets(line,sizeof line,stdin)||strcmp(line,"consumer\trequires\treason\n"))return 4;
    while(fgets(line,sizeof line,stdin)){
        unsigned i=index_of(strtok(line,"\t"));
        unsigned j=index_of(strtok(nullptr,"\t"));
        if(!strtok(nullptr,"\n")||edge[i][j])return 4;
        edge[i][j]=true;
    }
    if(ferror(stdin)||!n)return 4;
    for(unsigned k=0;k<n;k++)for(unsigned i=0;i<n;i++)if(edge[i][k])
        for(unsigned j=0;j<n;j++)edge[i][j]|=edge[k][j];
    for(unsigned i=0;i<n;i++)if(edge[i][i])return 1;
    puts("consumer\trequires");
    for(unsigned i=0;i<n;i++)for(unsigned j=0;j<n;j++)if(edge[i][j])
        printf("%s\t%s\n",ids[i],ids[j]);
    return fflush(stdout)!=0;
}
