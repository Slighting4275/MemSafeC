/* Each token has one spelling source. The descriptor is a container,
   never that source. Origin determines the durable owner. The paste
   marker carries no demand. Keep the diagnostic call site separate. */
enum Value28 { Borrow28=1, Builtin28, Pasted28, String28, Empty28 };
enum Constructor28 { BodyCopy, ArgumentCopy, ExpandedCopy, Placemarker,
                      StringRaw, StringOptional, OptionalCopy, PastePair, PasteEither };
typedef struct {enum Value28 value;unsigned owner,role,location;bool space;} Token28;
static unsigned backing28(enum Value28 v){
    if(v==Borrow28)return File28;
    if(v==Builtin28)return Number28;
    return v==Empty28?0:Arena28;
}
/* Cover all legal productions of one output position. A stringized
   result carries a published ID even for empty input. A marker paste
   selects by value before the in-place destination can be written. */
static bool constructors28(const Witness28 *w,unsigned fault){
    unsigned seen=0;
    for(unsigned a=1;a<=5;a++)for(unsigned b=1;b<=5;b++)
    for(unsigned j=0;j<8;j++)for(unsigned op=0;op<=PasteEither;op++){
        bool lead=j&1,prior=j&2,first=j&4;
        Token28 x={a,backing28(a),1,1,prior},y={b,backing28(b),2,2,lead};
        Token28 r=x;
        unsigned v=a,loc=1,id=1;
        bool expected=lead;
        switch(op){
        case BodyCopy:
            if(a>2)continue;
            r.location=loc=3;r.space=lead;break;
        case OptionalCopy:case ArgumentCopy:case ExpandedCopy:
            if(a==Empty28&&op!=OptionalCopy)continue;
            if(first)r.space=lead;
            expected=first?lead:prior;break;
        case Placemarker:
            r=(Token28){Empty28,0,0,3,lead};v=Empty28;id=0;loc=3;break;
        case StringRaw:case StringOptional:
            r=(Token28){String28,Arena28,3,3,lead};v=String28;id=3;loc=3;break;
        case PastePair:
            if(a==Empty28||b==Empty28)continue;
            r=(Token28){Pasted28,w->scan[5],4,3,x.space};
            v=Pasted28;id=4;loc=3;expected=prior;break;
        case PasteEither:
            if(a!=Empty28&&b!=Empty28)continue;
            r=x.value==Empty28?y:x;r.space=x.space;
            if(a==Empty28){v=b;loc=id=2;}
            expected=prior;break;
        }
        if(fault==1&&op==ExpandedCopy)r.owner=Scratch28;
        if(fault==2&&op==PasteEither)r.space=y.space;
        if(fault==3&&op==OptionalCopy)continue;
        if(r.value!=v||r.owner!=backing28(v)||r.role!=id||r.location!=loc||r.space!=expected)return false;
        seen|=1u<<op;
    }
    /* At loop head used<=i. A successful paste consumes the operator
       and right operand and writes used-1. used>0 and i+1<n are
       checked in the grammar. Both orders of reading the operands
       precede entry. Failed paste keeps the old allocation and len. */
    Form paid=F(0,-1,1),right=F(-2,0,-1,1);
    return seen==511&&plus25(F(-2,-1,0,1),paid,right)&&
           plus25(F(2,-1,1),paid,F(2))&&slices(0);
}
/* For an arbitrary stack of nested invocations classify a vector as
   a frozen ancestor, current output, or frame-owned local. Exhaust
   cache and optional paths on the designated principal. Check that
   partial objects do not flow to a successful consumer. */
static bool unwind28(const Witness28 *w,const Proof27 *p,unsigned fault){
    for(unsigned k=0;k<5;k++)for(unsigned bits=0;bits<64;bits++){
        Return27 child=p->path[k];
        bool optional=bits&1,empty=bits&2,add=bits&4,paste=bits&8,valid=bits&16,done=bits&32;
        if(w->append[k]==3){if(child.leave||child.resume)return false;continue;}
        enum { CacheOwner=1,ArgsOwner=2,BodyOwner=4,OptionOwner=8,RawOwner=16,
               ReverseOwner=32,Caller=64,Borrowed=128 };
        unsigned live=CacheOwner|ArgsOwner|BodyOwner|RawOwner|ReverseOwner|Caller|Borrowed;
        unsigned read=0;
        bool ok=child.resume;
        if(ok||fault==1)read|=CacheOwner;
        if((read&CacheOwner)&&w->append[k]!=1)return false;
        if(optional&&ok){
            live|=OptionOwner;
            if(!empty)ok=add&&paste;
            if(ok&&!empty)read|=OptionOwner;
            if(fault!=2)live&=~OptionOwner;
        }
        if(ok)ok=add&&paste;
        if(ok)read|=BodyOwner;
        /* Macro publication precedes disposal. Every caller continuation
           reads the reverse stack only on a true result. */
        live&=~(CacheOwner|ArgsOwner|RawOwner|BodyOwner);
        if(ok)read|=ReverseOwner;
        live&=~ReverseOwner;
        if(fault==3)live&=~Borrowed;
        if(live!=(Borrowed|Caller))return false;
        if(!ok&&(read&ReverseOwner))return false;
        /* No outward write after false expand_line. Source publication
           can itself fail after an arbitrary validated earlier prefix. */
        bool append=ok&&done&&valid&&!empty;
        if(append&&!(read&BodyOwner))return false;
    }
    return true;
}
/* Exits after owner establishment. Distinguish no file, preprocessor
   false, parser false, clean stream, stream error, terminal. A bit
   means a still owned region (empty vector included). No demand for
   cleanup is introduced at the terminal cut. */
static bool exits28(const Witness28 *w,const Route26 *r,unsigned fault){
    unsigned covered=0;
    for(unsigned path=0;path<16;path++){
        bool file=path&1,pp=path&2,parse=path&4,error=path&8;
        unsigned result=!file?1:!pp?2:!parse?3:error?5:4;
        if(w->exits[result-1]!=result)return false;
        bool draft=file&&pp&&parse;
        if(draft!=(result==4||result==5))return false;
        for(unsigned stop=0;stop<=4;stop++){
            if(stop&&((stop>=2&&!file)||(stop>=3&&!pp)||(stop==4&&!draft)))continue;
            if(stop){if(w->exits[5]!=6)return false;covered|=32;continue;}
            unsigned live=127;
            for(unsigned j=0;j<7;j++){
                unsigned region=r->release[j];
                if(fault&&j==3)region=7;
                if(region<1||region>7)return false;
                unsigned bit=1u<<(region-1);
                if(!(live&bit)||(region==7&&live!=bit))return false;
                live^=bit;
            }
            if(live)return false;
            covered|=1u<<(result-1);
        }
    }
    return covered==63;
}
