/* Each node is a class of objects, not a concrete witness. The supplied
 * relation must be exactly the least reflexive transitive closure. */
enum { RANGE, EFFECT, VECTOR, CALL, FLOW, DROP, FLAGS, TYPES };
typedef struct {
    unsigned links[TYPES],persistent,roots;
} Exports;

static bool lifetime(const Exports *g,const unsigned char *reach){
    if(g->roots!=((1u<<RANGE)|(1u<<CALL)|(1u<<FLOW)|(1u<<DROP)|(1u<<FLAGS)))return false;
    for(unsigned i=0;i<TYPES;i++){
        unsigned seen=1u<<i,prior;
        do{
            prior=seen;
            for(unsigned j=0;j<TYPES;j++)if(prior&(1u<<j))seen|=g->links[j];
        }while(prior!=seen);
        if(reach[i]!=seen)return false;
        if((g->roots&(1u<<i))&&(seen&~g->persistent))return false;
        /* Nil and fresh extension of a well-typed graph, including
         * multiple heads sharing a suffix. No tree assumption. */
        for(unsigned j=0;j<TYPES;j++)
            if((g->links[i]&(1u<<j))&&(reach[j]&~seen))return false;
    }
    return true;
}

static unsigned image18(unsigned m,unsigned x){
    return !!((m&3)&x)+2*!!((m>>2)&x);
}
static bool transfer18(unsigned kind,unsigned matrix,unsigned inv){
    if(matrix>=16)return false;
    for(unsigned x=0;x<4;x++){
        unsigned a=x&1,b=(x>>1)&1;
        unsigned result=image18(matrix,x);
        unsigned d=kind==0?a:kind==1?b:a||b;
        unsigned s=kind==3?a||b:b;
        if(result!=d+2*s)return false;
        for(unsigned y=0;y<4;y++){
            if((x&~y)==0 && (result&~image18(matrix,y)))return false;
            unsigned back=((y&1)?matrix&3:0)|((y&2)?matrix>>2:0);
            if(!!(result&y)!=!!(x&back))return false;
        }
        /* x is concrete support, z is its upper bound. A weak update
         * covers both choices. A definite overwrite must have no peer
         * requiring the old lane. Identity handles a diagonal. */
        for(unsigned z=0;z<4;z++){
            unsigned before=(x&1)+2*(z&1),source=(x>>1)+(z&2);
            if(!(inv&(1u<<before))||!(inv&(1u<<source)))continue;
            for(unsigned chosen=0;chosen<2;chosen++){
                if((kind==0&&chosen)||(kind==1&&!chosen))continue;
                unsigned old=chosen?b:a;
                unsigned next=image18(matrix,z);
                unsigned retained=old+2*(next&1);
                if(!(inv&(1u<<retained)))return false;
                if(kind==3&&!(inv&(1u<<(old+(next&2)))))return false;
            }
        }
    }
    return true;
}

/* Formal origin substitution is a relational image. Fold the witness
 * dimension independently of holder cardinality. Distinguish prior
 * contributions from the current callee and the caller's old value. */
static bool substitution18(unsigned inv){
    for(unsigned x=0;x<4;x++)if(inv&(1u<<x))
    for(unsigned y=0;y<4;y++)if(inv&(1u<<y))
    for(unsigned prefix=0;prefix<4;prefix++)if(inv&(1u<<prefix)){
        unsigned joined=prefix|(x&y);
        if(!(inv&(1u<<joined)))return false;
        for(unsigned z=0;z<4;z++)if(inv&(1u<<z)){
            if((joined&z)!=((prefix&z)|(x&(y&z))))return false;
            if(!(inv&(1u<<(joined&z))))return false;
        }
    }
    return true;
}

/* Replaying without production subjects proves only the abstract
 * statements. The source gate runs the same rules on the decoded graph. */
static int kernel18(const unsigned char *c,size_t n,const Exports *g){
    if(n!=23||memcmp(c,"GD18",4))return 5;
    if(c[4]!='A')return 2;
    if(!lifetime(g,c+5))return 1;
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<2;j++){
        unsigned depth=c[12+i*2+j];
        if(depth>3||(!j&&depth!=i)||(j&&(!depth||depth-1!=i)))return 1;
    }
    unsigned inv=c[22];
    /* Empty, excess abstract support and issuance. Exclude a concrete
     * observation with no represented origin. */
    if(inv>=16 || (inv&2) || !(inv&1) || !(inv&4) || !(inv&8))return 1;
    for(unsigned k=0;k<4;k++)if(!transfer18(k,c[18+k],inv))return 1;
    return substitution18(inv)?0:1;
}
static int replay18(const char *file,const Exports *g,unsigned char buf[64]){
    FILE *f=fopen(file,"rb");
    if(!f)return 4;
    size_t n=fread(buf,1,64,f);
    if(ferror(f)||fclose(f))return 4;
    if(n==64)return 3;
    return kernel18(buf,n,g);
}
