[[sc::drop(clean)]] struct Ticket {
    unsigned long long value;
};

void clean(struct Ticket *t) {
    if (t->value & 1) t->value = t->value * 3 + 1;
    else t->value = t->value + 2;
}

unsigned long long control(unsigned long long n) {
    unsigned long long x = 1;
    unsigned long long i = 0;
    while (i < 3) {
        defer { x = x * 2 + 1; }
        ++i;
        if ((n & 1) && i == 1) continue;
        x = x + i;
        if ((n & 2) && i == 2) break;
    }
    do {
        x = x + 3;
        --i;
    } while (i > 0);
    for (unsigned long long j = 0; j < 2; ++j) {
        if ((n & 4) && j == 1) break;
        x = x + j + 1;
    }
    switch (n & 3) {
        case 0: x = x + 4; [[fallthrough]];
        case 1: x = x + 7; break;
        case 2: x = x + 10; break;
        default: x = x + 13; break;
    }
    {
        defer { x = x + 5; }
        if (n & 8) goto finish;
        x = x + 9;
    }
finish:
    return (n & 16) ? x + 2 : x + 1;
}

int main(void) {
    for (unsigned long long n = 0; n < 32; ++n) {
        struct Ticket t = {n};
        sc_print_i64(control(n));
        sc_print("\n");
    }
    return 0;
}
