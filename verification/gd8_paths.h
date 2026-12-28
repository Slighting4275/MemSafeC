/* Source-specific path interpretation, independent of ScMirPlace. */
typedef struct { unsigned offset, extent, lane; } CellPath;
static CellPath select_cell(unsigned index){
    return (CellPath){8*index,8,73+(index!=0)};
}
static bool paths(void){
    unsigned projection[][3]={{67,0,2},{72,0,2},{77,1,2},{84,1,2},{102,0,1},{103,0,1},
        {123,0,2},{149,1,2},{167,1,1},{168,1,1},{185,0,1},{187,0,1},{190,0,1},{191,0,1},
        {194,0,2},{209,0,2},{220,0,2}};
    /* Recover the root and successive field types from the source at
       each aligned span. Array selection changes extent, not field depth. */
    static const char declarations[]=
        "struct Cell { const int *ref; };\n"
        "struct Set { struct Cell one; struct Cell many[2]; };\n"
        "struct Heap { int *_Owned _Nullable first; int *_Owned _Nullable other; };\n"
        "[[sc::drop(observe)]] struct Watch { const int *ref; };\n"
        "void observe(struct Watch *w) { sc_print_i64(*w->ref); }\n";
    check(sizeof source>=sizeof declarations&&!memcmp(source,declarations,sizeof declarations-1));
    static const char *const spelling[]={"h.one.ref","h.one.ref","h.many[n & 1].ref",
        "h.many[1].ref","&h.one","&h.one","h.one.ref","h.many[0].ref",
        "&h.many[1]","&h.many[1]","dst->ref","_Take(heap.first)","heap.first","heap.first",
        "h.one.ref","h.one.ref","h.one.ref"};
    for(unsigned j=0;j<sizeof spelling/sizeof *spelling;j++){
        unsigned i=projection[j][0];
        Cut8 *r=image.row+i;
        const char *path=spelling[j];
        check(r->offset<sizeof source&&strlen(path)<=sizeof source-r->offset);
        check(!memcmp(source+r->offset,path,strlen(path)));
        unsigned root=i==185?29:i>=187&&i<=191?0:9;
        bool store=i==67||i==77||i==185||i==190||i==191;
        check((store?r->dst:r->src)==root);
        if(root==9){
            bool many=strstr(path,".many[")!=nullptr;
            check(r->first==many&&r->depth==1+(unsigned)(strstr(path,".ref")!=nullptr));
        }
    }
    for(unsigned j=0;j<sizeof projection/sizeof *projection;j++){
        Cut8 *r=image.row+projection[j][0];
        check(r->first==projection[j][1]&&r->depth==projection[j][2]&&!r->last);
    }
    for(unsigned a=0;a<3;a++)for(unsigned b=0;b<3;b++){
        CellPath x=select_cell(a),y=select_cell(b);
        check(x.offset+x.extent<=24);
        bool overlap=x.offset<y.offset+y.extent&&y.offset<x.offset+x.extent;
        check(overlap==(a==b)&&(!overlap||x.lane==y.lane));
        check(x.lane==image.row[a?78:68].output[0].first);
    }
    /* For an arbitrary occurrence, split the OR of all bindings into
       selected and remaining witnesses. A weak write retains both.
       Iterate independently over every bit in a production word. */
    for(unsigned k=0;k<64;k++)for(unsigned bits=0;bits<32;bits++){
        uint64_t bit=UINT64_C(1)<<k;
        uint64_t old=bits&1?bit:0,rest=bits&2?bit:0,fresh=bits&4?bit:0;
        bool uncertain=bits&8,taken=bits&16;
        if(!uncertain&&(!taken||rest))continue;
        uint64_t concrete=(taken?fresh:old)|rest;
        uint64_t abstract=fresh|(uncertain?old|rest:0);
        check(!(concrete&~abstract));
        if(!uncertain)check(concrete==abstract);
    }
    return true;
}
static bool represented(unsigned i,unsigned h,unsigned value){
    return (image.row[i].origins[h]&value)==value&&!image.row[i].invalid[h];
}
/* Classes of positive n: 1,2,3,even >=4, odd >=5. For larger n the
   predecessor is positive and switches parity. Reconsider cut at entry. */
static bool step(void){
    const unsigned left[]={4,16},right[]={8,16,1024};
    for(unsigned n=1;n<=5;n++)for(unsigned guard=0;guard<2;guard++)
    for(unsigned a=0;a<2;a++)for(unsigned b=0;b<3;b++)for(unsigned mask=0;mask<4;mask++){
        unsigned h[]={16,left[a],right[b]};
        unsigned heap=mask;
        check(represented(55,74,h[1]|h[2]));
        check(represented(68,73,h[0]));
        h[1+(n&1)]=h[0];
        check(represented(78,74,h[1]|h[2]));
        if(guard){
            unsigned dest=n==2?2:0;
            check(represented(185,29,dest?512:32));
            h[dest]=1024;
            check(represented(186,select_cell(dest).lane,1024));
            unsigned captured=heap&1;
            heap&=~1u;
            check(image.row[187].kind==2&&image.row[188].kind==1&&image.row[189].kind==1);
            check(image.row[190].kind==21&&!(heap&1)&&image.row[191].kind==6);
            heap|=captured;
            check(image.row[192].kind==21&&heap==mask);
        }
        check(represented(128,43,h[0])&&represented(144,81,256)&&image.row[145].invalid[81]);
        unsigned defer=n==3?199:n==2?214:225;
        check(image.row[defer].kind==7&&represented(defer,image.row[defer].src<H?image.row[defer].src:0,h[0]));
        check(represented(defer+3,83,h[1])&&live[defer][83]);
        check(h[1]==4||h[1]==16);
        check(h[2]==8||h[2]==16||h[2]==1024);
        if(n<=2){
            check(represented(89,70,h[2])&&!live[89][74]&&image.row[100].kind==21);
        }else check(represented(55,73,h[0])&&represented(55,74,h[1]|h[2]));
    }
    return true;
}
/* Independent graph query: some path reaches a use before a strong kill. */
static unsigned successors[N][N],degree[N];
static bool reachable(unsigned i,unsigned h,bool *seen){
    if(seen[i])return false;
    seen[i]=true;
    for(unsigned k=0;k<degree[i];k++){
        unsigned j=successors[i][k];
        if(use[j][h]||(!kill[j][h]&&reachable(j,h,seen)))return true;
    }
    return false;
}
static bool demand(void){
    for(unsigned i=0;i<N;i++){
        degree[i]=0;
        for(unsigned j=0;j<N;j++)if(edge[i][j])successors[i][degree[i]++]=j;
    }
    unsigned count=0;
    for(unsigned h=0;h<H;h++)for(unsigned i=0;i<N;i++){
        bool seen[N]={0};
        check(live[i][h]==reachable(i,h,seen));
        count+=live[i][h]&&state[i][h].bits;
    }
    printf("GD8 demanded bindings %u\n",count);
    return true;
}
static bool mutations(void){
    noisy=false;
    unsigned rejected=0;
    for(unsigned i=0;i<N;i++){
        Cut8 *r=image.row+i;
        for(unsigned j=0;j<H;j++)if(r->origins[j]){
            r->origins[j]^=1;
            check(!inclusion());
            r->origins[j]^=1;
            rejected++;
        }
        if(r->output[0].width){
            r->output[0].weak^=1;
            check(!layout());
            r->output[0].weak^=1;
            rejected++;
        }
        if(r->drop[0].width){
            r->drop[0].width=0;
            check(!layout());
            r->drop[0].width=1;
            rejected++;
        }
    }
    unsigned *fields[]={image.root+4,image.parent+8,image.ancestor+1,&image.row[55].src,
        &image.row[77].first,&image.row[186].output[1].first,&image.row[199].kind,
        &image.row[187].kind,&image.row[219].src,&image.row[89].block};
    for(unsigned j=0;j<sizeof fields/sizeof *fields;j++){
        *fields[j]^=1;
        check(!layout()||!paths()||!step());
        *fields[j]^=1;
        rejected++;
    }
    printf("GD8 rejected %u mutations\n",rejected);
    return true;
}
