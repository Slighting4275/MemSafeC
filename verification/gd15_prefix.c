/* Compose the existing two closed source interpreters at one table key.
 * Colour one arbitrary dynamic acquisition. A second use of that colour
 * is forbidden by occurrence identity, independently of handle reuse. */
#define main gd12_main
#include "gd12_service.c"
#undef main

enum { SLOT=1, LIVE=2, MARKED=4, USED=8, DEAD=16, COUNT=32 };
enum Event { OTHER, OPEN, READ, WRITE, CLOSE, EVENTS };

static bool induction(Program p,OpenCode o){
    bool seen[COUNT]={true},changed;
    do {
        changed=false;
        for(unsigned s=0;s<COUNT;s++)if(seen[s]){
            bool slot=s&SLOT,live=s&LIVE,marked=s&MARKED,used=s&USED,dead=s&DEAD;
            if(slot!=live||(marked&&(!live||!used||dead))||used!=(marked||dead))return false;
            for(unsigned op=OTHER;op<EVENTS;op++)for(unsigned mask=0;mask<64;mask++){
                bool ok=mask&1,write=mask&2,config_error=mask&4,colour=mask&8;
                bool positive=mask&16,err=mask&32;
                if(op==OPEN&&slot)continue; /* target vacancy, all other keys frame */
                bool acquire=op==OPEN&&ok;
                if(colour&&(!acquire||used))continue;
                bool reject=acquire&&(write!=o.wrong_mode)&&(config_error!=o.invert);
                bool install=acquire&&!reject&&!o.publish;
                bool cleanup=reject&&!o.leak;
                bool consumed=op==CLOSE&&live;
                bool fresh=acquire&&!(write&&config_error);
                bool after=install||(slot&&(op!=CLOSE||p.retain));
                bool owns=fresh||(live&&!consumed);
                bool still=(marked&&!consumed)||(colour&&fresh);
                bool retired=dead||(marked&&consumed)||(colour&&!fresh);
                if((unsigned)live+acquire!=(unsigned)after+consumed+cleanup)return false;
                if(op==OPEN&&!fresh&&after)return false;
                if(op==READ||op==WRITE){
                    bool zero_error=op==READ?(p.read_or?!positive||err:!positive&&err)
                                            :(p.write_or?!positive||err:!positive&&err);
                    bool count=slot&&!zero_error&&(op==READ||ok!=p.flush_success);
                    if(count!=(live&&(positive||!err)&&(op==READ||ok)))return false;
                }
                unsigned t=after*SLOT+owns*LIVE+still*MARKED+(used||colour)*USED+retired*DEAD;
                if(!seen[t]){seen[t]=true;changed=true;}
            }
        }
    }while(changed);
    return seen[USED|DEAD|SLOT|LIVE]&&seen[USED|MARKED|SLOT|LIVE]&&seen[USED|DEAD];
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    static char source[1024*1024];
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 4;
    size_t n=fread(source,1,sizeof source,f);
    if(ferror(f)||fclose(f))return 4;
    if(n==sizeof source)return 3;
    Program p;
    OpenCode o;
    if(memchr(source,0,n)||!decode(source,&p)||!decode_open(source,&o))return 2;
    if(!acquisition(o)||!step(p)||!induction(p,o))return 1;
    p.retain=true;
    if(induction(p,o))return 1;
    p.retain=false;
    o.leak=true;
    if(induction(p,o))return 1;
    puts("GD15 stream prefixes preserve ownership and retirement across handle reuse");
    return 0;
}
