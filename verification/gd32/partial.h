#define J(a,...) __VA_OPT__(a ## __VA_ARGS__) ## t
#define D(x) int x(int x);
D(start J(+,x))
