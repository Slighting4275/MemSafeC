int main(void) {
    {
        volatile int phase = 11;
        if (phase != 11) return 1; /* M17C_BEFORE_DECLARATION */
    }
    volatile int later = 47;
    volatile int phase = 29;
    return phase == 29 && later == 47 ? 0 : 2; /* M17C_AFTER_DECLARATION */
}
