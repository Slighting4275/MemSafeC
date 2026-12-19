/* GD5. All fields unsigned words, no compiler pointers. */
#include <stdint.h>
typedef uint64_t U;
enum { Blocks=49, Rows=48 };
typedef struct { U op,d,a,b,k,width,uns,arg; } Op;
typedef struct { U count,term,test,yes,no,ret,must,may,loans; Op row[Rows]; } Block5;
typedef struct { U site,op,l,r,d,block,yes,no; } Origin5;
typedef struct { U version,locals,parent,child,ancestor; Origin5 origin[6]; Block5 cfg[3][Blocks]; } Graph;
typedef struct { U frame,iteration,x,end,cut,stop,move,reinit,live,next,route; } Visit;
