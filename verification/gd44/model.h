/* Shared statement, no decision procedure. The sites denote guarded
 * alternatives, with stuttering between observations. Project one private
 * owner at a time. Returns are to its lender in the current activation. */
enum Permission { Empty=1, Whole=2, Reading=4, Updating=8, Moving=16,
                  Ended=32, Residual=64, Fault=128 };
enum Action { Keep, Acquire, Inspect, ReadBack, Mutate, WriteBack, Replace,
              Rebind, Exclusive, Retire, Weak, Stop };
enum Cut { Start, Buffer, Query, Returned, Building, Owned, Detached, Fold,
           Paste, Failure, Finished, Terminal, Allocated, Cuts };
typedef struct { enum Cut from; enum Action action; enum Cut to; unsigned site; } Arc;
static const Arc edges[]={
    /* Instantiate with either buffer. Terminal includes unreturned calls. */
    {Start,Keep,Finished,358}, {Start,Stop,Terminal,365},
    {Start,Acquire,Buffer,363}, {Start,Acquire,Buffer,364},
    {Buffer,Stop,Terminal,365}, {Buffer,Keep,Buffer,379},
    {Buffer,Inspect,Query,388}, {Buffer,Inspect,Query,389},
    {Query,Keep,Query,76}, {Query,Keep,Query,88}, {Query,Keep,Query,132},
    {Query,Stop,Terminal,79}, {Query,ReadBack,Returned,89},
    {Query,ReadBack,Returned,112}, {Returned,Keep,Returned,389},
    {Returned,Retire,Finished,390}, {Returned,Retire,Finished,391},
    /* Track a body or optional until completion or abandonment of its
     * fold. No positive-length fold until a successful allocation. */
    {Start,Keep,Building,499}, {Start,Keep,Building,556},
    {Building,Keep,Building,501}, {Building,Keep,Finished,256},
    {Building,Stop,Terminal,240}, {Building,Acquire,Allocated,241},
    {Owned,Exclusive,Owned,244}, {Owned,Keep,Owned,414},
    {Owned,Keep,Owned,501}, {Owned,Keep,Finished,256},
    {Owned,Stop,Terminal,237}, {Owned,Stop,Terminal,240},
    {Owned,Replace,Detached,239}, {Detached,Rebind,Allocated,241},
    {Owned,Keep,Fold,502}, {Owned,Keep,Fold,561},
    {Fold,Keep,Finished,460}, {Fold,Keep,Finished,469},
    {Fold,Exclusive,Fold,466}, {Fold,Mutate,Paste,462},
    {Paste,Keep,Paste,332}, {Paste,Stop,Terminal,319},
    {Paste,WriteBack,Fold,309}, {Paste,WriteBack,Fold,348},
    {Paste,Keep,Failure,348}, {Failure,WriteBack,Finished,463},
    /* Abstract join across 525 and 529. Assignment on the taken branch
     * is definite. For the joined service footprint the former
     * obligation can also persist. No such reference is required to exist. */
    {Owned,Weak,Owned,529},
    {Allocated,Exclusive,Owned,244}, {Paste,Keep,Failure,316},
    {Building,Keep,Finished,498}, {Owned,Keep,Finished,498},
    {Building,Keep,Finished,528}, {Owned,Keep,Finished,528},
    {Building,Keep,Finished,517}, {Owned,Keep,Finished,517},
    {Building,Keep,Finished,469}, {Owned,Keep,Owned,525},
    {Building,Keep,Building,414}, {Building,Keep,Finished,523},
    {Owned,Keep,Finished,523}, {Building,Keep,Finished,511},
    {Owned,Keep,Finished,511}, {Building,Keep,Finished,478},
    {Owned,Keep,Finished,478}, {Building,Keep,Finished,486},
    {Owned,Keep,Finished,486}, {Building,Keep,Finished,493},
    {Owned,Keep,Finished,493}, {Building,Keep,Finished,496},
    {Owned,Keep,Finished,496}, {Building,Keep,Finished,543},
    {Owned,Keep,Finished,543}
};
#define COUNT44(a) (sizeof(a)/sizeof *(a))
