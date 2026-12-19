#include "driver/frontend.h"
#include "check/moveck.c"
#include "check/borrowck.c"
#include <stdlib.h>
#include <string.h>

static ScFrontend fe;
static FILE *stream;
static unsigned mask(ScBitSet s) { return s.words ? s.words[0] : 0; }

#include "gd7_format.h"
static Certificate cert={.version=7};
static Observation *record(unsigned block,const ScBorrowState *s) {
    if(cert.count==Capacity) exit(3);
    Observation *r=cert.rows+cert.count++;
    r->block=block;
    for(unsigned j=0;j<Slots;j++) {
        r->sites[j]=mask(s->loans[j]);
        r->invalid[j]=s->invalid[j];
    }
    return r;
}
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *out,ScBorrowState *tmp) {
    if(strcmp(sc_intern_str(&fe.intern,f->name),"collect")) return;
    if(n!=5||f->local_count!=34||f->loan_slots!=4||f->block_count!=Blocks) exit(2);
    for(unsigned i=0;i<n;i++) {
        ScLoan v=loans[i];
        cert.origin[i]=(Origin){v.place.local,v.place.field_depth,
            v.place.field_depth?v.place.fields[0]:0,v.place.has_deref,v.is_mut,
            mask(v.parents),mask(v.ancestors),!!v.arena_region};
    }
    for(unsigned i=0;i<f->block_count;i++) {
        ScMirBlock b=f->blocks[i];
        Observation *r=record(i,in+i);
        r->kind=100+b.term.kind;
        r->src=b.term.target;
        r->dst=b.term.false_target;
        sc_bstate_copy(tmp,in+i,Slots);
        for(unsigned j=0;j<b.stmt_count;j++) {
            ScMirStmt s=b.stmts[j];
            ScMirBlock one={.stmts=&s,.stmt_count=1};
            if(sc_transfer_borrow_block(f,&one,loans,n,maps[i]+j,tmp,nullptr)) exit(1);
            r=record(i,tmp);
            r->offset=s.span.offset;
            r->kind=s.kind;
            r->src=s.src.local;
            r->dst=s.dst.local;
            ScMirPlace p=s.kind==SC_MIR_WRITE_PLACE?s.dst:s.src;
            r->depth=p.field_depth;
            if(p.field_depth) r->first=p.fields[0];
            if(p.field_depth>1) r->last=p.fields[1];
        }
        if(!sc_bstate_equals(tmp,out+i,Slots)) exit(1);
    }
}
int main(int argc,char **argv) {
    ScTargetInfo t;
    if(argc!=3||!sc_target_parse("x86_64-linux-gnu",&t)) return 4;
    ScFrontendSource input={.path=argv[1]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    if(sc_frontend_run(&fe,SC_STAGE_CHECKED)!=SC_STAGE_CHECKED||!cert.count) return 2;
    /* Relative name 3 denotes the fresh issue. The three age classes
       distinguish entry, one shift and two or more shifts. */
    for(unsigned i=0;i<36;i++){
        unsigned phase=i/12,owned=i/3%4,path=i%3;
        unsigned w[]={0,0,phase,owned,path,phase?phase==1?4:8:2,phase?8:4,
            path?2:0,path?3:0,path?1:0,path==2,path?owned:0,
            path?0:owned/2*2,path?0:owned%2,path?1:0,path?1:0};
        memcpy(cert.edge[i],w,sizeof w);
    }
    stream=fopen(argv[2],"wb");
    return !stream||fwrite(&cert,sizeof cert,1,stream)!=1||fclose(stream)?4:0;
}
