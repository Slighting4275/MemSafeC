/* A flow-insensitive escape check for the private stack object. Analyze
 * every spelling of p after preprocessing. Resolve recursive calls as a
 * closed system of parameter equations. This says nothing about other
 * roots reached THROUGH p (the arena, token buffer, etc.). */
#include "gd19_scope.h"
static void private21(const char *unit) {
    (void)scope19;
    lex19(locate(unit,"static const ScLocalTag *sc_find_local_tag(",1));
    size_t fn[96]={},begin[96]={},end[96]={};
    bool reach[96][96]={},effect[96]={};
    unsigned n=0;
    for(size_t i=1;i+4<length19;i++){
        if(!is19(i,"(")||!is19(i+1+is19(i+1,"const"),"ScParser"))continue;
        size_t arg=i+1+is19(i+1,"const");
        if(!is19(arg+1,"*")||!is19(arg+2,"p"))exit(2);
        size_t j=arg+3;
        while(j<length19&&!is19(j,")"))j++;
        if(is19(j+1,";"))continue;
        if(!is19(j+1,"{")||n>=95)exit(2);
        fn[n]=i-1;begin[n]=j+1;
        unsigned depth=1;
        for(j+=2;j<length19&&depth;j++){
            if(is19(j,"{"))depth++;
            if(is19(j,"}"))depth--;
        }
        if(depth)exit(2);
        end[n++]=j;
    }
    unsigned uses=0,writes=0,roots=0;
    for(size_t i=2;i+1<length19;i++){
        if(!is19(i,"p"))continue;
        if(is19(i-1,"*")&&is19(i-2,"ScParser"))continue;
        if(is19(i-1,"ScParser")&&is19(i+1,"=")){roots++;continue;}
        unsigned f=0;
        while(f<n&&!(i>begin[f]&&i<end[f]))f++;
        if(is19(i+1,"->")||is19(i+1,".")){
            if(is19(i-1,"&")||is19(i-1,"++")||is19(i-1,"--")||
               (f==n)!=is19(i+1,"."))exit(2);
            if(is19(i+2,"all_local_tags")||is19(i+2,"local_tag_count")){
                if(is19(i+3,"=")||is19(i+3,"++")){
                    if(f==n||!is19(fn[f],"sc_parse_block_item"))exit(2);
                    effect[f]=true;writes++;
                }else if(!is19(i+3,"==")&&!is19(i+3,">")&&!is19(i+3,";")&&
                         !is19(i+3,"}")&&!is19(i+3,","))exit(2);
            }
            continue;
        }
        size_t open=i-1-is19(i-1,"&");
        if(!open||!is19(open,"(")||(!is19(i+1,",")&&!is19(i+1,")"))||
           (f==n)!=is19(i-1,"&"))exit(2);
        unsigned callee=0;
        while(callee<n&&!same19(fn[callee],open-1))callee++;
        if(callee==n)exit(2);
        reach[f][callee]=true;uses++;
    }
    if(roots!=1||writes!=2)exit(2);
    for(unsigned k=0;k<n;k++)for(unsigned i=0;i<=n;i++)if(reach[i][k])
        for(unsigned j=0;j<n;j++)reach[i][j]|=reach[k][j];
    unsigned affected=0;
    for(unsigned i=0;i<=n;i++){
        bool may=effect[i];
        for(unsigned j=0;j<n;j++)may|=effect[j]&&reach[i][j];
        if(i==n&&!may)exit(2);
        if(may)affected++;
        if(i<n)printf("parser-formal\t%.*s\t%s\t%s\n",(int)words[fn[i]].n,words[fn[i]].s,
            may?"may-insert":"private-count/head-frame",reach[i][i]?"recursive":"acyclic");
    }
    printf("parser\t%u definitions\t%u substitutions\t%u direct updates\t%u may insert including root\n",
           n,uses,writes,affected);
}
