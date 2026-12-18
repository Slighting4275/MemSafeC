int add(int a, int b) { return a+b; }
int sum(int n, int acc) {
    int r = acc;
    if (n<3) { r=sum(n+1,acc+n); } else { r=acc; }
    return r;
}
int step(int x, int n) {
    int i=0;
    while (i<n) {
        int y=i+1;
        defer { x+=y; }
        defer { x=add(x,x); }
        if (i==2) { int y=3; x+=y; } else { x=add(x,y); }
        i+=1;
    }
    return x;
}
int main(void) { return add(step(1,4),sum(0,1)); }
