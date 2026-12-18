#ifndef MSC_VERIFICATION_ARENA_LIR_H
#define MSC_VERIFICATION_ARENA_LIR_H

#include "translation_input.h"

#include <stdio.h>
#include <string.h>

/* A versioned projection of the first-fold input and output. The independent
 * reader intentionally has no production LIR definitions or optimizer code. */
enum { AL_VALUES=1024, AL_BLOCKS=256, AL_INSTRUCTIONS=4096 };
#define AL_NONE UINT32_MAX
typedef enum AlOp {
    AL_CONST, AL_COPY, AL_ADD, AL_SUB, AL_AND, AL_OR, AL_SHL, AL_SHR,
    AL_EQ, AL_NE, AL_UGT, AL_ULE,
    AL_SLOT, AL_LOAD, AL_STORE, AL_MAP, AL_UNMAP, AL_TRAP, AL_OP_COUNT
} AlOp;
typedef enum AlTermKind { AL_EMPTY, AL_JUMP, AL_BRANCH, AL_RETURN } AlTermKind;
typedef struct AlInst {
    AlOp op;
    uint32_t dst, a, b;
    uint64_t imm;
    unsigned width, alignment, flags;
    bool dead;
} AlInst;
typedef struct AlTerm {
    AlTermKind kind;
    uint32_t value, yes, no;
    unsigned width;
} AlTerm;
typedef struct AlBlock { size_t start, end; AlTerm term; } AlBlock;
typedef struct AlProgram {
    uint32_t values, blocks;
    size_t count;
    AlInst inst[AL_INSTRUCTIONS];
    AlBlock block[AL_BLOCKS];
} AlProgram;

static const char *const al_names[] = {
    "CONST","COPY","ADD","SUB","AND","OR","SHL","SHR","CMP_EQ","CMP_NE","UCMP_GT","UCMP_LE",
    "ALLOCA","LOAD","STORE","SYSCALL_MMAP","SYSCALL_MUNMAP","TRAP"
};
static_assert(sizeof al_names/sizeof al_names[0]==AL_OP_COUNT);

static unsigned al_arity(AlOp op) {
    switch (op) {
        case AL_CONST: case AL_SLOT: case AL_TRAP: return 0;
        case AL_COPY: case AL_LOAD: case AL_MAP: return 1;
        default: return 2;
    }
}
static bool al_pure(AlOp op) { return op<AL_SLOT; }

static bool al_record(FILE *file, char line[static 256], TvFields *fields) {
    size_t n=0;
    int ch;
    while ((ch=fgetc(file))!='\n') {
        if (ch==EOF || ch<32 || ch>126 || n==255) return false;
        line[n++]=(char)ch;
    }
    line[n]='\0';
    return tv_split_record(line,fields);
}
static bool al_word(TvFields f, unsigned index, uint64_t max, uint64_t *out) {
    return index<f.count && tv_number(f.part[index],out) && *out<=max;
}
static bool al_reg(TvFields f,unsigned index,uint32_t *reg) {
    uint64_t word;
    if (!al_word(f,index,UINT32_MAX,&word)) return false;
    *reg=(uint32_t)word;
    return true;
}
static bool al_small(TvFields f,unsigned index,unsigned max,unsigned *out) {
    uint64_t word;
    if (!al_word(f,index,max,&word)) return false;
    *out=(unsigned)word;
    return true;
}
static AlOp al_opcode(const char *text) {
    for (AlOp op=AL_CONST; op<AL_OP_COUNT; ++op)
        if (strcmp(text,al_names[op])==0) return op;
    return AL_OP_COUNT;
}

static bool al_valid_inst(const AlProgram *p, const AlInst *i) {
    unsigned arity=al_arity(i->op);
    if ((arity>=1 ? i->a>=p->values : i->a!=AL_NONE) ||
        (arity>=2 ? i->b>=p->values : i->b!=AL_NONE)) return false;
    if (i->op==AL_STORE || i->op==AL_TRAP) {
        if (i->dst!=AL_NONE) return false;
    } else if (i->dst>=p->values) return false;
    if (i->op==AL_SLOT)
        return i->imm==8 && ((i->width==0 && i->alignment==0 && i->flags==0) ||
                            (i->width==8 && i->alignment==8 && i->flags==1));
    if (i->op==AL_LOAD || i->op==AL_STORE)
        return i->imm==0 && (i->width==1 || i->width==8) && i->alignment==0 &&
               i->flags<=1 && (i->op!=AL_STORE || i->flags==0);
    return (i->op==AL_CONST || i->imm==0) && i->width==0 && i->alignment==0 &&
           (i->flags==0 || (i->op==AL_COPY && i->flags==4));
}

static TvStatus al_read_inst(FILE *f,AlProgram *p,AlInst *i) {
    char line[256];
    TvFields t;
    if (!al_record(f,line,&t) || t.count!=5) return TV_INVALID;
    i->op=al_opcode(t.part[0]);
    if (i->op==AL_OP_COUNT) return TV_UNSUPPORTED;
    if (!al_reg(t,1,&i->dst) || !al_reg(t,2,&i->a) || !al_reg(t,3,&i->b) ||
        !al_word(t,4,UINT64_MAX,&i->imm)) return TV_INVALID;
    unsigned dead;
    if (!al_record(f,line,&t) || t.count!=5 || strcmp(t.part[0],"META")!=0 ||
        !al_small(t,1,64,&i->width) || !al_small(t,2,64,&i->alignment) ||
        !al_small(t,3,15,&i->flags) || !al_small(t,4,1,&dead)) return TV_INVALID;
    i->dead=dead!=0;
    return al_valid_inst(p,i)?TV_VERIFIED:TV_UNSUPPORTED;
}
static bool al_read_term(FILE *f,const AlProgram *p,AlTerm *t) {
    char line[256];
    TvFields x;
    if (!al_record(f,line,&x) || x.count==0) return false;
    if (strcmp(x.part[0],"NONE")==0) return x.count==1;
    if (strcmp(x.part[0],"JUMP")==0) {
        t->kind=AL_JUMP;
        return x.count==2 && al_reg(x,1,&t->yes) && t->yes<p->blocks;
    }
    if (strcmp(x.part[0],"BRANCH")==0) {
        t->kind=AL_BRANCH;
        return x.count==4 && al_reg(x,1,&t->value) && t->value<p->values &&
               al_reg(x,2,&t->yes) && al_reg(x,3,&t->no) && t->yes<p->blocks && t->no<p->blocks;
    }
    if (strcmp(x.part[0],"RETURN")==0) {
        t->kind=AL_RETURN;
        return x.count==3 && al_reg(x,1,&t->value) && t->value<p->values &&
               al_small(x,2,8,&t->width) && (t->width==4 || t->width==8);
    }
    return false;
}
static TvStatus al_read(FILE *f,AlProgram *p) {
    char line[256];
    TvFields x;
    if (!al_record(f,line,&x) || x.count!=3 || strcmp(x.part[0],"arena-lir-v1")!=0 ||
        !al_reg(x,1,&p->values) || !al_reg(x,2,&p->blocks) || !p->values || !p->blocks)
        return TV_INVALID;
    if (p->values>AL_VALUES || p->blocks>AL_BLOCKS) return TV_UNSUPPORTED;
    for (uint32_t b=0;b<p->blocks;++b) {
        uint64_t count;
        if (!al_record(f,line,&x) || x.count!=2 || strcmp(x.part[0],"BLOCK")!=0 ||
            !al_word(x,1,UINT64_MAX,&count)) return TV_INVALID;
        if (count>AL_INSTRUCTIONS-p->count) return TV_UNSUPPORTED;
        AlBlock *block=&p->block[b];
        block->start=p->count;
        for (uint64_t k=0;k<count;++k) {
            TvStatus status=al_read_inst(f,p,&p->inst[p->count++]);
            if (status!=TV_VERIFIED) return status;
        }
        block->end=p->count;
        if (!al_read_term(f,p,&block->term)) return TV_INVALID;
    }
    return fgetc(f)==EOF && !ferror(f)?TV_VERIFIED:TV_INVALID;
}

/* Constant transfer for the actual admitted Word64 subset. Shifts are
 * admitted for folding only when their source count is in range. */
static bool al_constant(AlOp op,uint64_t a,uint64_t b,uint64_t *out) {
    switch (op) {
        case AL_ADD: *out=a+b; return true;
        case AL_SUB: *out=a-b; return true;
        case AL_AND: *out=a&b; return true;
        case AL_OR: *out=a|b; return true;
        case AL_SHL: if (b>=64) return false; *out=a<<b; return true;
        case AL_SHR: if (b>=64) return false; *out=a>>b; return true;
        case AL_EQ: *out=a==b; return true;
        case AL_NE: *out=a!=b; return true;
        case AL_UGT: *out=a>b; return true;
        case AL_ULE: *out=a<=b; return true;
        default: return false;
    }
}

#endif
