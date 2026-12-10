// EXPECT: SC0237
#include <stdint.h>

struct pair { int64_t *_Owned a; };

static void sink(int64_t *_Owned p) { (void)p; }

int64_t read_after_take(struct pair s) {
    sink(_Take(s.a));
    return *s.a;
}

int main(void) { return 0; }
