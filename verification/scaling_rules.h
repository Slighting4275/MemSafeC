/* Pointwise simulation. Bits denote membership of an arbitrary witness,
 * not bounds on the number of origins, edges or passes. */
static bool scaling_lemma(unsigned fault) {
    for(unsigned m=0;m<256;m++){
        bool x=m&1,y=m&2,u=m&4,v=m&8,same=m&16,valid=m&32,peer=m&64,multi=m&128;
        if((u&&!x)||(v&&!y))continue;
        bool old=x&&y&&peer&&(u||v||(same&&valid));
        bool indexed=(x||fault==1)&&y&&(peer||fault==2)&&
                     (((u||v)&&fault!=3)||(multi?(same&&valid):(same&&(valid||fault==4))));
        if(old!=indexed)return false;
        // Prefix nonempty witness and non-null descriptor invariant.
        bool present=x||(y&&!u),many=v||(x&&y&&!u);
        if((v&&!x))continue;
        unsigned capped=(v?2u:x?1u:0u)+(y&&!u);
        if(present!=(capped>0)||many!=(capped>1))return false;
        if((x||y)!=((x?1u:0u)+(y?1u:0u)>0))return false;
    }
    for(unsigned m=0;m<4096;m++){
        bool member=m&1,own=m&2,shared=m&4,write=m&8,active=m&16;
        bool larger=m&32,upper=m&64,upper_trigger=m&128,done=m&256;
        bool stable=m&512,quiet=m&1024,old_write=m&2048;
        bool trigger=member||own;
        bool fire=shared&&(member||(own&&fault!=5))&&fault!=6;
        bool consequence=trigger&&shared&&write;
        // The upper set contains current facts, inherits triggers
        // positively, and satisfies the original implication.
        if((active&&!upper)||(trigger&&!upper_trigger)||(upper_trigger&&shared&&write&&!upper))continue;
        bool next=(active&&fault!=7)||(fire&&(fault==8?old_write:write))||fault==9;
        if(done&&shared&&write&&!active)continue;
        if((active&&!next)||(next&&!upper)||(consequence&&!next))return false;
        // Each fired implication stays satisfied under later growth.
        if(next&&!larger)continue;
        if((fire||done)&&shared&&write&&!larger)return false;
        if(stable&&next!=active)continue;
        if(quiet&&stable&&consequence&&!active)return false;
    }
    // The prefix before i has been visited. At a firing, move the
    // unvisited final item to i, then retire exactly the fired item.
    for(unsigned b=0;b<4;b++){
        bool fire=b&1,last=b&2;
        unsigned before=last?1:2;
        unsigned retired=fire&&fault!=10;
        unsigned advanced=!fire||fault==11;
        if(retired+advanced!=1||retired>before)return false;
        if(fire&&!last&&advanced)return false;
    }
    // Reuse requires the same immutable topology and frozen actuals.
    for(unsigned m=0;m<8;m++){
        bool batch=m&1,prepared=m&2,same=m&4;
        if(batch&&prepared&&!same)continue;
        if(prepared&&(batch||fault==12)&&!same)return false;
    }
    return true;
}

static bool scaling_decode(const char *unit) {
    Source s={.next=strstr(unit,"if (!sc_bitset_test(&active, edge.trigger)")};
    if(!s.next||!need(&s,"if(!sc_bitset_test(&active,edge.trigger)"))return false;
    bool either=borrow_choice(&s,"||","&&");
    if(!need(&s,"(edge.own==(4294967295U)"))return false;
    bool both=borrow_choice(&s,"&&","||");
    if(!need(&s,"!sc_bitset_intersects(&active,&summary->effects[edge.own].writes)))"))return false;
    for(unsigned m=0;m<8;m++){
        bool member=m&1,absent=m&2,intersects=m&4;
        bool miss=both?(absent&&!intersects):(absent||!intersects);
        bool skip=either?(!member||miss):(!member&&miss);
        if((!skip)!=(member||(!absent&&intersects)))return false;
    }
    return true;
}

/* Process the binary digits of slot = base + offset, least significant
 * first. Addition carry equals inverse subtraction borrow on each step.
 * Zero initial carry and no final overflow make this an integer equality. */
static bool scaling_arithmetic(unsigned fault) {
    for(unsigned m=0;m<8;m++){
        unsigned base=m&1,offset=(m>>1)&1,carry=m>>2;
        unsigned sum=base+offset+carry,slot=sum%2;
        unsigned borrow=slot<(base+carry);
        unsigned recovered=(slot+2-base-(fault==1?0:carry))%2;
        if(recovered!=offset||borrow!=sum/2)return false;
    }
    for(unsigned m=0;m<8;m++){
        unsigned slot=m&1,base=(m>>1)&1,borrow=m>>2;
        unsigned digit=(slot+2-base-borrow)%2;
        unsigned sum=digit+base+borrow;
        if(sum%2!=slot||sum/2!=(slot<base+borrow))return false;
    }
    // Growth guard and rejection of the first overflowing element count.
    for(size_t bytes=1;bytes<=128;bytes++){
        size_t safe=SIZE_MAX/bytes;
        size_t cap=SIZE_MAX/2/bytes+(fault==2);
        if(cap>safe/2||cap+1<=safe/2)return false;
    }
    return true;
}

/* Stationarity at a whole pass. For an arbitrary indexed dependency,
 * distinguish retired earlier, retired now and skipped. If skipped, its
 * trigger was false at the visit and may become true only on growth. */
static bool scaling_completion(unsigned fault) {
    for(unsigned m=0;m<512;m++){
        bool done=m&1,at_visit=m&2,at_end=m&4,write=m&8,covered=m&16;
        bool growth=m&32,pending=m&64,prior=m&128,local=m&256;
        if(at_visit&&!at_end)continue;
        if(!done&&!at_visit&&!pending)continue;
        if(!done&&!at_visit&&at_end&&!growth)continue;
        if((done||at_visit)&&write&&!covered)continue;
        bool retry=(fault!=3&&growth)&&pending;
        if(!retry&&at_end&&write&&!covered)return false;
        bool changed=(fault!=4&&prior)||local;
        if(changed!=(prior||local))return false;
    }
    // A quiet point of either algorithm is an upper bound for every
    // prefix of the other. Instantiate that rule in both directions.
    for(unsigned m=0;m<16;m++){
        bool a=m&1,b=m&2,closed_a=m&4,closed_b=m&8;
        if(closed_b&&a&&!b&&fault!=5)continue;
        if(closed_a&&b&&!a&&fault!=6)continue;
        if(closed_a&&closed_b&&a!=b)return false;
    }
    return true;
}
static int scaling_proof(char **paths) {
    static char r[2*1024*1024];
    if(!read_preprocessed(paths[2],r,sizeof r)||!call_bodies(r)||!scaling_decode(r)||
       !call_fold(r)||!admit_origin_creation(r)||!scaling_lemma(0))return 1;
    for(unsigned i=1;i<=12;i++)if(scaling_lemma(i))return 1;
    if(!scaling_arithmetic(0)||!scaling_completion(0))return 1;
    for(unsigned i=1;i<=2;i++)if(scaling_arithmetic(i))return 1;
    for(unsigned i=3;i<=6;i++)if(scaling_completion(i))return 1;
    const char *mutations[]={"if (!right.present || !out->effect_count)",
        "if (slot < right.single.slot)", "check->writers[--pending]",
        "if (check->batch != SC_INDEXED)", "check->writer_cap > (18446744073709551615UL)",
        "changed && pending", "if (row->words[w]) return true;"};
    for(unsigned i=0;i<sizeof mutations/sizeof *mutations;i++)
        if(!reject_cleanup_mutation(r,mutations[i],0,'X',call_bodies))return 1;
    puts("PASS writer equivalence: indexed join, pending rank, upper bound and closure, 25 rejections");
    return 0;
}
