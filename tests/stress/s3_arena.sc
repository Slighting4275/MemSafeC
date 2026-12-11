/* M5d stress: an arena-allocated binary search tree with weighted keys. */
#include <stdint.h>
#include <stddef.h>

static uint64_t tree_walk(const struct TreeNode *_Nullable n, uint64_t depth, uint64_t acc) {
    if (n == nullptr) {
        return acc;
    }
    acc = tree_walk(n->left, depth + 1U, acc);
    acc = acc * 1315423911ULL + n->key * depth + n->weight;
    acc = tree_walk(n->right, depth + 1U, acc);
    return acc;
}

static uint64_t tree_height(const struct TreeNode *_Nullable n) {
    if (n == nullptr) {
        return 0;
    }
    uint64_t l = tree_height(n->left);
    uint64_t r = tree_height(n->right);
    return 1U + (l > r ? l : r);
}

uint64_t stress_arena(uint64_t seed) {
    uint64_t digest = 0;
    arena A {
        struct TreeNode *root = arena_alloc(A, struct TreeNode);
        root->key = 1ULL << 63;
        root->weight = 1;
        uint64_t s = seed;
        uint64_t dups = 0;
        for (int i = 0; i < 3000; ++i) {
            s = s * 6364136223846793005ULL + 1442695040888963407ULL;
            uint64_t key = s ^ (s >> 29);
            struct TreeNode *cur = root;
            bool placed = false;
            while (!placed) {
                if (key == cur->key) {
                    cur->weight += 1U;
                    ++dups;
                    placed = true;
                } else if (key < cur->key) {
                    /* A test of the field does not narrow it; a variable does. */
                    struct TreeNode *_Nullable next = cur->left;
                    if (next == nullptr) {
                        struct TreeNode *nn = arena_alloc(A, struct TreeNode);
                        nn->key = key;
                        nn->weight = (uint64_t)i;
                        cur->left = nn;
                        placed = true;
                    } else {
                        cur = next;
                    }
                } else {
                    /* A test of the field does not narrow it; a variable does. */
                    struct TreeNode *_Nullable next = cur->right;
                    if (next == nullptr) {
                        struct TreeNode *nn = arena_alloc(A, struct TreeNode);
                        nn->key = key;
                        nn->weight = (uint64_t)i;
                        cur->right = nn;
                        placed = true;
                    } else {
                        cur = next;
                    }
                }
            }
        }
        digest = tree_walk(root, 1, 0) ^ (tree_height(root) << 56) ^ dups;
    }
    return digest;
}
