/* Check the raw scanning induction up to each heap-changing service.
   The indexed certificate is validated before this supplementary pass. */
#define main dispatch_only
#include "process.c"
#undef main
bool match_frontier(void);
typedef struct {int a[6];} Lin;
#define LIN(...) ((Lin){{__VA_ARGS__}})
/* Verify P(x') as a nonnegative combination of two rows and a
   constant. v maps the old cursor coordinate to a new affine form. */
static bool entail(Lin post,Lin v,Lin a,Lin b,int slack){
    if(slack<0)return false;
    for(int k=0;k<6;k++)
        if((k==2?0:post.a[k])+post.a[2]*v.a[k]!=a.a[k]+b.a[k]+(k?0:slack))return false;
    return true;
}
static bool windows(int fault){
    /* 1,h,j,n,t,k. h is the outer cursor, j the inner scan, n the
       raw length. n-1 is initialized EOF. Therefore every iteration
       taking the non-EOF arm has j <= n-2 (possibly earlier EOF).
       Thus j++ always lands on or before the sentinel. */
    Lin here=LIN(0,0,1),first_index=LIN(1,1),next=LIN(fault==1?2:1,0,1);
    Lin outer=LIN(-2,-1,0,1),inner=LIN(-2,0,-1,1),zero=LIN(0);
    Lin safe=LIN(-1,0,-1,1),progress=LIN(-1,-1,1);
    if(!entail(safe,LIN(0),LIN(-1,0,0,1),zero,0)||
       !entail(safe,first_index,outer,zero,0)||!entail(progress,first_index,zero,zero,0)||
       !entail(safe,next,inner,zero,0)||!entail(progress,next,progress,zero,1))return false;
    /* For an ordinary run and nonempty directive respectively, t
       starts at h or h+2. h+1==j skips the directive. j>=t allows
       a zero argument count even at EOF. Each chosen k in [0,j-t)
       is backed by slot t+k. Incrementing t on the no-macro prefix
       preserves the exclusive end and strictly shrinks the suffix. */
    for(int dir=0;dir<2;dir++){
        int delta=dir?2:0;
        Lin start=LIN(-delta,-1,1),bound=dir?LIN(-2,-1,1):progress;
        if(!entail(start,here,bound,zero,dir?0:1)||
           !entail(LIN(-delta-1,-1,0,1),here,start,safe,0))return false;
    }
    Lin in=LIN(-1,0,1,0,-1,-1);
    if(!entail(LIN(-2-(fault==2),0,0,1,-1,-1),here,in,safe,0))return false;
    /* Setting the third coordinate to be the suffix start, with
       fourth the exclusive end, j<end entails j+1<=end. */
    if(!entail(LIN(0,0,-1,1),next,LIN(-1,0,-1,1),zero,0))return false;
    /* count remains <=h for the direct emit path, including skipped
       lines. count' = count+j-h and h'=j. old t=count. */
    if(!entail(LIN(0,0,-1,0,0,1),LIN(fault==5, -1,0,0,1,1),LIN(0,1,0,0,-1),zero,0))return false;
    return true;
}
static bool cert(const char *file,void *v,size_t size){
    FILE *f=fopen(file,"rb");
    return f&&fread(v,1,size,f)==size&&fgetc(f)==EOF&&!ferror(f)&&!fclose(f);
}
static bool frontier(const Lexer26 *l,const Route26 *r,const Proof27 *p,int fault){
    if(!l->eof||l->path[Eof26].successor!=3||!l->path[Eof26].append||
       l->raw.last_power!=58||p->limits[0]!=64||!windows(fault))return false;
    if(memcmp(l->fields,r->fields,sizeof l->fields)||memcmp(p->fields,r->fields,sizeof p->fields))return false;
    unsigned reached=0;
    for(int d=0;d<=64;d++)for(int k=0;k<12;k++)for(int x=0;x<256;x++){
        int parent=x&1,active=!!(x&2);
        /* The fold over the parent is true at depth zero. The top
           flag can only suppress activity, never create it. */
        if((d==0&&!active)||(d==1&&!parent)||(d>0&&active&&!parent))continue;
        Env e={.d=d,.active=active,.parent=parent,.exists=!!(x&4),.has=!!(x&8),.ok=1,
          .taken=!!(x&16),.otherwise=!!(x&32),.special=k==3||k==4,
          .ret=!!(x&64),.answer=!!(x&128),.word=k==11?"":words[k]};
        statement(k==11?ordinary:first,&e);
        /* These services require further heap induction. The direct
           prefix of Run is charged one slot per raw input, not for
           expansion output. No such bound follows after the call. */
        if(e.action==Eval||e.action==Include||e.action==Embed||e.action==Run){
            reached|=1u<<e.action;
            continue;
        }
        if(!e.ok){
            if(!e.stop||(!e.diagnostic&&e.action!=Define))return false;
            reached|=128;continue;
        }
        if(e.d<0||e.d>64||e.d>d+1||e.d+1<d)return false;
        for(int i=0;i<e.d;i++)
            if(i>=d&&(e.d!=d+1||k>=3||fault==3))return false;
        if(e.action==Undef&&!e.has)return false;
        reached|=1u<<e.action;
    }
    if(reached!=255)return false;
    /* An arbitrary prefix of the dispatch-only subrelation emits
       nothing. EOF closes the iteration. Every break skips SC0026.
       Delete raw, then dictionary. A successful push is required to
       enter parsing; its only token has kind EOF. No declaration body
       or type is entered. Abort on allocation is a terminal edge. */
    for(unsigned d=0;d<=64;d++)for(unsigned bits=0;bits<8;bits++){
        bool broken=bits&1,diagnosed=bits&2,allocated=bits&4;
        bool residual=!broken&&d;
        bool append=!broken&&!residual;
        bool parse=append&&allocated;
        bool output=parse&&!diagnosed;
        if((output&&(broken||d||diagnosed))||(!append&&parse))return false;
        unsigned live=127;
        for(int i=0;i<7;i++){
            if(i==2&&append&&!allocated)break;
            unsigned id=i==1&&fault==4?1:p->release[i];
            if(id!=r->release[i]||id!=1u+i||!(live&(1u<<i)))return false;
            live&=~(1u<<i);
        }
        if(live!=(append&&!allocated?124u:0u))return false;
    }
    return true;
}
int main(void){
    Lexer26 l;Route26 r;Proof27 p;
    if(!match_frontier()||dispatch_only())return 1;
    if(!cert("build/tests/gd26_lexer.cert",&l,sizeof l)||
       !cert("build/tests/gd26_route.cert",&r,sizeof r)||
       !cert("build/tests/gd27_child.cert",&p,sizeof p))return 2;
    if(!frontier(&l,&r,&p,0))return 3;
    for(int k=1;k<=5;k++)if(frontier(&l,&r,&p,k))return 4;
    puts("scan\tEOF credit and both slices\t6 joins\t5 refusals");
    puts("exit\tdispatch-only prefix under dictionary and host contracts\tempty TU or early stop");
    puts("open\tEval Include Embed Run heap effects and general parser");
    return ferror(stdout)?5:0;
}
