/* Explicit two's-complement residues. Only the promoted 32-bit domain
 * reaches arithmetic. Narrow casts use truncation and sign extension. */
typedef enum { EX_OK, EX_UNSUPPORTED, EX_INVALID, EX_LIMIT, EX_TRAP } ExStatus;
static bool ex_scalar(const ScType *t){
    if(!t||t->kind!=SC_TY_PRIM)return false;
    switch(t->prim){
    case SC_PRIM_BOOL:case SC_PRIM_I8:case SC_PRIM_U8:case SC_PRIM_I16:
    case SC_PRIM_U16:case SC_PRIM_I32:case SC_PRIM_U32:return true;
    default:return false;
    }
}
static uint32_t ex_cast(uint32_t x,ScPrimKind p){
    if(p==SC_PRIM_BOOL)return !!x;
    unsigned bits=p==SC_PRIM_I8||p==SC_PRIM_U8?8:p==SC_PRIM_I16||p==SC_PRIM_U16?16:32;
    if(bits==32)return x;
    uint32_t mask=(1u<<bits)-1;
    x&=mask;
    if((p==SC_PRIM_I8||p==SC_PRIM_I16)&&(x>>(bits-1)))x|=~mask;
    return x;
}
static int64_t ex_integer(uint32_t x,bool u){
    return u||x<=INT32_MAX?(int64_t)x:(int64_t)x-INT64_C(4294967296);
}
static ExStatus ex_op(ScTokKind op,uint32_t a,uint32_t b,bool u,uint32_t *out){
    int64_t x=ex_integer(a,u),y=ex_integer(b,u);
    switch(op){
    case SC_TOK_PLUS:case SC_TOK_PLUS_EQ:*out=a+b;break;
    case SC_TOK_MINUS:case SC_TOK_MINUS_EQ:*out=a-b;break;
    case SC_TOK_STAR:case SC_TOK_STAR_EQ:*out=a*b;break;
    case SC_TOK_SLASH:case SC_TOK_SLASH_EQ:
    case SC_TOK_PERCENT:case SC_TOK_PERCENT_EQ:
        if(!b||(!u&&x==INT32_MIN&&y==-1))return EX_TRAP;
        *out=(uint32_t)(op==SC_TOK_SLASH||op==SC_TOK_SLASH_EQ?x/y:x%y);break;
    case SC_TOK_LSHIFT:case SC_TOK_LSHIFT_EQ:
        if(b>=32)return EX_TRAP;
        *out=a<<b;break;
    case SC_TOK_RSHIFT:case SC_TOK_RSHIFT_EQ:
        if(b>=32)return EX_TRAP;
        *out=x<0?~((~a)>>b):a>>b;break;
    case SC_TOK_AMP:case SC_TOK_AMP_EQ:*out=a&b;break;
    case SC_TOK_PIPE:case SC_TOK_PIPE_EQ:*out=a|b;break;
    case SC_TOK_CARET:case SC_TOK_CARET_EQ:*out=a^b;break;
    case SC_TOK_LT:*out=x<y;break;
    case SC_TOK_LT_EQ:*out=x<=y;break;
    case SC_TOK_GT:*out=x>y;break;
    case SC_TOK_GT_EQ:*out=x>=y;break;
    case SC_TOK_EQEQ:*out=x==y;break;
    case SC_TOK_BANG_EQ:*out=x!=y;break;
    default:return EX_UNSUPPORTED;
    }
    return EX_OK;
}
static bool ex_compound(ScTokKind op){
    switch(op){
    case SC_TOK_PLUS_EQ:case SC_TOK_MINUS_EQ:case SC_TOK_STAR_EQ:
    case SC_TOK_SLASH_EQ:case SC_TOK_PERCENT_EQ:case SC_TOK_LSHIFT_EQ:
    case SC_TOK_RSHIFT_EQ:case SC_TOK_AMP_EQ:case SC_TOK_PIPE_EQ:
    case SC_TOK_CARET_EQ:return true;
    default:return false;
    }
}
static ExStatus ex_capacity(size_t used,size_t width,size_t *next){
    if(!width||used>=1048576||used>SIZE_MAX/2)return EX_LIMIT;
    *next=used?2*used:16;
    return *next<=SIZE_MAX/width?EX_OK:EX_LIMIT;
}
static void *ex_grow(void *old,size_t *cap,size_t width){
    size_t n;
    REQUIRE(ex_capacity(*cap,width,&n)==EX_OK);
    void *p=realloc(old,n*width);
    REQUIRE(p);
    *cap=n;
    return p;
}
