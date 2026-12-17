#include "evidence.h"
#include "translation_input.h"
#include "translation_x86.h"

#include <stdio.h>
#include <string.h>

static bool check_interface(const char *directory, unsigned arguments) {
    char path[EVIDENCE_PATH_CAPACITY], function[64], count[24], word_type[16], extra;
    if (!evidence_path(path, sizeof path, directory, "typed-interface.txt")) return false;
    FILE *file = fopen(path, "r");
    if (file == nullptr) return false;
    uint64_t n;
    const bool valid = fscanf(file, "tv-interface-v1 %63s %23s %15s %c", function, count, word_type, &extra) == 3 &&
                       feof(file) && !ferror(file) && strcmp(word_type, "word64") == 0 &&
                       tv_number(count, &n) && n == arguments;
    return fclose(file) == 0 && valid;
}

static int check(const char *before, const char *after, const char *directory, bool machine) {
    TvPair pair;
    const TvStatus decision = tv_lir_pair(before, after, &pair);
    const TvObservation a = pair.before, b = pair.after;
    if (decision == TV_INVALID) {
        if (pair.first == TV_INVALID || pair.second == TV_INVALID) fputs("INVALID translation artifact\n", stderr);
        else fputs("REJECT translation changes observable behavior\n", stderr);
        return decision;
    }
    if (decision == TV_UNSUPPORTED) {
        puts("UNSUPPORTED translation fragment");
        return decision;
    }
    if (directory != nullptr && !check_interface(directory, a.arguments)) {
        fputs("INVALID typed interface for translation\n", stderr);
        return TV_INVALID;
    }
    if (machine) {
        const TvStatus status = tv_x86_image(directory, b.arguments, b.value, b.trapped);
        if (status == TV_UNSUPPORTED) puts("UNSUPPORTED x86-64 instruction fragment");
        else if (status == TV_INVALID) fputs("REJECT x86-64 artifact or observable behavior\n", stderr);
        else printf("PASS linked x86-64 image correspondence for %u symbolic Word64 arguments\n", b.arguments);
        return status;
    }
    printf("PASS translation for all Word64 assignments to %u symbolic arguments (%s)\n",
           a.arguments, a.trapped ? "trap preserved" : "return preserved");
    return TV_VERIFIED;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--x86-self-test") == 0) {
        if (!tv_x86_self_test()) return TV_INVALID;
        puts("PASS x86 model tests: zero flag, branch, trap, unknown opcode and protected caller stack");
        return TV_VERIFIED;
    }
    if (argc == 3) return check(argv[1], argv[2], nullptr, false);
    const bool machine = argc == 6 && strcmp(argv[1], "--machine") == 0;
    if (argc == 6 && (machine || strcmp(argv[1], "--bundle") == 0)) {
        char before[EVIDENCE_PATH_CAPACITY], after[EVIDENCE_PATH_CAPACITY];
        if (!translation_evidence_verify(argv[2], argv[3], argv[4], argv[5]) ||
            !evidence_path(before, sizeof before, argv[2], "before.lir") ||
            !evidence_path(after, sizeof after, argv[2], "after.lir")) {
            fputs("INVALID translation evidence identity\n", stderr);
            return TV_INVALID;
        }
        return check(before, after, argv[2], machine);
    }
    fputs("usage: check_translation BEFORE AFTER | --bundle DIR COMPILER PRODUCER SOURCE_COMMIT\n"
          "       check_translation --machine DIR COMPILER PRODUCER SOURCE_COMMIT\n", stderr);
    return TV_INVALID;
}
