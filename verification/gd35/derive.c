/* Discover an affine coordinate system for the last surviving chain.
   A plain copy starts a new chain. A successful paste extends the
   current chain. Derivation proposals have no authority at replay. */
#include <stdio.h>
#include <string.h>
static char unit[2000000];
int main(void){
    FILE *f=fopen("build/gd20/front/pp.i","rb");
    if(!f || fread(unit,1,sizeof unit,f)==sizeof unit || !feof(f) || ferror(f) || fclose(f))return 2;
    const char *copy=strstr(unit,"tokens->data[used++] = current;");
    const char *pair=strstr(unit,"tokens->data[++i]");
    if(!copy || !pair || pair>=copy)return 2;
    const char *args[]={"optional.data[j]","sub","replacement"};
    for(unsigned k=0;k<3;k++){
        char call[128];
        snprintf(call,sizeof call,"sc_pp_add_replacement(pp, out, %s)",args[k]);
        if(!strstr(unit,call))return 2;
        printf("publish %s\n",args[k]);
    }
    /* Solve i = a*u + b*k, start = c*u + d*k + e*r + f.
       k counts all merges and r counts trailing merges. */
    for(int a=0;a<=3;a++)for(int b=0;b<=3;b++)
    for(int c=0;c<=3;c++)for(int d=0;d<=3;d++)
    for(int e=-3;e<=0;e++)for(int offset=-3;offset<=0;offset++){
        if(a!=1 || b!=1+(pair<copy))continue;
        if(c!=a || d!=b || c+offset || d+e)continue;
        printf("coordinates %d %d %d %d %d %d\n",a,b,c,d,e,offset);
    }
    const char *names[]={"optional","body"};
    for(unsigned j=0;j<2;j++){
        char call[128];
        snprintf(call,sizeof call,"sc_pp_finish_pastes(pp, call, &%s)",names[j]);
        if(!strstr(unit,call))return 2;
        printf("fold %s\n",names[j]);
        puts("seed\ncopy current used\nmerge last next last\nreject left end operator call\nexit used");
    }
    puts("failure 498 528 501 517 560\nend");
    return ferror(stdout);
}
