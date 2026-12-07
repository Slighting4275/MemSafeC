struct Node {
    int val;
};

static int defer_check(void) {
    int acc = 1;
    {
        defer { acc = acc * 10; }
        defer { acc = acc + 2; }
        acc = 3;
    }
    /* LIFO defer order: acc = 3 -> +2 = 5 -> *10 = 50 */
    return acc;
}

int main(void) {
    int sum = 0;
    arena A {
        struct Node *n1 = arena_alloc(A, struct Node);
        struct Node *n2 = arena_alloc(A, struct Node);
        n1->val = 19;
        n2->val = 23;
        sum = n1->val + n2->val;
    }
    if (sum == 42 && defer_check() == 50) {
        return 0;
    }
    return 1;
}
