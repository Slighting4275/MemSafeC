/* Coefficientwise inequalities are sufficient on arbitrary natural
 * valuations. Coordinates here are symbolic, never a fixture index.
 * Five variables and a constant. The largest coefficient computed is
 * below 4096, including a rejected (single digit) proposal. */
typedef struct { int a[6]; } Linear;
static const Linear x={{1}}, y={{0,1}}, z={{0,0,1}}, t={{0,0,0,1}},
    spare={{0,0,0,0,1}}, unit={{0,0,0,0,0,1}};

static Linear plus(Linear a, Linear b) {
    for (unsigned i=0; i<6; i++) a.a[i] += b.a[i];
    return a;
}
static Linear scale(int c, Linear a) {
    for (unsigned i=0; i<6; i++) a.a[i] *= c;
    return a;
}
static Linear succ(Linear a) { return plus(a,unit); }
static bool le(Linear a, Linear b) {
    for (unsigned i=0; i<6; i++) if (a.a[i] > b.a[i]) return false;
    return true;
}
static bool equal(Linear a, Linear b) { return le(a,b) && le(b,a); }
