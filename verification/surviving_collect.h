/* Walk forward only until the first store. The compiler instead uses
 * predecessors and a fixed point, including a possible edge into entry. */
static void surviving_collect(ScArena *arena) {
    unsigned accepted=0;
    for(unsigned graph=0;graph<512;graph++){
        uint32_t pred[3][3];
        ScMirBlock blocks[3]={};
        ScMirFunc fn={.blocks=blocks,.block_count=3};
        blocks[2].term.kind=SC_TERM_RETURN;
        for(unsigned b=0;b<3;b++){
            blocks[b].preds=pred[b];
            for(unsigned a=0;a<3;a++)
                if(graph&(1u<<(3*a+b)))pred[b][blocks[b].pred_count++]=a;
        }
        for(unsigned flags=0;flags<64;flags++){
            bool kill[3],early[3];
            for(unsigned b=0;b<3;b++){
                kill[b]=flags&(1u<<b);
                early[b]=flags&(8u<<b);
            }
            unsigned seen=0,todo=1;
            bool safe=true;
            while(todo){
                unsigned b=0;
                while(!(todo&(1u<<b)))b++;
                seen|=1u<<b;
                if(early[b]||(!kill[b]&&b==2))safe=false;
                if(!kill[b])todo|=(graph>>(3*b))&7;
                todo&=~seen;
            }
            CHECK(sc_region_covered(&fn,kill,early)==safe);
            accepted+=safe;
        }
    }
    ScRegionLayout layout={.slots=1};
    ScRegionOrigin origins[8]={};
    bool touched[2]={};
    ScRegionCheck ck={.scratch=arena,.origins=origins,.origin_count=8,.call_written=touched,
                      .summarize=true,.summary.input_count=2};
    ScBitSet cells[2],targets=sc_bitset_new(arena,8),value=sc_bitset_new(arena,8);
    for(unsigned j=0;j<2;j++){
        cells[j]=sc_bitset_new(arena,8);
        origins[3+j].view=(ScRegionView){.layout=&layout,.slot=j};
    }
    unsigned hits=0,extra=0,unchanged=0;
    // Two aliased outputs, optional application, two RHS choices each.
    for(unsigned m=0;m<256;m++){
        unsigned concrete[2]={0,1};
        bool written[2]={};
        ck.summary.mutates=(ScBitSet){};
        for(unsigned j=0;j<2;j++){
            sc_bitset_clear_all(&cells[j]);
            sc_bitset_set(&cells[j],j);
            touched[j]=false;
        }
        for(unsigned j=0;j<2;j++){
            unsigned op=(m>>(4*j))&15,d=op&1,v=2+((op>>1)&1);
            bool cond=op&4;
            if(!cond||(op&8)){
                written[d]=true;
                concrete[d]=v;
                hits++;
            }
            sc_bitset_clear_all(&targets);
            sc_bitset_set(&targets,d+3);
            sc_bitset_clear_all(&value);
            sc_bitset_set(&value,v);
            sc_region_mutations(&ck,&targets,j+1);
            sc_region_apply_effect(&ck,cells,&targets,0,1,&value,cond);
            CHECK(sc_bitset_test(&ck.summary.mutates,d+3));
            CHECK(ck.summary.written_fields[d]==(j&&d==(m&1)?0:j+1));
            for(unsigned k=0;k<2;k++){
                CHECK(sc_bitset_test(&cells[k],concrete[k]));
                extra+=sc_bitset_count(&cells[k])-1;
                unchanged+=!written[k];
            }
        }
    }
    printf("PASS surviving collector: 32768 graph cases (%u covered), %u hits, 1024 inclusions, %u unchanged, %u extra\n",
           accepted,hits,unchanged,extra);
}
