static Edge edges[16][7];
/* Reconstruct the affine renaming at each end from the ordered events.
 * The input version denotes an arbitrary previous installation. */
static int substitute(const Edge *w,State in,State out){
    check(!w->activation&&!w->iteration&&w->atoms==in.mask);
    check(w->n==in.n&&w->owner==in.owner&&w->path==4+4);
    check(w->parent==1&&w->child==2&&!w->generation&&!w->version);
    unsigned issued=1,alive=1,spent=0,loans=3,region=0,epoch=0,route=0;
    unsigned pair=0,transfer=0;
    for(const char *t=out.word;*t;t++){
        switch(*t){
        case 'Q':check(!region&&!epoch);region=1;route=1;break;
        case 'W':check(region&&loans==3);break;
        case 'T':check(!pair&&loans==3);pair=3;loans|=4;transfer++;break;
        case '1':check(pair==3&&loans==7);pair&=~1u;loans&=~4u;break;
        case '2':check(pair==2&&loans==3);pair=0;break;
        case '8':check(!pair&&alive==1);break;
        case '9':case '5':check(alive&&!(alive&spent));spent|=alive;alive=0;break;
        case 'R':check(!alive&&issued==1&&spent==1);issued|=2;alive=2;break;
        case 'Z':check(region&&!pair&&loans==3);region=0;epoch++;break;
        case 'E':route=2;break;
        case 'V':check(loans==3);route=3;break;
        case 'P':check(loans==3&&!pair);loans=1;break;
        case 'F':check(loans==1&&!region);loans=0;epoch=2;break;
        default:check(*t=='A'||*t=='B'||*t=='D');
        }
        check(!(spent&alive)&&(spent|alive)==issued);
    }
    check(!pair&&!region&&w->route==route&&w->taken==transfer);
    check(w->retired==(spent&1)+(spent>>1));
    check(w->after_version==(alive?alive-1:2)&&w->after_epoch==epoch&&w->after_loans==loans);
    check(w->after_n==out.n&&w->after_owner==out.owner);
    if(!out.again){check(!alive&&!loans&&epoch==2);return 0;}
    check(epoch==1&&alive&&loans==3&&route>=2);
    /* Closure under a fresh binder. Check that each possible successor
     * valuation has a matching input class without traversing a cycle. */
    check(out.n>=2&&out.n<=4&&(out.owner==9||out.owner==5));
    unsigned next=1+out.n-2+3*(out.owner==5);
    for(unsigned m=0;m<16;m++){
        const Edge *to=&edges[m][next];
        check(to->atoms==m&&to->n==out.n&&to->owner==out.owner&&to->path==w->path);
        check(to->parent==w->parent&&to->child==w->child);
    }
    return 0;
}
/* A distinguished leaf of an arbitrary product. Prefix membership is
 * equality with the selected child AND membership in the remaining path. */
static int leaves(void){
    for(unsigned a=0;a<2;a++)for(unsigned b=0;b<2;b++)
    for(unsigned c=0;c<2;c++)for(unsigned full=0;full<2;full++){
        bool head=a&&b,tail=b&&c;
        check((head&&c)==(a&&tail));
        unsigned src=full,dst=0;
        if(head&&c){dst=src;src=0;}
        check(src+dst==full&&(!dst||!src));
        check(src==(full&&!(a&&b&&c)));
        /* Return the selected leaf or reinstall into the empty source. */
        if(dst){check(!src);src=dst;dst=0;}
        check(src==full&&!dst);
    }
    return 0;
}
