/* Untrusted coefficient proposal. Coordinates in each family are
 * stars, spaces, interior letters, arbitrary rank, hops minus one, 1. */
#include <stdio.h>

static void family(int width,int extra) {
    int stride=10+2*width, first=22+stride+extra;
    int call=13+extra, bytes=first-width-21;
    printf("grammar %d %d\n",width,extra);
    printf("lines 0 0 0 0 %d %d\n",stride,bytes);
    printf("target.byte 0 0 0 0 %d %d\n",stride,bytes-2);
    printf("target.rank 0 0 0 0 4 %d\n",3+extra);
    printf("call.rank 0 0 0 0 4 %d\n",call);
    printf("spent 0 0 0 0 2 %d\n",2+extra);
    printf("source.bytes 1 1 1 0 %d %d\n",stride,first+3);
    printf("star.offset 0 0 0 1 %d %d\n",stride,first);
    printf("word.offset 1 1 0 0 %d %d\n",stride,first);
    puts("word.bytes 0 0 1 0 0 2\nwindow 1 0 0 0 0 4\nbefore.star 0 0 0 0 1 3\n"
         "raw.slot 0 0 0 1 0 0\nargument.count 1 0 0 0 0 1");
    printf("word.index 1 0 0 0 4 %d\n",call+2);
    puts("collected 1 1\nword.top 0 0 0 0 0 1\nbody.size 1 0 0 0 0 3");
    printf("charge 1 0 0 0 2 %d\n",6+extra);
    puts("left 1 0 0 0 0 0\nright 1 0 0 0 0 2");
    printf("right.index 0 0 0 0 4 %d\n",call-1);
    printf("right.offset 0 0 0 0 %d %d\n",stride,bytes+18);
    puts("concat 0 0 1 0 0 3");
}

int main(void) {
    puts("GD39/1\n"
         "pending.slot 0 1 0 0 0 0\n"
         "vacated 1 1 0 0 0 1\n"
         "capacity 1 1 1 0 0 2\n"
         "destination 1 1 0 1 0 1\n"
         "stack.length 1 1 0 1 1 2\n"
         "macro.index 1 0 0 0 0 2\n"
         "name.id 1 0 0 0 0 7\n"
         "definition.rank 4 0 0 0 0 3\n"
         "step.work 2 0 0 0 0 2\n"
         "partition 2 2 2 1 1\n"
         "space 0 1 1 1\n"
         "hide.parent 1 0 0 0 0 0\n"
         "hide.member 1 0 0 0 0 7\n"
         "hide.cons 1 0 0 0 0 1\n"
         "union 0 0\n"
         "rhs.rank 4 1 0 0 0 3\n"
         "rhs.id 1 0 0 0 0 8\n"
         "renew 2 6\n"
         "cleanup 0 0 0 3\n"
         "owner 1 1 2 2 2 6");
    for (int w=1;w<=7;w+=6)
        for (int b=0;b<2;b++) family(w,b);
    puts("end");
    return fflush(stdout) || ferror(stdout);
}
