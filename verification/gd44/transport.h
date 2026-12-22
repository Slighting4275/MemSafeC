#include "references.h"
/* Natural coefficient proofs. x ordinary value bytes, y escaped bytes,
 * z unused pass-one allowance. Spaces are ordinary. Check base and both
 * induction steps, then the bounds on the two consecutive queries. */
static void quote(void) {
    literal("escape ");
    unsigned ordinary=number(' '),extra=number(' '),quotes=number('\n');
    Linear used=plus(x,y),size=plus(used,z);
    Linear written=plus(plus(scale(1+ordinary,x),scale(1+extra,y)),scale(quotes,unit));
    require(equal(written,plus(plus(used,y),scale(2,unit))) && le(succ(used),written) &&
            le(used,size) && le(written,plus(scale(2,size),scale(2,unit))),"quoted length");
    pair(used,written);
    /* At each power of two the largest completed count has a free bucket.
     * Check the largest possible next count, even before probing for a hit. */
    for (uint64_t b=512;b<=UINT32_MAX;b*=2) {
        uint64_t c=(7*b-1)/10;
        require(c+1<b && 10*c<7*b && 10*(c+1)>=7*b && c+1<UINT32_MAX,"threshold");
        for (uint64_t e=256;e<=UINT32_MAX;e*=2) {
            if (e-1>c) break;
            require(e*2<=UINT32_MAX && 2*e<=SIZE_MAX/24,"entry growth");
        }
    }
    require(2*1048576u+3<=SIZE_MAX,"byte bounds");
}
/* x earlier occupied slots before left, y earlier merges, z following
 * right slots. A successful merge reduces the live word by two. */
static void positions(void) {
    literal("fold ");
    unsigned left=number(' '),gap=number(' '),next=number('\n');
    Linear used=plus(x,scale(left,unit)),i=plus(used,scale(gap,y));
    Linear right=plus(i,scale(next,unit)),n=plus(succ(right),z);
    require(equal(used,succ(x)) && equal(i,plus(used,scale(2,y))) &&
            equal(right,succ(i)) && le(succ(x),i) && le(succ(right),n) &&
            equal(succ(right),plus(used,scale(2,succ(y)))) &&
            equal(succ(i),plus(succ(used),scale(2,y))),"fold coordinates");
}
/* Normalize one point, keeping the external read budget and authority
 * separate. Frame labels and allocation events are different sorts. */
typedef struct {
    unsigned lender,borrower,disposer;
    Object31 object;
    View31 view;
    Cell31 suspended;
} Loan;
static void handoff(Loan loan,unsigned borrower,unsigned resume,unsigned changed,
                    unsigned preserved,Ref31 older) {
    bool write=loan.object.kind==Token31;
    require(loan.borrower==borrower && borrower!=loan.lender,"borrow");
    require(loan.disposer==loan.lender &&
            release31(loan.object,loan.disposer==borrower,loan.view,&older,1)==Retire31,
            "borrowed disposal");
    if (!loan.view.range.bytes) {
        View31 backing={{loan.object.owner,loan.object.event,0,loan.object.extent},loan.suspended};
        Ref31 outstanding=loan.view.range;
        require(!write && !loan.view.cell.share && !outstanding.start &&
                live31(loan.object,outstanding) && loan.suspended.share==2 &&
                release31(loan.object,true,backing,&outstanding,1)==Escape31,"empty debt");
        require(resume==loan.lender,"lender");
        require(preserved==1 && !release31(loan.object,true,backing,&older,1),"suspended");
        return;
    }
    require(!access31(loan.object,loan.view,false) &&
            (!write || !access31(loan.object,loan.view,true)),"loan range");
    /* An unfinished activation retains the debt. Only realized returns
     * below permit the caller to recover its full point. */
    Cell31 joined;
    require(join31(loan.view.cell,loan.suspended,&joined) && joined.share==2,
            "loan budget");
    require(resume==loan.lender,"lender");
    for (size_t i=0;i<COUNT44(edges);i++) {
        Arc e=edges[i];
        if (e.action!=(write?WriteBack:ReadBack)) continue;
        require(safe[e.from]==(write?Updating:Reading) &&
                post(e.action,safe[e.from])==Whole,"return mode");
        Loan returned=loan;
        if (write && e.from!=Failure) returned.view.cell.value=changed;
        require(join31(returned.view.cell,returned.suspended,&joined) &&
                joined.share==2 && joined.value==(write && e.from!=Failure ?
                    changed : loan.view.cell.value) &&
                !access31(returned.object,returned.view,false),"return contents");
        require(preserved==1 && older.owner!=returned.object.owner,"suspended");
    }
}
static void transport(void) {
    literal("loan ");
    unsigned parent=number(' '),child=number(' ');
    unsigned borrower=number(' '),resume=number('\n');
    require(parent && child && parent!=child,"lender");
    literal("world ");
    unsigned before=number(' '),after=number(' ');
    unsigned fresh=number(' '),lookup=number('\n');
    require(before==parent && after==before,"common witness");
    if (renamedProof) require(parent==71 && child==72 && fresh==72,"renaming");
    literal("word ");
    unsigned first=number(' '),second=number(' '),chosen=number('\n');
    require(first==parent && second==child && chosen==first,"occurrence");
    literal("interval ");
    unsigned epoch=number(' '),initialized=number(' '),live=number('\n');
    require(epoch==1 && live==epoch,"physical lifetime");
    Object31 arena={2,epoch,1,initialized,1,1,Bytes31};
    View31 retained={{2,epoch,0,1},{first,1}};
    require(!access31(arena,retained,false),"initialized");
    literal("ancestors ");
    unsigned total=number(' '),preserved=number(' '),external=number('\n');
    require(total==preserved && total==retained.cell.share,"suspended");
    require(!external,"loan return");
    require(!combine31(arena,(View31[]){retained,retained},2),"shared read");
    literal("custody ");
    unsigned owner=number(' '),callee=number(' ');
    unsigned disposer=number(' '),release=number('\n');
    require(owner==parent && callee==child,"custody");
    /* An arbitrary first append. The unchanged initialized prefix
     * survives replacement. A stale coordinate cannot supply the loan. */
    Object31 backing={1,before,88,0,88,8,Token31};
    View31 slot={{1,before,0,88},{chosen,2}};
    Ref31 older=retained.range;
    require(!access31(backing,slot,true) && access31(backing,slot,false)==Uninit31,
            "frontier");
    backing.initialized+=slot.range.bytes;
    require(!replace31(&backing,slot,true,fresh,176,&older,1) &&
            access31(backing,slot,false)==Stale31,"replacement");
    slot.range.event=lookup;
    require(!access31(backing,slot,true),"generation");
    handoff((Loan){owner,callee,disposer,backing,slot,{}},borrower,resume,second,preserved,older);
    /* Two distinct private bases. Apply both cases of the value length.
     * An empty loan still cannot authorize disposal by the reader. */
    for (unsigned empty=0;empty<2;empty++) {
        Ref31 surviving[]={older,slot.range,{4,1,0,1-empty}};
        for (unsigned i=0;i<2;i++) {
            unsigned n=i ? 1-empty : 1;
            Object31 temp={3+i,1,1,n,1,1,Bytes31};
            View31 read={{3+i,1,0,n},{chosen,n}},all={{3+i,1,0,1},{chosen,2}};
            handoff((Loan){owner,callee,disposer,temp,read,{chosen,2-n}},
                    borrower,resume,chosen,preserved,older);
            Ref31 conflict={3+i,1,n,0};
            require(!release31(temp,release==disposer,all,surviving,3-i),"retirement owner");
            require(release31(temp,true,all,&conflict,1)==Escape31,"disposal");
        }
    }
    /* Size of a finite summary derivation = constructor + child +
     * all siblings. Both recursive rules must consume the constructor.
     * This ranks derivations, never stack capacity or C termination. */
    literal("derivation ");
    for (unsigned i=0;i<2;i++) {
        require(number(' ')==(i?501:414),"call rule");
        unsigned delta=number(i?'\n':' ');
        Linear childSize=i?y:x,siblings=i?x:y;
        Linear root=succ(plus(x,y));
        require(equal(plus(plus(childSize,siblings),scale(delta,unit)),root) &&
                le(succ(childSize),root),i?"circular summary":"strict subderivation");
    }
}
