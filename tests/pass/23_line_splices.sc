/* A line that ends in \ goes on in the next one, also inside a token. */
#inc\
lude <stdint.h>
#define JO\
IN(a, b) a##\
b
#define STRING(x) #x
// This comment goes on in the next line, \
so that is not code: return 1;
/\
* So does a comment that starts and ends in two lines. *\
/

static int32_t sum_\
of(int32_t first, int32_t second) {
    ret\
urn first + second;
}

int main(void) {
    int32_t total = sum_of(1\
2, 0\
x1\
0);
    total +\
= JOIN(1\
0, 0);
    if (total != 128) return 1;
    const uint8_t[_Slice] text = "a\
b\\
n\x4\
1";
    if (text.len != 4 || text[0] != 'a' || text[1] != 'b' || text[2] != '\\
n' || text[3] != 'A') return 2;
    const uint8_t[_Slice] name = STRING(sum_\
of);
    if (name.len != 6 || name[4] != 'o') return 3;
    double half = 0.\
5e\
0;
    return half + half == 1.0 ? 0 : 4;
}
