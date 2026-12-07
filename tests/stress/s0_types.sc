/*
 * M5d real-world stress suite: shared types. The driver merges every input
 * into one whole-program unit, so types are declared once, here, and this
 * file is listed first on the command line.
 */
#include <stdint.h>
#include <stddef.h>

/* 48 bytes: passed and returned by value through memory on every ABI. */
struct Particle {
    uint64_t id;
    double x;
    double y;
    double vx;
    double vy;
    int32_t mass;
    uint32_t hits;
};

/* A wire header packed into bitfields (M5b layout rules). */
struct PacketHdr {
    uint32_t version : 3;
    uint32_t kind : 5;
    uint32_t flags : 8;
    uint32_t length : 16;
    int32_t delta : 12;
    uint32_t seq : 20;
    uint64_t stamp : 40;
    uint64_t check : 24;
};

enum OpKind : uint8_t {
    OP_PUSH_INT = 0,
    OP_PUSH_REAL = 1,
    OP_ADD = 2,
    OP_MUL = 3,
    OP_NEG = 4,
    OP_TO_REAL = 5,
};

enum ValKind : uint8_t {
    VK_INT = 0,
    VK_REAL = 1,
};

[[sc::tagged_by(tag)]]
struct Value {
    enum ValKind tag;
    union {
        [[sc::when(VK_INT)]] int64_t i;
        [[sc::when(VK_REAL)]] double r;
    };
};

/* 24 bytes: one VM instruction. */
struct Insn {
    enum OpKind op;
    int64_t imm;
    double rimm;
};

struct TreeNode {
    uint64_t key;
    uint64_t weight;
    struct TreeNode *_Nullable left;
    struct TreeNode *_Nullable right;
};
