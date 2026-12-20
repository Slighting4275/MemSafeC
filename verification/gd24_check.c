/* Import the exact GD23 term evaluator, not just its verdict. */
#define main check_component23
#include "gd23_check.c"
#undef main
#include "gd24_subject.h"
#include "gd24_edges.h"
#include "gd24_inventory.h"

static void binary24(const char *path,void *dst,size_t count) {
    FILE *f=fopen(path,"rb");
    if (!f || fread(dst,1,count,f)!=count || fgetc(f)!=EOF || ferror(f)||fclose(f)) exit(4);
}
static void pinned24(const void *data,size_t n,Octet *dst,const char *pin) {
    sc_sha256(data,n,dst);
    char hex[65];
    for (unsigned j=0;j<32;j++) snprintf(hex+2*j,3,"%02x",dst[j]);
    if (strcmp(hex,pin)) exit(2);
}

typedef struct {
    Subject24 src;
    Octet hashes[3][32],history[262],t2[Bytes],edgehash[2][32],residual[Sites];
    Edge24 arms[2];
    Lemma24 lemma[2];
} Context24;

static bool import24(Context24 *c) {
    if (check_component23(2,(char*[]){"gd23_check","build/tests/gd23.cert",nullptr})) return false;
    binary24("build/tests/gd23.cert",c->t2,sizeof c->t2);
    binary24("build/tests/gd22_history.cert",c->history,sizeof c->history);
    size_t n=read_input("build/gd20/units.sha256");
    pinned24(buf,n,c->hashes[0],"ee31bf83da5d74bd8cb99ac0bfebbede071d78c414579fbc0af42c55292dc800");
    pinned24(c->history,sizeof c->history,c->hashes[1],"870ceb40e643e023f5156960cdde046d1a276c6158d2bd73df47c1b45cea4248");
    pinned24(c->t2,Bytes,c->hashes[2],"f941c0b169615e70569a3d839737b1d54ea52935c9ccc3903e70984d9d40000d");
    return history24(&c->src,c->history,sizeof c->history);
}

static bool verify_arm(const Context24 *c,const Edge24 *e,unsigned g,Lemma24 *l) {
    return !memcmp(c->hashes,e->inputs,sizeof e->inputs) && edge24(&c->src,e,g,l) &&
           splice24(e,&l->after);
}
static bool load_arm(Context24 *c,unsigned g) {
    Edge24 *e=c->arms+g;
    binary24(g?"build/tests/gd24_grow.cert":"build/tests/gd24_keep.cert",e,sizeof *e);
    sc_sha256((Octet *)e,sizeof *e,c->edgehash[g]);
    Lemma24 *l=c->lemma+g;
    if (!verify_arm(c,e,g,l)) return false;
    for (size_t j=0;j<sizeof *e;j++) {
        Edge24 bad=*e;
        ((Octet*)&bad)[j]^=255;
        Lemma24 tmp;
        if (verify_arm(c,&bad,g,&tmp)) return false;
    }
    printf("edge\t%u->83\tcells=%u\tterminal-mask=%u\tconditional\trefusals=%zu\n",
           g?80:78,l->domains,l->terminal,sizeof *e);
    return true;
}

#include "gd24_join.h"
#include "gd24_text.h"

static bool qualify24(const Context24 *c,const Join24 *w,bool report) {
    bool component=composition24(c,w) && text24(c,w);
    if (!component || !route24(c,w) || !arguments24(w)) return false;
    if (report) puts("dependencies\tT1->78,80->T2->publication\tT4,publication->text->T6\tT6,T7->T8->T9->T10\tMERGE PRIOR open");
    unsigned residual=0,proved=0;
    for (unsigned i=0;i<Sites;i++) {
        if (w->callers[i]!=c->residual[i]) return false;
        residual|=w->callers[i];
        proved+=!w->callers[i];
    }
    /* Graph closure was reconstructed both from proof22 and contracts.
       Its imported caller/last-use/writer leaves are not discharged by
       the partial path. In particular neither arm is universal yet. */
    unsigned inherited=c->history[260]|c->t2[142];
    unsigned mask=inherited|residual;
    bool complete=proved==Sites && !mask;
    bool composed=complete && w->edges==3;
    if (w->classes[0]!=complete || w->classes[1]!=composed) return false;
    if (report) {
        puts("route\tsc_run_bindgen->sc_preprocess_file\torders=6\tthree literal calls\tlocal");
        puts("consumer\treturn-K or vacancy through realloc, reservation and publication\tframed");
        puts("T6\tsc_pp_text\tgenerated, default, raw, decimal\tcaller origins open");
        printf("GD24\tT2=5\ttext=%u\tlocal-edges=2\tcaller-mask=%u\tsites=%u/%u\t"
               "class6=%u\tclass7=%u\tT9=%u\tT10=%u\n",component?5u:3u,mask,proved,Sites,complete,composed,mask,mask);
    }
    return true;
}

static bool refusals24(const Context24 *c,const Join24 *w) {
    Code24 source=decode_text();
    for (unsigned i=1;i<=source.used;i++) {
        Code24 bad=source; bad.tree[i].op=BadArg;
        if (interpretation24(&bad,w)) return false;
    }
    printf("spelling\t%u deleted expression nodes refused\n",source.used);
    for (size_t i=0;i<sizeof *w;i++) {
        Join24 bad=*w;
        ((Octet*)&bad)[i]^=255;
        if (qualify24(c,&bad,false)) return false;
    }
    /* Both original proofs remain valid. The connector chooses the
       other path's live generation or the other path's capacity. */
    for (unsigned g=0;g<2;g++) {
        const Edge24 *e=c->arms+g;
        Cut24 correct=c->lemma[g].after;
        if (splice24(e,&c->lemma[1-g].after)) return false;
        for (unsigned j=0;j<Variables;j++) {
            Cut24 wrong=correct;
            ++wrong.term[j];
            if (splice24(e,&wrong)) return false;
        }
        Cut24 expired=correct;
        expired.live&=~Live;
        if (splice24(e,&expired)) return false;
        if (frame24(e,OldB,OldB) || frame24(e,OldE,OldE)) return false;
        Join24 drop=*w;
        drop.edges&=~(1u<<g);
        drop.classes[1]=1;
        if (qualify24(c,&drop,false)) return false;
        Join24 promote=*w;
        promote.classes[g]=1;
        if (qualify24(c,&promote,false)) return false;
    }
    for (unsigned j=0;j<Sites;j++) {
        Join24 lost=*w;
        lost.callers[j]=0;
        lost.classes[0]=lost.classes[1]=1;
        if (qualify24(c,&lost,false)) return false;
    }
    puts("negative\tall join octets, crossed proofs, 28 broken substitutions, expiry, "
         "alias, dropped edges, 40 deleted callers, class 6/7 escalation refused");
    return true;
}
#ifndef GD24_DRIVER
#define GD24_DRIVER main
#endif
int GD24_DRIVER(int argc,char **argv) {
    if (argc!=2) return 4;
    Context24 c={};
    if (!import24(&c)) return 1;
    if (!strcmp(argv[1],"keep")) return !load_arm(&c,0);
    if (!strcmp(argv[1],"grow")) return !load_arm(&c,1);
    inventory24(c.residual);
    if (!strcmp(argv[1],"callers")) return ferror(stdout)?4:0;
    if (strcmp(argv[1],"join")) return 4;
    if (!load_arm(&c,0) || !load_arm(&c,1)) return 1;
    read_input("build/gd24/witness.tsv");
    require("witness\tbindgen raw relocated empty generated invalid decimal miss rehash-hit\n");
    Join24 w;
    binary24("build/tests/gd24_join.cert",&w,sizeof w);
    if (!qualify24(&c,&w,false) || !refusals24(&c,&w) || !qualify24(&c,&w,true)) return 1;
    return ferror(stdout)?4:0;
}
