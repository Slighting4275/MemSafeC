unsigned long long tv_mix(unsigned long long x, unsigned long long y) {
    return (x + (7ULL + 9ULL)) * 3ULL - y;
}

unsigned long long tv_wrap(unsigned long long x) {
    return x + (18446744073709551615ULL + 2ULL);
}

unsigned long long tv_local(unsigned long long x) {
    unsigned long long factor = 2ULL + 3ULL;
    return x * factor + (12ULL + 9ULL);
}

unsigned long long tv_constant(void) {
    return 7ULL + 35ULL;
}

unsigned long long tv_array(unsigned long long x) {
    unsigned long long cells[3] = { x, x + (8ULL + 4ULL), x };
    cells[1u] = cells[1u] + (7ULL + 2ULL);
    return cells[1u];
}

unsigned long long tv_convert(unsigned long long x) {
    return x + (unsigned char)(250ULL + 12ULL);
}

unsigned long long tv_nonlinear(unsigned long long x, unsigned long long y) {
    return x * y;
}

unsigned long long tv_branch(unsigned long long x) {
    return x ? 2ULL : 3ULL;
}

int main(void) {
    if (tv_mix(8ULL, 5ULL) != 67ULL || tv_wrap(23ULL) != 24ULL ||
        tv_local(5ULL) != 46ULL || tv_nonlinear(3ULL, 9ULL) != 27ULL) return 1;
    return tv_constant() == 42ULL && tv_array(10ULL) == 31ULL &&
           tv_convert(10ULL) == 16ULL && tv_branch(0ULL) == 3ULL ? 0 : 1;
}
