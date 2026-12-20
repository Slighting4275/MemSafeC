#define J(...) __VA_OPT__(wi ## d) ## ge ## t
int J(x)(void);
int J()(void);
