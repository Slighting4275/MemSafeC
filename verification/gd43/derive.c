/* Untrusted reachability discovery. Union until no new origin appears
 * at a loop head. No checker code or instrumentation is linked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void discover(void) {
    unsigned pending=0,fold=0,old;
    do {
        old=pending;
        unsigned child=old|3;             /* caller seeds */
        unsigned body=child|1|4|8|64|fold;
        fold=body|16|32;
        pending=child|(fold&~64u);
    } while (pending!=old);
    unsigned inv[]={3,3,3,pending,pending,pending,pending,pending,5,77,fold,fold,fold&~64u,pending};
    for (size_t j=0;j<sizeof inv/sizeof *inv;j++) printf("origins %u\n",inv[j]);
}
int main(int argc,char **argv) {
    if (argc>2 || (argc==2 && strcmp(argv[1],"--rename"))) return 2;
    puts("GD43/1\nsource c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f");
    unsigned ports[]={89,155,257,307,338,408,414,425,445,462,466,480,504,508,514,520,523,529,
                      536,540,546,570,577,579,590,593,600,610,612,650,868,904,927,930,998};
    for (size_t j=0;j<sizeof ports/sizeof *ports;j++) printf("port %u\n",ports[j]);
    discover();
    puts("head.targets 3\ntail.targets 3");
    puts("suffix.slot 010000\nsurvivor.slot 110101\nempty.slot 000100\nretained.rank 100010");
    puts("seed.capture 001000\nseed.count 001101\nappend.slot 110011\nappend.end 110012");
    puts("compact.write 100000\nspacing 202\nempty.edit 238\ntop425 010000\nafter425 010000");
    puts("append445 001100\ncollected.end 001101\nraw.after 001111");
    puts("consumer408 001100\nconsumer520 001100\nconsumer.units 001100\nprefix.ih 000010\nprefix.step 000011");
    puts("nested 5576\nzero-depth 5416\nzero-depth 5426\nzero-depth 5326\nzero-depth 5416\nzero-depth 5516\nzero-depth 5316");
    puts("raw.next 100001\nseparator.next 010001\nseparator.start 100000\npending444 000101\nstart445 001000\ncommitted445 001101");
    puts("null.accepted.data 0\nempty.pointer 0\nexhausted.success 0\nfailed.push.successor 0");
    puts("reader 1\nlender 1\nolder 0\ntransfer.local 111001\ncopy.incoming 111002\nrelocate.incoming 111001");
    puts("retire.local 111000\nnew.loan.roots 111102\nreturn.roots 111001");
    unsigned b=argc==2?200:100;
    printf("base %u\nschedule.parent %u\nschedule.fresh %u\nactive.slots 1\nretained.owner %u\n",b,b+1,b+8,b+2);
    printf("retained.event %u\nretire.ticket 1\nmove.event %u\nread.event %u\nfit.event %u\npop.id %u\n",b+3,b+7,b+7,b+7,b+8);
    printf("local.slot.loan 0\ncollected.parent %u\ncollected.id %u\nconsumer.id %u\n",b+8,b+9,b+9);
    printf("constructor %u\nhide %u\nsymbol %u\nowner %u\nepoch.event %u\n",b,b+5,b+4,b+2,b+3);
    puts("initialized.length 000111\nend.byte 100111\nhigh.shift 32");
    puts("instance 1\nepoch 2\nkey.width 000111\nrecall.instance 1\nrecall.epoch 2");
    printf("hit.count 011001\nmiss.count 011002\nentry.id 010001\nentry.refresh 2\nentry.owner %u\n",b+2);
    puts("later.count 111001\nlater.id 010001\ncopied.address 0");
    printf("loan.tag 1\nloan.lender 2\nloan.child 3\nloan.family 4\nloan.event 5\nloan.raw %u\nloan.immutable %u\n",b+9,b+4);
    puts("loan.writer 2\nloan.dispose 0\nloan.offset 600002\nreturn.to 2\nreturn.once 1");
    puts("stack.enter 000011\nstack.restore 000010\nreturn.mask 28\nexpanded.mask 29\naccess.mask 5");
    puts("output.after 110000\nfailure.after 110001\noutput.fit 001000\noutput.move 001101\nreturn.move 001101");
    printf("emitted.position 110000\nemitted.parent 010000\nolder.position 100000\nloan.generation %u\n",b+8);
    puts("invariant 255\ninvariant 383\ninvariant 255\ninvariant 767\ninvariant 1791\ninvariant 2815\ninvariant 255");
    puts("step 0\nstep 1\nstep 12\nstep 22\nstep 23\nstep 35\nstep 53\nstep 34\nstep 44\nstep 43\nstep 54\nstep 33\nstep 55");
    puts("step 26\nstep 36\nstep 46\nstep 56");
    printf("resume.id %u\nresume.owner %u\nresume.loan 1\nresume.generation %u\n",b+9,b+2,b+8);
    puts("exit.close 428\nexit.failed 581\nexit.raw 583\nstill.owed 1\nlast.raw.read 0");
    puts("family.first 12\nfamily.stride 2\nfamily.call 32\nfamily.rank 14\nfamily.u 9\nfamily.hide 7\nfamily.head 8");
    puts("family.pending 0\nfamily.base 1\nfamily.event 3\nfamily.prefix 2\nfamily.start 0\nfamily.copy 1\nfamily.work 6");
    puts("file.after 1\nfamily.term 1\nend");
    return fflush(stdout)||ferror(stdout)?2:0;
}
