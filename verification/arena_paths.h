#ifndef MSC_ARENA_PATHS_H
#define MSC_ARENA_PATHS_H

/* Independent client semantics for arena_lifecycle.sc. Execute all six
 * Boolean client observations, including counterfactual early exits. The
 * nominal run must also get the specified bytes without intervention. */
typedef struct PathMemory {
    unsigned char bytes[6][69632];
    uint64_t size[6];
    unsigned maps, pops, seen;
} PathMemory;

static bool path_step(PathMemory *m, const AlInst *i, uint64_t a, uint64_t b,
                      unsigned mask, uint64_t *result) {
    static const unsigned sizes[]={65536,69632,69632,69632,65536};
    static const unsigned releases[]={3,2,1,5,4};
    static const unsigned reads[]={127,136,148,213,222,324};
    static const unsigned values[]={3,7,11,0,0,13};
    static const unsigned objects[]={1,2,3,4,4,4};
    static const unsigned offsets[]={16,16+8199*8,16,16,16+8199*8,24};
    const uint64_t stride=131072;
    if (i->op==AL_CONST) { *result=i->imm; return true; }
    if (i->op==AL_COPY) { *result=a; return true; }
    if (al_pure(i->op)) return al_constant(i->op,a,b,result);
    if (i->op==AL_SLOT) {
        if (i->imm!=8) return false;
        *result=8*(i->dst+1);
        return true;
    }
    if (i->op==AL_MAP) {
        if (m->maps>=5 || a!=sizes[m->maps]) return false;
        m->size[++m->maps]=a;
        *result=m->maps*stride;
        return true;
    }
    uint64_t object=a/stride, off=a%stride;
    if (object>5 || !m->size[object]) return false;
    if (i->op==AL_UNMAP) {
        if (!object || off || b!=m->size[object] || m->pops>=5) return false;
        unsigned expected=m->maps==4 && m->pops==3 ? 4 : releases[m->pops];
        if (object!=expected) return false;
        ++m->pops;
        m->size[object]=0;
        *result=0;
        return true;
    }
    if ((i->width!=1 && i->width!=8) || off+i->width>m->size[object]) return false;
    unsigned char *p=m->bytes[object]+off;
    if (i->op==AL_STORE) {
        for (unsigned j=0;j<i->width;j++) p[j]=(unsigned char)(b>>(8*j));
        return true;
    }
    if (i->op!=AL_LOAD) return false;
    *result=0;
    for (unsigned j=0;j<i->width;j++) *result|=(uint64_t)p[j]<<(8*j);
    for (unsigned k=0;k<6;k++) if (reads[k]==i->dst) {
        if (object!=objects[k] || off!=offsets[k] || *result!=values[k] ||
            i->width!=(k==0?1u:8u) || (m->seen>>k)) return false;
        m->seen|=1u<<k;
        *result^=(mask>>k)&1u;
    }
    return true;
}

static bool client_path(const AlProgram *p, unsigned mask, PathMemory *m) {
    memset(m,0,sizeof *m);
    m->size[0]=8*(AL_VALUES+1);
    uint64_t reg[AL_VALUES]={};
    bool defined[AL_VALUES]={};
    uint32_t b=0;
    for (unsigned fuel=0;fuel<256 && b<p->blocks;fuel++) {
        const AlBlock *block=&p->block[b];
        for (size_t j=block->start;j<block->end;j++) {
            const AlInst *i=&p->inst[j];
            if (i->dead) continue;
            if ((i->a!=AL_NONE && !defined[i->a]) || (i->b!=AL_NONE && !defined[i->b])) return false;
            uint64_t result=0;
            if (!path_step(m,i,i->a==AL_NONE?0:reg[i->a],i->b==AL_NONE?0:reg[i->b],mask,&result)) return false;
            if (i->dst!=AL_NONE) { reg[i->dst]=result; defined[i->dst]=true; }
        }
        AlTerm t=block->term;
        if (t.kind==AL_JUMP) { b=t.yes; continue; }
        if (t.value>=p->values || !defined[t.value]) return false;
        if (t.kind==AL_BRANCH) { b=reg[t.value]?t.yes:t.no; continue; }
        if (t.kind!=AL_RETURN) return false;
        unsigned ret=(mask&7)?1:(mask&24)?2:mask?3:0;
        unsigned seen=0;
        for (unsigned k=0;k<6;k++) {
            seen|=1u<<k;
            if ((mask>>k)&1u) break;
        }
        return reg[t.value]==ret && m->seen==seen && m->pops==m->maps &&
               m->maps==(ret==1?3u:ret==2?4u:5u);
    }
    return false;
}

static bool client_paths(const AlProgram *p) {
    PathMemory *m=malloc(sizeof *m);
    if (!m) return false;
    bool ok=true;
    for (unsigned mask=0;mask<64 && ok;mask++) ok=client_path(p,mask,m);
    free(m);
    return ok;
}
#endif
