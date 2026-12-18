/* Least relations over finite, selected evaluation derivations.
 * Uppercase premises are proper subderivations. Lowercase premises
 * are primitive transitions. A clause binds one state per cut, including
 * the history, and one observation word per premise. */
typedef struct {
    const char *name;
    char result;
    const char *premises;
} SimClause;
static const SimClause sim_language[]={
    {"literal",'E',"v"}, {"read",'E',"r"}, {"unary",'E',"Ev"},
    {"binary",'E',"EEv"}, {"select",'E',"EbE"}, {"short",'E',"Eb"},
    {"address",'E',"Dq"}, {"subslice",'E',"EEEq"}, {"store",'E',"EDw"},
    {"compound",'E',"EDrw"}, {"replace",'E',"EDcwu"}, {"move",'E',"Dm"},
    {"call",'E',"EEaSkx"}, {"temporary",'E',"Et"}, {"convert",'E',"Ev"},
    {"root",'D',"r"}, {"field",'D',"Dd"}, {"index",'D',"DEd"},
    {"aggregate-empty",'G',""}, {"aggregate-leaf",'G',"EG"},
    {"aggregate",'E',"Gt"}, {"temps-empty",'T',""}, {"expire",'T',"uT"},
    {"empty",'L',""}, {"sequence",'L',"SL"}, {"block",'S',"hLKg"},
    {"expression",'S',"ET"}, {"declare",'S',"Ei"}, {"branch",'S',"EbS"},
    {"skip",'S',"Eb"}, {"register",'S',"f"}, {"static",'S',""},
    {"arena",'S',"oSKz"}, {"reset",'S',"y"}, {"release",'S',"z"},
    {"clean-empty",'K',""}, {"deferred",'K',"sSK"}, {"drop",'K',"uK"},
    {"arena-exit",'K',"zK"}, {"capture",'R',"EcK"}, {"void-return",'R',"K"},
    {"function",'S',"LR"}, {"base-frame",'A',"i"}, {"activate",'A',"Aai"},
    {"pop-frame",'A',"Ax"}, {"here",'H',""}, {"parent",'H',"KgH"},
    {"same-label",'S',"j"}, {"ancestor-label",'S',"Hj"},
    {"while-entry",'S',"jW"}, {"while-exit",'W',"Eb"},
    {"while-next",'W',"EbSKjW"}, {"while-break",'W',"EbSKj"},
    {"while-continue",'W',"EbSKjW"}, {"do-entry",'S',"SKjW"},
    {"for-entry",'S',"hSFKg"}, {"for-exit",'F',"Eb"},
    {"for-next",'F',"EbSKEjF"}, {"for-continue",'F',"EbSKEjF"},
    {"for-break",'F',"EbSKj"}, {"switch",'S',"EbL"}, {"fall",'L',"SjL"},
    {"prefix-zero",'P',""}, {"prefix-expression",'P',"PE"},
    {"prefix-statement",'P',"PS"}, {"prefix-edge",'P',"PKj"},
    {"prefix-activation",'P',"Pa"}, {"prefix-return",'P',"PRx"},
    {"prefix-primitive",'P',"Pl"}, {"terminal",'X',"Pp"}
};
enum { SIM_CASES=sizeof sim_language/sizeof *sim_language, SIM_MAX=16 };
static const char sim_domain[]="EDGTLSKRAHWFPX";
static const char sim_atoms[]="vrbqdwcumatkxihgfsozyjlp";
static const char sim_contract[]="S10.24/v1 joint-history fresh-keys typed-edges aligned-effects ordered-projection live-entry";
static const char sim_claim[]="forall finite selected derivations: joint-entry implies exists matching fragment with same word and joint-exit";

/* Each slot asserts forall related entries at left, exists a matching
 * fragment to right, with that premise interval's word. Variables are
 * clause-local ordinals, instantiated simultaneously. */
typedef struct {
    unsigned left,right;
    bool terminal;
} SimSlot;
static bool sim_case(FILE *file,const SimClause *c){
    size_t n=strlen(c->premises);
    if(n>SIM_MAX||!strchr(sim_domain,c->result))return false;
    SimSlot slots[2*SIM_MAX+1]={};
    unsigned used=0;
    for(;;){
        int op=fgetc(file);
        if(op=='Q'){
            int sort=fgetc(file),idx=fgetc(file)-'A';
            if(sort!=c->result||idx<0||(unsigned)idx>=used)return false;
            SimSlot end=slots[idx];
            return end.left==0&&end.right==n&&end.terminal==(sort=='X')&&fgetc(file)=='\n';
        }
        if(used>=2*SIM_MAX+1)return false;
        SimSlot s={};
        if(op=='I'||op=='M'){
            int premise=fgetc(file)-'A',kind=fgetc(file);
            if(premise<0||(size_t)premise>=n||kind!=c->premises[premise])return false;
            if(!strchr(op=='I'?sim_domain:sim_atoms,kind)||kind=='X')return false;
            int left=fgetc(file)-'A',right=fgetc(file)-'A';
            if(left!=premise||right!=premise+1)return false;
            s=(SimSlot){(unsigned)left,(unsigned)right,kind=='p'};
        }else if(op=='Z'){
            int var=fgetc(file)-'A';
            if(var<0||(size_t)var>n)return false;
            s=(SimSlot){(unsigned)var,(unsigned)var,false};
        }else if(op=='C'){
            int a=fgetc(file)-'A',b=fgetc(file)-'A';
            if(a<0||b<0||(unsigned)a>=used||(unsigned)b>=used)return false;
            SimSlot l=slots[a],r=slots[b];
            if(l.right!=r.left||l.terminal)return false;
            s=(SimSlot){l.left,r.right,r.terminal};
        }else return false;
        slots[used++]=s;
    }
}
static bool sim_literal(FILE *file,const char *text){
    while(*text)if(fgetc(file)!=*text++)return false;
    return true;
}
#include "simulation_invariant.h"
static bool sim_accept(FILE *file){
    if(!sim_literal(file,sim_contract)||fgetc(file)!='\n')return false;
    bool done[SIM_CASES]={};
    for(unsigned j=0;j<SIM_CASES;j++){
        int x=fgetc(file)-'!',y=fgetc(file)-'!';
        if(x<0||x>=64||y<0||y>=64)return false;
        unsigned id=(unsigned)x*64+(unsigned)y;
        if(id>=SIM_CASES||done[id])return false;
        const SimClause *c=sim_language+id;
        if(!sim_literal(file,c->name)||fgetc(file)!=' '||!sim_case(file,c))return false;
        done[id]=true;
    }
    /* Distinct in-range indices of cardinality SIM_CASES cover every
     * constructor. No rule can cite a theorem currently being proved. */
    return sim_read_invariants(file)&&sim_literal(file,sim_claim)&&fgetc(file)=='\n'&&fgetc(file)==EOF&&!ferror(file);
}

/* Prove one step on an arbitrary key in each product component. Same
 * source path is selected for both polarities. Kills and generations
 * are supplied with opposite inclusions for the two abstractions. */
static bool sim_product(unsigned fault){
    for(unsigned m=0;m<4096;m++){
        bool x=m&1,may=m&2,must=m&4,kill=m&8,gen=m&16;
        bool weak=m&32,strong=m&64,extra=m&128,certain=m&256;
        bool peer_may=m&512,peer_must=m&1024,same=m&2048;
        if((x&&!may)||(must&&!x)||(weak&&!kill)||(kill&&!strong)||
           (gen&&!extra)||(certain&&!gen))continue;
        bool actual=(x&&!kill)||gen;
        bool possible=(may&&!(fault==1?strong:weak))||extra;
        bool definite=(must&&!(fault==2?weak:strong))||certain;
        if((actual&&!possible)||(definite&&!actual))return false;
        bool joined_may=fault==3?possible&&peer_may:possible||peer_may;
        bool joined_must=fault==4?definite||peer_must:definite&&peer_must;
        if((actual&&!joined_may)||(joined_must&&!actual))return false;
        /* same is equality of the complete dynamic key. */
        bool remaining=x&&!(kill&&(same||fault==5));
        if(!same&&remaining!=x)return false;
        bool owned=x,initialized=may,moved=!may,eligible=owned&&initialized&&!moved;
        if(eligible&&(!initialized||moved))return false;
    }
    return true;
}

/* List cons laws at an arbitrary declaration and an arbitrary target
 * identity. A fresh hiding key cannot shadow a resolved registration. */
static bool sim_stack(unsigned fault){
    for(unsigned m=0;m<256;m++){
        bool head=m&1,tail=m&2,key=m&4,outer=m&8,fresh=m&16;
        bool current=m&32,initial=m&64,deep=m&128;
        if(fresh&&key)continue;
        bool found=key?head:tail;
        if(fresh&&(fault==1?head:found)!=tail)return false;
        if(found&&(fault==2?initial:current)!=current)return false;
        /* outer: identity in strict ancestor chain. head: current
         * identity matches. deep: source strictly deeper than target. */
        if((deep&&head)||(!deep&&outer))continue;
        bool walk=deep?outer:(fault==3||head);
        if(walk!=(head||outer))return false;
    }
    return true;
}
static bool sim_source(const char *tc,const char *emit,const char *lower){
    return admit_effects(tc)&&admit_places(lower)&&st_scope(tc)&&st_wrapper(lower)&&st_control(lower)&&verify_cleanup_edges(tc)&&
        cleanup_body(tc,"if (rename) {","s->var.renamed_for_defer=true; ScInterner *in=tc->ctx->intern;")&&
        cleanup_body(tc,"e->ty = sym->type;","if(sym->local_decl!=nullptr)e->ident=sym->local_decl->var.name;")&&
        cleanup_body(emit,"if (s->var.used_at_compile_time || s->var.renamed_for_defer)",
                     "fputs(\"[[maybe_unused]] \",em->out);")&&
        cleanup_body(emit,"if (s->for_s.init->var.used_at_compile_time || s->for_s.init->var.renamed_for_defer)",
                     "fputs(\"[[maybe_unused]] \",em->out);");
}
