/* Inductive finite quotients. Negative transitions are disabled in the source.
 * The producer guesses the coupling, the checker verifies all enabled arcs. */
static int atom_owner(unsigned s,unsigned a){
    /* 0 empty, 1 live, 2 live+incoming, 3 captured+incoming,
     * 4 installed+captured, 5 transferred, 6 terminal. */
    if(s==6)return -1;
    switch(a){
    case 0:return s==0?1:-1;
    case 1:return s==1?2:-1;
    case 2:return s==2?3:-1;
    case 3:return s==3?4:-1;
    case 4:return s==4?1:-1;
    case 5:return s==1?5:-1;
    case 6:return s==5?1:-1;
    case 7:return s==1?0:-1;
    case 8:return s==4?6:-1;
    default:return (int)s;
    }
}
static int atom_flags(unsigned t,unsigned a){
    /* receiver, argument, snapshot, stopped */
    switch(a){
    case 0:return t|1;
    case 1:return t|2;
    case 2:return (t&~1u)|4;
    case 3:return (t&~2u)|1;
    case 4:return t&~4u;
    case 5:return (t&~1u)|2;
    case 6:return (t&~2u)|1;
    case 7:return t&~1u;
    case 8:return t|8;
    default:return (int)t;
    }
}
static bool atom_responsibility(unsigned s,unsigned t){
    return s<=6&&((t&1)!=0)==(s==1||s==2||s==4||s==6)&&
        ((t&2)!=0)==(s==2||s==3||s==5)&&((t&4)!=0)==(s==3||s==4||s==6)&&
        ((t&8)!=0)==(s==6);
}
/* Query a fixed fresh generation. 0 unopened, 1 open before this generation,
 * 2 live, 3 pending dependent, 4 invalidated, 5 closed. */
static int atom_epoch(unsigned s,unsigned a){
    switch(a){
    case 0:return !s?1:-1;
    case 1:return s==1?2:-1;
    case 2:return s==2?3:-1;
    case 3:return s==3?2:-1;
    case 4:return s==2||s==4?4:s==1?1:-1;
    case 5:return s==1||s==2||s==4?5:-1;
    case 6:return s==2||s==3?(int)s:-1;
    default:return (int)s;
    }
}
static int atom_region(unsigned t,unsigned a){
    /* open, this generation valid, demand */
    switch(a){
    case 0:return 1;
    case 1:return t|2;
    case 2:return t|4;
    case 3:return t&~4u;
    case 4:return t&1u;
    case 5:return 0;
    default:return (int)t;
    }
}
static bool atom_valid(unsigned s,unsigned t){
    return s<=5&&t<8&&((t&1)!=0)==(s>0&&s<5)&&
        ((t&2)!=0)==(s==2||s==3)&&((t&4)!=0)==(s==3);
}
/* Compare paired components. 0 equal so far, 1 disjoint, 2 barrier.
 * Even symbols are retained, odd symbols omitted. */
static int atom_full(unsigned s,unsigned a){
    return s?(int)s:(int)(a/2);
}
static int atom_prefix(unsigned t,unsigned a){
    if(t)return (int)t;
    if(a&1)return 2;
    return a==2?1:a==4?2:0;
}
static bool atom_overlap(unsigned s,unsigned t){
    return s<=2&&t<=2&&(!t?!s:t!=1||s==1);
}
/* A queried outer binding bit and an arbitrary stack of appended current
 * bindings. Reverse removal consumes only the current suffix. */
static int atom_suffix(unsigned s,unsigned a){
    if(s>=4)return -1;
    if(a<2)return s|2;
    return s&1;
}
static int atom_restore(unsigned t,unsigned a){
    if(a==2)return t&1;
    return t|2;
}
static const SimMachine atoms[]={
    {"owner","itcwumrup.",1,atom_owner,atom_flags,atom_responsibility},
    {"epoch","otfsyzq.",1,atom_epoch,atom_region,atom_valid},
    {"projection","eeDDXX",1,atom_full,atom_prefix,atom_overlap},
    {"suffix","iig",3,atom_suffix,atom_restore,sim_equal}
};
static const SimClause extra[]={
    {"direct-root",'D',""},{"plain-store",'E',"DEw"},{"place-compound",'E',"DErw"},
    {"scalar-result",'E',"vt"},{"binary-result",'E',"EEvt"},
    {"two-argument-summary",'E',"EEa"},{"defer-step",'K',"sS"}
};
enum { N_ATOMS=sizeof atoms/sizeof *atoms,N_EXTRA=sizeof extra/sizeof *extra };
static bool atom_closed(const SimMachine *m,const unsigned *row,unsigned fault){
    for(unsigned i=0;i<16;i++){
        if((m->initial&(1u<<i))&&!(row[i]&(1u<<i)))return false;
        for(unsigned j=0;j<16;j++)if(row[i]&(1u<<j)){
            if(!m->related(i,j))return false;
            for(unsigned a=0;m->alphabet[a];a++){
                int s=m->source(i,a);
                if(s==-1)continue;
                int t=fault?15:m->target(j,a);
                if(s<0||s>=16||t<0||t>=16||!(row[s]&(1u<<t)))return false;
            }
        }
    }
    return true;
}
static const char atom_header[]="PR1 selected-live-only external-terminal-explicit fresh-keys checked-input\n";
static bool atom_replay(FILE *file){
    if(!sim_literal(file,atom_header))return false;
    for(unsigned i=0;i<N_EXTRA;i++){
        const SimClause *c=extra+i;
        if(!sim_literal(file,c->name)||fgetc(file)!=' '||!sim_case(file,c))return false;
    }
    for(unsigned i=0;i<N_ATOMS;i++){
        const SimMachine *m=atoms+i;
        if(!sim_literal(file,m->name)||fgetc(file)!=' ')return false;
        unsigned row[16]={};
        for(unsigned s=0;s<16;s++)for(unsigned j=0;j<4;j++){
            int c=fgetc(file);
            const char *hex="0123456789abcdef";
            const char *p=c>0?strchr(hex,c):nullptr;
            if(!p)return false;
            row[s]=row[s]*16+(unsigned)(p-hex);
        }
        if(fgetc(file)!='\n'||!atom_closed(m,row,0)||atom_closed(m,row,1))return false;
        row[0]=0;
        if(atom_closed(m,row,0))return false;
    }
    return fgetc(file)==EOF&&!ferror(file);
}
static bool atom_helpers(const char *u){
    return admit_mir_flow(u)&&admit_places(u)&&ex_replacement_source(u)&&
        cleanup_body(u,"if (sc_is_assign_tok(e->binary.op)) {",
         "ScMirPlace storage=sc_ref_place(lc,e->binary.lhs);"
         "(void)sc_lower_expr(lc,e->binary.rhs,nullptr,false);ScMirPlace lhs_pl={};");
}
/* Any old slot, including a queried prefix slot, is distinct from the
 * insertion index. The appended binding is removed exactly at its scope.
 * Test all Boolean cases for a fixed element of the old array. */
static bool atom_laws(unsigned fault){
    for(unsigned b=0;b<256;b++){
        bool existing=b&1,match=b&2,old=b&4,added=b&8,exit=b&16;
        bool bit=b&32,yes=b&64,no=b&128;
        bool keep=existing||!exit;
        bool stored=existing&&fault!=1?old:added;
        if(existing&&(!keep||stored!=old))return false;
        if(!existing&&keep==exit)return false;
        bool found=match&&!exit?added:old;
        bool reverse=(!match||(exit&&fault!=2))?old:added;
        if(found!=reverse)return false;
        bool successor=bit?yes:no;
        bool selected=(yes&&(bit!=(fault==3)))||(no&&!bit);
        if(successor!=selected)return false;
    }
    return true;
}
