int sl(int64_t x, int64_t y) { if (x < y) { return 17; } else { return 29; } }
int sle(int64_t x, int64_t y) { if (x <= y) { return 17; } else { return 29; } }
int sg(int64_t x, int64_t y) { if (x > y) { return 17; } else { return 29; } }
int sge(int64_t x, int64_t y) { if (x >= y) { return 17; } else { return 29; } }
int se(int64_t x, int64_t y) { if (x == y) { return 17; } else { return 29; } }
int sn(int64_t x, int64_t y) { if (x != y) { return 17; } else { return 29; } }
int ul(uint64_t x, uint64_t y) { if (x < y) { return 17; } else { return 29; } }
int ule(uint64_t x, uint64_t y) { if (x <= y) { return 17; } else { return 29; } }
int ug(uint64_t x, uint64_t y) { if (x > y) { return 17; } else { return 29; } }
int uge(uint64_t x, uint64_t y) { if (x >= y) { return 17; } else { return 29; } }
int ue(uint64_t x, uint64_t y) { if (x == y) { return 17; } else { return 29; } }
int un(uint64_t x, uint64_t y) { if (x != y) { return 17; } else { return 29; } }
int main(void) { return sl(1,2); }
