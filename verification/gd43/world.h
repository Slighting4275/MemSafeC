/* Pointwise projection at an arbitrary live spelling byte. One budget
 * across active, suspended and retained holders, independent of the number
 * of occurrence edges. Retaining a key does not mint a ticket. */
static void permissions43(void) {
    Object31 bytes={1,1,3,3,1,1,Bytes31};
    View31 tickets[]={{{1,1,0,2},{1,0}},{{1,1,1,2},{1,0}},{{1,1,1,1},{1,0}}};
    tickets[0].cell.share=take43("reader");
    tickets[1].cell.share=take43("lender");
    tickets[2].cell.share=take43("older");
    size_t n=tickets[2].cell.share?3:2;
    need43(combine31(bytes,tickets,n)==Good31,"aggregate");
    /* Fold an arbitrary older ledger at the point where the new
     * interval overlaps it. Check associativity including failed joins. */
    for (unsigned a=0;a<9;a++) for (unsigned b=0;b<9;b++) for (unsigned c=0;c<9;c++) {
        Cell31 i={a/3,a%3},j={b/3,b%3},k={c/3,c%3},ij,jk,m,nc;
        bool left=join31(i,j,&ij)&&join31(ij,k,&m);
        bool right=join31(j,k,&jk)&&join31(i,jk,&nc);
        need43(left==right && (!left||(m.share==nc.share && m.value==nc.value)),"ledger-fold");
    }
    /* At each constructor there is one inbound field per initialized
     * occurrence. Split total into older frames, sibling edges and local
     * copies. Reallocation transports edges, it does not copy ownership. */
    Linear older=plus(x,y),active=succ(z),all=plus(older,active);
    prove43("transfer.local",all);
    prove43("copy.incoming",succ(all));
    prove43("relocate.incoming",all);
    prove43("retire.local",plus(older,z));
    prove43("new.loan.roots",plus(all,succ(t)));
    prove43("return.roots",all);
}

/* A shadow of a single distinguished occurrence. Keys and event names
 * are separate sorts. The sibling has identical payload, different
 * publication. Relocation preserves publication, collection makes a
 * fresh child. Reading the cache cannot rewrite the old raw identity. */
typedef struct {
    unsigned id,parent,origin,owner,event,meaning,hide;
    Linear length,sym;
} Carrier43;
#include "publication.h"
typedef struct {
    Carrier43 published,raw;
    Object31 backing;
    View31 slot;
    Lookup43 before,after[3];
    unsigned loan,lender,borrower;
} World43;
static World43 transport43(void) {
    unsigned b=take43("base");
    need43(b>16 && b<=9000,"base");
    Carrier43 lhs={b+1,b,b,b+2,b+3,b+4,b+5,succ(plus(t,spare)),succ(y)};
    Carrier43 other=lhs;
    other.id=b+6;
    unsigned parent=take43("schedule.parent");
    need43(parent==lhs.id && parent!=other.id,"schedule.parent");
    Carrier43 published=lhs;
    published.id=take43("schedule.fresh");
    published.parent=parent;
    need43(published.id>b+6 && published.id<9900,"schedule.fresh");
    /* The schedule step already includes any 572 rewrite in lhs. */
    Object31 stack={2,b,88,88*take43("active.slots"),88,8,Token31};
    View31 cell={{2,b,0,88},{published.id,2}};
    unsigned retained=take43("retained.owner");
    unsigned retained_event=take43("retained.event");
    Ref31 roots[]={{lhs.owner,lhs.event,0,1},{retained,retained_event,1,0}};
    bool authority=take43("retire.ticket")==1;
    unsigned moved=take43("move.event");
    need43(!replace31(&stack,cell,authority,moved,176,roots,LENGTH43(roots)) &&
           moved==b+7 && retained==lhs.owner,"relocation");
    need43(access31(stack,cell,false)==Stale31,"prior-dead");
    cell.range.event=take43("read.event");
    need43(!access31(stack,cell,false),"read.event");
    value43("fit.event",stack.event);
    value43("pop.id",cell.cell.value);
    Carrier43 local=published;
    /* Overwrite the vacated slot before testing any dependency of the
     * local. The temporary holds a value and cannot borrow that slot. */
    cell.cell.value=other.id;
    need43(!access31(stack,cell,true) && cell.cell.value!=local.id,"reuse");
    value43("local.slot.loan",0);
    Carrier43 raw=local;
    raw.parent=take43("collected.parent");
    need43(raw.parent==local.id,"collected.parent");
    raw.id=take43("collected.id");
    need43(raw.id>local.id,"collected.id");
    value43("consumer.id",raw.id);
    value43("constructor",raw.origin);
    value43("hide",raw.hide);
    value43("symbol",raw.meaning);
    value43("owner",raw.owner);
    value43("epoch.event",raw.event);
    prove43("initialized.length",raw.length);
    prove43("end.byte",plus(x,raw.length));
    /* The low word is insufficient on its own. Decomposition into
     * arbitrary hi and lo is exact on this target. */
    static_assert(SIZE_MAX==UINT64_MAX && sizeof(ScToken)==48);
    value43("high.shift",sizeof(uint32_t)*8);
    World43 w={.published=published,.raw=raw,
               .backing={5,b+8,88,88,88,8,Token31},
               .slot={{5,b+8,0,88},{raw.id,2}}};
    w.before=publication43(raw,w.after);
    for (size_t j=0;j<LENGTH43(roots);j++)
        need43(!access31(w.before.bytes,(View31){roots[j],{raw.meaning,1}},false),"retained-live");
    return w;
}

/* Tagged loan, with no rule equating exclusive use to disposal. The
 * event, owner and ordinal of a field are distinct from the current
 * output backing. All older loans are passed as an untouched prefix. */
typedef struct {
    unsigned tag,lender,borrower,family,event,raw,immutable,writer,dispose;
    Linear offset;
} Loan43;
static void loans43(World43 *w) {
    Linear hole=plus(scale(48,x),scale(16,unit));
    need43(le(plus(hole,scale(24,unit)),scale(48,succ(x))),"embedded");
    Loan43 opened={1,2,3,4,5,w->slot.cell.value,w->raw.meaning,2,0,hole};
    Loan43 carried={};
    carried.tag=take43("loan.tag");
    carried.lender=take43("loan.lender");
    carried.borrower=take43("loan.child");
    carried.family=take43("loan.family");
    carried.event=take43("loan.event");
    carried.raw=take43("loan.raw");
    carried.immutable=take43("loan.immutable");
    carried.writer=take43("loan.writer");
    carried.dispose=take43("loan.dispose");
    carried.offset=scale(8,term43("loan.offset"));
    need43(carried.tag==opened.tag && carried.lender==opened.lender &&
           carried.borrower==opened.borrower && carried.family==opened.family &&
           carried.event==opened.event && equal(carried.offset,hole),"loan-identity");
    need43(carried.raw==opened.raw && carried.immutable==opened.immutable,"immutable-loan");
    need43(carried.writer==opened.writer && !carried.dispose,"borrow-authority");
    value43("return.to",carried.lender);
    value43("return.once",1);
    w->loan=carried.tag;
    w->lender=carried.lender;
    w->borrower=carried.borrower;
    prove43("stack.enter",succ(spare));
    prove43("stack.restore",spare);
    /* Cache hit, refused entry, success, immediate and partial failure.
     * The hit and refusal do not open a loan. Any completed call marks
     * expanded, but only an ok path proceeds to read its current prefix. */
    unsigned returned=take43("return.mask");
    unsigned marked=take43("expanded.mask");
    unsigned reads=take43("access.mask");
    for (unsigned j=0;j<5;j++) {
        unsigned bit=1u<<j;
        need43(!!(returned&bit)==(j>=2) && !!(marked&bit)==(j!=1) &&
               !!(reads&bit)==(j==0||j==2),"return-branches");
    }
    need43((returned|marked|reads)<32,"return-width");
    /* x prior outputs followed by y child emissions. Including y=0
     * also covers prefixes suspended before any child write. */
    prove43("output.after",plus(x,y));
    prove43("failure.after",plus(x,succ(y)));
    prove43("output.fit",z);
    Linear moved=term43("output.move");
    need43(equal(moved,plus(z,succ(t))),"output.move");
    prove43("return.move",moved);
    /* With x prior values and y+1+z performed child emissions, each
     * old relative position and the y-th new emission survive even
     * on a subsequent failure. This binds order given those emissions. */
    Linear selected=term43("emitted.position");
    need43(equal(selected,plus(x,y)) &&
           equal(plus(succ(selected),z),plus(x,succ(plus(y,z)))),"emitted.position");
    prove43("emitted.parent",y);
    prove43("older.position",x);
    /* A sealed raw vector admits a temporarily shared view. Restore
     * the writer to its lender after all inner reads have finished. */
    View31 locked=w->slot;
    locked.cell.share=1;
    View31 read=locked;
    read.range.event=take43("loan.generation");
    read.cell.value=carried.raw;
    need43(!combine31(w->backing,(View31[]){locked,read},2) &&
           join31(read.cell,locked.cell,&w->slot.cell) &&
           !access31(w->backing,w->slot,true),"loan.generation");
}
static World43 world43(void) {
    permissions43();
    World43 w=transport43();
    loans43(&w);
    return w;
}
