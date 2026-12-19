/* Small-step interpretation of the pinned emitted loop fragment.
 * Every administrative operation in the loop must be consumed. */
static bool predicate(const char **p,uint64_t n,uint64_t cut,bool *result){
    if(!accept(p,"((({ auto _sc_cmp_a = +(n); auto _sc_cmp_b = +("))return false;
    uint64_t rhs;
    if(accept(p,"cut"))rhs=cut;
    else if(accept(p,"0"))rhs=0;
    else if(accept(p,"1"))rhs=1;
    else if(accept(p,"2"))rhs=2;
    else return false;
    if(!accept(p,"); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x"))return false;
    if(accept(p,">"))*result=n>rhs;
    else if(accept(p,"<"))*result=n<rhs;
    else if(accept(p,"=="))*result=n==rhs;
    else return false;
    return accept(p,"_sc_cmp_y; })) != 0)");
}
static bool emitted(const char *unit){
    const char *loop=strstr(unit,"while (");
    if(!loop)return false;
    /* Arbitrary previous one, each possible array origin. Identities
       distinguish two initial x references from the repeated site. */
    for(unsigned n=0;n<=5;n++)for(unsigned cut=0;cut<=6;cut++)
    for(unsigned bits=0;bits<8;bits++)for(unsigned owner=0;owner<2;owner++){
        const char *p=loop;
        unsigned cell[]={bits&1?512:2,bits&2?16:4,bits&4?512:8};
        unsigned expected[]={16,cell[1],cell[2]};
        bool test;
        if(!accept(&p,"while")||!predicate(&p,n,cut,&test)||test!=(n>0))return false;
        if(!test)continue;
        if(!accept(&p,"{")||!accept(&p,"(void)((h.one.ref = (&(*p))));"))return false;
        cell[0]=16;
        if(!accept(&p,"(void)((h.many[(n & 1)].ref = h.one.ref));"))return false;
        cell[1+(n&1)]=cell[0];
        expected[1+n%2]=16;
        if(!accept(&p,"if")||!predicate(&p,n,cut,&test)||test!=(n<cut))return false;
        if(!accept(&p,"{")||!accept(&p,"struct Cell *dst = (&h.one);")||!accept(&p,"if"))return false;
        bool alias;
        if(!predicate(&p,n,cut,&alias)||!accept(&p,"{")||!accept(&p,"(void)((dst = (&h.many[1])));")||
           !accept(&p,"}")||!accept(&p,"(void)((dst->ref = (&y)));"))return false;
        if(test)cell[alias?2:0]=512;
        if(n<cut)expected[n==2?2:0]=512;
        if(memcmp(cell,expected,sizeof cell))return false;
        unsigned first=owner,t=0,temp=0,old=0;
        if(!accept(&p,"int32_t *t = _Take(heap.first);")||!accept(&p,"{"))return false;
        if(test){t=first;first=0;}
        if(!accept(&p,"int32_t *_sc_new = _Take(t);"))return false;
        if(test){temp=t;t=0;}
        if(!accept(&p,"int32_t *_sc_old = heap.first;"))return false;
        if(test)old=first;
        if(!accept(&p,"(void)((heap.first = _Take(_sc_new)));"))return false;
        if(test){first=temp;temp=0;}
        if(!accept(&p,"if (_sc_old != nullptr) { SC_FREE_SIZED(_sc_old, sizeof(*_sc_old)); _sc_old = nullptr; }")||
           first!=owner||old||t||temp||!accept(&p,"}")||!accept(&p,"}"))return false;
        if(!accept(&p,"{")||!accept(&p,"ScRtArena _sc_arena_A = sc_rt_arena_new(4096);")||
           !accept(&p,"{")||!accept(&p,"int32_t *scratch = ((int32_t *)sc_rt_arena_alloc(&_sc_arena_A, sizeof(int32_t), alignof(int32_t)));")||
           !accept(&p,"(void)(((*scratch) = (*h.one.ref)));")||!accept(&p,"struct Watch temp = { (&(*scratch)) };")||
           !accept(&p,"observe(&temp);")||!accept(&p,"}")||!accept(&p,"sc_rt_arena_free(&_sc_arena_A);")||
           !accept(&p,"}")||!accept(&p,"struct Watch guard = { h.many[0].ref };")||
           !accept(&p,"(void)((n = (n - 1)));"))return false;
        for(unsigned exit=0;exit<3;exit++){
            if(exit<2){
                if(!accept(&p,"if")||!predicate(&p,n-1,cut,&test)||test!=(n==3-exit)||
                   !accept(&p,"{")||!accept(&p,"{"))return false;
            }
            if(!accept(&p,"{")||!accept(&p,"(void)(sc_print_i64((*h.one.ref)));")||
               !accept(&p,"}")||!accept(&p,"observe(&guard);"))return false;
            if(exit<2&&(!accept(&p,exit?"break;":"continue;")||!accept(&p,"}")||!accept(&p,"}")))return false;
        }
        if(!accept(&p,"}")||!accept(&p,"int32_t a = (*h.many[1].ref);")||
           !accept(&p,"(void)(((*p) = a));")||!accept(&p,"{ auto _sc_ret = x;")||
           !accept(&p,"(void)(_sc_drop_struct_Heap((&heap)));")||!accept(&p,"return _sc_ret;"))return false;
    }
    return true;
}
