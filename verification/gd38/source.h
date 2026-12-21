/* One arbitrary initialized prefix coordinate (value term 1) or the
 * separate terminating coordinate (term 2 for NUL). Distinct live
 * allocations are renamed injectively. No pointer to tmp survives. */
static Object31 byte_copy(Ref31 dst,bool sentinel) {
    Object31 tmp={4,4,1,0,1,1,Bytes31};
    View31 in={{4,4,0,1},{sentinel ? 2u : 1u,2}};
    check(!apply31(&tmp,(Action31){.op=Store31,.operand=in},nullptr,0,nullptr,0));
    Object31 out={dst.owner,dst.event,1,0,1,1,Bytes31};
    check(!live31(tmp,dst) && !access31(tmp,in,false));
    View31 write={dst,{sentinel ? 2u : in.cell.value,2}};
    check(!apply31(&out,(Action31){.op=Store31,.operand=write},nullptr,0,nullptr,0));
    check(!apply31(&tmp,(Action31){.op=Drop31,.operand=in,.authority=true},nullptr,0,&dst,1));
    check(!tmp.owner && !access31(out,write,false));
    return out;
}
/* span.c:12–139. Counts are natural, not modular. A successful file
 * read returns x bytes out of the requested x+y. Only x bytes may be
 * copied even if the unused tail happens to be zero. */
static Object31 introduction(void) {
    Linear temporary=term("read.capacity",succ(plus(x,y)));
    Linear content=term("registered.capacity",succ(x));
    check(CHAR_BIT==8 && sizeof(size_t)==8 && sizeof(long)==8 &&
          SIZE_MAX-LONG_MAX>=1 && le(content,temporary) && le(succ(x),content));
    /* Base (count,cap)=(0,8). Successor either fits, or count+1==cap.
       Doubling at the last power is refused, before changing any id.
       The old prefix copied by realloc ends strictly before the new slot.
       Two passes count/store exactly 1+#LF entries, or abort on excess. */
    Linear id=term("next.id",succ(x));
    check(le(succ(id),scale(2,id)) && UINT32_MAX<=SIZE_MAX/sizeof(ScSourceFile)
          && UINT32_MAX<=SIZE_MAX/sizeof(uint32_t));
    for (uint32_t cap=8;;) {
        check(cap<UINT32_MAX);
        if (cap>UINT32_MAX/2) break;
        check(cap*2>cap);
        cap*=2;
    }
    /* Project a prior initialized slot onto one preserved typed element.
       The referent is a distinct allocation. A cache hit stores nothing. */
    Object31 table={2,2,2,1,1,1,Bytes31};
    Ref31 bytes={1,1,0,1};
    View31 full={{2,2,0,2},{1,2}};
    check(replace31(&table,full,true,3,4,&bytes,1)==Good31 &&
          table.initialized==1 && !live31(table,full.range));
    Object31 copy=byte_copy(bytes,false);
    check(live31(byte_copy(bytes,true),bytes));
    check(!access31(copy,(View31){bytes,{1,2}},true));
    return copy;
}

/* GD26 supplies start <= end <= F at each emitting successor. Split
 * F=start+width+rest. Query subranges do not replace spelling ranges. */
static Lexer26 lexical(void) {
    Linear f=term("extent",plus(x,plus(y,z)));
    Linear end=term("end",plus(x,y));
    check(le(x,end) && le(end,f) && le(succ(end),succ(f)));
    for (unsigned b=0;b<64;b++) {
        size_t bit=(size_t)1<<b;
        size_t high=(uint32_t)(bit>>32),low=(uint32_t)bit;
        check(!((high<<32)&low) && ((high<<32)|low)==bit);
    }
    Lexer26 w;
    FILE *in=fopen("build/tests/gd26_lexer.cert","rb");
    if (!in || fread(&w,sizeof w,1,in)!=1 || fgetc(in)!=EOF || ferror(in) || fclose(in)) exit(2);
    begin("words");
    /* Each pair names the source of the low/high pieces consumed by
       pp.c:297-298. Offset = start, length = end-start. */
    for (unsigned axis=1;axis<=2;axis++) check(number()==axis && number()==axis);
    literal("\n");
    begin("sites");
    for (unsigned i=0;i<Cases26;i++) {
        Edge26 e=w.path[i];
        check(e.rule==i);
        if (!e.append) { check(e.successor!=3); continue; }
        if (i==Eof26) { check(e.successor==3); continue; }
        check(e.successor==1 && e.minimum>=1);
        unsigned line=number();
        switch (i) {
        case Name26: check(line==415 && e.query==9); break;
        case Integer26: case Overflow26: case Float26: check(line==514); break;
        case Tick26: check(line==532 && e.query==10 && e.offset==1); break;
        case Character26: check(line==554); break;
        case String26: check(line==606 && e.query==11); break;
        case Single26: case Double26: case Triple26:
            /* Punctuation alone leaves the high length at zero. */
            check(line==707 && e.minimum==1+i-Single26 && e.minimum<=3);
            break;
        default: check(false);
        }
    }
    literal("\n");
    return w;
}

/* A point of the initialized spelling region, uniformly renamed to
 * owner/event/value 1. Only one token-independent loan moves down the
 * sequential call chain. Copies carry references, never new tickets. */
typedef struct { Object31 file; View31 retained,reader; } Loan;
static Loan borrow(Object31 file) {
    begin("loan");
    Loan a={file,{{1,1,0,1},{1,0}},{{0,0,0,1},{1,0}}};
    a.reader.range.owner=number();
    a.reader.range.event=number();
    a.retained.cell.share=number();
    a.reader.cell.share=number();
    check(number()==0 && number()==0); /* generated_spelling, hide */
    literal("\n");
    check(!combine31(a.file,(View31[]){a.retained,a.reader},2) &&
          access31(a.file,a.reader,true)==NoWrite31);
    return a;
}
static void restore(Loan a) {
    View31 whole=a.retained;
    check(join31(a.retained.cell,a.reader.cell,&whole.cell) &&
          release31(a.file,true,whole,&a.reader.range,1)==Escape31 &&
          access31(a.file,whole,true)==Good31);
}
