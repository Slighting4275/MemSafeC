#ifndef GD31_FRAMES_H
#define GD31_FRAMES_H
/* A residual is a product of point observations, including generation
   tokens for the allocations behind retained interior references.
   Outcome describes the current primitive, never an enclosing rollback. */
enum Operation31 {Read31,Store31,Move31,Drop31,Unknown31};
typedef struct {enum Operation31 op;View31 operand;bool authority;size_t next,size;} Action31;
static enum Error31 apply31(Object31 *o,Action31 a,const View31 *rest,size_t n,
                             const Ref31 *refs,size_t nr){
    if((unsigned)a.op>=Unknown31)return Effect31;
    bool write=a.op!=Read31;
    enum Error31 e=access31(*o,a.operand,write);
    if(e)return e;
    if((e=combine31(*o,rest,n)))return e;
    Ref31 r=a.operand.range;
    for(size_t j=0;j<n;j++){
        Ref31 f=rest[j].range;
        if(a.op==Move31||a.op==Drop31)return Retire31;
        if(!r.bytes||!f.bytes||f.start>=r.start+r.bytes||r.start>=f.start+f.bytes)continue;
        if(write)return Overlap31;
        /* All nonempty proper shares have weight one. A third claim
           at the same position would be invalid even pairwise equal. */
        Cell31 z;
        if(!join31(a.operand.cell,rest[j].cell,&z))return Overlap31;
        for(size_t k=0;k<j;k++){
            Ref31 b=rest[k].range;
            size_t x=r.start>f.start?r.start:f.start;
            if(b.start>x)x=b.start;
            if(x<r.start+r.bytes&&x<f.start+f.bytes&&x<b.start+b.bytes)return Overlap31;
        }
    }
    if(a.op==Move31)return replace31(o,a.operand,a.authority,a.next,a.size,refs,nr);
    if(a.op==Drop31){
        e=release31(*o,a.authority,a.operand,refs,nr);
        if(!e)*o=(Object31){};
        return e;
    }
    if(a.op==Store31){
        size_t end=r.start+r.bytes;
        for(size_t i=0;i<nr;i++)if(refs[i].owner==o->owner){
            Ref31 p=refs[i];
            if(!live31(*o,p)||p.start>o->extent||p.bytes>o->extent-p.start)return Stale31;
            if(p.bytes&&r.bytes&&p.start<end&&r.start<p.start+p.bytes)return Escape31;
        }
        if(end>o->initialized)o->initialized=end;
    }
    return Good31;
}
#endif
