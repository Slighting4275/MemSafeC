/* One site per holder. Warshall reachability in the opposite direction
 * independently computes all possible pre-cleanup demand sets. */
static void check_graphs(void) {
    for (unsigned shape=0;shape<4096;shape++) {
        ScArena arena;
        sc_arena_init(&arena,4096);
        ScBorrowState s={};
        sc_bstate_alloc(&arena,&s,4,68);
        unsigned need[4]={1,2,4,8}, bit=0;
        ScDropTransfer edges[12], *rows=nullptr;
        for (unsigned i=0;i<4;i++) {
            sc_bitset_set(&s.loans[i],64+i);
            for (unsigned j=0;j<4;j++) {
                if (i==j) continue;
                if (shape&(1u<<bit)) {
                    need[j]|=1u<<i;
                    edges[bit]=(ScDropTransfer){i,j,rows};
                    rows=edges+bit;
                }
                bit++;
            }
        }
        unsigned bad=shape%4;
        s.invalid[bad]=true;
        s.invalid_span[bad].offset=123;
        for (unsigned k=0;k<4;k++)
            for (unsigned j=0;j<4;j++)
                if (need[j]&(1u<<k)) need[j]|=need[k];
        sc_apply_drop_transfers(&s,rows);
        for (unsigned j=0;j<4;j++) {
            if (s.loans[j].words[0] || s.loans[j].words[1]!=need[j] ||
                s.invalid[j]!=!!(need[j]&(1u<<bad)) ||
                (s.invalid[j]&&s.invalid_span[j].offset!=123)) exit(1);
        }
        sc_arena_destroy(&arena);
    }
}
