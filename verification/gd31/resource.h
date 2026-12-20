#ifndef GD31_RESOURCE_H
#define GD31_RESOURCE_H
#include <stddef.h>
#include <stdint.h>
#include <stdckdint.h>

/* At a fixed allocation coordinate, value is a logical term name.
   The environment interns typed terms including interior references.
   Zero shares denote absence. A separate point at the owner represents
   the right to retire. It never licenses a store. */
typedef struct {unsigned value,share;} Cell31;
static bool join31(Cell31 a,Cell31 b,Cell31 *z){
    if(a.share>2||b.share>2||a.share+b.share>2)return false;
    if(a.share&&b.share&&a.value!=b.value)return false;
    *z=(Cell31){a.share?a.value:b.share?b.value:0,a.share+b.share};
    return true;
}
enum Kind31 {Bytes31,Token31,Bucket31,Entry31,HideNode31,Descriptor31};
typedef struct {
    size_t owner,event,extent,initialized,stride,alignment;
    enum Kind31 kind;
} Object31;
typedef struct {size_t owner,event,start,bytes;} Ref31;
typedef struct {Ref31 range;Cell31 cell;} View31;
enum Error31 {
    Good31,Stale31,Range31,Uninit31,Overlap31,NoWrite31,Retire31,
    Escape31,Effect31,BadFold31,WrongWord31,Path31,Induction31,
    Missing31,Alias31,Permission31,Scope31,Inverse31,Partial31,Cache31
};
static bool live31(Object31 o,Ref31 r){
    return o.owner&&o.event&&o.owner==r.owner&&o.event==r.event;
}
static inline enum Error31 access31(Object31 o,View31 v,bool writing){
    Ref31 r=v.range;
    if(!live31(o,r))return Stale31;
    static const size_t widths[]={1,88,4,24,16,48},alignments[]={1,8,4,8,8,8};
    if((unsigned)o.kind>Descriptor31||o.stride!=widths[o.kind]||
       o.alignment!=alignments[o.kind])return Range31;
    if(!o.stride||!o.alignment||(o.alignment&(o.alignment-1))||
       alignof(max_align_t)%o.alignment||o.stride%o.alignment||
       o.extent%o.stride||o.initialized%o.stride||o.initialized>o.extent||
       r.start%o.stride||r.bytes%o.stride||r.start>o.extent||r.bytes>o.extent-r.start)
        return Range31;
    if(!v.cell.share||v.cell.share>2)return Permission31;
    if(writing&&v.cell.share!=2)return NoWrite31;
    if(r.start>o.initialized||(!writing&&r.bytes>o.initialized-r.start))return Uninit31;
    return Good31;
}
/* Sweep at each start. On each nonempty intersection the latest start
   is contained by all intersecting claims, including equal starts. */
static inline enum Error31 combine31(Object31 o,const View31 *v,size_t count){
    for(size_t j=0;j<count;j++){
        enum Error31 e=access31(o,v[j],false);
        if(e)return e;
    }
    for(size_t j=0;j<count;j++){
        size_t k=v[j].range.start;
        Cell31 z={};
        for(size_t m=0;m<count;m++){
            Ref31 r=v[m].range;
            if(k>=r.start&&k-r.start<r.bytes&&!join31(z,v[m].cell,&z))return Overlap31;
        }
    }
    return Good31;
}
/* The caller transfers full ownership of the backing, including spare
   space. Retained references may be interior and zero-length. */
static inline enum Error31 release31(Object31 o,bool authority,View31 all,
                              const Ref31 *retained,size_t n){
    if(!authority||all.range.start||all.range.bytes!=o.extent||access31(o,all,true))
        return Retire31;
    for(size_t j=0;j<n;j++)if(retained[j].owner==o.owner)return Escape31;
    return Good31;
}
static inline enum Error31 replace31(Object31 *o,View31 all,bool authority,size_t new_event,
                              size_t extent,const Ref31 *refs,size_t n){
    enum Error31 e=release31(*o,authority,all,refs,n);
    if(e)return e;
    /* new_event is the next fresh event in the global allocation history. */
    if(new_event<=o->event)return Stale31;
    if(extent<o->initialized||extent%o->stride)return Range31;
    o->event=new_event;
    o->extent=extent;
    return Good31;
}
#endif
