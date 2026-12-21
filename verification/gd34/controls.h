static void controls34(void){
    Object31 o={6,1,1408,88,88,8,Token31};
    Action31 drop={Drop31,{{6,1,0,1408},{0,2}},true,0,0};
    Graph34 g={};
    Ref31 v[8];
    edge34(&g,0,(Ref31){3,2,0,88});
    edge34(&g,3,(Ref31){21,1,8,16});
    edge34(&g,21,(Ref31){20,1,0,16});
    edge34(&g,3,(Ref31){30,1,7,6});
    edge34(&g,0,(Ref31){30,1,7,6}); /* legal sharing */
    edge34(&g,99,(Ref31){99,1,0,8}); /* no root */
    size_t count=collect34(&g,v);
    MUST(count==4&&covers34(&g,v,count)&&!covers34(&g,nullptr,0));
    for(size_t i=0;i<count;i++){
        Ref31 old=v[i];
        v[i]=v[count-1];
        MUST(checked34(&o,drop,&g,v,count-1)==Missing31);
        v[i]=old;v[i].event++;
        MUST(!covers34(&g,v,count));
        v[i]=old;v[i].owner++;
        MUST(!covers34(&g,v,count));
        v[i]=old;
    }
    Object31 transfer=o;
    MUST(effect34(&transfer,drop,&g)==Good31&&!transfer.owner);
    MUST(effect34(&transfer,drop,&g)==Stale31);
    edge34(&g,20,(Ref31){6,1,8,1});
    MUST(effect34(&o,drop,&g)==Escape31&&o.owner);
    MUST(checked34(&o,drop,&g,v,count)==Missing31);
    Action31 store={.op=Store31,.operand={{6,1,0,88},{0,2}}};
    MUST(effect34(&o,store,&g)==Escape31);
    g.n=0;
    MUST(!collect34(&g,v)&&!effect34(&o,drop,&g)&&!o.owner);
    free(g.e);
}
