/* Untrusted affine candidate. Every free coordinate is a natural number.
 * Renaming affects allocation names, never logical keys. */
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
    if (argc>2 || (argc==2 && strcmp(argv[1],"--rename"))) return 2;
    unsigned b=argc==2?600:300;
    puts("GD42/1\nsubject c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f");
    printf("base %u\n",b);
    puts("rehash.keep 1\ninverse.new 1\ninverse.prefix 1\nload 7\ndenominator 10\nprobe.hit 128\ncollision.advance 1\nvacant.stop 1\nrehash.before.lookup 78");
    puts("epoch.live 1\nprior.id 1 0 0 0 0 1\nprior.count 1 1 0 0 0 1\nmiss.id 1 1 0 0 0 2\nhit.id 1 0 0 0 0 1\nhit.count 1 1 0 0 0 1");
    puts("miss.copy 105\nmiss.nul 0 0 0 1 0 0\nentry.bytes 24 0 0 0 0 48\nold.tail 1 1 0 0 0 2\nbuckets.current 7\nentries.current 7");
    puts("join.count 1 1 1 0 0 1\njoin.old.bytes 1\nend.count 1 1 1 0 1 1\nend.old.length 0 0 0 1 0 0\nend.epoch 1\nrecall.id 1 0 0 0 0 1\nrecall.logical 1\nrecall.address 0");
    puts("fatal.return 0\nfailed.scan.count 1 1 1 0 0 1\ndestroy.epoch 0");
    puts("keyword.table 61");
    puts("wrappers 1 0 0 0 0 1\ndefinition.bytes 15 1 0 0 0 15\ndefinition.tokens 7 0 0 0 0 7\nleft.length 0 0 1 0 0 1\nright.length 0 0 0 1 0 1");
    puts("paste.byte 15 1 0 0 0 30\nright.byte 15 1 0 0 0 33\ncall.byte 17 2 0 1 0 37\nleft.byte 17 2 0 1 0 39\nsource.end 18 2 1 1 0 43");
    puts("call.ordinal 9 0 0 0 0 18\nleft.ordinal 9 0 0 0 0 20\nright.ordinal 7 0 0 0 0 15\nouter.raw 3 0 0 0 0 4\nouter.watched 2 0 0 0 0 2");
    puts("outer.top 1 0 0 0 0 2\nouter.start 0\ninner.top 1\ninner.start 0\ninner.count 1\nfirst.read 408\nraw.read 520\ncache.K 0\nleft.site 536\noperator.site 546\nright.site 546\nfold 561");
    puts("cost 2 0 0 0 0 6\nactive.loans 1 0 0 0 0 1\nafter.loans 0 0 0 0 0 0");
    puts("dst.left 0 0 0 0 0 0\norigin.left 9 0 0 0 0 20\ndst.right 0 0 1 0 0 1\norigin.right 7 0 0 0 0 15\nsentinel 0 0 1 1 0 2\nallocation 0 0 1 1 0 3");
    puts("limit.power 20\nlimit.split 0 0 1 1 1 2\nreject.first 1 1 0 0 0 1\nreject.second 0 1 0 1 0 1\nreject.write 0\ncopy.320 0 0 1 0 0 1\ncopy.321 0 0 0 1 0 1\ncopy.322 0");
    puts("scan.index 1 0 0 0 0 0\nscan.more 1 1 0 0 0 1\nscan.end 0 0 1 1 0 2\nscan.length 0 0 1 1 0 2\nscan.eof 0 0 1 1 0 2\nscan.slots 2\nscan.kind 2\nscan.errors 0\nscan.trailing 0");
    printf("text.owner %u\nfile.content %u\n",b+2,b+1);
    puts("input.loan 1\ninput.return 1\nactive.roots 896\nmanager.edges 26\nentry.edges 1\ntoken.pointers 0\ntemporary.dispose 1\nrelease 2 3 1 4 5 6");
    puts("query.id 1 0 0 0 0 1\nquery.count 1 1 0 0 0 1\nquery.lex 414\nquery.text 340\nsecond.hit 1\nsecond.append 0\ntoken.sym 1 0 0 0 0 1\ntoken.generated 1 0 0 0 0 1\nkey.length 0 0 1 1 0 2");
    puts("miss.before 1 0 0 0 0 0\nmiss.installed 1 0 0 0 0 1\nmiss.second 1 0 0 0 0 1\nprior.second 1 1 0 0 0 1");
    puts("failed.publish 0\nfailure.cleanup 6\nsurvivor.owner 0");
    printf("survivor.event %u\n",b);
    puts("survivor.read 1\nsurvivor.bytes 42\nsurvivor.extent 0 0 1 1 0 2");
    puts("bare.count 1 0 0 0 1 12\nbare.symbol 1 0 0 0 1 13\nbare.hit 1 0 0 0 1 13\nmixed.symbol 0 0 0 0 0 15\npad.existing 1 0 0 0 1 14");
    puts("growth 13 256 512 512 14 256 512 512 256 512 512 512 358 512 512 1024 359 512 1024 1024");
    puts("stack.empty 0 0 0 0 0 0\nstack.step 1 0 0 0 0 1\nheld.index 0 1 0 0 0 0\nheld.depth 0 1 1 0 0 1\nheld.share 1\ncurrent.share 1\nolder.share 0\nolder.writes 0");
    puts("field.byte 0 48 0 0 0 16\nraw.event 0 0 1 0 0 1\nIH.size 1 0 0 0 0 0\nIH.parent 1 1 0 0 0 1\nIH.base 1\nIH.success 1 0 0 0 0 2");
    puts("result.operator 15 1 0 0 0 30\nresult.call 17 2 0 1 0 37\nresult.sym 1 0 0 0 1 13\nresult.flags 1 1 0 0 0\nK.space 0\ninner.space 0\nwrapper.space 1\nwrapper.hide 1 0 0 0 0 2");
    puts("intersection 0\nhide.new 564\nhide.copy 572\nschedule 579\nappend 600\ncache.rank 0 0 0 0 0 0\ncache.event 0 0 0 0 0 1\ncache.access 1\ncache.copy 534\ncache.disposal 581\nfailed.access 0\nfailed.dispose 1\nfailed.prefix 1 0 0 0 0 2");
    puts("sequence.empty 0 0 0 0 0 0\nsequence.step 1 0 0 0 0 1\nservice.count 1 1 0 0 1 1\nservice.old 1 0 0 0 0 1\nservice.old.length 0 0 1 1 0 2\nservice.owner 0\nservice.read 1");
    puts("collected.rank 0 1 0 0 0 0\ncollected.start 1 0 0 0 0 0\ncollected.slot 1 1 0 0 0 0\ncollected.order 1 1 0 0 0 0\ncollected.live 1\ncollected.generated 1 0 0 0 0 1\nconsumer.slot 1 1 0 0 0 0\nconsumer.read 1\nconsumer.length 292\nconsumer.lookup 293");
    puts("B.start 0\nB.next 1\nB.raw 5\nB.slot 0\nB.hole 0 0 0 0 0 64\nB.hide.same.tail 1\nB.hide.same.head 0\nB.occurrence 1");
    puts("B.writers 17 18 0 0 255 256 1 0 357 358 0 1\nB.read 0\nB.copy 1\nB.publish 536\nB.fold.left 1\nB.lookup 293");
    puts("actions 0 0 1 8 2 4 3 16 4 32 5 112 6 64 7 128 8 240\naction.coverage 511\nraw.move.event 2\nraw.move.exposed 0\nrecursive.failure 8\ndomain 15");
    puts("end");
    return fflush(stdout) || ferror(stdout)?2:0;
}
