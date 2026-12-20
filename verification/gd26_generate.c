/* Untrusted proof proposal. The order of the rows is irrelevant. */
#include "gd26_wire.h"
#include "backend/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void load(const char *path,void *obj,size_t n,U25 *hash){
    FILE *f=fopen(path,"rb");
    if(!f||fread(obj,1,n,f)!=n||fgetc(f)!=EOF||ferror(f)||fclose(f))exit(4);
    sc_sha256(obj,n,hash);
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    Lexer26 l={
        .owner=1,.old_symbols={0,0,1,1},
        .raw={48,128,58,2,1,2,{0,0,1,1},{1,1,0}},
        .pp={88,16,57,2,1,2,{0,0,1,1},{1,1,0}},
        .path={
            {Space26,1,0,0,0,0,0,1},{Newline26,1,0,0,0,0,0,1},
            {Splice26,2,1,0,0,0,0,1},{Line26,2,1,0,0,0,0,1},
            {Block26,4,1,0,0,0,0,1},{BrokenBlock26,2,1,0,1,0,0,2},
            {Name26,1,0,1,0,9,0,1},{Integer26,1,1,1,0,0,0,1},
            {Overflow26,1,1,1,5,0,0,1},{Float26,1,1,1,0,0,0,1},
            {Tick26,2,2,1,0,10,1,1},{Character26,2,2,1,0,0,0,1},
            {BrokenChar26,1,2,0,2,0,0,2},{String26,2,0,1,0,11,0,1},
            {BrokenString26,1,0,0,3,0,0,2},{Single26,1,2,1,0,0,0,1},
            {Double26,2,2,1,0,0,0,1},{Triple26,3,2,1,0,0,0,1},
            {Unexpected26,0,2,0,4,0,0,2},{Eof26,0,0,1,0,0,0,3}
        },
        .loop={1,1,1,1,1,1,1,1,1,1,1,1,1},.rank={1,1,1},
        .branches={78,80},.probe={1,2,3},.retained={{1,1,2},{1,1,2}},
        .writes={3,101,44,156,53,37,37},.temporary={1,2,1,1},
        .line={1,1,1},.cursor={1,1},.eof=1,.claim=1
    };
    if(!strcmp(argv[1],"lexer")){
        Prefix25 a;Lifetime25 b;
        load("build/tests/gd25_prefix.cert",&a,sizeof a,l.prefix);
        load("build/tests/gd25_lifetime.cert",&b,sizeof b,l.life);
        for(unsigned i=0;i<6;i++){
            memcpy(l.fields[i],a.order[i].exit.binding,3);
            l.fields[i][3]=b.order[i].builtin[0].id;
            l.fields[i][4]=b.order[i].builtin[1].id;
        }
        return fwrite(&l,1,sizeof l,stdout)!=sizeof l||fflush(stdout);
    }
    if(strcmp(argv[1],"route"))return 4;
    Route26 r={.file={8,31,2},.recursive={64,1,1,0},.arg={0,1,1,1},
        .expand={1,1,1,1},.angle={1,1,1},.failure={2,2,2,2,1},
        .release={1,2,3,4,5,6,7},.claims={7,0,0,0}};
    load("build/tests/gd26_lexer.cert",&l,sizeof l,r.lexer);
    memcpy(r.fields,l.fields,sizeof r.fields);
    return fwrite(&r,1,sizeof r,stdout)!=sizeof r||fflush(stdout);
}
