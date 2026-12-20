/* Classify every reference to an interner entry point in the AST dumps,
 * including references outside ordinary function bodies. Intervening
 * call sites and alias effects are a separate obligation. */
typedef struct {
    char unit[256],caller[160],file[160],function[48];
    unsigned row,category;
    bool seen;
} Reference24;
static Reference24 refs24[256];
static unsigned refcount24;
static unsigned category24(const char *name) {
    if (!strcmp(name,"sc_intern_init")) return 1;
    if (!strcmp(name,"sc_intern") || !strcmp(name,"sc_intern_n")) return 2;
    if (!strcmp(name,"sc_intern_len") || !strcmp(name,"sc_intern_str")) return 3;
    if (!strcmp(name,"sc_intern_destroy")) return 4;
    return 0;
}
static unsigned effects24(void) {
    FILE *f=fopen("build/gd20/effects.tsv","r");
    if (!f) exit(4);
    unsigned stores=0, pairs=0, count[5]={};
    char line[16384];
    while (fgets(line,sizeof line,f)) {
        if (!strchr(line,'\n')) exit(3);
        char *v[6];
        for (unsigned i=0;i<6;i++) if (!(v[i]=strtok(i?nullptr:line,"\t"))) exit(3);
        bool call=!strcmp(v[4],"call");
        char name[160]={};
        if (call && sscanf(v[5]," CallExpr %159s",name)!=1) continue;
        if (!strcmp(v[2],"src/common/intern.c") && strcmp(v[4],"control") &&
            (!call || !strcmp(name,"free") || !strcmp(name,"realloc"))) {
            printf("writer\t%s\t%s\t%s\t%s\t%s\tuniversal-open\n",v[0],v[1],v[3],v[4],v[5]);
            ++stores;
        }
        unsigned kind=category24(name);
        if (!kind) continue;
        if (refcount24==256 || strlen(v[0])>=256 || strlen(v[2])>=160 || strlen(v[3])>=160)
            exit(3);
        Reference24 *r=refs24+refcount24;
        strcpy(r->unit,v[0]);strcpy(r->file,v[2]);strcpy(r->caller,v[3]);strcpy(r->function,name);
        r->category=kind;r->row=strtoul(v[1],nullptr,10);
        bool novel=true;
        for (unsigned i=0;i<refcount24;i++)
            if (!strcmp(refs24[i].file,r->file) && !strcmp(refs24[i].caller,r->caller)) novel=false;
        pairs+=novel;
        ++count[kind];++refcount24;
    }
    if (ferror(f)||fclose(f)) exit(4);
    printf("inventory\tinit=%u\tinsert=%u\tobserve=%u\tretire=%u\tpairs=%u\twriters=%u\n",
           count[1],count[2],count[3],count[4],pairs,stores);
    if (count[1]!=3 || count[2]!=Sites || count[3]!=86 || count[4]!=3 || pairs!=68 || stores!=52)
        exit(2);
    return count[2];
}

static unsigned ast24(const char *name) {
    FILE *f=fopen(name,"r");
    if (!f) exit(4);
    char line[16384];
    unsigned row=0, prior=0, call=0, depth=0, escapes=0;
    while (fgets(line,sizeof line,f)) {
        if (!strchr(line,'\n')) exit(3);
        ++row;
        unsigned d=strspn(line," |-`");
        const char *p=line+d;
        if (!strncmp(p,"CallExpr ",9)) { call=row;depth=d; }
        if (!strncmp(p,"ImplicitCastExpr ",17) && strstr(p,"<FunctionToPointerDecay>"))
            prior=row;
        if (strncmp(p,"DeclRefExpr ",12) || !strstr(p," Function ")) continue;
        const char *start=strchr(strstr(p," Function "),'\'');
        char sym[160];
        if (!start || sscanf(start,"'%159[^']'",sym)!=1 || !category24(sym)) continue;
        bool direct=prior==row-1 && call==row-2 && d==depth+4;
        Reference24 *r=nullptr;
        if (direct) for (unsigned j=0;j<refcount24;j++)
            if (!strcmp(name,refs24[j].unit) && call==refs24[j].row &&
                !strcmp(sym,refs24[j].function)) r=refs24+j;
        if (!r || r->seen) {
            printf("unmatched-reference\t%s\t%u\t%s\n",name,row,sym);
            ++escapes;
        } else r->seen=true;
    }
    if (ferror(f)||fclose(f)) exit(4);
    return escapes;
}

static void inventory24(Octet *open) {
    unsigned needed=effects24(), found=0, units=0, escapes=0, literals=0;
    FILE *f=fopen("build/gd20/units.sha256","r");
    if (!f) exit(4);
    char name[264],hex[65];
    while (fscanf(f,"%64s %255s",hex,name)==2) {
        size_t len=read_input(name);
        unsigned char digest[32];
        sc_sha256((unsigned char *)buf,len,digest);
        for (unsigned j=0;j<32;j++) {
            char h[3];
            snprintf(h,sizeof h,"%02x",digest[j]);
            if (strncmp(hex+2*j,h,2)) exit(2);
        }
        ++units;
        strcpy(name+strlen(name)-1,"ast");
        escapes+=ast24(name);
        Reference24 *local[Sites];
        unsigned slots=0, pos=0;
        for (unsigned j=0;j<refcount24;j++) {
            Reference24 *r=refs24+j;
            if (strcmp(name,r->unit)) continue;
            if (!r->seen) exit(2);
            if (r->category==2) {
                if (slots==Sites) exit(2);
                local[slots++]=r;
            } else printf("operation\t%s\t%u\t%s\t%s\n",name,r->row,r->caller,r->function);
        }
        unsigned line=1;
        for (const char *t=buf;*t;t++) {
            if (*t=='\n') ++line;
            if (strncmp(t,"sc_intern(",10) && strncmp(t,"sc_intern_n(",12)) continue;
            const char *args=strchr(t,'(')+1;
            if (!strncmp(args,"ScInterner *",12)) continue;
            const char *comma=strchr(args,','),*end=strchr(t,'\n');
            if (pos>=slots || !comma || !end || comma>=end || found>=needed) exit(2);
            Reference24 *r=local[pos++];
            if (strlen(r->function)!=(size_t)(args-1-t) ||
                strncmp(t,r->function,strlen(r->function))) exit(2);
            const char *arg=comma+1;
            while (*arg==' ') ++arg;
            size_t n=0;
            if (*arg=='"') {
                n=strspn(arg+1,"_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
                if (!n || arg[1+n]!='"' || arg[2+n]!=')' || strcmp(r->function,"sc_intern"))
                    exit(3);
                ++literals;
            }
            /* A literal supplies a static, readable, terminated and
               disjoint key. External writes and owner lifetime persist. */
            open[found++]=n?5:7;
            printf("caller\t%u\t%s\t%u\t%u\t%s\t%zu\t%u\t%.*s\n",found,
                   name,r->row,line,r->caller,n,open[found-1],(int)(end-t),t);
        }
        if (pos!=slots) exit(2);
    }
    if (!feof(f)||ferror(f)||fclose(f)) exit(4);
    printf("references\tunits=%u\tdirect=%u\tother=%u\tliterals=%u\tindirect histories open\n",
           units,refcount24,escapes,literals);
    if (units!=55 || found!=needed || escapes || literals!=16) exit(2);
}
