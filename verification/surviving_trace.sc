[[sc::drop(finish)]] struct Job { int *out; int digit; };
struct Batch {struct Job item;};
static void show(int n){sc_print_i64(n);sc_print(" ");}
static void append(int *p,int digit,int depth){
    if(depth){append(p,digit,depth-1);return;}
    *p=*p*10+digit;
    show(*p);
}
static void finish(struct Job *self){
    if(self->digit) append(self->out,self->digit,2);
    if(self->digit==9)sc_exit(37);
}
static void consume(struct Job a){(void)0;}
static void run(int early){
    int a=1;int b=2;
    {
        struct Job job={&a,3};
        job=(struct Job){&b,4};
        if(early)consume(job);
        defer {a=a*10+5;show(a);}
        defer {append(&a,6,0);}
        {struct Batch batch={{&a,7}};}
    }
    show(a);show(b);
    consume((struct Job){&b,8});
    show(b);
}
int main(int argc,char **argv){
    if(argc>1){
        int a=1;int b=2;
        struct Job later={&a,3};
        struct Job first={&b,9};
        int c=4;defer {append(&c,1,0);}
        return 0;
    }
    run(0);run(1);
    arena A {
        int *p=arena_alloc(A,int);*p=5;
        {struct Job j={p,6};}
        show(*p);
    }
    return 0;
}
