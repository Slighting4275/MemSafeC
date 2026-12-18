int recur(int x,int n){
    if(x<n){ x=recur(x+1,n); }
    return x;
}
int shadow(int x,int n){
    defer { x+=n; }
    int z=recur(x,n);
    { int n=z; x+=n; }
    return x;
}
int main(void){sc_print_i64(shadow(1,3));return 0;}
