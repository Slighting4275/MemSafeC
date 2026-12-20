#include "escape.h"
bool decode_escape28(Code28 *);
/* Numeric bounds before evaluation, in the coordinates
   1, initial cursor u, input n, iteration c, capacity E, current j.
   cap: E-u-k*n>=0, paid: u+k*c-j>=0. With c<n there
   are k free positions. For k=1 j=u+c. For k=2, j=u+c+
   number of escaped bytes in the first c. All byte offsets are
   coordinates in the original live allocation. */
static bool room28(int k,int width){
    Form cap=F(0,-1,-k,0,1),paid=F(0,1,0,k,0,-1),more=F(-1,0,1,-1);
    if(!consequence(F(-width,0,0,0,1,-1),(Form[]){cap,paid,more,F(k-width)},
            (unsigned[]){1,1,(unsigned)k,1},4)||width>k||width<1)return false;
    /* Body increments j by width and c by 1. Preserve paid. */
    if(!plus25(F(k-width,1,0,k,0,-1),paid,F(k-width)))return false;
    /* End head c<=n yields j<=E. Inner c++ is representable
       also when n=SIZE_MAX since c<n on every back edge. */
    return consequence(F(0,0,0,0,1,-1),(Form[]){cap,paid,F(0,0,1,-1)},
                       (unsigned[]){1,1,(unsigned)k},3);
}
/* Abstract execute one body. A read is from an arbitrary byte of an
   input disjoint from the two fresh simultaneous scratch allocations.
   No operation may write to a previous position. Output increments
   and the trace of guarded reads are observable separately. */
static bool step28(const Code28 *c,const Witness28 *w){
    if(CHAR_BIT!=8||alignof(char)!=1||sizeof(size_t)!=8||sizeof(char)!=1||
       c->op[0]!=Init28||c->op[1]!=Guard28||c->op[8]!=Next28)return false;
    /* 1,base,n,c,E. A read requires c<n and n<=E-base. */
    if(!plus25(F(-1,-1,0,-1,1),F(0,-1,-1,0,1),F(-1,0,1,-1))||
       !plus25(F(0,-1,0,0,1),F(0,-1,-1,0,1),F(0,0,1))||
       !room28(1,1)||!room28(2,1)||!room28(2,2))return false;
    unsigned branches=0;
    for(unsigned b=0;b<256;b++){
        unsigned taken=0,reads=0,u=0,j=0;
        U25 v=0,q[2]={},x=0;
        for(unsigned i=2;i<=7;i++){
            switch(c->op[i]){
            case Read28:x=(U25)b;++reads;break;
            case PutValue28:if(u++)return false;v=x;break;
            case Quote28:++reads;taken=x==c->quote;break;
            case Slash28:if(!taken){++reads;taken=x==c->slash;}break;
            case PutEscape28:if(taken){if(j>=2)return false;q[j++]=c->escape;}break;
            case PutText28:if(j>=2)return false;++reads;q[j++]=x;break;
            default:return false;
            }
        }
        /* The specification is defined on unsigned octets, including
           embedded zero. C char conversion preserves all bit patterns
           on this installation. A true first comparison skips the next. */
        bool escape=b==34||b==92;
        if((unsigned char)(char)b!=b||reads!=(b==34?3u:4u)||u!=1||v!=b||
           j!=1u+escape||q[j-1]!=b||(escape&&q[0]!=92))return false;
        const U25 *a=w->emitted[b];
        if(a[0]!=v||a[1]!=j||a[2]!=q[0]||a[3]!=q[j-1])return false;
        branches|=b==34?1:b==92?2:4;
    }
    return branches==7;
}
static bool component28(const Witness28 *w){
    Code28 c={};
    if(!decode_escape28(&c)||!step28(&c,w)||room28(2,3))return false;
    for(unsigned i=0;i<9;i++){
        Code28 m=c;m.op[i]=0;
        if(step28(&m,w))return false;
    }
    Code28 bad=c;bad.quote=33;if(step28(&bad,w))return false;
    bad=c;bad.slash=91;if(step28(&bad,w))return false;
    bad=c;bad.escape=93;if(step28(&bad,w))return false;
    printf("escape28\t9 operations\t256 inputs\t3 read paths\t13 refusals\n");
    return true;
}
