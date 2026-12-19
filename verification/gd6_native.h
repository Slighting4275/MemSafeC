/* Word tokens outside the range of private addresses and small literals.
 * Only the six explicitly recognized operand forms can inspect a token. */
enum { Base=512, Heap=32768, X=1000000, End,Cut,Stop,Y,Regs=384 };
#define slot(j) (Base+64*(j))
static int native(State s,State expected,unsigned phase,bool repeat){
    W v[Regs]={},saved[Regs]={},mem[Heap+32]={};
    bool defined[Regs]={},carry[Regs]={},mapped=false,entered=false;
    unsigned pc=0;
    bool opt=phase==2;
    const W n=slot(8)+8;
    for(unsigned fuel=0;fuel<100;fuel++){
        check(pc<h.blocks[phase]);
        Block *b=&graph[phase][pc];
        if(pc==3){
            if(entered){
                s.again=true;
                check(!mapped&&mem[n]==s.n&&mem[slot(23)]==s.owner);
                for(unsigned j=0;j<Regs;j++)if(carry[j]){
                    W z=saved[j];
                    if(opt&&j==164)z=Y;
                    if(opt&&j>=170&&j<=172)z=0;
                    check(defined[j]&&v[j]==z);
                }
                if(!opt)check(mem[slot(4)]==Y&&mem[slot(5)]==End&&mem[slot(6)]==Cut&&
                    mem[slot(7)]==Stop&&mem[slot(16)]==n&&mem[slot(21)]==n&&
                    !mem[slot(40)]&&!mem[slot(41)]&&!mem[slot(43)]);
                check(same(s,expected));return 0;
            }
            check(mapped&&mem[Heap+8]==65536&&!mem[Heap]&&mem[slot(8)]==7&&
                mem[n-4]==6&&!mem[n]&&mem[slot(23)]==9);
            check((opt?v[168]:mem[slot(16)])==n&&(opt?v[169]:mem[slot(21)])==n);
            check((opt?v[170]:mem[slot(40)])==Heap&&(opt?v[171]:mem[slot(41)])==16&&
                  (opt?v[172]:mem[slot(43)])==65536);
            if(repeat){
                mem[n]=s.n;mem[slot(23)]=s.owner;mapped=false;
                if(opt)v[170]=v[171]=v[172]=0;
                else mem[slot(40)]=mem[slot(41)]=mem[slot(43)]=0;
            }
            defined[0]=defined[26]=false;
            memcpy(saved,v,sizeof v);memcpy(carry,defined,sizeof carry);
            entered=true;
        }
        if(pc==7){check(mapped);event(&s,'Q');}
        if(pc==(opt?38:18)){check(!mapped);event(&s,'Z');}
        if(pc==(opt?49:29)){check(!mapped);event(&s,'F');}
        for(unsigned j=0;j<b->count;j++){
            Step u=b->row[j];
            check(u.a==UINT32_MAX||(u.a<Regs&&defined[u.a]));
            check(u.b==UINT32_MAX||(u.b<Regs&&defined[u.b]));
            W a=u.a<Regs?v[u.a]:0,t=u.b<Regs?v[u.b]:0,z=0;
            switch(u.op){
            case 1:check(u.k<X||u.k>=UINT64_MAX-65536);z=u.k;break;
            case 2:{
                const unsigned abi[]={7,6,2,1};
                check(u.d<4&&u.k==abi[u.d]);z=X+u.d;break;
            }
            case 3:z=a;break;
            case 4:check(a<=9&&u.width==4);z=a;break;
            case 5:
                if(a==X){check(t==1&&(s.mask&1));z=Y;}
                else{check(a<X&&t<X&&a+t<X);z=a+t;}
                break;
            case 6:check(a>=t&&!(a>=X&&a<=Y)&&t<X);z=a-t;break;
            case 10:case 11:check(a<=9&&t==10);z=u.op==10?a/t:a%t;break;
            case 15:case 16:check(a<X&&t<X);z=u.op==15?a&t:a|t;break;
            case 20:
                if(a==Y){check(t==Stop);z=guard(&s,2);}
                else{check(a<X&&t<X);z=a==t;}
                break;
            case 21:check(a<X&&t<X);z=a!=t;break;
            case 22:check(a<=9&&!t);z=0;break;
            case 26:
                check((a==X&&(t==End||t==Cut))||(a==Y&&t==Cut));
                z=guard(&s,a==Y?3:t==End?0:1);break;
            case 27:check(a==Heap&&t==UINT64_MAX-65536);z=a<=t;break;
            case 28:check(a<X&&t<X);z=a>t;break;
            case 45:check(u.d<Regs&&u.k&&u.k<=64);z=slot(u.d);
                memset(mem+z,0,64*sizeof(W));
                if(u.d==85)mem[z]=2;
                break;
            case 46:case 47:
                check(a>=Base&&a<Heap+32&&(a<Heap||mapped));
                check(u.width==8||u.width==4||u.width==1);
                if(a==slot(85))check(u.width==1);
                if(u.op==46){z=mem[a];if(a==slot(85))check(z==1);break;}
                if(a==Heap+16)check(t==4&&u.width==4);
                if(a==n&&entered){
                    check(u.width==4);
                    if(pc==5){check(t==s.n);event(&s,'P');}
                    else if(pc==7){check(t==4&&mem[Heap+16]==4);event(&s,'W');}
                    else{check(t==3);event(&s,'V');}
                    s.n=t;
                }
                if(a==slot(85))check(t<=1&&mem[a]==(t?0:2));
                if(a==slot(23)&&entered){check(t==5);s.owner=t;event(&s,'R');}
                mem[a]=t;continue;
            case 48:{
                check(u.arg<Regs&&defined[u.arg]);
                W addr=v[u.arg];
                if(!u.k){
                    check(u.extra==u.arg&&addr==slot(87)&&mem[addr]==1&&mem[addr+8]==n);
                    check(mem[slot(85)]==1&&mem[slot(84)+16]==2);
                    mem[n]=s.n=2;event(&s,'T');output(&s,1);
                }else if(u.k==3){check(addr==slot(84)&&mem[addr+16]==2);output(&s,2);}
                else if(u.k==1){check(addr==slot(114)&&mem[addr]==s.owner);output(&s,8);output(&s,s.owner);}
                else{check(u.k==2&&addr==slot(23));output(&s,mem[addr]);}
                continue;
            }
            case 53:check(a>=Base&&a<Heap&&t==1&&u.k==1&&mem[a]>=48&&mem[a]<=57);
                event(&s,mem[a]);continue;
            case 55:check(!mapped&&a==65536);mapped=true;mem[Heap]=mem[Heap+8]=mem[Heap+16]=0;z=Heap;break;
            case 56:check(mapped&&a==Heap&&t==65536);mapped=false;z=0;break;
            default:return __LINE__;
            }
            check(u.d<Regs);v[u.d]=z;defined[u.d]=true;
        }
        if(b->end==3){
            check(b->ret<Regs&&defined[b->ret]&&v[b->ret]==s.n&&mem[n]==s.n&&!mapped);
            s.owner=0;check(same(s,expected));return 0;
        }
        check(b->end==1||(b->end==2&&b->test<Regs&&defined[b->test]));
        pc=b->end==1||v[b->test]?b->yes:b->no;
    }
    return 1;
}
