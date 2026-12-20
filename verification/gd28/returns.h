/* Universal projection at one old or newly appended token and one
   selected byte. The enclosing vector is mutable, backing bytes are
   not. Its descriptor may be rebound without changing the token. */
typedef struct {
    unsigned descriptor,epoch;
    bool live,full,has,complete;
    View28 selected;
} Vec28;
static enum Why extension(Vec28 *v,const Lexer26 *l,View28 item,bool new_position){
    if(!v->live||v->complete||(!v->has&&!new_position))return Disposal;
    if(v->full){
        v->epoch++;
        if(!new_position){
            unsigned copy=0;
            for(unsigned i=0;i<8;i++){
                unsigned bit=(v->selected.byte>>i)&1;
                copy|=l->pp.retain[bit*2+((item.byte>>i)&1)]<<i;
            }
            v->selected.byte=copy;
        }
    }
    if(new_position)v->selected=item;
    v->has=true;
    return Good;
}
/* The two distinct recursive descents are one paid macro entry or
   strict interior. Zero-cost edges must be well founded without either.
   The terminal child has no subsequent event. False retains prefix
   ownership even if the cache flag was set. */
static enum Why returns28(const Proof27 *p,const Lexer26 *l,const Witness28 *w){
    const U25 *h=w->rank;
    if(!(h[0]>h[1]&&h[2]>h[3]&&h[3]>h[0])||!rank27(p))return Cycle;
    for(unsigned j=0;j<5;j++){
        Return27 path=p->path[j];
        if(path.hit&&w->append[j]!=1)return Missing28;
        if(!path.entered&&!path.hit&&w->append[j])return Missing28;
        if(path.entered&&!path.returned){
            if(w->append[j]!=3||path.leave||path.marked||path.resume)return Missing28;
            continue;
        }
        if(path.returned&&!path.ok){
            if(w->append[j]==1)return Reuse;
            if(w->append[j]!=2)return Disposal;
        }
        if((w->append[j]==1)!=!!path.resume)return Missing28;
        /* At an arbitrary append k the previous prefix is empty or
           inhabited. Split each observed index at k. Each possible
           origin is preserved when the descriptor moves. */
        for(unsigned bits=0;bits<128;bits++)for(unsigned b=0;b<256;b++){
            bool nonempty=bits&1,old=bits&2,move=bits&4,more=bits&8;
            if(old&&!nonempty)continue;
            if(!path.entered&&!path.hit&&(nonempty||more))continue;
            unsigned origin=(bits&16)?Arena28:File28;
            size_t start=(bits&32)?((size_t)1<<32):0;
            View28 input={1,origin,1,origin,6,start,1,start+2,start+2,(U25)b,true,true};
            View28 prior=input;prior.byte=(U25)(b^255);prior.object=9;
            Vec28 v={p->roots[1],1,true,move,nonempty,false,prior};
            if(more&&extension(&v,l,input,!old))return Disposal;
            if(v.epoch!=1u+(move&&more)||v.descriptor==p->roots[0])return Generation;
            v.complete=path.hit||(path.returned&&path.ok);
            if(path.resume){
                if(!v.complete)return Reuse;
                if(v.has){
                    View28 before=more&&!old?input:prior;
                    enum Why c=observe(v.selected,before,false,2);
                    if(c)return c;
                    /* For both the optional and direct substitution
                       append, destruction of the cache retires exactly
                       the container, never its transitive storage. */
                    Vec28 body={p->roots[5],1,true,(bits&64)!=0,false,false,{}};
                    if(body.descriptor==v.descriptor||extension(&body,l,v.selected,true))return Alias;
                    v.live=false;
                    c=observe(body.selected,before,false,3);
                    if(c)return c;
                }
            }else if(v.complete||!v.live)return Disposal;
        }
    }
    return Good;
}
/* Insert event at parse_block_item. On either ordinary return the
   number of outstanding increments is zero. On a terminal allocation
   path the equality is deliberately not used. At the merge, one
   advance consumes one list cell and one slot, even on parse false. */
static bool consumer28(const Route26 *r,const Proof27 *p){
    if(!emit26(r)||!last27(r,p))return false;
    /* count-list == 0, after increment difference 1, prepend restores.
       1,n,k,j. k unvisited. 0<k<=n => 0<=k-1<n. */
    for(int insert=0;insert<=1;insert++)for(int stop=0;stop<4;stop++){
        int debt=0;
        if(insert){
            ++debt;
            if(stop)continue;
            --debt;
        }
        if(debt)return false;
    }
    if(!plus25(F(0,1,0,-1),F(0,1,-1),F(0,0,1,-1)))return false;
    /* Let h be the pointer-prefix length and j the traversed count.
       Both passes start at outer, follow immutable inner exactly h
       times. The second stops at the identical base. map(rev xs)
       equals map(xs) when every suffix write is a constant. */
    Form remaining=F(-1,1,-1);
    return plus25(F(0,1,-1),remaining,F(1))&&
           plus25(F(-1,1,-1),remaining,F(0));
}
static enum Why check28(const Witness28 *w,const Proof27 *p,const Lexer26 *l,const U25 *ops){
    U25 hash[32];sc_sha256((const U25*)p,sizeof *p,hash);
    if(memcmp(w->parent,hash,32)||memcmp(w->fields,p->fields,sizeof p->fields))return WrongJoin;
    if(w->classes[2])return Universal;
    if(w->classes[0]!=1||w->classes[1])return Prefix;
    unsigned seen=0;
    for(int i=0;i<6;i++){
        unsigned k=w->exits[i];
        if(!k||k>6||(seen&(1u<<k)))return Missing28;
        seen|=1u<<k;
    }
    enum Why e=words(w,ops);
    if(!e)e=numbers(w,0);
    if(!e)e=scanner(w,l);
    if(!e)e=returns28(p,l,w);
    return e;
}
#define BAD28(edit,expected) do{ Witness28 x=*w;edit;enum Why code=check28(&x,p,l,ops); \
    if(code!=(expected))return false;printf("reject28\t%s\t%s\n",why[code],#edit); }while(0)
#define VIEW28(edit,expected) do{ View28 x=ref;edit;enum Why code=observe(x,ref,true,4); \
    if(code!=(expected))return false;printf("reject28\t%s\t%s\n",why[code],#edit); }while(0)
static bool negatives28(const Witness28 *w,const Proof27 *p,const Lexer26 *l,const U25 *ops){
    BAD28(x.fields[2][0]++,WrongJoin);
    BAD28(x.emitted['q'][3]='r',Bytes28);
    BAD28(x.emitted[34][1]--,Bytes28);
    BAD28(x.gap[7][0]=0,Gap);
    BAD28(x.decimal[1][1]='9',Format);
    BAD28(x.decimal[1][6]=1,Sentinel28);
    BAD28(x.paste[1][1]=0,Overlap);
    BAD28(x.paste[0][0]=2,Bytes28);
    BAD28(x.scan[1]=1,Window);
    BAD28(x.scan[2]=0,Sentinel28);
    BAD28(x.scan[5]=Scanner28,Expired);
    BAD28(x.rank[3]=x.rank[0],Cycle);
    BAD28(x.append[3]=1,Reuse);
    BAD28(x.append[3]=0,Disposal);
    BAD28(x.append[4]=0,Missing28);
    BAD28(x.exits[3]=1,Missing28);
    BAD28(x.classes[1]=1,Prefix);
    BAD28(x.classes[2]=1,Universal);
    View28 ref={1,2,3,File28,4,3,2,6,6,55,true,true};
    if(observe(ref,ref,true,4)!=Good)return false;
    VIEW28(x.owner++,Alias);
    VIEW28(x.epoch--,Generation);
    VIEW28(x.until--,Early);
    VIEW28(x.init--,Sentinel28);
    VIEW28(x.base=SIZE_MAX,Range);
    VIEW28(x.length=SIZE_MAX,Range);
    VIEW28(x.byte++,Bytes28);
    if(numbers(w,1)!=Changed||widths(1)||budget(1))return false;
    puts("reject28\tchanged second decimal input, shifted high word, extra output byte");
    return true;
}
int main(void){
    Base26 t={};Lexer26 l;Route26 r;Proof27 p;Witness28 w;U25 ops[2];
    binary24("build/tests/gd26_lexer.cert",&l,sizeof l);
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    binary24("build/tests/gd27_child.cert",&p,sizeof p);
    binary24("build/tests/gd28_words.cert",&w,sizeof w);
    if(!syntax28(ops)||!base26(&t)||!decode26(&l)||lexer26(&t,&l,l.writes)||
       downstream26(&t,&l,&r)||!frames27(&p)||prove27(&p,&l,&r)||!refuse27(&p,&l,&r)||
       replay_origins27(&t,&l)||replay_directive27(&t,&l,&r))return 2;
    if(!widths(0)||!transport(&t,&l)||!consumer28(&r,&p)||!component28(&w))return 3;
    enum Why code=check28(&w,&p,&l,ops);
    if(code){fprintf(stderr,"GD28: %s\n",why[code]);return 4;}
    if(!negatives28(&w,&p,&l,ops))return 5;
    if(!constructors28(&w,0)||!unwind28(&w,&p,0)||!exits28(&w,&r,0)||exits28(&w,&r,1))return 6;
    for(unsigned k=1;k<=3;k++)if(constructors28(&w,k)||unwind28(&w,&p,k))return 7;
    puts("construct28\t9 constructor transfers\t6 exit projections\t7 refusals");
    for(unsigned i=0;i<6;i++)printf("order28\t%u,%u,%u\tspell and append under frame\tall final uses open\n",
        p.fields[i][0],p.fields[i][1],p.fields[i][2]);
    printf("GD28\t%zu bytes\t256 byte steps\t16 gap steps\t5 conditional returns\tB=open\tC=open\n",sizeof w);
    return ferror(stdout)?4:0;
}
