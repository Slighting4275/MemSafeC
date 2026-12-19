/* Partial interpretation of generated C. The pinned translation unit
 * supplies declaration, control, arena and drop helper contracts. */
static bool consume(const char **p,const char *s){
    *p+=strspn(*p," \t\n");
    if(strncmp(*p,s,strlen(s)))return false;
    *p+=strlen(s);
    return true;
}
static bool fragment(const char *unit,const Certificate *c){
    const char *body=strstr(unit,"(void)((h.");
    const char *move=strstr(unit,"int32_t *local = ");
    const char *last=strstr(unit,"int32_t a = ");
    check(body&&move&&last&&body<move&&move<last);
    for(unsigned i=0;i<36;i++){
        const uint32_t *w=c->edge[i];
        unsigned h[]={1,2},v[]={w[3]&1,w[3]&2,0,0,0};
        if(w[4]){
            const char *p=body;
            for(unsigned k=0;k<2;k++){
                check(consume(&p,"(void)((h."));
                unsigned dst;
                if(consume(&p,"older"))dst=0;
                else {check(consume(&p,"latest"));dst=1;}
                check(consume(&p,"= "));
                if(consume(&p,"h.latest"))h[dst]=h[1];
                else {check(consume(&p,"(&(*p))"));h[dst]=3;}
                check(consume(&p,"));"));
            }
            check(w[7]==h[0]&&w[8]==h[1]);
            if(w[4]==2){
                p=move;
                const char *names[]={"r.pair.first","r.pair.other","local","_sc_new","_sc_old"};
                const char *prefix[]={"int32_t *local = ","{","int32_t *_sc_new = ","int32_t *_sc_old = ","(void)((r.pair.first = "};
                const unsigned dst[]={2,0,3,4,0};
                for(unsigned k=0;k<5;k++){
                    check(consume(&p,prefix[k]));
                    if(k==1)continue;
                    bool clear=consume(&p,"_Take(");
                    unsigned j=0;
                    while(j<5&&!consume(&p,names[j]))j++;
                    check(j<5&&j!=dst[k]&&!v[dst[k]]);
                    v[dst[k]]=v[j];
                    if(clear){v[j]=0;check(consume(&p,")"));}
                    check(consume(&p,k==4?"));":";"));
                    unsigned seen=0;
                    for(unsigned t=0;t<5;t++){
                        check(!(seen&v[t]));
                        seen|=v[t];
                    }
                    check(seen==w[3]);
                }
                check(consume(&p,"if (_sc_old != nullptr) { SC_FREE_SIZED(_sc_old, sizeof(*_sc_old)); _sc_old = nullptr; }"));
                check(!v[2]&&!v[3]&&!v[4]);
            }
            check(v[0]==(w[11]&1)&&v[1]==(w[11]&2));
        } else {
            const char *p=last;
            check(consume(&p,"int32_t a = (*h.older);")&&consume(&p,"int32_t b = (*h.latest);"));
            check(consume(&p,"(void)(((*p) = a));")&&consume(&p,"{ auto _sc_ret = b;"));
            check(consume(&p,"(void)(_sc_drop_struct_Record((&r)));")&&consume(&p,"return _sc_ret;"));
            check(w[12]==v[1]&&w[13]==v[0]);
        }
    }
    return true;
}
