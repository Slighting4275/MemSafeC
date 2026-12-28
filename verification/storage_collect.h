/* Independent byte intervals and single dynamic bindings. Production
 * place predicates and may sets are used only by the comparison below. */
typedef struct {
    uint64_t allocation, epoch, base, limit;
} ByteView;

static bool project_view(ByteView parent,uint64_t offset,uint64_t count,
                         uint64_t stride,ByteView *out) {
    if (parent.limit<parent.base || offset>parent.limit-parent.base) return false;
    uint64_t first=parent.base+offset;
    if (stride && count>(parent.limit-first)/stride) return false;
    *out=(ByteView){parent.allocation,parent.epoch,first,first+count*stride};
    return true;
}

static bool byte_overlap(ByteView a,ByteView b) {
    return a.allocation==b.allocation && a.epoch==b.epoch &&
        a.base<a.limit && b.base<b.limit && a.base<b.limit && b.base<a.limit;
}

static void byte_views(void) {
    ByteView a={7,5,UINT64_MAX-64,UINT64_MAX},left,right,empty,nested,flat,cross;
    CHECK(project_view(a,0,4,8,&left) && project_view(a,32,4,8,&right));
    CHECK(project_view(a,64,0,8,&empty) && !byte_overlap(empty,a));
    CHECK(!byte_overlap(left,right) && byte_overlap(a,a));
    CHECK(project_view(a,24,2,8,&cross) && byte_overlap(left,cross) && byte_overlap(cross,right));
    CHECK(project_view(right,8,1,8,&nested) && project_view(a,40,1,8,&flat));
    CHECK(nested.base==flat.base && nested.limit==flat.limit && byte_overlap(flat,nested));
    CHECK(!project_view(a,65,0,1,&empty) && !project_view(a,1,UINT64_MAX,2,&empty));
    CHECK(project_view(a,0,1,0,&empty) && !byte_overlap(empty,left));
    flat.epoch++;
    CHECK(!byte_overlap(flat,nested));
    flat.epoch--; flat.allocation++;
    CHECK(!byte_overlap(flat,nested));
}

typedef struct {
    unsigned pc,child,copy;
    bool bad,copy_bad;
} StoragePoint;

typedef struct {
    StoragePoint points[128];
    unsigned count;
} StoragePaths;

static void storage_enqueue(StoragePaths *paths,StoragePoint point) {
    for (unsigned i=0;i<paths->count;i++) {
        StoragePoint p=paths->points[i];
        if (p.pc==point.pc && p.child==point.child && p.copy==point.copy &&
            p.bad==point.bad && p.copy_bad==point.copy_bad) return;
    }
    CHECK(paths->count<128);
    paths->points[paths->count++]=point;
}

/* The program issues a root, selects a derived view, copies it, reads
 * through the parent, and exits via a use or repeats. An overwritten
 * instance has no observable generation number. The copy is separate. */
static StoragePaths collect_views(const ByteView fields[2],ByteView read,bool both) {
    StoragePaths paths={};
    storage_enqueue(&paths,(StoragePoint){});
    for(unsigned i=0;i<paths.count;i++) {
        StoragePoint q=paths.points[i];
        switch (q.pc) {
        case 0: case 4:
            q.pc=1;
            storage_enqueue(&paths,q);
            if (both) { q.pc=2; storage_enqueue(&paths,q); }
            break;
        case 1: case 2:
            if (q.copy && byte_overlap(fields[q.pc-1],fields[q.copy-1])) q.copy_bad=true;
            q.child=q.pc; q.bad=false; q.pc=3;
            storage_enqueue(&paths,q);
            break;
        case 3:
            q.copy=q.child;
            q.copy_bad=q.bad=byte_overlap(fields[q.child-1],read);
            q.pc=4; storage_enqueue(&paths,q);
            q.pc=5; storage_enqueue(&paths,q);
            break;
        case 5: break;
        default: CHECK(false);
        }
    }
    return paths;
}

static void compare_storage_paths(ScArena *arena) {
    byte_views();
    unsigned points=0,alarms=0,excess=0,aliases=0;
    for(unsigned test=0;test<3;test++) {
        ByteView fields[3],object={9,2,100,112};
        for(unsigned i=0;i<3;i++) CHECK(project_view(object,i*4,1,4,&fields[i]));
        unsigned access=test==2?2:1;
        StoragePaths paths=collect_views(fields,fields[access],test!=1);
        ScLoan loans[3]={{.place.local=0,.is_mut=true}};
        ScMirStmt borrow[3]={{.kind=SC_MIR_BORROW,.src.local=0,.dst.local=1,.is_mut=true}};
        for (unsigned d=1;d<=2;d++) {
            ScMirPlace field={.local=1,.has_deref=true,.field_depth=1,.fields={d-1}};
            loans[d]=(ScLoan){.id=d,.place=field,.is_mut=true,.ancestors=sc_bitset_new(arena,3)};
            borrow[d]=(ScMirStmt){.kind=SC_MIR_BORROW,.src=field,.dst.local=2,.is_mut=true};
        }
        ScMirStmt use[]={
            {.kind=SC_MIR_COPY_BORROW,.src.local=2,.dst.local=3},
            {.kind=SC_MIR_DEREF_READ,.src={.local=1,.has_deref=true,.field_depth=1,.fields={access}}}
        };
        ScMirStmt ret={.kind=SC_MIR_RETURN_VAL,.src.local=3};
        uint32_t entry[]={0,4},join[]={1,2},back=3,ids[]={0,1,2},*maps[]={ids,ids+1,ids+2,nullptr,nullptr,nullptr};
        ScMirBlock blocks[]={
            {.stmts=borrow,.stmt_count=1},
            {.id=1,.preds=entry,.pred_count=2,.stmts=borrow+1,.stmt_count=1},
            {.id=2,.preds=entry,.pred_count=2,.stmts=borrow+2,.stmt_count=1},
            {.id=3,.preds=join,.pred_count=2,.stmts=use,.stmt_count=2},
            {.id=4,.preds=&back,.pred_count=1},
            {.id=5,.preds=&back,.pred_count=1,.stmts=&ret,.stmt_count=1}
        };
        ScMirFunc fn={.blocks=blocks,.block_count=6,.local_count=4};
        ScBorrowState in[6]={},out[6]={},tmp={};
        sc_bstate_alloc(arena,&tmp,4,3);
        tmp.types=sc_arena_alloc_array(arena,const ScType *,4);
        for(unsigned i=0;i<6;i++){
            sc_bstate_alloc(arena,&in[i],4,3);
            sc_bstate_alloc(arena,&out[i],4,3);
        }
        sc_solve_borrow_states(&fn,loans,3,maps,in,out,&tmp);
        bool concrete=false;
        for(unsigned i=0;i<paths.count;i++) {
            StoragePoint q=paths.points[i];
            ScBorrowState *s=&in[q.pc];
            if (q.pc) CHECK(sc_bitset_test(&s->loans[1],0));
            if (q.child) {
                CHECK(sc_bitset_test(&s->loans[2],q.child) && sc_bitset_test(&loans[q.child].ancestors,0));
                aliases++;
            }
            if (q.copy) {
                CHECK(sc_bitset_test(&s->loans[3],q.copy) && sc_bitset_test(&loans[q.copy].ancestors,0));
                aliases++;
            }
            CHECK((!q.bad||s->invalid[2]) && (!q.copy_bad||s->invalid[3]));
            concrete|=q.pc==5 && q.copy_bad;
        }
        bool abstract=in[5].invalid[3];
        CHECK((!concrete||abstract) && abstract==(test!=2) && concrete==(test==0));
        points+=paths.count; alarms+=concrete; excess+=abstract&&!concrete;
    }
    printf("PASS storage collecting: %u reachable points, 18 production inputs, %u binding checks, %u concrete and %u conservative alarms\n",
           points,aliases,alarms,excess);
}
