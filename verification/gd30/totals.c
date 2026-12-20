#include "route.inc"
#undef main
#undef sc_run_bindgen
enum Audit { Accepted, Missing, Duplicate, Wrong };
static enum Audit classify(const Observation *r,unsigned n){
    unsigned seen=0;
    for(unsigned i=0;i<n;i++){
        unsigned s=r[i].subject,v=r[i].result;
        if(s>6||v>Empty||(s<4)==(v==Empty))return Wrong;
        unsigned mask=1u<<(s<4?2*s+v:8+s-4);
        if(seen&mask)return Duplicate;
        seen|=mask;
    }
    return seen==2047?Accepted:Missing;
}
int main(void){
    CHECK(!frozen30()&&classify(observed,used30)==Accepted);
    FILE *f=fopen("build/gd30/outcomes.tsv","w");CHECK(f);
    static const char *const names[]={"356","357","358","include","arity","parse","missing"};
    static const char *const results[]={"draft","returning error","empty"};
    for(unsigned i=0;i<used30;i++){
        Observation copy[12];memcpy(copy,observed,sizeof observed);
        Observation o=copy[i];
        fprintf(f,"%s\t%s\n",names[o.subject],results[o.result]);
        copy[11]=o;CHECK(classify(copy,12)==Duplicate);
        copy[i]=copy[10];CHECK(classify(copy,10)==Missing);
        copy[i]=o;copy[i].result=o.result==Empty?Draft:Empty;
        CHECK(classify(copy,11)==Wrong);
    }
    fputs("11\t4 draft\t4 returning error\t3 empty\t33 rejected\n",f);
    CHECK(!ferror(f)&&!fclose(f));
    return 0;
}
