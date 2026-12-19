/* Closed C23 syntax directed interpretation of sc_apply_drop_transfers.
 * Heap separation, valid finite lists and imported helper contracts
 * are external premises. Each field is a decoded instruction operand. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {bool to,from,lhs,rhs,test,guard,write,read,weak,init,notify,again;} Rule;
static bool take(const char **s,const char *t){
    size_t n=strlen(t);
    if(strncmp(*s,t,n))return false;
    *s+=n;
    return true;
}
static bool alt(const char **s,const char *x,const char *y,bool *p){
    if(take(s,x)){*p=true;return true;}
    *p=false;
    return take(s,y);
}
static bool decode(const char *s, Rule *r){
    return take(&s,"static void sc_apply_drop_transfers(ScBorrowState *st, const ScDropTransfer *rows) {\n    bool changed;\n    do {\n        changed = ")
        && alt(&s,"true","false",&r->init)
        && take(&s,";\n        for (const ScDropTransfer *row = rows; row; row = row->next) {\n            uint32_t dst = row->")
        && alt(&s,"to","from",&r->to) && take(&s,", src = row->") && alt(&s,"to","from",&r->from)
        && take(&s,";\n            changed |= sc_bitset_union_with(&st->loans[")
        && alt(&s,"dst","src",&r->lhs) && take(&s,"], &st->loans[") && alt(&s,"dst","src",&r->rhs)
        && take(&s,"]);\n            if (st->invalid[") && alt(&s,"dst","src",&r->test)
        && take(&s,"] && !st->invalid[") && alt(&s,"dst","src",&r->guard)
        && take(&s,"]) {\n                sc_loan_assign(st, ") && alt(&s,"dst","src",&r->write)
        && take(&s,", ") && alt(&s,"dst","src",&r->read) && take(&s,", ") && alt(&s,"true","false",&r->weak)
        && take(&s,");\n                changed = ") && alt(&s,"true","false",&r->notify)
        && take(&s,";\n            }\n        }\n    } while (") && alt(&s,"changed","false",&r->again)
        && take(&s,");\n}\n");
}
static bool lemma(Rule r){
    if(r.init||!r.again)return false;
    bool sub[]={r.from,r.to};
    for(unsigned v=0;v<256;v++){
        bool a[]={v&1,v&2},bad[]={v&4,v&8};
        bool dst=a[1]||a[0],invalid=bad[1]||bad[0];
        bool growth=v&16,previous=v&32,required=v&64,need=v&128;
        bool changed=growth||previous;
        bool expected=changed||(dst!=a[1])||(invalid!=bad[1]);
        bool keep=a[0],prior=bad[0],before=a[1];
        bool l=sub[r.lhs],h=sub[r.rhs];
        changed|=a[h]&&!a[l];
        a[l]|=a[h];
        if(bad[sub[r.test]]&&!bad[sub[r.guard]]){
            bool w=sub[r.write],q=sub[r.read];
            if(w!=q){
                a[w]=a[q]||(r.weak&&a[w]);
                bad[w]=bad[q]||(r.weak&&bad[w]);
            }
            changed=r.notify;
        }
        if(a[0]!=keep||bad[0]!=prior||a[1]!=dst||bad[1]!=invalid||changed!=expected)return false;
        if(((a[1]&&need)||(a[0]&&required))!=((before&&need)||(keep&&(required||need))))return false;
    }
    return true;
}
int main(int argc,char **argv){
    static char data[8000000];
    if(argc!=2)return 4;
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 4;
    size_t n=fread(data,1,sizeof data,f);
    if(ferror(f)||fclose(f))return 4;
    if(n==sizeof data)return 3;
    if(memchr(data,0,n))return 1;
    const char *name="static void sc_apply_drop_transfers(";
    const char *s=strstr(data,name);
    Rule r;
    if(!s||strstr(s+1,name)||!decode(s,&r)||!lemma(r))return 1;
    unsigned pass=0;
    for(unsigned i=0;i<4096;i++){
        Rule mutation={i&1,i&2,i&4,i&8,i&16,i&32,i&64,i&128,i&256,i&512,i&1024,i&2048};
        pass+=lemma(mutation);
    }
    printf("%s 256 arbitrary-coordinate valuations, %u equivalent, %u rejected\n",argv[1],pass,4096-pass);
    return 0;
}
