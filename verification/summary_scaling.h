/* Keep timing outside the correctness gates. One batch has a frozen
 * entry and 16 substitutions. The benchmark observes the complete row. */
#include <time.h>
static void scaling_run(unsigned n,unsigned shape) {
    ScArena arena;
    sc_arena_init(&arena,65536);
    ScRegionLayout one={.slots=1},layout={.slots=n};
    ScRegionOrigin origins[6]={};
    origins[3].view=(ScRegionView){.slot=0,.layout=&layout};
    origins[4].view=(ScRegionView){.slot=n,.layout=&layout};
    origins[5].view=(ScRegionView){.slot=n/2,.layout=&layout};
    ScMirFunc fn={.local_count=2};
    ScRegionLocal locals[2]={{.view={.layout=&one}},{.view={.layout=&one,.slot=1}}};
    ScRegionCheck ck={.fn=&fn,.scratch=&arena,.locals=locals,.origin_count=6,.origins=origins};
    uint32_t args[]={0,1};
    ScMirStmt call={.call_arg_count=2,.ref_args=args};
    ScRegionInput inputs[256]={};
    ScRegionOutput outputs[2]={{.layout=&layout,.effect_count=n},{.arg=1,.layout=&layout,.effect_count=n,.first_effect=n}};
    ScRegionEffect effects[256]={};
    ScRegionSummary sum={.inputs=inputs,.input_count=2*n,.outputs=outputs,.output_count=2,
                         .effects=effects,.effect_count=2*n};
    unsigned bits=2*n+3;
    ScBitSet seed=sc_bitset_new(&arena,bits);
    ScBitSet state[]={sc_bitset_new(&arena,6),sc_bitset_new(&arena,6)};
    const unsigned masks[]={16,8,32,48,1};
    state[0].words[0]=8;
    state[1].words[0]=masks[shape];
    for(unsigned i=0;i<2*n;i++){
        inputs[i]=(ScRegionInput){.arg=i/n,.member=i%n,.end=i%n+1};
        effects[i].writes=sc_bitset_new(&arena,bits);
        if(shape!=2||i%2==0)sc_bitset_set(&effects[i].writes,3+(i+1)%(2*n));
        if(shape==4||i%4==0)sc_bitset_set(&seed,3+i);
    }
    unsigned long long hash=1;
    unsigned repeats=128/n;
    size_t links=0,scratch=0;
    clock_t prep=0,start=clock();
    for(unsigned rep=0;rep<repeats;rep++){
#ifndef SC_BASELINE
        clock_t t=clock();
        sc_region_index_writers(&ck,state,&call,&sum);
        prep+=clock()-t;
        ck.batch=SC_INDEXED;
        links=ck.writer_count;
        scratch=ck.writer_cap*sizeof(*ck.writers)+ck.binding_cap*sizeof(*ck.bindings);
#endif
        for(unsigned j=0;j<16;j++){
            const ScBitSet *row=sc_region_call_inputs(&ck,state,&call,&sum,&seed);
            for(unsigned w=0;w<row->num_words;w++)hash=hash*31+row->words[w];
        }
    }
    double scale=1000./CLOCKS_PER_SEC;
    printf("matrix-%u-%u %.6f %llu %u %zu %zu %.6f\n",n,shape,
           scale*(clock()-start),hash,repeats,links,scratch,scale*prep);
    sc_arena_destroy(&arena);
}

static int scaling_benchmark(void) {
    unsigned sizes[][4]={{1,1,2,1},{2,2,2,2},{4,4,4,2},{8,4,4,2},{16,4,4,2},{32,4,4,2},
                          {4,8,4,2},{4,16,4,2},{4,4,8,4}};
    for(unsigned i=0;i<sizeof sizes/sizeof *sizes;i++){
        unsigned *p=sizes[i];
        clock_t t=clock();
        CallCounts c=call_ring(p[0],p[1],p[2],p[3],true);
        printf("ring-%u-%u-%u-%u %.6f %u %u %u %u %u %u %zu %zu\n",
               p[0],p[1],p[2],p[3],1000.*(clock()-t)/CLOCKS_PER_SEC,
               c.returns,c.extra,c.writes,c.exits,c.reads,c.rounds,c.persistent,c.temporary);
    }
    for(unsigned n=1;n<=128;n*=2)
        for(unsigned shape=0;shape<5;shape++)scaling_run(n,shape);
    return 0;
}
