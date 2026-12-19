int climb(uint64_t x, uint64_t y) { while (x < y) { x = x + 1; } return 17; }
int mix(int32_t x, int64_t y) { if (x < y) { return 17; } else { return 29; } }
int main(void) { return climb(1,4); }
