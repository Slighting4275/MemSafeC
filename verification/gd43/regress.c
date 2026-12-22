#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static const char proof[]="build/gd43/pending.cert";
static void demand(const char *path,const char *mode,int code,const char *expected) {
    Result r=run_command((const char *[]){"build/tests/gd43_check",path,mode,nullptr});
    if (r.status!=code || r.out.size || r.err.size!=strlen(expected) || strcmp(expected,r.err.data)) {
        fprintf(stderr,"expected %d %sreceived %d %s%s",code,expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}
static void trial(Blob b,const char *start,const char *end,const char *change,int code,const char *error) {
    char path[]="build/gd43/trial.XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0 && start && end && start<=end);
    FILE *f=fdopen(fd,"w");
    size_t n=(size_t)(start-b.data);
    REQUIRE(f && fwrite(b.data,1,n,f)==n && fputs(change,f)>=0 && fputs(end,f)>=0 && !fclose(f));
    demand(path,nullptr,code,error);
    REQUIRE(!unlink(path));
}
typedef struct { const char *original,*replacement,*last,*reason; } Case43;
/* Exact whole input rows. For multi-row rules last names the point
 * where the complete premise has been read. */
static const Case43 changes[]={
    {"port 610","port 612",nullptr,"port"},
    {"port 579","port 590",nullptr,"port"},
    {"port 414","port 445",nullptr,"port"},
    {"port 508","port 536",nullptr,"port"},
    {"origins 77","origins 69","origins 63","origin-closure"},
    {"head.targets 3","head.targets 7","tail.targets 3","pointer-flow"},
    {"suffix.slot 010000","suffix.slot 100000",nullptr,"suffix.slot"},
    {"survivor.slot 110101","survivor.slot 110100",nullptr,"survivor.slot"},
    {"empty.slot 000100","empty.slot 000000",nullptr,"empty.slot"},
    {"retained.rank 100010","retained.rank 100000",nullptr,"retained.rank"},
    {"compact.write 100000","compact.write 100001",nullptr,"compact.write"},
    {"spacing 202","spacing 238","empty.edit 238","spacing"},
    {"empty.edit 238","empty.edit 206",nullptr,"empty.edit"},
    {"top425 010000","top425 010001",nullptr,"top425"},
    {"append445 001100","append445 000100",nullptr,"append445"},
    {"consumer408 001100","consumer408 000000",nullptr,"consumer408"},
    {"consumer520 001100","consumer520 001101",nullptr,"consumer520"},
    {"prefix.ih 000010","prefix.ih 000011",nullptr,"prefix.ih"},
    {"nested 5576","nested 5176","first:zero-depth 5416","nested"},
    {"zero-depth 5426","zero-depth 5416",nullptr,"zero-depth"},
    {"zero-depth 5516","zero-depth 5316",nullptr,"zero-depth"},
    {"separator.start 100000","separator.start 010000",nullptr,"separator.start"},
    {"pending444 000101","pending444 000100",nullptr,"pending444"},
    {"failed.push.successor 0","failed.push.successor 1",nullptr,"failed.push.successor"},
    {"older 0","older 1",nullptr,"aggregate"},
    {"reader 1","reader 0","older 0","aggregate"},
    {"lender 1","lender 2","older 0","aggregate"},
    {"copy.incoming 111002","copy.incoming 111001",nullptr,"copy.incoming"},
    {"retire.local 111000","retire.local 011000",nullptr,"retire.local"},
    {"return.roots 111001","return.roots 011001",nullptr,"return.roots"},
    {"schedule.parent 101","schedule.parent 106",nullptr,"schedule.parent"},
    {"retained.owner 102","retained.owner 2","move.event 107","relocation"},
    {"retire.ticket 1","retire.ticket 0","move.event 107","relocation"},
    {"move.event 107","move.event 100",nullptr,"relocation"},
    {"read.event 107","read.event 100",nullptr,"read.event"},
    {"fit.event 107","fit.event 108",nullptr,"fit.event"},
    {"pop.id 108","pop.id 106",nullptr,"pop.id"},
    {"local.slot.loan 0","local.slot.loan 1",nullptr,"local.slot.loan"},
    {"collected.parent 108","collected.parent 106",nullptr,"collected.parent"},
    {"consumer.id 109","consumer.id 108",nullptr,"consumer.id"},
    {"constructor 100","constructor 101",nullptr,"constructor"},
    {"owner 102","owner 2",nullptr,"owner"},
    {"epoch.event 103","epoch.event 102",nullptr,"epoch.event"},
    {"high.shift 32","high.shift 0",nullptr,"high.shift"},
    {"initialized.length 000111","initialized.length 000110",nullptr,"initialized.length"},
    {"key.width 000111","key.width 000110",nullptr,"key.width"},
    {"recall.instance 1","recall.instance 2","entry.owner 102","current-key"},
    {"recall.epoch 2","recall.epoch 3","entry.owner 102","current-key"},
    {"hit.count 011001","hit.count 011002","entry.owner 102","lookup-count"},
    {"miss.count 011002","miss.count 011001","entry.owner 102","lookup-count"},
    {"entry.refresh 2","entry.refresh 1","entry.owner 102","current-key"},
    {"entry.owner 102","entry.owner 106",nullptr,"current-key"},
    {"copied.address 0","copied.address 1",nullptr,"copied.address"},
    {"loan.tag 1","loan.tag 2","loan.offset 600002","loan-identity"},
    {"loan.lender 2","loan.lender 3","loan.offset 600002","loan-identity"},
    {"loan.child 3","loan.child 2","loan.offset 600002","loan-identity"},
    {"loan.offset 600002","loan.offset 600001",nullptr,"loan-identity"},
    {"loan.immutable 104","loan.immutable 105","loan.offset 600002","immutable-loan"},
    {"loan.writer 2","loan.writer 1","loan.offset 600002","borrow-authority"},
    {"loan.dispose 0","loan.dispose 1","loan.offset 600002","borrow-authority"},
    {"return.to 2","return.to 3",nullptr,"return.to"},
    {"return.once 1","return.once 0",nullptr,"return.once"},
    {"return.once 1","return.once 2",nullptr,"return.once"},
    {"return.mask 28","return.mask 12","access.mask 5","return-branches"},
    {"access.mask 5","access.mask 21",nullptr,"return-branches"},
    {"return.move 001101","return.move 001000",nullptr,"return.move"},
    {"failure.after 110001","failure.after 100000",nullptr,"failure.after"},
    {"invariant 255","invariant 511","invariant 255","entry-inclusion"},
    {"invariant 383","invariant 127","step 12","forward"},
    {"step 12","step 22",nullptr,"step"},
    {"step 44","step 43",nullptr,"step"},
    {"step 43","step 44",nullptr,"step"},
    {"still.owed 1","still.owed 0",nullptr,"still.owed"},
    {"last.raw.read 0","last.raw.read 1",nullptr,"last.raw.read"},
    {"family.first 12","family.first 13",nullptr,"610-family"},
    {"family.stride 2","family.stride 0",nullptr,"610-family"},
    {"family.call 32","family.call 33",nullptr,"610-family"},
    {"family.rank 14","family.rank 15",nullptr,"610-family"},
    {"family.u 9","family.u 8",nullptr,"610-family"},
    {"family.hide 7","family.hide 0",nullptr,"572-family"},
    {"family.head 8","family.head 7",nullptr,"596-family"},
    {"family.pending 0","family.pending 7",nullptr,"590-family"},
    {"family.base 1","family.base 0",nullptr,"579-family"},
    {"family.event 3","family.event 4",nullptr,"579-family"},
    {"family.prefix 2","family.prefix 1",nullptr,"425-family"},
    {"family.start 0","family.start 1",nullptr,"445-family"},
    {"family.copy 1","family.copy 0",nullptr,"534-family"},
    {"family.work 6","family.work 5",nullptr,"536-family"},
    {"file.after 1","file.after 0",nullptr,"lexical-service"},
    {"family.term 1","family.term 2",nullptr,"425-family"},
    {"active.slots 1","active.slots 0","read.event 107","read.event"},
    {"retained.event 103","retained.event 100","copied.address 0","retained-live"},
    {"entry.id 010001","entry.id 010002","entry.owner 102","current-key"},
    {"loan.raw 109","loan.raw 108","loan.offset 600002","immutable-loan"},
    {"emitted.parent 010000","emitted.parent 001000",nullptr,"emitted.parent"},
    {"loan.generation 108","loan.generation 107",nullptr,"loan.generation"},
    {"step 46","step 43",nullptr,"step"},
    {"resume.id 109","resume.id 108","resume.generation 108","resume-carrier"},
    {"resume.owner 102","resume.owner 2","resume.generation 108","resume-carrier"},
    {"resume.loan 1","resume.loan 2","resume.generation 108","resume-tag"},
    {"resume.generation 108","resume.generation 107",nullptr,"resume-carrier"}
};
static const char *find43(Blob b,const char *row,bool last) {
    size_t n=strlen(row);
    const char *result=nullptr;
    for (const char *p=b.data;*p;) {
        const char *end=strchr(p,'\n');
        REQUIRE(end);
        if ((size_t)(end-p)==n && !memcmp(p,row,n)) {
            result=p;
            if (!last) break;
        }
        p=end+1;
    }
    REQUIRE(result);
    return result;
}
int main(void) {
    Blob b=read_file(proof);
    size_t count=sizeof changes/sizeof *changes;
    for (size_t i=0;i<count;i++) {
        Case43 c=changes[i];
        const char *p=find43(b,c.original,false);
        bool first=c.last && !strncmp(c.last,"first:",6);
        const char *cut=c.last?find43(b,c.last+(first?6:0),!first):p;
        unsigned row=1;
        for (const char *q=b.data;q<cut;q++) row+=*q=='\n';
        char expected[128];
        int length=snprintf(expected,sizeof expected,"GD43 reject\t%u\t%s\n",row,c.reason);
        REQUIRE(length>0 && (size_t)length<sizeof expected);
        trial(b,p,p+strlen(c.original),c.replacement,1,expected);
    }
    const char *source=strstr(b.data,"source ");
    REQUIRE(source);
    trial(b,source+7,source+8,"a",5,"GD43 invalid source binding\n");
    trial(b,source+7,source+8,"?",3,"GD43 malformed\t2\n");
    trial(b,find43(b,"end",false),b.data+b.size,"",4,"GD43 missing end\n");
    trial(b,b.data,b.data+1,"?",3,"GD43 malformed\t1\n");
    unsigned end=0;
    for (size_t i=0;i<b.size;i++) end+=b.data[i]=='\n';
    char bad[64];
    snprintf(bad,sizeof bad,"GD43 malformed\t%u\n",end);
    trial(b,b.data+b.size,b.data+b.size,"x",3,bad);
    free(b.data);
    demand("build/gd43",nullptr,2,"GD43 proof I/O failure\n");
    demand(proof,"--unsupported",87,"GD43 unsupported demand\n");
    demand(proof,"--original",86,"GD43 unresolved\t03a\t425 origins 63, outstanding facts 1276\n");
    printf("GD43 rejected %zu alterations and eight diagnostic controls\n",count);
    return fflush(stdout)||ferror(stdout);
}
