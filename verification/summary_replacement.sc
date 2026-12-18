struct Box{int *p;};
static int *mix(struct Box *a, struct Box *b,int *p){a->p=p;return b->p;}
int run(void){int x=1;int y=2;struct Box a={&x};struct Box *u=&a;struct Box *v=u;int *p=mix(u,v,&y);x=3;return *p;}
int main(void){return run();}
