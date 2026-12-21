/* Untrusted candidate induction coefficients and resource partitions. */
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
    if (argc>2 || (argc==2 && strcmp(argv[1],"--rename"))) return 2;
    int base=argc==2?30:10;
    puts("GD40/1\nsubject c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f");
    puts("key.K 1 0 0 0 0 9\nlast.formal 1 0 0 0 0 8\nparameter.use 8\nchild.key 9\ndefinition.arm 546\ncache.arm 536");
    puts("first.wid 0 0 0 0 0 37\nsecond.wid 0 0 0 0 0 42");
    puts("M.eligible 1\nchild.invoke 0\nK.eligible 1\nplus.invoke 0\nchild.measure 0 0 0 0 0 1\nparent.measure 1 0 0 0 0 2");
    puts("child.remaining 0 0 0 0 0 0\ncontinuation.next 1 0 0 0 0 1");
    puts("interior 0 1 1 0 0 0\nunread 0 0 0 1 1 1");
    puts("loop.input 0 1 1 1 1 1");
    puts("open 0 0 1 0 1\nclose 2 0 0 0 0\ncomma 1 0 0 1 0\nordinary 0 0 0 0 1");
    puts("nested.open 0 1 2 0 1\nnested.close 0 1 0 0 1\nnested.comma 0 1 1 0 1\nnested.data 0 1 1 0 1");
    puts("arity 0 1 0 1 0 1\nsplit.start 0 0 1 0 0 0");
    puts("seed.length 0 1 1 0 1 3\ninspect.length 0 1 1 0 1 2\nconsume.length 0 1 1 0 1 1");
    puts("pending.position 0 0 0 1 0 0\nschedule.slot 0 0 0 0 1 0");
    puts("data.slot 0 0 0 1 1 1");
    puts("loop.base 1 0 0 0 0 0\nloop.next 1 0 0 0 0 1\nrecords 1 1 0 0 0 1");
    puts("record.byte 48 0 0 0 0 0\nembedded.byte 48 0 0 0 0 16\nflag.byte 48 0 0 0 0 40");
    puts("initialized 48 48 0 0 0 48\nremaining.record 1 0 1 0 0 1");
    puts("raw.prefix 1 1 0 0 0 0\nrealloc.event 4\ngrown 2 0 0 0 0 2");
    printf("fresh %d\n",base);
    puts("file.event 1\nretained.share 1\nactive.share 1\nreturned.share 2\nprivate.ticket 2\nextra.writer 0");
    puts("raw.point 176");
    puts("caller.roots 14\nservice.edges 1\nscheduled.edges 17\nhide.tail 0\nchild.loans 96\noutstanding 0\nresumed 31");
    printf("free.cache %d\nfree.family %d\nfree.raw %d\nfree.body %d\nraw.generation %d\ncurrent.generation 55\nbase.offset 0\n",
           base+7,base+5,base+6,base+8,base+6);
    puts("sibling 60\nsibling.target 60\nsibling.event 60\nprivate.extent 88 88 0 0 0 0");
    puts("charge.failure 1 0\npartial.raw 3 0\nenter.failure 2 0\npublish.failure 7 0\nscheduled 7 1\nexits 31");
    puts("definition.bytes 2 0 1 0 0 15\ndefinition.tokens 2 0 0 0 0 7\ndefinition.last 2 0 0 0 0 6");
    puts("invocation.rank 2 0 0 0 0 16\ninvocation.byte 2 0 1 0 0 35");
    puts("matched.rank 3 1 0 0 0 18\nmatched.byte 3 1 1 1 0 37");
    puts("pending.rank 3 1 0 0 0 19\npending.byte 3 1 1 1 0 38\ndefinition.z 2 0 1 0 0 33");
    puts("definition.spelling 2 0 1 0 0 13\nresumed.key 1 0 0 0 0 9\nresumed.origin 2 0 0 0 0 6\nsuffix.byte 3 1 1 1 1 38");
    puts("child.origin 0 0 0 0 0 18\nchild.byte 0 0 0 0 0 37\nchild.unread 0\nchild.emitted 1");
    puts("cache.parent 18\nbody.parent 6\nintersection 0\nhide.member 7\nlookup 9\nsuppressed 0");
    puts("noninvocation.length 1 0 0 0 0 1\npredecessor.work 0 0 0 0 0 2");
    puts("source.bytes 1 1 1 0 0 25\nstar.offset 0 0 0 1 0 22\nword.offset 1 1 0 0 0 22");
    puts("word.bytes 0 0 1 0 0 2\nwindow 1 0 0 0 0 4\nbefore.star 0 0 0 0 1 3\n"
         "raw.slot 0 0 0 1 0 0\nargument.count 1 0 0 0 0 1\nword.index 1 0 0 0 0 11");
    puts("collected 1 1\nword.top 0 0 0 0 0 1\nbody.size 1 0 0 0 0 3\ncharge 1 0 0 0 0 6");
    puts("left 1 0 0 0 0 0\nright 1 0 0 0 0 2\nright.index 0 0 0 0 0 8");
    puts("right.offset 0 0 0 0 0 18\nconcat 0 0 1 0 0 3\ndischarged 3\nend");
    return fflush(stdout) || ferror(stdout);
}
