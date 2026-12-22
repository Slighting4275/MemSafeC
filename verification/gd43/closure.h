/* In the value projection the only pointer field is hide. Its only
 * constructors are null, the arena cons and propagation of a previous
 * head/tail. The following checks bind the premise about the type graph
 * and the specific direct transfer sites. Other writes require a frame. */
static void fields43(const char *path,const char *name,const char *close,const char *pointer) {
    Blob b=read_file(path);
    char *p=strstr(b.data,name);
    bound43(p!=nullptr);
    char *end=strstr(p,close);
    bound43(end!=nullptr);
    bool found=false;
    while (p<end) {
        if (!strncmp(p,"/*",2)) {
            p=strstr(p+2,"*/");
            bound43(p && p<end);
            p+=2;
        } else {
            if (*p=='*') {
                bound43(pointer && !found && !strncmp(p,pointer,strlen(pointer)));
                found=true;
            }
            p++;
        }
    }
    bound43(found==(pointer!=nullptr));
    free(b.data);
}
static unsigned direct43(void) {
    fields43("src/front/token.h","typedef struct ScToken {","} ScToken;",nullptr);
    fields43("src/common/span.h","typedef struct ScSpan {","} ScSpan;",nullptr);
    fields43("src/front/pp.c","typedef struct ScPpToken {","} ScPpToken;","*hide;");
    fields43("src/front/pp.c","typedef struct ScPpHide {","} ScPpHide;","*next;");
    Blob b=read_file("src/front/pp.c");
    const char *cuts[]={
        "if (tokens->len == tokens->cap)", "tokens->cap > SIZE_MAX / sizeof(ScPpToken) / 2",
        "tokens->data = data;", "tokens->data[tokens->len++] = tok;",
        "ScPpHide *entry = sc_arena_alloc(pp->arena, ScPpHide);",
        "*entry = (ScPpHide){ .name = name, .next = hide };",
        "if (a == b) return a;", "const ScPpHide *result = nullptr;",
        "result = sc_pp_hide(pp, result, a->name);", "a = sc_pp_hide(pp, a, b->name);",
        ".hide = sc_pp_intersect(pp, left.hide, right.hide)",
        "--input->len; /* '(' */", "while (input->len > 0)", "current = input->data[--input->len]",
        "depth == 0 && kind == SC_TOK_RPAREN", "*closing_hide = current.hide;",
        "!m->variadic && m->param_count == 0 && raw->len != 0", "index + 1 < m->param_count",
        "depth == 0 && kind == SC_TOK_COMMA && (!m->variadic || index < m->param_count)",
        "++index;", "!m->variadic && index >= m->param_count", "args[index].start = raw->len;",
        "if (kind == SC_TOK_LPAREN) ++depth;", "if (kind == SC_TOK_RPAREN) --depth;",
        "if (args != nullptr) ++args[index].count;", "sc_pp_push(raw, current);",
        "ScPpToken sub = data[j];", "sc_pp_add_replacement(pp, out, sub)",
        "sc_pp_read_args(pp, macro, input, call, &raw, args, &closing_hide)",
        "sc_pp_intersect(pp, name.hide, closing_hide) : name.hide",
        "hide = sc_pp_hide(pp, hide, macro->name);", "size_t used = 0;", "bool gap = false;",
        "ScPpToken sub = body.data[i];", "gap |= sub.token.has_leading_space;",
        "if (sub.token.kind == SC_TOK_EOF) continue;",
        "used == 0 ? name.token.has_leading_space : gap;",
        "sub.hide = sc_pp_union(pp, hide, sub.hide);","body.data[used++] = sub;",
        "gap = false;", "if (used == 0 && input->len != 0)", "sc_pp_push(input, body.data[i - 1])",
        "free(args[i].expansion.data);","free(args);","free(raw.data);","free(body.data);",
        "ScPpTokens input = {};", "while (input.len > 0 && ok)", "item = input.data[--input.len]",
        "m != nullptr && !sc_pp_hidden(item.hide, m->name)",
        "!m->function_like || (input.len > 0 && input.data[input.len - 1].token.kind == SC_TOK_LPAREN)",
        "sc_pp_expand_macro(pp, m, item, &input)", "sc_pp_push(out, item);","free(input.data);"
    };
    const char *p=b.data;
    for (size_t i=0;i<LENGTH43(cuts);i++) {
        p=strstr(p,cuts[i]);
        bound43(p!=nullptr);
        p+=strlen(cuts[i]);
    }
    free(b.data);
    /* Possible targets are null, arena, carrier, temporary. Base
     * injections and induction on chain length. A newly allocated cons
     * only links into the previous set. Equal-head return, intersection
     * traversal and union may also take zero steps. */
    unsigned heads=take43("head.targets");
    unsigned tails=take43("tail.targets");
    need43((heads&1) && (heads&2) && !(heads&~tails) && !(tails&~heads) &&
           !((heads|tails)&~3u),"pointer-flow");
    return 3u; /* direct historical origin and head class */
}

/* Guaranteed facts. The direct value graph gives ancestry and head
 * class, even when current access to the head isn't proved. Physical
 * facts are capabilities in one heap, never historical bits. */
enum {
    History=1, HeadClass=2, Bytes=4, Meaning=8, Chain=16, Budget=32, Roots=64,
    Cell=128, Flight=256, Fixed=512, Lent=1024, Slice43=2048,
    Payload=History|HeadClass|Bytes|Meaning|Chain|Budget|Roots
};
enum Stage43 { Queue, Air, Building, Sealed, Waiting, Reading, Cleanup, Stages };
typedef struct { unsigned from,to,drop,add; } Step43;
static const Step43 flow43[]={
    {Queue,Queue,0,0},       /* push, pop earlier, 577, refill or grow */
    {Queue,Air,Cell,Flight}, /* actual 425 */
    {Air,Building,Flight,Cell}, /* only committed 445 */
    {Building,Building,0,0}, /* further appends including replacement */
    {Building,Sealed,0,Fixed}, /* accepting close */
    {Sealed,Reading,0,Slice43}, /* 408,520 */
    {Reading,Sealed,Slice43,0}, /* end view, future reads possible */
    {Sealed,Waiting,0,Lent}, /* recursive argument selection */
    {Waiting,Waiting,0,0},  /* arbitrary compatible older prefix */
    {Waiting,Sealed,Lent,0}, /* correct matched successful return */
    {Reading,Waiting,Slice43,Lent}, /* 528 suspends the view as a root */
    {Sealed,Sealed,0,0},    /* cache reuse and service loops */
    {Reading,Reading,0,0},  /* further reads */
    {Building,Cleanup,0,0}, /* rejected close, separator or exhaustion */
    {Sealed,Cleanup,Fixed,0}, /* last use, nonuse or refusal */
    {Waiting,Cleanup,Lent|Fixed,0}, /* failed child after restoration */
    {Reading,Cleanup,Slice43|Fixed,0} /* ordinary or failed substitution */
};
static unsigned required43(unsigned state) {
    unsigned carrier=state==Air?Flight:Cell;
    return Payload|carrier|(state>=Sealed && state!=Cleanup?Fixed:0)|
           (state==Waiting?Lent:0)|(state==Reading?Slice43:0);
}
static unsigned closure43(World43 w) {
    unsigned inv[Stages];
    for (unsigned s=0;s<Stages;s++) inv[s]=take43("invariant");
    unsigned init=Payload|Cell;
    need43(!(inv[Queue]&~init),"entry-inclusion");
    unsigned reached=1u<<Queue;
    for (size_t i=0;i<LENGTH43(flow43);i++) {
        Step43 e=flow43[i];
        unsigned edge=take43("step");
        need43(edge==10*e.from+e.to,"step");
        /* Forward inclusion and backward demand use the SAME edge.
         * Unknown effects may not assume the compatible service rule. */
        unsigned out=(inv[e.from]&~e.drop)|e.add;
        need43(!(inv[e.to]&~out) && !(e.drop&~inv[e.from]),"forward");
        unsigned pre=required43(e.to)&~e.add;
        need43(!(pre&e.drop) && !(pre&~inv[e.from]),"backward");
        if (reached&(1u<<e.from)) reached|=1u<<e.to;
    }
    need43(reached==(1u<<Stages)-1,"nonempty");
    for (unsigned s=0;s<Stages;s++)
        need43(inv[s]==required43(s),"consumer");
    /* Recheck the actual post-service view at both return continuations. */
    unsigned id=take43("resume.id");
    unsigned owner=take43("resume.owner");
    unsigned tag=take43("resume.loan");
    View31 current=w.slot;
    current.range.event=take43("resume.generation");
    current.cell.value=id;
    for (size_t i=0;i<LENGTH43(flow43);i++) {
        Step43 step=flow43[i];
        if (step.from==Waiting)
            need43(tag==w.loan && w.lender!=w.borrower,"resume-tag");
        if (step.to<Building) continue;
        need43(id==w.raw.id && w.raw.parent==w.published.id && owner==w.raw.owner &&
               !access31(w.backing,current,false),"resume-carrier");
        for (size_t j=0;j<LENGTH43(w.after);j++) {
            Lookup43 key=w.after[j];
            need43(recalls43(w.raw,w.before,key),"resume-key");
            if (step.to==Cleanup) {
                Ref31 keep[]={key.reader.range,key.held.range,key.link.range};
                need43(!release31(w.backing,true,current,keep,LENGTH43(keep)),"release-raw");
            }
        }
    }
    /* For a watched raw occurrence, ordinary reads cannot discharge it.
     * All releases are after return to the cleanup branch. Before a
     * successful 445, neither delimiters nor abort create a raw debt. */
    value43("exit.close",428);
    value43("exit.failed",581);
    value43("exit.raw",583);
    value43("still.owed",1);
    value43("last.raw.read",0); /* no access after 583 */
    return inv[Queue]|inv[Waiting]|inv[Reading];
}

/* Evidence is indexed by producer class or direct service occurrence,
 * then by scope. Never fill an unconditional cell with a local theorem.
 * A signature is a set of required facts, not proof of the guarantee. */
typedef struct {
    unsigned required,direct,conditional;
} Leaf43;
typedef struct {
    Leaf43 origin[6],service[240];
} Leaves43;
static unsigned missing43(Leaves43 *leaves,unsigned target,bool conditional) {
    unsigned missing=0;
    for (unsigned i=0;i<246;i++) {
        Leaf43 p=i<6?leaves->origin[i]:leaves->service[i-6];
        unsigned supplied=p.direct|(conditional?p.conditional:0);
        missing|=(target&p.required)&~supplied;
    }
    return missing;
}
/* Check that the demand rule accepts complete evidence and detects
 * one missing origin or one intervening store. These synthetic leaves
 * never enter the subject decision. */
static void discriminator43(void) {
    Leaves43 trial={};
    for (unsigned i=0;i<6;i++) trial.origin[i]=(Leaf43){255,255,0};
    for (unsigned j=0;j<240;j++) trial.service[j]=(Leaf43){2047,2047,0};
    need43(!missing43(&trial,2047,false),"complete");
    trial.origin[1].direct&=~Bytes;
    need43(missing43(&trial,2047,false)==Bytes,"missing-origin");
    trial.origin[1].direct|=Bytes;
    trial.service[239].direct&=~Budget;
    trial.service[239].conditional=Budget;
    need43(missing43(&trial,2047,false)==Budget&&!missing43(&trial,2047,true),"missing-frame");
}
static unsigned effect43(const char *call,const char *effect) {
    if (!strcmp(effect,"replace")||!strcmp(effect,"release")) return Cell|Roots|Budget|Bytes|Chain;
    if (!strcmp(call,"sc_intern_n")) return Meaning|Bytes|Roots;
    if (!strcmp(call,"sc_pp_expand")||!strcmp(call,"sc_pp_expand_arg")) return Lent|Roots|Cell|Budget;
    if (!strcmp(effect,"stop")) return 0; /* no successor */
    if (!strcmp(effect,"read")||!strcmp(effect,"classify")) return Budget|Bytes;
    /* Unknown indirect interference demands the entire external frame.
     * Direct constructor ancestry is historical. */
    return Roots|Budget|Bytes|Meaning|Chain|Cell;
}
static Leaves43 evidence43(unsigned origins,unsigned direct,unsigned conditional) {
    Leaves43 leaves={};
    unsigned demand[Stages]={[Reading]=required43(Reading),[Cleanup]=required43(Cleanup)};
    bool changed;
    do {
        changed=false;
        for (size_t i=0;i<LENGTH43(flow43);i++) {
            Step43 e=flow43[i];
            unsigned before=(demand[e.to]&~e.add)|e.drop;
            unsigned extra=before&~demand[e.from];
            demand[e.from]|=extra;
            changed|=extra!=0;
        }
    } while (changed);
    for (unsigned i=0;i<6;i++) if (origins&(1u<<i))
        leaves.origin[i]=(Leaf43){demand[Queue],direct,conditional};
    Result r=run_command((const char *[]){"build/tests/gd37_check","--services",
                                           "build/gd37/argument.cert",nullptr});
    Blob inventory=read_file("docs/verification/gd42/services.tsv");
    bound43(!r.status && !r.err.size && inventory.size==r.out.size &&
            !memcmp(inventory.data,r.out.data,inventory.size));
    free(inventory.data);
    unsigned total=0;
    char *p=strchr(r.out.data,'\n');
    while (p && p[1]) {
        char *end=strchr(++p,'\n');
        bound43(end && total<LENGTH43(leaves.service));
        *end=0;
        for (unsigned i=0;i<3;i++) {
            p=strchr(p,'\t');
            bound43(p!=nullptr);
            p++;
        }
        char *effect=strchr(p,'\t');
        bound43(effect && effect>p && effect[1] && !strchr(effect+1,'\t'));
        *effect++=0;
        unsigned footprint=effect43(p,effect);
        leaves.service[total++]=(Leaf43){footprint,direct,conditional};
        p=end;
    }
    free_result(r);
    bound43(total==LENGTH43(leaves.service));
    return leaves;
}
static int demand43(Leaves43 *proof,unsigned origins,unsigned target,bool conditional) {
    unsigned missing=missing43(proof,target,conditional);
    if (missing) {
        fprintf(stderr,"GD43 unresolved\t03a\t425 origins %u, outstanding facts %u\n",origins,missing);
        return 86;
    }
    if (conditional) puts("GD43 inductive\tpending word and outstanding reads under compatible steps");
    else if (target==(History|HeadClass)) puts("GD43 direct\tconstructor flow and hide pointer classes");
    else puts("03a\tall raw occurrences through last use");
    return fflush(stdout)||ferror(stdout)?2:0;
}
