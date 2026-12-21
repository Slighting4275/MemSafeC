#ifndef GD34_RETAIN_H
#define GD34_RETAIN_H
#include "gd31/resource.h"
#include "gd31/frames.h"
#include <stdlib.h>
/* Edges are interior capabilities, never disposal rights. Owner 0 denotes
   the surviving environment. Reachability conservatively follows all
   initialized edges of a reached object, even through a narrow slice. */
typedef struct { size_t from; Ref31 to; } Edge34;
typedef struct { Edge34 *e; size_t n,capacity; } Graph34;
static void edge34(Graph34 *g,size_t from,Ref31 to){
    if(g->n==g->capacity){
        if(g->capacity>SIZE_MAX/2/sizeof *g->e)abort();
        g->capacity=g->capacity?g->capacity*2:16;
        g->e=realloc(g->e,g->capacity*sizeof *g->e);
        if(!g->e)abort();
    }
    g->e[g->n++]=(Edge34){from,to};
}
static bool same34(Ref31 a,Ref31 b){
    return a.owner==b.owner&&a.event==b.event&&a.start==b.start&&a.bytes==b.bytes;
}
/* Worklist closure. A reference only needs processing once. */
static size_t collect34(const Graph34 *g,Ref31 *v){
    size_t n=0;
    for(size_t i=0;i<=n;i++){
        size_t owner=i?v[i-1].owner:0;
        for(size_t j=0;j<g->n;j++)if(g->e[j].from==owner){
            Ref31 r=g->e[j].to;
            size_t k=0;
            while(k<n&&!same34(v[k],r))k++;
            if(k==n)v[n++]=r;
        }
    }
    return n;
}
/* Independent least fixed point by repeated edge relaxation. No proposed
   entry can establish a root or justify itself through an unreachable cycle. */
static bool covers34(const Graph34 *g,const Ref31 *v,size_t n){
    bool *seen=calloc(g->n+1,sizeof *seen);
    if(!seen)abort();
    bool change;
    do{
        change=false;
        for(size_t j=g->n;j--;){
            Edge34 e=g->e[j];
            if(seen[j])continue;
            bool live=!e.from;
            for(size_t i=0;!live&&i<g->n;i++)
                live=seen[i]&&g->e[i].to.owner==e.from;
            if(live){seen[j]=true;change=true;}
        }
    }while(change);
    bool ok=true;
    for(size_t i=0;i<g->n;i++)if(seen[i]){
        size_t j=0;
        while(j<n&&!same34(g->e[i].to,v[j]))j++;
        if(j==n)ok=false;
    }
    for(size_t j=0;j<n;j++){
        size_t i=0;
        while(i<g->n&&(!seen[i]||!same34(g->e[i].to,v[j])))i++;
        if(i==g->n)ok=false;
    }
    free(seen);
    return ok;
}
static enum Error31 checked34(Object31 *o,Action31 a,const Graph34 *g,const Ref31 *v,size_t n){
    if(!covers34(g,v,n))return Missing31;
    return apply31(o,a,nullptr,0,v,n);
}
static enum Error31 effect34(Object31 *o,Action31 a,const Graph34 *g){
    Ref31 *v=calloc(g->n+1,sizeof *v);
    if(!v)abort();
    size_t n=collect34(g,v);
    enum Error31 result=checked34(o,a,g,v,n);
    free(v);
    return result;
}
#endif
