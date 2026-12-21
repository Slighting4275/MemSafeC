/* Independent descriptor interpreter for the finite certificate. Allocation
   identities are (descriptor lifetime, allocation event) rather than
   observed addresses. Only a writer of its own live vector may replace it. */
#include "retain.h"
typedef struct {Object31 o;size_t length;bool live,returned,ok;size_t slots[32];} Storage;
/* Abstract word projection. Every retained slot has its own interval.
   Generated keys point into the entry array, not into the source cache.
   The observation build separately traverses the physical payloads. */
static enum Error31 change34(Storage *v,Storage *s,Action31 a){
    Graph34 g={};
    for(size_t i=1;i<256;i++){
        Storage *b=v+i;
        if(!b->live||!b->o.owner)continue;
        if(b==s&&a.op==Drop31)continue;
        size_t parent=b==s&&a.op==Move31?0:i;
        if(parent)edge34(&g,0,(Ref31){i,b->o.event,0,b->length*88});
        for(size_t j=0;j<b->length;j++){
            if(parent)edge34(&g,i,(Ref31){i,b->o.event,j*88,88});
            Row t=expected[b->slots[j]];
            if(t.key)edge34(&g,parent,(Ref31){256,1,t.key*24,24});
        }
    }
    enum Error31 why=effect34(&s->o,a,&g);
    free(g.e);
    return why;
}
static void dispose(Storage *v,Storage *s){
    MUST(s->live);
    if(s->o.owner){
        View31 all={{s->o.owner,s->o.event,0,s->o.extent},{0,2}};
        MUST(!change34(v,s,(Action31){.op=Drop31,.operand=all,.authority=true}));
    }
    s->live=false;
}
static void storage(void){
    Storage v[256]={};
    size_t active[256],depth=0,allocations=0,release=0;
    for(size_t j=0;j<n;j++){
        Row x=actual[j];size_t k=x.id;MUST(k>0&&k+1<256);
        Storage *s=&v[k];
        if(x.op=='B'){
            MUST(!s->live&&!v[k+1].live&&depth<256);
            active[depth++]=k;s->live=v[k+1].live=true;
        }
        MUST(depth&&s->live);
        size_t stack=active[depth-1];
        if(!s->returned)MUST(k==stack||k==stack+1);
        else MUST(k>stack+1&&strchr("CHUF",x.op));
        Object31 *o=&s->o;
        if(strchr("SRE",x.op)){
            MUST(k==stack+(x.op=='E'));
            if(s->length==o->extent/88){
                if(!o->owner){
                    *o=(Object31){k,1,16*88,0,88,8,Token31};
                    allocations++;
                }else{
                    View31 all={{k,o->event,0,o->extent},{0,2}};
                    MUST(o->extent<=SIZE_MAX/2);
                    MUST(!change34(v,s,(Action31){Move31,all,true,o->event+1,2*o->extent}));
                }
            }
            View31 put={{k,x.event,s->length*88,88},{(unsigned)x.origin,2}};
            MUST(!change34(v,s,(Action31){.op=Store31,.operand=put}));
            MUST(s->length<32);
            s->slots[s->length]=j;
            s->length++;
        }
        if(x.op=='P'||x.op=='U'){
            if(x.op=='U')MUST(s->returned&&s->ok&&s->length==1);
            else MUST(k==stack&&s->length);
            View31 read={{k,x.event,(s->length-1)*88,88},{(unsigned)x.origin,1}};
            MUST(expected[s->slots[s->length-1]].origin==x.origin);
            MUST(!apply31(o,(Action31){.op=Read31,.operand=read},&read,1,nullptr,0));
            if(x.op=='P')s->length--;
        }
        MUST(x.len==s->length&&o->event==x.event&&x.cap==o->extent/88&&x.len<=o->initialized/88);
        if(x.op=='X'){
            MUST(k==stack+1&&(!x.arg||!v[stack].length));
            release+=!!v[stack].o.owner;dispose(v,&v[stack]);
            s->returned=true;s->ok=x.arg;
            /* Root destination is transferred to the line caller. */
            if(!--depth)s->live=false;
        }else if(x.op=='F'){
            MUST(s->returned&&s->ok==x.arg);
            release+=!!o->owner;dispose(v,s);
        }else if(x.op=='H')MUST(s->returned&&s->ok);
        else if(x.op=='C')MUST(s->returned&&s->ok==x.arg);
    }
    MUST(!depth);
    for(unsigned k=0;k<256;k++)MUST(!v[k].live);
    printf("backings\t%zu allocated\t%zu retired\t%zu transferred\n",allocations,release,allocations-release);
}
