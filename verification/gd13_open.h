/* Extend the GD12 closed decoder with the whole acquisition loop.
 * The invariant at fd is that every lower key is occupied and unchanged.
 * Occupied keys stutter. At the first vacancy no later key is inspected. */
typedef struct {bool wrong_mode, invert, leak, publish;} OpenCode;
static bool decode_open(const char *unit,OpenCode *code) {
    const char *s=strstr(unit,"static inline int32_t sc_open_mode(");
    return s && take(&s,"static inline int32_t sc_open_mode(const char *path, const char *mode) {\n"
        "    for (int32_t fd = 3; fd < 35; ++fd) {\n"
        "        FILE **slot = sc_fd_table_slot(fd);\n"
        "        _Atomic(uint32_t) *state = sc_fd_state_slot(fd);\n"
        "        uint32_t free_state = 0U;\n"
        "        if (slot == nullptr || state == nullptr ||\n"
        "            !__c11_atomic_compare_exchange_strong(state, &free_state, 1U,\n"
        "                                                     memory_order_acq_rel, memory_order_relaxed)) {\n"
        "            continue;\n"
        "        }\n"
        "        FILE *f = fopen(path, mode);\n"
        "        if (f == nullptr) {\n"
        "            __c11_atomic_store(state, 0U, memory_order_release);\n"
        "            return -1;\n"
        "        }\n\n\n\n"
        "        if (mode[0] ")
        && option(&s,"==","!=",&code->wrong_mode)
        && take(&s," 'w' && setvbuf(f, nullptr, 2, 0) ")
        && option(&s,"!=","==",&code->invert)
        && take(&s," 0) {\n")
        && option(&s,"            (void)fclose(f);\n","            ;\n",&code->leak)
        && take(&s,"            __c11_atomic_store(state, 0U, memory_order_release);\n"
            "            return -1;\n        }\n")
        && option(&s,"        *slot = f;\n        __c11_atomic_store(state, 2U, memory_order_release);\n","        ;\n",&code->publish)
        && take(&s,"        return fd;\n    }\n    return -1;\n}\n");
}
static bool acquisition(OpenCode code) {
    for(unsigned key=3;key<=35;key++) for(unsigned j=3;j<35;j++)
    for(unsigned bits=0;bits<16;bits++) {
        bool write=bits&1,opened=bits&2,failed=bits&4,prior=bits&8;
        if((j<key&&!prior)||(j==key&&prior)) continue;
        bool acquired=key<35 && opened;
        bool setup=acquired && (write!=code.wrong_mode);
        bool reject=setup && (failed!=code.invert);
        bool consumed=reject && !code.leak;
        bool returns=acquired && !reject;
        bool installed=returns && !code.publish;
        bool after=prior || (j==key && installed);
        bool success=key<35 && opened && (!write || !failed);
        if(returns!=success || after!=(prior || (j==key && success)) ||
           acquired!=(installed || consumed) || (installed && consumed)) return false;
    }
    return true;
}
