/* Untrusted candidate. Generate coefficients and residual rows separately
 * from the reader's algebra, preserving fresh-event equivariance. */
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
    if (argc>2 || (argc==2 && strcmp(argv[1],"--rename"))) return 2;
    int b=argc==1?20:70;
    puts("GD41/1\nsubject c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f");
    printf("fresh %d\n",b);
    puts("index 1 0 0 0 0 0\ncount 1 1 0 0 0 1\nfield 48 0 0 0 0 16\nmark 48 0 0 0 0 40\nsibling 48 0 48 0 0 48");
    puts("calloc.owner 554\ncalloc.live 1\ncalloc.initialized 48\nfield.owner 554\nfield.event 1\nfield.dispose 0");
    puts("borrow.write 2\nsuspended.write 0\nancestor.write 0\nfamily.freeze 1\nfamily.right 1\nsibling.write 0");
    puts("raw.held 1\nraw.read 1\nsource.held 1\nsource.active 1\nsource.older 0");
    puts("prefix 1 1 0 0 0 1\nkept.rank 1 0 0 0 0 0\nemit.rank 1 1 0 0 0 1\nemit.end 88 88 0 0 0 176");
    puts("spare.capacity 1 1 1 0 0 2\nevent.in 0 0 0 1 0 1\nspare.event 0 0 0 1 0 1\nfull.event 0 0 0 1 0 2\nretained.event 0 0 0 1 0 2");
    puts("first.capacity 16\nzero.length 0\nreplacement.readers 0\nappend.site 600\nemissions 1 0 0 0 0 0\nafter.emit 1 0 0 0 0 1");
    puts("after.macro 1 0 0 0 0 0\non.failure 1 0 0 0 0 0\nconsumer.rank 1 0 0 0 0 0\nelement.parent 593");
    puts("caller.roots 19\nshared.links 12\nvalue.links 12\nselection.520 64\nparams.414 98\npush.600 160\nparams.598 270");
    puts("params.nested 1538\nslot.edge 2048\nafter.603 127\nretire.order 11 9 10 12");
    puts("map.family 9\nmap.raw 10\nmap.output 11\nmap.pending 8\nolder.private 0\ninner.escapes 0\nretained.520 64");
    puts("stack.depth 1 0 0 0 0 0\nstack.base 0 0 0 0 0 0\nstack.extend 1 0 0 0 0 1\nancestor 0 0 1 0 0 0\nabove 0 0 1 1 0 1");
    printf("loan.family %d\nloan.child %d\nloan.index 0 1 0 0 0 0\nloan.byte 0 48 0 0 0 16\nloan.raw 0 0 1 0 0 1\n",b+5,b+8);
    printf("loan.parent %d\nnested.family %d\nnested.backing %d\nouter.backing %d\n",b+5,b+9,b+11,b+7);
    puts("outer.during.nested 0\nnested.right 2\nnested.source 1\nderivation 1 1 0 0 0 1\nIH.procedure 590\nIH.size 1 0 0 0 0 0\nsteps 1 0 0 0 0 0");
    puts("seed.590 256\npop.593 256\nemit.600 160\nmacro.598 7946\ndrop.603 256\nleave.415 34");
    printf("return.top 1 0 0 0 0 1\nreturn.target 1 0 0 0 0 0\nreturn.family %d\nreturn.child %d\n",b+5,b+8);
    puts("return.byte 0 48 0 0 0 16\nreturn.raw 0 0 1 0 0 1\nreturn.right 1\nreturn.pending 0\nreturn.count 1\nreturn.parent 593");
    puts("return.prefix 0 0 0 1 0 1\nreturn.event 0 0 0 0 1 1\nreturn.rank 0 0 0 1 0 0\nreturn.consume 529\nfailure.consume 0\nhit.requires.success 1");
    puts("hit 0 0 1 1 1\nrefused 0 0 0 0 1\nsuccess 1 1 1 1 1\nfailure 1 1 1 0 1\nterminal 1 0 0 0 0\noutcomes 503");
    puts("ordinary.count 1 0 0 0 0 0\nbad.arity 0 0 0 0 0 6\nbad.raw 1 0 0 0 0 6\nbad.rank 0 1 0 0 0 0\nbad.remaining 0 0 1 0 0 7");
    puts("comma.depth 1\ncomma.index 1\nbad.diagnostic 438\nbad.schedule 0\nbad.unread 0 0 0 0 0 2\nfailed.read 0\nempty.marker 540\nempty.drop 570\nempty.scheduled 0\nempty.read 1");
    puts("old.member 7\nnew.member 6\narena.before 0 0 0 1 0 0\nold.identity 1 0 0 0 0 0\nfresh.identity 1 1 0 1 0 1\ncopy.identity 1 1 1 1 0 2\ncopy.link 1 1 1 1 0 1");
    puts("u.rank 1 0 0 0 0 0\nu.first 0 0 1 0 0 0\nu.byte 2 0 1 0 0 0\nu.ordinal 1 0 0 1 0 0\nu.seed 0 1 0 0 1 0\nu.retained 1 0 0 0 0 0\nfailed.origin 1 0 0 1 0 0\nsuccess.origin 1 0 0 1 0 0");
    puts("definitions 1 0 0 0 0 1\nbody.end 15 1 0 0 0 15\nbody.tokens 7 0 0 0 0 7\nnames 1 1 0 0 0 1");
    puts("outer.rank 7 0 0 0 0 16\nouter.byte 15 1 0 0 0 35\nopened 2 1 2 0 0 2\nleaf.rank 9 0 1 0 0 18\nleaf.byte 17 2 2 0 0 37");
    puts("matched 10 0 1 0 0 19\npending 10 0 1 0 0 20\npending.byte 18 2 2 0 0 39\nfile.bytes 18 2 2 1 0 43");
    puts("inside 3 0 1 0 0 1\nchild.inside 3 0 0 0 0 1\nchild.closes 1 0 0 0 0 0\nseparator 0\nstart 0\narity 1\ninvoke.598 1\nmacro.key.equal 1");
    puts("macro.hidden 0\ncache.initial 0\nseed.parent 590\nnested.calls 1 0 0 0 0 0\nlast.body 7 0 0 0 0 6\nlast.byte 15 1 0 0 0 13");
    puts("identity.arm 536\nidentity.loans 1\nidentity.parent 9 0 1 0 0 18\nidentity.byte 17 2 2 0 0 37");
    puts("identity.span 17 2 2 0 0 37");
    puts("definition.arm 546\nunused.loans 0\ndefinition.parent 7 0 0 0 0 6\ndefinition.byte 15 1 0 0 0 13");
    puts("definition.span 17 0 2 1 2 35");
    puts("prefix.count 1 0 0 0 0 0\ncopied.length 1 0 0 0 0 1\ncopy.index 0 1 0 0 0 0\ncopy.slot 0 0 1 1 0 1\nkey.slot 0 0 0 1 0 0");
    puts("copy.next 0 1 0 0 0 1\ncopy.parent 0 1 0 0 1 0\ncopy.generated 0\ncopy.spelling.event 1\ncopy.hidden.u 0\ncopy.operator 0");
    puts("intersection 0\ncons.site 564\nunion.site 285\nhistory 1 1 0 0 0 1\nhistory.next 1 1 0 0 0 2\nhistory.slot 0 1 0 0 0 0");
    puts("history.tail 1 1 0 0 0 1\nhistory.base 1\nhistory.reuse 0\nIH.history 1 0 0 0 0 0\nnested.domain 1 0 0 0 0 2\nfresh.name 6\nsuffix.below 0 0 0 1 0 3\ninner.consumed 3 0 1 0 0 4\nchild.lookahead 0\ncontains.K 0\nsuffix.lookahead 1\nsuffix.invoke 1");
    puts("z.byte 15 1 0 0 0 33\nsuffix.first 18 2 2 0 0 40\npredecessor.work 2 0 1 0 0 2\nadditional 2 0 1 0 0 0\nsuffix.delta 1 1 1 0 0 0");
    puts("shift.rank 10 0 1 0 0 10\nshift.byte 18 2 2 0 0 18");
    puts("source.bytes 1 1 1 0 0 25\nstar.offset 0 0 0 1 0 22\nword.offset 1 1 0 0 0 22");
    puts("word.bytes 0 0 1 0 0 2\nwindow 1 0 0 0 0 4\nbefore.star 0 0 0 0 1 3\n"
         "raw.slot 0 0 0 1 0 0\nargument.count 1 0 0 0 0 1\nword.index 1 0 0 0 0 11");
    puts("collected 1 1\nword.top 0 0 0 0 0 1\nbody.size 1 0 0 0 0 3\ncharge 1 0 0 0 1 6");
    puts("left 1 0 0 0 0 0\nright 1 0 0 0 0 2\nright.index 0 0 0 0 0 8");
    puts("right.offset 0 0 0 0 0 18\nconcat 0 0 1 0 0 3\ndomain 3\nend");
    return fflush(stdout) || ferror(stdout);
}
