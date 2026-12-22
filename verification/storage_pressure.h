#include "storage_limits.h"
static char sysroot[128];
static bool metric(const char *key,uint64_t *out) {
    char path[256];
    int n=snprintf(path,sizeof path,"%s/%s",sysroot,key);
    if (n<0 || (size_t)n>=sizeof path) return false;
    FILE *f=fopen(path,"r");
    if (!f) return false;
    char tail;
    bool ok=fscanf(f,"%"SCNu64" %c",out,&tail)==1 && feof(f) && !ferror(f);
    return !fclose(f) && ok;
}
static bool identify(int log) {
    FILE *f=popen("/usr/bin/findmnt -rn -o FSTYPE,UUID -T .","r");
    if (!f) return false;
    char type[64],uuid[64];
    int n=fscanf(f,"%63s%63s",type,uuid);
    if (pclose(f) || n<1) return false;
    if (strcmp(type,"btrfs")) return dprintf(log,"allocation=non-btrfs\n")>0;
    if (n!=2 || strlen(uuid)!=36 || strspn(uuid,"0123456789abcdef-")!=36) return false;
    snprintf(sysroot,sizeof sysroot,"/sys/fs/btrfs/%s",uuid);
    return true;
}
static bool device(uint64_t capacity) {
    char path[192];
    snprintf(path,sizeof path,"%s/devices",sysroot);
    DIR *dir=opendir(path);
    if (!dir) return false;
    unsigned found=0;
    errno=0;
    struct dirent *d;
    while ((d=readdir(dir))) {
        if (*d->d_name=='.') continue;
        uint64_t size;
        int n=snprintf(path,sizeof path,"devices/%s/size",d->d_name);
        if (n<0 || (size_t)n>=sizeof path || !metric(path,&size) ||
            ckd_mul(&size,size,512) || size!=capacity) { closedir(dir); return false; }
        found++;
        errno=0;
    }
    int err=errno;
    uint64_t a,b,c;
    return !closedir(dir) && !err && found==1 && metric("devinfo/1/missing",&a) && !a &&
        metric("devinfo/1/replace_target",&b) && !b && metric("devinfo/1/writeable",&c) && c;
}
static bool counters(Pressure *p) {
    char path[192];
    snprintf(path,sizeof path,"%s/devinfo/1/error_stats",sysroot);
    FILE *f=fopen(path,"r");
    if (!f) return false;
    const char *keys[]={"write_errs","read_errs","flush_errs","corruption_errs","generation_errs"};
    bool ok=true;
    for (unsigned i=0;i<5 && ok;i++) {
        char key[64];
        uint64_t v;
        ok=fscanf(f,"%63s %"SCNu64,key,&v)==2 && !strcmp(key,keys[i]) &&
           !ckd_add(&p->errors,p->errors,v);
    }
    char tail;
    ok=ok && fscanf(f," %c",&tail)==EOF && feof(f) && !ferror(f);
    return !fclose(f) && ok;
}
static bool stalls(Pressure *p,int log) {
    struct timespec up;
    if (clock_gettime(CLOCK_MONOTONIC,&up)) return false;
    p->uptime=(uint64_t)up.tv_sec;
    FILE *f=fopen("/proc/pressure/io","r");
    if (!f) return false;
    double a,b,c,d,e;
    bool ok=fscanf(f,"some avg10=%lf avg60=%lf avg300=%lf total=%"SCNu64
        " full avg10=%lf avg60=%lf avg300=%lf total=%"SCNu64,
        &p->recent,&a,&b,&p->io,&c,&d,&e,&p->full)==8;
    char tail;
    ok=ok && a>=0 && a<=100 && b>=0 && b<=100 && c>=0 && c<=p->recent &&
        d>=0 && d<=a && e>=0 && e<=b && fscanf(f," %c",&tail)==EOF && feof(f) && !ferror(f);
    return !fclose(f) && ok && dprintf(log,
        "\npsi uptime=%ju some=%.2f/%.2f/%.2f full=%.2f/%.2f/%.2f us=%ju/%ju\n",
        (uintmax_t)p->uptime,p->recent,a,b,c,d,e,(uintmax_t)p->io,(uintmax_t)p->full)>0;
}
static bool sample(Pressure *p) {
    uint64_t n,m;
    if (!device(p->capacity) || !counters(p) ||
        !metric("features/block_group_tree",&n) || n>1) return false;
    p->feature=true;
    p->tree=n;
    if (!metric("allocation/data/total_bytes",&p->data) ||
        !metric("allocation/data/disk_total",&n) || n!=p->data ||
        !metric("allocation/data/bytes_used",&p->used) ||
        !metric("allocation/metadata/total_bytes",&p->meta) ||
        !metric("allocation/metadata/disk_total",&n) || ckd_mul(&m,p->meta,2) || n!=m ||
        !metric("allocation/metadata/bytes_used",&p->occupied) ||
        !metric("allocation/system/disk_total",&p->system) ||
        !metric("allocation/global_rsv_size",&p->pool) ||
        !metric("allocation/global_rsv_reserved",&p->held)) return false;
    p->charged=p->occupied;
    p->committed=p->used;
    const char *keys[]={"bytes_may_use","bytes_pinned","bytes_reserved","bytes_readonly","bytes_zone_unusable"};
    for (size_t i=0;i<5;i++) {
        char path[96];
        snprintf(path,sizeof path,"allocation/metadata/%s",keys[i]);
        if (!metric(path,&n) || ckd_add(&p->charged,p->charged,n)) return false;
        snprintf(path,sizeof path,"allocation/data/%s",keys[i]);
        if (!metric(path,&n) || ckd_add(&p->committed,p->committed,n)) return false;
    }
    return true;
}
static bool exclusive(int log) {
    char path[192],operation[96];
    snprintf(path,sizeof path,"%s/exclusive_operation",sysroot);
    FILE *f=fopen(path,"r");
    bool known=f && fgets(operation,sizeof operation,f) && strchr(operation, '\n');
    if (f && fclose(f)) known=false;
    return dprintf(log,"exclusive=%s",known?operation:"unknown\n")>0 &&
           known && !strcmp(operation,"none\n");
}
static Pressure previous;
static bool monitor(int log,uint64_t capacity,uint64_t remaining) {
    if (!*sysroot) return true;
    Pressure p={.capacity=capacity};
    p.psi=stalls(&p,log);
    p.measured=sample(&p);
    const char *reason=admission(&p,previous.measured?&previous:nullptr,remaining);
    if (!p.measured || !p.psi) {
        dprintf(log,"allocation=unknown missing required sysfs or PSI information\n");
        return false;
    }
    if (dprintf(log,"allocation=%s slack=%ju data=%ju/%ju metadataDUP=%ju/%ju charged=%ju "
        "globalHeld=%ju/%ju errors=%ju balance=unknown groups=unknown\n",
        reason?reason:"admitted",(uintmax_t)p.unallocated,(uintmax_t)p.used,(uintmax_t)p.data,
        (uintmax_t)p.occupied,(uintmax_t)p.meta,(uintmax_t)p.charged,(uintmax_t)p.held,
        (uintmax_t)p.pool,(uintmax_t)p.errors)<0) return false;
    if (previous.measured && p.io>=previous.io && p.full>=previous.full &&
        dprintf(log,"psi_interval_us=%ju/%ju\n",(uintmax_t)(p.io-previous.io),
                (uintmax_t)(p.full-previous.full))<0) return false;
    if (dprintf(log,"tree=%d data_charged=%ju\n",p.tree,(uintmax_t)p.committed)<0 ||
        !exclusive(log)) return false;
    previous=p;
    return !reason;
}
