int main(void) {
    int x=4;
    int *p=&x;
    int *c=&*p;
    int y=*c;
    *p=y;
    return *p;
}
