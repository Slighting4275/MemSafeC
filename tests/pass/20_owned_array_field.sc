#include <stdint.h>
#include <stddef.h>

[[sc::drop(tok_drop)]] struct Tok { const uint64_t *_Nullable trace; uint64_t digit; };

/* Keep the trace independent of I/O and the allocator on every native target. */
static void append(const uint64_t *_Nullable address, uint64_t digit) {
    if (address != nullptr) {
        __unsafe {
            uint64_t *trace = (uint64_t *)address;
            *trace = *trace * 10 + digit;
        }
    }
}

static void tok_drop(struct Tok *t) { append(t->trace, t->digit); }

static struct Tok tok(const uint64_t *_Nullable trace, uint64_t digit) {
    return (struct Tok){ .trace = trace, .digit = digit };
}

struct Shelf { struct Tok first; struct Tok slots[2][2]; struct Tok last; };
struct Box { struct Tok items[2]; };

enum Kind : uint8_t { EMPTY = 0, TOKEN = 1, ROW = 2 };
[[sc::tagged_by(tag)]] struct Tagged {
    enum Kind tag;
    union {
        [[sc::when(EMPTY)]] uint64_t empty;
        [[sc::when(TOKEN)]] struct Tok token;
        [[sc::when(ROW)]] struct Tok row[2];
    };
};

static struct Box box(const uint64_t *_Nullable trace, uint64_t first, uint64_t second) {
    return (struct Box){ .items = { tok(trace, first), tok(trace, second) } };
}

static void consume(struct Box b) { (void)b.items[0].digit; }

static void conditional(const uint64_t *_Nullable trace, bool moved, bool replaced) {
    struct Box b = box(trace, 1, 2);
    if (moved) {
        consume(b);
        append(trace, 7);
    }
    if (replaced) {
        b = box(trace, 3, 4);
        append(trace, 8);
    }
}

static struct Tok replacement(const uint64_t *_Nullable trace) {
    append(trace, 9);
    return tok(trace, 3);
}

static size_t index_once(const uint64_t *_Nullable trace) {
    append(trace, 8);
    return 0;
}

int main(void) {
    uint64_t trace = 0;
    const uint64_t *address = &trace;
    {
        struct Shelf shelf = { .first = tok(address, 5),
            .slots = { { tok(address, 1), tok(address, 2) }, { tok(address, 3), tok(address, 4) } },
            .last = tok(address, 6) };
        (void)shelf.slots[1][1].digit;
    }
    if (trace != 643215) return 1;
    trace = 0;
    address = &trace;
    {
        struct Tagged variants[3] = {
            { .tag = TOKEN, .token = tok(address, 1) },
            { .tag = ROW, .row = { tok(address, 2), tok(address, 3) } }
        };
        variants[0] = (struct Tagged){ .tag = TOKEN, .token = tok(address, 4) };
    }
    if (trace != 1324) return 2;
    trace = 0;
    address = &trace;
    {
        struct Tok values[3] = { tok(address, 1), tok(address, 2) };
        values[index_once(address)] = replacement(address);
    }
    if (trace != 98123) return 3;
    trace = 0;
    address = &trace;
    conditional(address, false, false);
    if (trace != 21) return 4;
    trace = 0;
    address = &trace;
    conditional(address, true, false);
    if (trace != 217) return 5;
    trace = 0;
    address = &trace;
    conditional(address, false, true);
    if (trace != 21843) return 6;
    trace = 0;
    address = &trace;
    conditional(address, true, true);
    if (trace != 217843) return 7;
    return 0;
}
