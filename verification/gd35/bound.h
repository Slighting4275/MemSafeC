#include "gd28/paste_source.c"
#include "front/token.h"
#define V(c) do{if(!(c)){fprintf(stderr,"delivery line %d\n",__LINE__);exit(1);}}while(0)
typedef struct {char *s;int d,up,end;} DNode;
static DNode a[20000];
static int n;
static int up(int i){V(i>0&&i<=n);return a[i].up;}
static int end(int i){V(i>0&&i<=n);return a[i].end;}
static bool kind(int i,const char *s){return i>0&&i<=n&&!strncmp(a[i].s,s,strlen(s));}
static bool has(int i,const char *s){return i>0&&i<=n&&strstr(a[i].s,s);}
static void scan(const char *path){
    FILE *f=fopen(path,"r");V(f);char line[8192];int t=0;
    while(n)free(a[n--].s);
    while(fgets(line,sizeof line,f)){
        V(strchr(line,'\n'));int d=strspn(line," |-\x60");
        while(t&&a[t].d>=d){a[t].end=n+1;t=up(t);}
        V(++n<20000);char *s=malloc(strlen(line+d)+1);V(s);
        a[n]=(DNode){strcpy(s,line+d),d,t,0};t=n;
    }
    while(t){a[t].end=n+1;t=up(t);}
    V(feof(f)&&!ferror(f)&&!fclose(f));
}
