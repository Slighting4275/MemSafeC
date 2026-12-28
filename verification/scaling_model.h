/* Finite reference relation. Adjacency is independently materialized as
 * ordinary Boolean matrices and closed by synchronous set expansion. */
#include "validated_closure.h"

static bool model_share(unsigned a,unsigned i,unsigned b,unsigned j) {
    unsigned base[]={0,0,0,8,9,12},width[]={0,0,0,2,1,2};
    for(unsigned x=0;x<6;x++)for(unsigned y=0;y<6;y++){
        if(x==2||y==2||!(a&(1u<<x))||!(b&(1u<<y)))continue;
        if(!x||!y||(i<width[x]&&j<width[y]&&base[x]+i==base[y]+j))return true;
    }
    return false;
}

static void scaling_model(ScArena *arena) {
    const unsigned bits[]={0,1,2,31,32,33,63,64,65,127,128,129,255,256,257};
    unsigned bit_checks=0,rows=0,edges=0,changes=0;
    for(unsigned t=0;t<sizeof bits/sizeof *bits;t++){
        ScBitSet s=sc_bitset_new(arena,bits[t]);
        CHECK(!sc_region_nonempty(&s));
        for(unsigned i=0;i<bits[t];i++){
            sc_bitset_set(&s,i);
            CHECK(sc_region_nonempty(&s)&&sc_bitset_count(&s)==1);
            sc_bitset_clear(&s,i);
            CHECK(!sc_region_nonempty(&s));
            bit_checks++;
        }
    }
    ScRegionLayout one={.slots=1},two={.slots=2};
    ScRegionOrigin origin[6]={};
    origin[3].view=(ScRegionView){.layout=&two,.slot=8};
    origin[4].view=(ScRegionView){.layout=&one,.slot=9};
    origin[5].view=(ScRegionView){.layout=&two,.slot=12};
    ScMirFunc fn={.local_count=3};
    ScRegionLocal local[3]={};
    ScRegionInput in[6]={};
    ScRegionOutput out[3]={};
    ScRegionEffect effect[6]={};
    ScBitSet state[14],mapped=sc_bitset_new(arena,6);
    for(unsigned i=3;i<14;i++){state[i]=sc_bitset_new(arena,6);sc_bitset_set(state+i,i%6);}
    uint32_t args[]={0,1,2};
    ScMirStmt call={.call_arg_count=3,.ref_args=args};
    ScRegionSummary sum={.input_count=6,.inputs=in,.outputs=out,.output_count=3,.effect_count=6,.effects=effect};
    ScRegionCheck ck={.fn=&fn,.scratch=arena,.locals=local,.origin_count=6,.origins=origin},old=ck;
    for(unsigned p=0;p<3;p++){
        local[p].view=(ScRegionView){.layout=&one,.slot=p};
        state[p]=sc_bitset_new(arena,6);
        out[p]=(ScRegionOutput){.arg=p,.layout=&two,.first_effect=2*p,.effect_count=2};
    }
    for(unsigned i=0;i<6;i++)in[i]=(ScRegionInput){.arg=i/2,.member=i%2,.end=i%2+1};
    for(unsigned t=3;t<sizeof bits/sizeof *bits;t++){
        unsigned n=bits[t];
        ScBitSet seed=sc_bitset_new(arena,n);
        for(unsigned j=0;j<6;j++)effect[j].writes=sc_bitset_new(arena,n);
        for(unsigned pair=0;pair<4096;pair++){
            unsigned mask[]={pair%64,pair/64,(pair*37+t)%64};
            for(unsigned p=0;p<3;p++)state[p].words[0]=mask[p];
            bool peer[6][6]={};
            for(unsigned i=0;i<6;i++)for(unsigned j=0;j<6;j++)
                peer[i][j]=i/2!=j/2&&model_share(mask[i/2],i%2,mask[j/2],j%2);
            ck.batch=SC_NEW_CALL;
            ck.summarize=true;
            ck.summary=(ScRegionSummary){.input_count=3};
            int selection[3]={-1,-1,-1};
            for(unsigned step=0;step<3;step++){
                // The same entry sees growing effects. Start with a
                // formal bit, then an own writer and finally a tail bit.
                bool expected[257]={},write[6][257]={};
                unsigned start=step==0?3+pair%6:step==1?10:n-1;
                if(!step&&pair%13==0)start=n;
                sc_bitset_clear_all(&seed);
                if(start<n){sc_bitset_set(&seed,start);expected[start]=true;}
                for(unsigned j=0;j<6;j++){
                    sc_bitset_clear_all(&effect[j].writes);
                    unsigned origins[]={3+(j+pair+1)%6,10+j,n-1};
                    for(unsigned h=0;h<=step;h++){
                        if((pair+j+h)%7==0)continue;
                        write[j][origins[h]]=true;
                        sc_bitset_set(&effect[j].writes,origins[h]);
                    }
                }
                unsigned candidates[]={3,4,5,6,7,8,10,11,12,13,14,15,n-1};
                bool progress;
                do {
                    bool fired[6]={};
                    for(unsigned i=0;i<6;i++){
                        fired[i]=expected[3+i];
                        for(unsigned h=0;h<13;h++){
                            unsigned x=candidates[h];
                            fired[i]|=expected[x]&&write[i][x];
                        }
                    }
                    progress=false;
                    for(unsigned i=0;i<6;i++)if(fired[i])for(unsigned j=0;j<6;j++)if(peer[i][j])
                        for(unsigned h=0;h<13;h++){
                            unsigned x=candidates[h];
                            if(write[j][x]&&!expected[x]){expected[x]=progress=true;changes++;}
                        }
                }while(progress);
                const ScBitSet *a=validated_call_inputs(&old,state,&call,&sum,&seed);
                const ScBitSet *b=sc_region_call_inputs(&ck,state,&call,&sum,&seed);
                CHECK(a->num_bits==n&&b->num_bits==n&&sc_bitset_equals(a,b));
                for(unsigned x=0;x<n;x++)CHECK(sc_bitset_test(b,x)==expected[x]);
                // Independent concrete lane image. Static and unresolved
                // coordinates have no width. The two record views overlap
                // at slot 9. Nonformal tail sources map to unknown.
                unsigned image=0;
                for(unsigned id=3;id<n;id++)if(expected[id]){
                    if(id>=9){image|=1;continue;}
                    unsigned member=(id-3)%2,binding=mask[(id-3)/2];
                    image|=binding&3;
                    if(binding&8)image|=1u<<((8+member)%6);
                    if(binding&16)image|=member?16:1u<<(9%6);
                    if(binding&32)image|=1u<<((12+member)%6);
                }
                sc_region_substitute(&ck,state,&call,&sum,&seed,(ScRegionWant){},&mapped);
                CHECK(mapped.words[0]==image);
                sc_region_mutations(&ck,&mapped,step+1);
                for(unsigned lane=0;lane<3;lane++){
                    if(image&(8u<<lane))selection[lane]=selection[lane]<0?(int)step+1:0;
                    if(selection[lane]<0){
                        CHECK(!ck.summary.mutates.words||!sc_bitset_test(&ck.summary.mutates,3+lane));
                    }else CHECK(sc_bitset_test(&ck.summary.mutates,3+lane)&&
                               ck.summary.written_fields[lane]==selection[lane]);
                }
                if(ck.batch==SC_INDEXED&&step==2){
                    bool got[6][6]={};
                    for(size_t e=0;e<ck.writer_count;e++){
                        ScRegionWriter w=ck.writers[e];
                        CHECK(w.trigger>=3&&w.trigger<9&&w.own==w.trigger-3&&w.count&&w.first<6&&w.count<=6-w.first);
                        for(unsigned j=0;j<w.count;j++)got[w.own][w.first+j]=true;
                    }
                    for(unsigned i=0;i<6;i++)for(unsigned j=0;j<6;j++){
                        CHECK(peer[i][j]==got[i][j]);
                        edges++;
                    }
                }
                rows++;
            }
        }
    }
    CHECK(rows==147456&&edges==1769472);
    printf("PASS indexed closure: %u rows, %u relations, %u model additions, %u bit positions\n",rows,edges,changes,bit_checks);
}
