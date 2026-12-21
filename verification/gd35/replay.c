#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gd29/vector.h"
#include "gd31/resource.h"
#include "gd31/frames.h"
#include "join.h"
bool boundary32(void);
#define ACCEPT(x) do{if(!(x)){fprintf(stderr,"GD35 rejected rule %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static FILE *cert;
static void row(const char *expected){
    char line[128];
    ACCEPT(fgets(line,sizeof line,cert) && !strcmp(line,expected));
}

/* Affine forms in four independent natural numbers: earlier cells,
   earlier merges, current chain merges, unread tail. Plus a constant.
   Bounded coefficient grammar and fixed depth keep these int operations
   within [-1024,1024]. The variables themselves are never instantiated. */
typedef struct {int v[5];} Form;
static const Form zero={},cells={{1}},prior={{0,1}},trail={{0,0,1}},
    tail={{0,0,0,1}},one={{0,0,0,0,1}};
static Form add(Form a,Form b){
    for(int j=0;j<5;j++)a.v[j]+=b.v[j];
    return a;
}
static Form times(int m,Form a){
    for(int j=0;j<5;j++)a.v[j]*=m;
    return a;
}
static bool le(Form a,Form b){
    for(int j=0;j<5;j++)if(a.v[j]>b.v[j])return false;
    return true;
}
static bool eq(Form a,Form b){return le(a,b)&&le(b,a);}
static Form next(Form a){return add(a,one);}
static Form prev(Form a){return add(a,times(-1,one));}
static bool lt(Form a,Form b){return le(next(a),b);}
typedef struct {int a,b,c,d,e,f;} Coordinates;
static Form cursor(Coordinates q,Form u,Form k){
    return add(times(q.a,u),times(q.b,k));
}
static Form start(Coordinates q,Form u,Form k,Form r){
    return add(add(times(q.c,u),times(q.d,k)),add(times(q.e,r),times(q.f,one)));
}

/* The prefix partitions into u contiguous chains. Each chain consists
   of one atom followed by zero or more operator/atom pairs. A chain's
   result is the nested ordered term paste(previous,op,right). Its
   leaves are indexed publications, not equivalence classes of bytes.
   Keep the actual inputs of earlier successful calls opaque. */
static bool induct(Coordinates q){
    if(!eq(cursor(q,zero,zero),zero))return false;
    /* Plain branch, even empty prefix. The current slot is captured
       before a possibly self-overlapping store. */
    Form u=cells,k=prior,i=cursor(q,u,k),n=add(next(i),tail);
    if(!le(u,i)||!lt(i,n)||!lt(u,next(i))||
       !eq(cursor(q,next(u),k),next(i))||
       !eq(start(q,next(u),k,zero),i))return false;
    /* Nonempty prefix. k = earlier merges + trailing merges.
       The unprocessed suffix begins at i. Successful guarding exposes
       two slots, with arbitrary suffix after them. */
    u=next(cells);k=add(prior,trail);i=cursor(q,u,k);
    n=add(next(next(i)),tail);
    Form first=start(q,u,k,trail),left=prev(u),right=next(i);
    if(!eq(first,cursor(q,cells,prior))||
       !eq(i,next(add(first,times(2,trail))))||
       !le(zero,left)||!lt(left,u)||!le(u,i)||!lt(i,right)||!lt(right,n))return false;
    /* The precondition for the next iteration is an unchanged earlier
       prefix [0,left), exactly one updated last cell, and preservation
       of every slot from i+2. The right leaf is the original i+1. */
    Form after=cursor(q,u,next(k));
    if(!eq(after,next(right))||!lt(i,after)||!le(after,n)||!lt(left,after)||
       !eq(start(q,u,next(k),next(trail)),first))return false;
    /* Exit at n=i, including the empty fold. */
    return le(cells,cursor(q,cells,prior));
}

static void folds(void){
    row("seed\n");
    row("copy current used\n");
    row("merge last next last\n");
    row("reject left end operator call\n");
    row("exit used\n");
    /* Short circuit evaluation. Number of remaining cells saturates
       at two. No access to the next slot on either early guard. */
    for(int left=0;left<=1;left++)for(int remain=0;remain<=2;remain++)
    for(int op=0;op<=1;op++)for(int right_op=0;right_op<=1;right_op++)
    for(int success=0;success<=1;success++){
        enum {Exit,Copy,Reject,Failed,Merged} result=Exit;
        bool reads_next=false,call=false;
        if(remain){
            if(!op)result=Copy;
            else if(!left || remain==1)result=Reject;
            else{
                reads_next=true;
                if(right_op)result=Reject;
                else{call=true;result=success?Merged:Failed;}
            }
        }
        ACCEPT(reads_next==(op && left && remain==2));
        ACCEPT(call==(op && left && remain==2 && !right_op));
        ACCEPT((result==Exit)==!remain && (result==Copy)==(remain && !op));
        ACCEPT((result==Reject)==(remain && op && !call));
        ACCEPT((result==Failed)==(call && !success));
        ACCEPT((result==Merged)==(call && success));
    }
}

/* Normal false return from either argument site. Check an arbitrary
   suspended optional continuation by a one-frame induction. In
   particular, line 514 executes even on failure but 546 does not. */
static void unwind(void){
    row("failure 498 528 501 517 560\n");
    for(int stringify=0;stringify<=1;stringify++)for(int len=0;len<=1;len++){
        bool child=false;
        bool call502=child,ok=child && call502;
        bool call504=ok && stringify;
        bool copy508=!call504 && ok && len;
        bool return517=!copy508 && !ok;
        ACCEPT(!call502 && !call504 && !copy508 && return517);
        bool outer560=!return517;
        ACCEPT(!outer560);
    }
}
#include "transport.h"
int live35(const char *mode,const char *path);
int main(int argc,char **argv){
    if(argc==4 && !strcmp(argv[1],"--live")){
        ACCEPT(boundary32() && services35());
        return live35(argv[2],argv[3]);
    }
    bool resources=argc==3 && !strcmp(argv[1],"--resources");
    ACCEPT((argc==2 || resources) && boundary32());
    if(!strcmp(argv[1],"--demand"))return demand35();
    cert=fopen(argv[resources?2:1],"rb");
    ACCEPT(cert);
    row("publish optional.data[j]\n");
    row("publish sub\n");
    row("publish replacement\n");
    ACCEPT(arithmetic((Plan){16,2,2},(Layout){88,8})==Valid);
    ACCEPT(single((Step){1,1,1,true,true,true,true,false})==Valid);
    char line[128];
    ACCEPT(fgets(line,sizeof line,cert));
    Coordinates q;
    int end=0;
    ACCEPT(sscanf(line,"coordinates %2d %2d %2d %2d %2d %2d%n",
        &q.a,&q.b,&q.c,&q.d,&q.e,&q.f,&end)==6 && !strcmp(line+end,"\n"));
    ACCEPT(induct(q));
    for(int j=0;j<6;j++){
        Coordinates bad=q;
        int *p[]={&bad.a,&bad.b,&bad.c,&bad.d,&bad.e,&bad.f};
        (*p[j])++;
        ACCEPT(!induct(bad));
    }
    row("fold optional\n");folds();
    row("fold body\n");folds();
    unwind();row("end\n");
    ACCEPT(fgetc(cert)==EOF && !ferror(cert) && !fclose(cert));
    if(resources){
        resources35(q);
        return ferror(stdout);
    }
    puts("12a\tconditional positions\ti=u+2k\tlast origin=u-1+2(k-r)\t6 mutations refused");
    puts("09a\tfalse selection unwinds through 517, no next selection");
    puts("12b\topen\t05c permissions, 06a spelling and 12c prior constructors");
    return ferror(stdout);
}
