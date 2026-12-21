/* Record numbers count certificate lines, independently of C line numbers.
 * An inference over several restrictions is judged at the completing row. */
static bool explain;
static unsigned record=1;

[[noreturn]] static void reject(unsigned row, const char *rule,
                               const char *file, int line, const char *predicate) {
    if (!explain) fail_at(file,line,predicate);
    fprintf(stderr,"reject\t%u\t%s\n",row,rule);
    exit(1);
}

#define AT_RULE(row,rule,check) do { \
    if (!(check)) reject(row,rule,__FILE__,__LINE__,#check); \
} while (0)
/* Stringify here as well, before expanding embedded macros such as BIT. */
#define RULE(rule,check) do { \
    if (!(check)) reject(record,rule,__FILE__,__LINE__,#check); \
} while (0)
