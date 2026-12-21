#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
enum { LINE = 8192, LIMIT = 20000 };
typedef struct {uint64_t before, after;} Pair;
static Pair entries[LIMIT];
static int by_old(const void *a,const void *b){
    const Pair *p=a,*q=b;
    return (p->before>q->before)-(p->before<q->before);
}
static int by_new(const void *a,const void *b){
    const Pair *p=a,*q=b;
    return (p->after>q->after)-(p->after<q->after);
}
static bool label(const char *s,uint64_t *id){
    if(strncmp(s,"0x55",4) && strncmp(s,"0x56",4))return false;
    for(int k=4;k<14;k++)if(!isxdigit((unsigned char)s[k]))return false;
    if(isxdigit((unsigned char)s[14]))return false;
    *id=strtoull(s,nullptr,16);
    return true;
}
static int compare(const char *name){
    FILE *a=fopen("gd33","r"),*b=fopen(name,"r");
    if(!a||!b)return 2;
    char x[LINE],y[LINE];
    size_t n=0,lines=0,unique=0;
    while(fgets(x,sizeof x,a)){
        lines++;
        if(!fgets(y,sizeof y,b)||strlen(x)!=strlen(y)||!strchr(x,'\n'))return 3;
        for(size_t j=0;x[j];){
            uint64_t i=0,k=0;
            if(label(x+j,&i)){
                if(!label(y+j,&k)||n==LIMIT)return 4;
                entries[n++]=(Pair){i,k};j+=14;
            }else{
                if(x[j]!=y[j]){fprintf(stderr,"difference at %zu %zu\n",lines,j);return 5;}
                ++j;
            }
        }
    }
    if(!n||fgetc(b)!=EOF||!feof(a)||!feof(b)||ferror(a)||ferror(b)||fclose(a)||fclose(b))return 6;
    qsort(entries,n,sizeof *entries,by_old);
    for(size_t j=0;j<n;++j){
        if(!j||entries[j-1].before!=entries[j].before)unique++;
        else if(entries[j-1].after!=entries[j].after)return 7;
    }
    qsort(entries,n,sizeof *entries,by_new);
    for(size_t j=1;j<n;++j)if(entries[j-1].after==entries[j].after&&entries[j-1].before!=entries[j].before)return 8;
    printf("%s\t%zu lines\t%zu labels\t%zu distinct\tbijection\n",name,lines,n,unique);
    return 0;
}
int main(int argc,char **argv){
    if(argc<2)return 2;
    for(int i=1;i<argc;i++){int r=compare(argv[i]);if(r)return r;}
    return ferror(stdout);
}
