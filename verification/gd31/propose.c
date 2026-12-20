/* Untrusted discovery. Search for a separating inequality i - a*used >= 0
   and the exact number of discarded cells per accepted operator. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char s[2000000];
static unsigned occurrences(const char *str){
    unsigned n=0;
    for(const char *p=s;(p=strstr(p,str));p+=strlen(str))n++;
    return n;
}
int main(void){
    FILE *f=fopen("build/gd20/front/pp.i","rb");
    if(!f||fread(s,1,sizeof s,f)>=sizeof s||!feof(f)||ferror(f)||fclose(f))return 2;
    const char *head=strstr(s,"static bool sc_pp_finish_pastes(");
    if(!head)return 2;
    const char *p=strstr(head,"tokens->data[used++] = current;");
    const char *q=strstr(head,"tokens->data[++i]");
    const char *h=strstr(head,"i < tokens->len; ++i");
    if(!p||!q||!h||q>=p||h>=q)return 2;
    int di[2]={1,1+(q<p)},du[2]={p>h,0};
    for(int a=4;a>0;a--)for(int b=0;b<6;b++){
        if(di[0]!=a*du[0]||di[1]!=a*du[1]+b)continue;
        printf("fold %d %d %d %d %d %d\n",di[0],du[0],di[1],du[1],a,b);
    }
    const char *cuts[]={"sc_pp_add_replacement(pp, out, optional.data[j])",
        "sc_pp_add_replacement(pp, out, sub)","sc_pp_add_replacement(pp, out, replacement)",
        "sc_pp_finish_pastes(pp, call, &optional)","sc_pp_finish_pastes(pp, call, &body)"};
    for(int i=0;i<5;i++)printf("cut %d %u\n",i,occurrences(cuts[i]));
    /* Kleene iteration on possible origins at an arbitrary prefix
       position: file, builtin decimal, placemarker, interned. */
    unsigned set=0,old;
    do{
        old=set;
        if(occurrences(".spelling = tok.span"))set|=1;
        if(occurrences("sc_pp_define_int(&pp,"))set|=2;
        if(occurrences("replacement.token.kind = SC_TOK_EOF;"))set|=4;
        if((old&3)&&occurrences(".generated_spelling = sc_intern_n("))set|=8;
        printf("origins %u\n",set);
    }while(set!=old);
    return ferror(stdout);
}
