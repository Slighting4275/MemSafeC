/* Closed expression grammar of sc_pp_text, with the source manager and
 * interner accessor bodies checked in the same derivation. Operand
 * terms are distinct even when the underlying C types coincide. */
enum SpellingOp { BadArg, InternerArg, ManagerArg, SymbolArg, FileArg,
                  SliceLen, OffsetArg, ContentArg, NumberArg, OutputArg,
                  IntegerArg, StrCall, LenCall, GetCall, PublishCall, ByteAdd };
typedef struct { enum SpellingOp op; unsigned a,b,c; } Expr24;
typedef struct {
    Expr24 tree[40];
    unsigned used,guard,len,hit,file,raw,ptr,integer,fallback;
} Code24;

static unsigned spelling_expr(Code24 *p) {
    if (++p->used>=40) unsupported();
    unsigned id=p->used;
    Expr24 *t=p->tree+id;
    if (take("(")) {
        /* A complete pair of corresponding high and low words. The
           parentheses around the pointer displacement are required. */
        need("(");
        bool displacement=!take("size_t");
        if(displacement){need("(");need("size_t");}
        need(")");need("token");need("->");need("token");need(".");
        need(displacement?"spelling_offset_hi":"spelling_len_hi");
        need("<<");need("32");need(")");need("|");
        need("token");need("->");need("spelling");need(".");
        need(displacement?"offset":"len");
        if(displacement)need(")");
        t->op=displacement?OffsetArg:SliceLen;
    } else if (take("pp")) {
        need("->");
        if (take("intern")) t->op=InternerArg;
        else { need("srcmgr");t->op=ManagerArg; }
    } else if (take("token")) {
        need("->");
        if (take("generated_spelling")) t->op=SymbolArg;
        else if (take("token")) { need(".");need("int_val");t->op=IntegerArg; }
        else {
            need("spelling");need(".");
            need("file_id");t->op=FileArg;
        }
    } else if (take("file")) {
        need("->");need("content");t->op=ContentArg;
    } else if (take("*")) { need("len");t->op=OutputArg; }
    else if (take("number")) t->op=NumberArg;
    else {
        if (take("sc_intern_str")) t->op=StrCall;
        else if (take("sc_intern_len")) t->op=LenCall;
        else if (take("sc_srcmgr_get")) t->op=GetCall;
        else { need("sc_intern_n"); t->op=PublishCall; }
        need("(");t->a=spelling_expr(p);need(",");t->b=spelling_expr(p);
        if (t->op==PublishCall) {need(",");t->c=spelling_expr(p);}
        need(")");
    }
    if (take("+")) {
        if (++p->used>=40) unsupported();
        unsigned sum=p->used;
        unsigned b=spelling_expr(p);
        p->tree[sum]=(Expr24){ByteAdd,id,b,0};
        return sum;
    }
    return id;
}
static unsigned statement24(Code24 *p,bool store) {
    if (store) { need("*");need("len");need("="); }
    else need("return");
    unsigned value=spelling_expr(p);
    need(";");
    return value;
}
static Code24 decode_text(void) {
    read_input("build/gd20/front/pp.i");
    Code24 p={};
    at=strstr(buf,"static const char *sc_pp_text(");
    if (!at || !(at=strchr(at,'{'))) exit(3);
    need("{");need("if");need("(");p.guard=spelling_expr(&p);
    need("!=");need("SC_SYM_NONE");need(")");need("{");
    p.len=statement24(&p,true);p.hit=statement24(&p,false);need("}");
    need("const");need("ScSourceFile");need("*");need("file");need("=");
    p.file=spelling_expr(&p);need(";");
    need("if");need("(");need("file");need("!=");need("nullptr");need(")");need("{");
    p.raw=statement24(&p,true);p.ptr=statement24(&p,false);need("}");
    need("char");need("number");need("[");need("32");need("]");need(";");
    need("*");need("len");need("=");need("(");need("size_t");need(")");
    need("snprintf");need("(");need("number");need(",");need("sizeof");need("(");
    need("number");need(")");need(",");need("\"%llu\"");need(",");need("(");
    need("unsigned");need("long");need("long");need(")");
    p.integer=spelling_expr(&p);need(")");need(";");
    p.fallback=statement24(&p,false);
    need("}");
    return p;
}

enum SpellingTerm { Invalid24, OwnerI, Manager, GenerationID, FileID, RawSize, Off,
                    Content, Number, Digits, UIntValue, ReturnedID, FileRecord, Missing,
                    PublishedLen, DefaultLen, PublishedPtr, DefaultPtr, SlicePtr, DigitPtr };
typedef struct {
    unsigned symbol,file;
    enum SpellingTerm stored;
    bool selected,formatted,called;
} Memory24;
static enum SpellingTerm eval24(const Code24 *p,Memory24 *m,unsigned j) {
    const Expr24 t=p->tree[j];
    switch (t.op) {
        case InternerArg:return OwnerI;
        case ManagerArg:return Manager;
        case SymbolArg:return GenerationID;
        case FileArg:return FileID;
        case SliceLen:return RawSize;
        case OffsetArg:return Off;
        case ContentArg:return m->selected?Content:Invalid24;
        case NumberArg:return m->formatted?Number:Invalid24;
        case OutputArg:return m->stored;
        case IntegerArg:return UIntValue;
        case BadArg:return Invalid24;
        default:break;
    }
    enum SpellingTerm a=eval24(p,m,t.a);
    enum SpellingTerm b=eval24(p,m,t.b);
    switch (t.op) {
        case GetCall:
            if (a!=Manager || b!=FileID) return Invalid24;
            return m->file==Within24?FileRecord:Missing;
        case LenCall:
            if (a!=OwnerI || b!=GenerationID) return Invalid24;
            return m->symbol==Within24?PublishedLen:DefaultLen;
        case StrCall:
            if (a!=OwnerI) return Invalid24;
            if (b==ReturnedID && m->called) return DigitPtr;
            if (b!=GenerationID) return Invalid24;
            return m->symbol==Within24?PublishedPtr:DefaultPtr;
        case PublishCall:
            if (a!=OwnerI || b!=Number || eval24(p,m,t.c)!=Digits || m->called) return Invalid24;
            m->called=true;
            return ReturnedID;
        case ByteAdd:return a==Content && b==Off ? SlicePtr:Invalid24;
        default:return Invalid24;
    }
}
static bool interpretation24(const Code24 *p,const Join24 *w) {
    unsigned seen=0;
    for (unsigned id=0;id<3;id++) for (unsigned file=0;file<3;file++) {
        Memory24 m={.symbol=id,.file=file};
        if (eval24(p,&m,p->guard)!=GenerationID) return false;
        enum SpellingTerm ret;
        if (id!=Zero24) {
            m.stored=eval24(p,&m,p->len);
            ret=eval24(p,&m,p->hit);
        } else {
            enum SpellingTerm record=eval24(p,&m,p->file);
            if (record==FileRecord) {
                m.selected=true;
                m.stored=eval24(p,&m,p->raw);
                ret=eval24(p,&m,p->ptr);
            } else if (record==Missing) {
                if (eval24(p,&m,p->integer)!=UIntValue) return false;
                m.formatted=true;
                m.stored=Digits;
                ret=eval24(p,&m,p->fallback);
            } else return false;
        }
        const enum SpellingTerm lens[]={DefaultLen,PublishedLen,RawSize,Digits};
        const enum SpellingTerm pointers[]={DefaultPtr,PublishedPtr,SlicePtr,DigitPtr};
        unsigned k=w->spell[id][file][1];
        if (k>3 || m.stored!=lens[k] || ret!=pointers[k] ||
            m.called!=(k==Decimal24) || m.selected!=(k==File24)) return false;
        seen|=1u<<k;
    }
    return seen==15;
}
