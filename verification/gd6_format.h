#include <stdint.h>
typedef uint64_t W;
enum { MAXB=192, MAXI=128 };
typedef struct { W op,d,a,b,k,width,arg,extra; } Step;
typedef struct { W count,end,test,yes,no,ret,must,may,parent,child,invalid; Step row[MAXI]; } Block;
typedef struct { W site,op,left,right,block,yes,no; } Guard;
typedef struct { W root,depth,first,last,deref,mut,parents,ancestors,arena; } Loan;
typedef struct { W version,locals,loans,blocks[3]; Guard guard[4]; Loan loan[8]; } Header;
/* Bound names 0=current, 1=successor. A retained installation is 0,
 * a new one is 1. Inactive fields have value 2. */
typedef struct {
    W activation,iteration,atoms,n,owner,path,parent,child,generation,version;
    W taken,retired,after_n,after_owner,after_version,after_loans,after_epoch,route;
} Edge;
