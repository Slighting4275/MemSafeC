#include <stddef.h>
#include <stdint.h>

enum State : int16_t { WAITING = -3, READY = 4 };

struct Node {
    int32_t value;
    const struct Node *_Nullable next;
};

[[sc::tagged_by(tag)]]
struct Payload {
    enum State tag;
    union {
        [[sc::when(READY)]] int32_t word;
        [[sc::when(WAITING)]] uint32_t bits;
    };
};

struct Sample {
    int8_t i8;
    uint8_t u8;
    int16_t i16;
    uint16_t u16;
    int32_t i32;
    uint32_t u32;
    int64_t i64;
    uint64_t u64;
    size_t size;
    bool flag;
    float f32;
    double f64;
    enum State state;
    struct Payload payload;
    int32_t values[3];
    struct Node node;
};

typedef const int32_t[_Slice] View;

int view_length(const View *s);
int inspect(volatile int param, struct Sample record, View input);
