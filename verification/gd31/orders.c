/* Supplement to the scanner cut. Free words, not bounded token streams.
   Prefix x left . gap . marker right suffix, where gap is dead logical
   storage. Each run with the displayed guard instantiates this factorization. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(c) do {if(!(c)){fprintf(stderr,"fold check failed %d\n",__LINE__);exit(2);}}while(0)
static char file[1048576];
static void bind(void){
    FILE *f=fopen("build/gd20/front/pp.i","rb");
    CHECK(f&&fread(file,1,sizeof file,f)<sizeof file&&feof(f)&&!fclose(f));
    const char *form=
    "static bool sc_pp_finish_pastes(ScPpState *pp, ScSpan call, ScPpTokens *tokens) {\n"
    "    size_t used = 0;\n"
    "    for (size_t i = 0; i < tokens->len; ++i) {\n"
    "        ScPpToken current = tokens->data[i];\n"
    "        if (current.paste_operator) {\n"
    "            if (used == 0 || i + 1 == tokens->len || tokens->data[i + 1].paste_operator) {\n"
    "                return sc_pp_macro_error(pp, call, \"'##' requires tokens on both sides\");\n"
    "            }\n"
    "            if (!sc_pp_paste(pp, &current, tokens->data[used - 1], tokens->data[++i], &tokens->data[used - 1])) {\n"
    "                return false;\n"
    "            }\n"
    "        } else {\n"
    "            tokens->data[used++] = current;\n"
    "        }\n"
    "    }\n"
    "    tokens->len = used;\n"
    "    return true;\n"
    "}";
    char *p=strstr(file,form);CHECK(p&&!strstr(p+1,form));
    CHECK(strstr(p,"sc_pp_finish_pastes(pp, call, &optional));")&&strstr(p,"sc_pp_finish_pastes(pp, call, &body);"));
    CHECK(strstr(file,"const ScPpToken *paste, ScPpToken left, ScPpToken right, ScPpToken *out)")&&
          strstr(file,"*out = left.token.kind == SC_TOK_EOF ? right : left;")&&
          strstr(file,"out->token.has_leading_space = left.token.has_leading_space;"));
}
/* N^4 with first component the literal constant. Induction step
   quantified over every value of the other three parameters. */
typedef struct {int k,x,g,z;} Form;
static Form add(Form a,Form b){return (Form){a.k+b.k,a.x+b.x,a.g+b.g,a.z+b.z};}
static bool eq(Form a,Form b){return a.k==b.k&&a.x==b.x&&a.g==b.g&&a.z==b.z;}
static bool le(Form a,Form b){return a.k<=b.k&&a.x<=b.x&&a.g<=b.g&&a.z<=b.z;}
static const Form one={1,0,0,0},minus={-1,0,0,0},prefix={0,1,0,0},gap={0,0,1,0},suffix={0,0,0,1};
enum Reason {Ok, NoLeft, NoRight, Marker, OldRight, WrongSlot, Clobber, Early, Stale, Overrun, NoProgress, ReliedOnFailure};
typedef struct {Form cursor,left,right,output;unsigned read,write;} Call;
static unsigned orders;
static enum Reason permute(unsigned todo,Call c,Form used,Form i,Form n,int fault){
    if(!todo){
        if(!eq(c.output,prefix)||!eq(c.left,prefix))return WrongSlot;
        if(!eq(c.right,add(i,one))||!eq(c.cursor,c.right))return OldRight;
        if(!le(add(c.left,one),i)||!le(add(c.right,one),n))return Overrun;
        if(!eq(add(add(c.cursor,one),suffix),n))return NoProgress;
        if(!le(used,add(c.cursor,one)))return Clobber;
        orders++;return Ok;
    }
    for(int j=0;j<5;j++)if(todo&(1u<<j)){
        Call d=c;unsigned r=0,w=0;
        /* read/write sets for pp, current, data, used, i. Merely
           taking the address of a slot does not store through it. */
        switch(j){
            case 0:r=1;break;
            case 1:r=2;break;
            case 2:d.left=add(used,minus);r=4|8;break;
            case 3:r=4|16;w=16;
                d.right=fault==OldRight?d.cursor:add(d.cursor,one);
                d.cursor=add(d.cursor,one);break;
            case 4:r=4|8;d.output=fault==WrongSlot?used:add(used,minus);
                if(fault==Early)w=4;
                break;
        }
        if((d.write&r)||(w&(d.read|d.write)))return Early;
        d.write|=w;d.read|=r;
        enum Reason q=permute(todo^(1u<<j),d,used,i,n,fault);
        if(q)return q;
    }
    return Ok;
}
static enum Reason step(int fault){
    /* Plain step. x=used, i=x+g, N=i+1+z. By-value capture
       precedes the store even when the dead gap vanishes. */
    Form i=add(prefix,gap),n=add(add(i,one),suffix);
    Form dest=fault==Clobber?add(i,one):prefix;
    if(!le(add(dest,one),add(i,one))||!le(add(i,one),n))return Clobber;
    if(!eq(add(add(i,one),suffix),n))return NoProgress;
    /* Operator step. x=used-1, g=i-used, z=N-i-2. */
    Form used=add(prefix,one);
    i=add(used,gap);n=add(add(add(i,one),one),suffix);
    enum Reason q=permute(31,(Call){.cursor=i},used,i,n,fault);
    if(q)return q;
    /* Short-circuit. Reading the adjacent slot requires both guards. */
    for(unsigned b=0;b<8;b++){
        bool left=b&1,right=b&2,marker=b&4;
        bool inspect=(left||fault==NoLeft)&&(right||fault==NoRight);
        bool call=inspect&&(!marker||fault==Marker);
        if(inspect&&!left)return NoLeft;
        if(inspect&&!right)return NoRight;
        if(call&&marker)return Marker;
        if(call!=(left&&right&&!marker))return Clobber;
    }
    /* A chain retains a current generated ID, or the surviving
       placemarker operand. Scratch must not be the next left source.
       Arbitrary earlier prefix and suffix are outside the one store. */
    for(unsigned mask=0;mask<32;mask++){
        bool pl=mask&1,pr=mask&2,accepted=mask&4,fallback=mask&8,more=mask&16;
        bool scan=!pl&&!pr,pass=!scan||accepted||fallback;
        bool resume=more&&(pass||fault==ReliedOnFailure);
        enum {Left,Right,Key,Scratch} value=pl?Right:pr?Left:fault==Stale?Scratch:Key;
        if(resume&&!pass)return ReliedOnFailure;
        if(resume&&value==Scratch)return Stale;
    }
    return Ok;
}
int main(void){
    bind();
    CHECK(sizeof(size_t)==8&&step(Ok)==Ok&&orders==120);
    printf("fold\tplain alias and gap\tpaste argument orders=%u\n",orders);
    enum Reason faults[]={NoLeft,NoRight,Marker,OldRight,WrongSlot,Clobber,Early,Stale,ReliedOnFailure};
    for(unsigned i=0;i<sizeof faults/sizeof *faults;i++)CHECK(step(faults[i])==faults[i]);
    puts("fold\tguards=8\tcontinuations=32\trejected=9\trequires represented operands and scanner transfer");
    return ferror(stdout);
}
