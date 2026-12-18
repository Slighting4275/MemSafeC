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
