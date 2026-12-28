#include "check/borrowck.c"
#include <stdio.h>
/* Reverse edges on boundary/holder pairs, separately seeded at each query. */
static unsigned preimage(unsigned mask,unsigned node) {
    unsigned seen=1u<<node, prior;
    do {
        prior=seen;
        for(unsigned i=0;i<32;i++)if(seen&(1u<<i)){
            unsigned b=i/8,h=i%4;
            if(i&4){
                seen|=1u<<(8*b+h);
                if(h==b)seen|=1u<<(8*b+(b+1)%4);
            }else{
                unsigned bit=0;
                for(unsigned u=0;u<4;u++)for(unsigned v=0;v<4;v++)
                    if(u!=v){
                        if(v==b&&(mask&(1u<<bit)))seen|=1u<<(8*u+4+h);
                        bit++;
                    }
            }
        }
    }while(prior!=seen);
    return seen&15;
}
int main(void){
    unsigned long long checks=0;
    for(unsigned mask=0;mask<4096;mask++){
        ScArena arena;
        sc_arena_init(&arena,4096);
        ScBorrowState in[4]={},out[4]={},tmp={};
        ScMirBlock block[4]={};
        ScLoan loans[4]={};
        ScMirStmt stmts[4]={};
        ScDropTransfer rows[4];
        unsigned pred[4][4],unused[4]={},*maps[4];
        ScMirFunc f={.blocks=block,.block_count=4,.local_count=9};
        sc_bstate_alloc(&arena,&tmp,9,4);
        tmp.types=sc_arena_alloc_array(&arena,const ScType *,9);
        for(unsigned b=0;b<4;b++){
            sc_bstate_alloc(&arena,&in[b],9,4);
            sc_bstate_alloc(&arena,&out[b],9,4);
            sc_bitset_set(&in[0].loans[b],b);
            loans[b]=(ScLoan){.id=b,.place=sc_place_local(b+4),
                .ancestors=sc_bitset_new(&arena,4),.parents=sc_bitset_new(&arena,4)};
            rows[b]=(ScDropTransfer){(b+1)%4,b,nullptr};
            stmts[b]=(ScMirStmt){.kind=SC_MIR_DROP,.dst=sc_place_local(8),.drop_transfers=rows+b};
            block[b]=(ScMirBlock){.id=b,.stmts=stmts+b,.stmt_count=1,.preds=pred[b]};
            maps[b]=unused+b;
        }
        unsigned bad=(mask/8)%4;
        in[0].invalid[bad]=true;
        in[0].invalid_span[bad].offset=73;
        unsigned bit=0;
        for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++)if(i!=j){
            if(mask&(1u<<bit))pred[j][block[j].pred_count++]=i;
            bit++;
        }
        sc_solve_borrow_states(&f,loans,4,maps,in,out,&tmp);
        for(unsigned i=0;i<32;i++){
            ScBorrowState *s=(i&4?out:in)+i/8;
            unsigned need=preimage(mask,i),h=i%4;
            if(s->loans[h].words[0]!=need||s->invalid[h]!=!!(need&(1u<<bad))||
               (s->invalid[h]&&s->invalid_span[h].offset!=73)){
                fprintf(stderr,"mismatch %u %u %u\n",mask,i,need);
                return 1;
            }
            checks++;
        }
        sc_arena_destroy(&arena);
    }
    printf("4096 predecessor graphs with implicit transfers, %llu endpoint holder checks\n",checks);
}
