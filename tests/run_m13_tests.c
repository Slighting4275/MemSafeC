#define _POSIX_C_SOURCE 200809L

#include "m13c/harness.h"

#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define ELEMENTS "tests/m13a/differential.sc"
#define REDUCTION_EDGES "tests/m13c/reduction_edges.sc"
#define MATRIX_SOURCE FP_WORK "/matrix.sc"
#define BOUNDARIES FP_WORK "/boundaries"

enum { LENGTHS = 34, OFFSETS = 8, ELEMENT_KERNELS = 12, EDGE_SCENARIOS = 7, REDUCTIONS = 4 };

const char *compiler;
const NativeTarget targets[4] = {
    { "sse2", "--target=x86_64-linux-gnu", "--cpu-features=sse2", false, false },
    { "avx2", "--target=x86_64-linux-gnu", "--cpu-features=avx2", false, true },
    { "neon", "--target=aarch64-linux-gnu", nullptr, true, false },
    { "neon-macho", "--target=aarch64-macos", nullptr, true, false },
};
static const NativeTarget win64 = { "win64", "--target=x86_64-windows-msvc", nullptr, false, false };

[[noreturn]] void fail_at(const char *file, int line, const char *check) {
    fprintf(stderr, "FAIL [M13] %s:%d: %s\n", file, line, check);
    exit(1);
}

static Blob read_stream(FILE *file) {
    REQUIRE(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    REQUIRE(length >= 0 && fseek(file, 0, SEEK_SET) == 0);
    size_t size = (size_t)length;
    char *data = malloc(size + 1);
    REQUIRE(data != nullptr && fread(data, 1, size, file) == size);
    data[size] = '\0';
    return (Blob){ data, size };
}

Blob read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    REQUIRE(file != nullptr);
    Blob blob = read_stream(file);
    REQUIRE(fclose(file) == 0);
    return blob;
}

void write_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr && fputs(text, file) >= 0 && fclose(file) == 0);
}

Result run_command(const char *const argv[]) {
    FILE *out = tmpfile(), *err = tmpfile();
    REQUIRE(out != nullptr && err != nullptr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        if (dup2(fileno(out), STDOUT_FILENO) < 0 || dup2(fileno(err), STDERR_FILENO) < 0) _exit(126);
        fclose(out);
        fclose(err);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    REQUIRE(waited == pid && (WIFEXITED(status) || WIFSIGNALED(status)));
    Result result = { read_stream(out), read_stream(err),
                      WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status) };
    REQUIRE(fclose(out) == 0 && fclose(err) == 0);
    return result;
}

void free_result(Result result) {
    free(result.out.data);
    free(result.err.data);
}

Blob command_output(const char *const argv[]) {
    Result result = run_command(argv);
    if (result.status != 0 || result.err.size != 0) {
        for (size_t i = 0; argv[i] != nullptr; ++i) fprintf(stderr, "%s ", argv[i]);
        fprintf(stderr, "\nexit %d\n%s%s", result.status, result.out.data, result.err.data);
        REQUIRE(false);
    }
    free(result.err.data);
    return result.out;
}

static void checked_command(const char *const argv[]) {
    free(command_output(argv).data);
}

void native_build(const char *output, const char *source, const NativeTarget *target,
                  bool reassociate, bool debug) {
    const char *args[11] = { compiler, "build", "--backend=native", target->target };
    size_t n = 4;
    if (target->cpu != nullptr) args[n++] = target->cpu;
    if (reassociate) args[n++] = FP_OPT_IN;
    if (debug) args[n++] = "-g";
    args[n++] = "-o";
    args[n++] = output;
    args[n] = source;
    checked_command(args);
}

typedef enum Runner { DIRECT, AARCH64, WINE, AVX_EMULATED } Runner;
typedef struct Configuration {
    const char *name;
    const NativeTarget *target;
    Runner runner;
    int trap;
    const char *trap_message;
    unsigned vector_bits;
} Configuration;

static void build_fixture(const Configuration *config, const char *source, const char *output,
                          bool opt_in, bool trap_overflow) {
    if (config->target != nullptr) {
        if (!trap_overflow) {
            native_build(output, source, config->target, opt_in, false);
        } else {
            const char *args[11] = { compiler, "build", "--backend=native", config->target->target };
            size_t n = 4;
            if (config->target->cpu != nullptr) args[n++] = config->target->cpu;
            args[n++] = "--trap-overflow";
            args[n++] = "-o";
            args[n++] = output;
            args[n] = source;
            checked_command(args);
        }
    } else if (strcmp(config->name, "filc") == 0) {
        checked_command((const char *const[]){ compiler, "verify-filc", "-o", output, source,
            trap_overflow ? "--trap-overflow" : nullptr, nullptr });
    } else {
        char c[FP_PATH_SIZE];
        REQUIRE(snprintf(c, sizeof c, "%s.c", output) < (int)sizeof c);
        checked_command((const char *const[]){ compiler, "emit-c", "-o", c, source,
            trap_overflow ? "--trap-overflow" : nullptr, nullptr });
        checked_command((const char *const[]){ "gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra",
             "-Werror", "-Iinclude", "-Istdlib", "-o", output, c, nullptr });
    }
}

static Result run_fixture(Runner runner, const char *binary, const char *arg) {
    const char *args[12] = {};
    size_t n = 0;
    if (runner == AARCH64) {
        args[n++] = "qemu-aarch64";
    } else if (runner == AVX_EMULATED) {
        args[n++] = "qemu-x86_64";
        args[n++] = "-cpu";
        args[n++] = "max";
    } else if (runner == WINE) {
        args[n++] = "env";
        args[n++] = "WINEDEBUG=-all";
        args[n++] = "WINEDLLOVERRIDES=winedbg.exe=d";
        args[n++] = "firejail";
        args[n++] = "--quiet";
        args[n++] = "--deterministic-exit-code";
        args[n++] = "/usr/bin/wine";
    }
    args[n++] = binary;
    args[n] = arg;
    return run_command(args);
}

static bool host_has_avx2(void) {
    FILE *cpuinfo = fopen("/proc/cpuinfo", "r");
    if (cpuinfo == nullptr) return false;
    char *line = nullptr;
    size_t capacity = 0;
    bool seen = false, available = true;
    while (getline(&line, &capacity, cpuinfo) >= 0) {
        if (strncmp(line, "flags", 5) != 0) continue;
        seen = true;
        available &= strstr(line, " avx2 ") != nullptr;
    }
    free(line);
    fclose(cpuinfo);
    return seen && available;
}

static void check_cli(void) {
    const char *reject[][4] = {
        {"build", "--backend=native", FP_OPT_IN, FP_OPT_IN},
        {"build", "--backend=native", FP_OPT_IN "=true"},
        {"build", "--backend=native", FP_OPT_IN "="},
        {"build", FP_OPT_IN},
        {"build", "--backend=filcc", FP_OPT_IN},
        {"check", FP_OPT_IN},
        {"emit-c", FP_OPT_IN},
        {"verify-filc", FP_OPT_IN},
    };
    const char *output = FP_WORK "/rejected";
    REQUIRE(unlink(output) == 0 || errno == ENOENT);
    for (size_t i = 0; i < sizeof reject / sizeof *reject; ++i) {
        const char *args[9] = { compiler };
        size_t n = 1;
        for (size_t j = 0; j < 4 && reject[i][j] != nullptr; ++j) args[n++] = reject[i][j];
        args[n++] = "-o";
        args[n++] = output;
        args[n] = MATRIX_SOURCE;
        Result result = run_command(args);
        REQUIRE(result.status == 2 && strstr(result.err.data, "error[SC0014]") != nullptr);
        REQUIRE(access(output, F_OK) != 0);
        free_result(result);
    }
    Blob help = command_output((const char *const[]){ compiler, "--help", nullptr });
    REQUIRE(strstr(help.data, FP_OPT_IN) != nullptr);
    free(help.data);
    puts("PASS [M13b] help and 8 rejected CLI forms");
}

static const double seeds[] = { -0.0, 1.0, -7.0, 0.25 };
static const double weights[] = { 1.0, -0.0, 0.5, 3.0, -1.0, -0.5, -2.0, 1.25,
                                   0.25, 2.0, 1.5, -1.25, -0.25, 4.0, -3.0, 0.75 };
static const double pattern32[] = { 0x1p24, 1.0, -0x1p24, 1.0, 3.25, -2.5, 0x1p-148, -0.0,
                                    -0.0, -0x1p-148, -11.0, 7.5, -0x1p24, 0.5, 0x1p24, 1.5 };
static const double pattern64[] = { 0x1p53, 1.0, -0x1p53, 1.0, 3.25, -2.5, 0x1p-1073, -0.0,
                                    -0.0, -0x1p-1073, -11.0, 7.5, -0x1p53, 0.5, 0x1p53, 1.5 };

static void emit_values(FILE *file, const char *type, const char *name, unsigned bits,
                        const double *values, size_t n) {
    fprintf(file, "static const %s %s%u[%zu] = {", type, name, bits, n);
    for (size_t i = 0; i < n; ++i) fprintf(file, "%s%#.17g", i == 0 ? "" : ", ", values[i]);
    fputs("};\n", file);
}

static void make_matrix_source(void) {
    FILE *file = fopen(MATRIX_SOURCE, "wb");
    REQUIRE(file != nullptr);
    fputs("#include \"../../tests/m13b/kernels.sc\"\n", file);
    for (unsigned bits = 32; bits <= 64; bits *= 2) {
        const char *type = bits == 32 ? "float" : "double";
        emit_values(file, type, "pattern", bits, bits == 32 ? pattern32 : pattern64, 16);
        emit_values(file, type, "weights", bits, weights, 16);
        emit_values(file, type, "seeds", bits, seeds, 4);
    }
    fputs("#include \"../../tests/m13b/matrix.inc\"\n", file);
    REQUIRE(fclose(file) == 0);
}

static double round_value(double value, unsigned bits) {
    if (bits == 32) {
        volatile float rounded = (float)value;
        return rounded;
    }
    volatile double rounded = value;
    return rounded;
}

static uint64_t reference_word(unsigned bits, unsigned width, size_t n, size_t offset, bool dot) {
    double terms[LENGTHS] = {};
    const double *pattern = bits == 32 ? pattern32 : pattern64;
    double seed = offset == OFFSETS ? -0.0 : seeds[offset & 3];
    size_t right = (offset + 1) & 7;
    for (size_t i = 0; i < n; ++i) {
        double value = offset == OFFSETS ? -0.0 : pattern[(offset + i) & 15];
        double weight = offset == OFFSETS ? 1.0 : weights[((right + i) * 5 + 1) & 15];
        terms[i] = dot ? round_value(value * weight, bits) : value;
    }
    size_t lanes = width / bits;
    size_t full = lanes != 0 ? n - n % lanes : 0;
    if (full != 0) {
        double sums[8] = {};
        sums[0] = seed;
        for (size_t j = 1; j < lanes; ++j) sums[j] = -0.0;
        for (size_t j = 0; j < full; ++j) sums[j % lanes] = round_value(sums[j % lanes] + terms[j], bits);
        if (width == 256) {
            lanes /= 2;
            for (size_t j = 0; j < lanes; ++j) sums[j] = round_value(sums[j] + sums[j + lanes], bits);
        }
        while (lanes > 1) {
            lanes /= 2;
            for (size_t j = 0; j < lanes; ++j) sums[j] = round_value(sums[2 * j] + sums[2 * j + 1], bits);
        }
        seed = sums[0];
    }
    for (size_t j = full; j < n; ++j) seed = round_value(seed + terms[j], bits);
    if (bits == 32) {
        float f = (float)seed;
        uint32_t raw;
        memcpy(&raw, &f, sizeof raw);
        return raw;
    }
    uint64_t raw;
    memcpy(&raw, &seed, sizeof raw);
    return raw;
}

static void verify_numeric_matrix(const char *text, const Configuration *config, unsigned width) {
    for (size_t n = 0; n < LENGTHS; ++n) {
        for (size_t offset = 0; offset <= OFFSETS; ++offset) {
            for (size_t dot = 0; dot < 2; ++dot) {
                for (unsigned bits = 32; bits <= 64; bits *= 2) {
                    char expected[20];
                    snprintf(expected, sizeof expected, "0x%016" PRIx64 " ",
                             reference_word(bits, width, n, offset, dot != 0));
                    if (strncmp(text, expected, 19) != 0) {
                        fprintf(stderr, "%s width=%u length=%zu offset=%zu %s%u: expected %s got %.19s\n",
                                config->name, width, n, offset, dot ? "dot" : "sum", bits, expected, text);
                        REQUIRE(false);
                    }
                    text += 19;
                }
            }
            REQUIRE(*text++ == '\n');
        }
    }
    REQUIRE(*text == '\0');
}

static void check_probe(FILE *log, const Configuration *config, const char *mode, const char *binary,
                        const char *arg, const char *output, int status) {
    Result result = run_fixture(config->runner, binary, arg);
    fprintf(log, "%s\t%s\t%s\t%d\n", config->name, mode, arg == nullptr ? "matrix" : arg, result.status);
    bool stderr_ok = status != 0 && config->trap_message != nullptr
                         ? strstr(result.err.data, config->trap_message) != nullptr : result.err.size == 0;
    if (result.status != status || strcmp(result.out.data, output) != 0 || !stderr_ok) {
        fprintf(stderr, "%s %s %s exit=%d\n%s%s", config->name, mode, arg == nullptr ? "" : arg,
                result.status, result.out.data, result.err.data);
        REQUIRE(false);
    }
    free_result(result);
}

static void check_differential(const Configuration *config, FILE *log) {
    char binary[FP_PATH_SIZE];
    snprintf(binary, sizeof binary, FP_WORK "/element-%s.exe", config->name);
    build_fixture(config, ELEMENTS, binary, false, false);
    check_probe(log, config, "elementwise", binary, nullptr, "matrix and overlap passed\n", 0);
    check_probe(log, config, "elementwise", binary, "v", "entered\ndone\n", 0);
    check_probe(log, config, "elementwise", binary, "r", "entered\n", config->trap);
    check_probe(log, config, "elementwise", binary, "w", "entered\n", config->trap);
    printf("PASS [M13c] %s: %u bit-exact elementwise cases, 32 overlaps, 2 adjacent controls, "
           "2 rounding probes, 1 bounds control and 2 bounds traps\n",
           config->name, LENGTHS * OFFSETS * ELEMENT_KERNELS);
    for (unsigned width = 0;; width = config->vector_bits) {
        const char *mode = width == 0 ? "strict" : "reassociate";
        snprintf(binary, sizeof binary, FP_WORK "/matrix-%s-%s.exe", config->name, mode);
        build_fixture(config, MATRIX_SOURCE, binary, width != 0, false);
        Result result = run_fixture(config->runner, binary, nullptr);
        REQUIRE(result.status == 0 && result.err.size == 0);
        verify_numeric_matrix(result.out.data, config, width);
        free_result(result);
        fprintf(log, "%s\t%s\tnumeric-matrix\t0\n", config->name, mode);
        check_probe(log, config, mode, binary, "f", "entered\n", config->trap);
        check_probe(log, config, mode, binary, "d", "entered\n", config->trap);
        check_probe(log, config, mode, binary, "v", "entered\ndone\n", 0);
        snprintf(binary, sizeof binary, FP_WORK "/edges-%s-%s.exe", config->name, mode);
        build_fixture(config, REDUCTION_EDGES, binary, width != 0, false);
        check_probe(log, config, mode, binary, width == 0 ? "s" : width == 128 ? "n" : "a",
                    "FP reduction edge matrix passed\n", 0);
        printf("PASS [M13c] %s %s: %u numeric and %u IEEE edge sums/dots, "
               "1 bounds control and 2 bounds traps\n", config->name, mode,
               LENGTHS * (OFFSETS + 1) * REDUCTIONS, LENGTHS * OFFSETS * EDGE_SCENARIOS * REDUCTIONS);
        if (width == config->vector_bits) break;
    }
}

static void check_affine_c(const char *binary) {
    char path[FP_PATH_SIZE];
    REQUIRE(snprintf(path, sizeof path, "%s.c", binary) < (int)sizeof path);
    Blob generated = read_file(path);
    const char *const names[] = { "uint32_t pair_sum(", "uint32_t complete_pairs(",
                                 "uint32_t guarded_pairs(", "uint32_t checked_pair(" };
    size_t count = sizeof names / sizeof *names;
    for (size_t i = 0; i < count; ++i) {
        const char *start = strstr(generated.data, names[i]);
        REQUIRE(start != nullptr);
        const char *end = strstr(start, "\n}\n");
        REQUIRE(end != nullptr);
        const char *guard = strstr(start, "if (_sc_i >= _sc_s.len)");
        bool checked = guard != nullptr && guard < end;
        REQUIRE(checked == (i == count - 1));
    }
    free(generated.data);
}

static void check_scalar_hardening(const Configuration *config, FILE *log) {
    const char *fixture = "tests/m15a/scalar.sc";
    char binary[FP_PATH_SIZE];
    snprintf(binary, sizeof binary, FP_WORK "/scalar-%s.exe", config->name);
    build_fixture(config, fixture, binary, false, false);
    if (strcmp(config->name, "backend-a") == 0) check_affine_c(binary);
    check_probe(log, config, "scalar", binary, nullptr, "scalar hardening passed\n", 0);
    check_probe(log, config, "scalar", binary, "z", "", 0);
    check_probe(log, config, "scalar", binary, "c", "before\nafter\n", 0);
    check_probe(log, config, "scalar", binary, "u", "before\n", config->trap);
    check_probe(log, config, "scalar", binary, "w", "before\n", config->trap);
    snprintf(binary, sizeof binary, FP_WORK "/scalar-trap-%s.exe", config->name);
    build_fixture(config, fixture, binary, false, true);
    check_probe(log, config, "scalar", binary, "o", "before\n", config->trap);
    printf("PASS [M15a] %s affine, zero-trip, wrap, overflow and scalar selection cases\n", config->name);
}

static void check_narrow_differential(const Configuration *config, FILE *log) {
    char binary[FP_PATH_SIZE];
    snprintf(binary, sizeof binary, FP_WORK "/narrow-%s.exe", config->name);
    build_fixture(config, "tests/m15b/narrow.sc", binary, false, false);
    check_probe(log, config, "narrow", binary, nullptr, "narrow matrix and overlap passed\n", 0);
    check_probe(log, config, "narrow", binary, "z", "", 0);
    check_probe(log, config, "narrow", binary, "t", "before\n", config->trap);
    check_probe(log, config, "serialize", binary, "s", "before\n", config->trap);
    printf("PASS [M15c] %s 272 length/alignment cases including swapped bytes, 78 overlap controls, "
           "zero trip and two unproven traps\n", config->name);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 3 || argc == 4);
    compiler = argv[1];
    REQUIRE(mkdir(FP_WORK, 0755) == 0 || errno == EEXIST);
    REQUIRE(setenv("LC_ALL", "C", 1) == 0 && setenv("SC_BACKEND_WERROR", "1", 1) == 0);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    bool scalar_only = argc == 4 && strcmp(argv[3], "--m15a") == 0;
    bool narrow_only = argc == 4 && strcmp(argv[3], "--m15b") == 0;
    if (argc == 4 && !scalar_only && !narrow_only) {
        check_integer_baseline(argv[3]);
        return 0;
    }
    Runner avx_runner = host_has_avx2() ? DIRECT : AVX_EMULATED;
    const Configuration configs[] = {
        { "backend-a", nullptr, DIRECT, -SIGILL, nullptr, 0 },
        { "native-x64", &targets[0], DIRECT, -SIGILL, nullptr, 128 },
        { "native-avx2", &targets[1], avx_runner, -SIGILL,
          avx_runner == DIRECT ? nullptr : "uncaught target signal 4", 256 },
        { "native-a64", &targets[2], AARCH64, -SIGTRAP, "uncaught target signal 5", 128 },
        { "native-win64", &win64, WINE, 29, "Unhandled illegal instruction", 0 },
        { "filc", nullptr, DIRECT, -SIGTRAP, "filc safety error: llvm trap intrinsic", 0 },
    };
    if (scalar_only) {
        FILE *log = fopen(FP_WORK "/m15a-results.tsv", "wb");
        REQUIRE(log != nullptr);
        fputs("configuration\tmode\tcase\texit\n", log);
        for (size_t i = 0; i < sizeof configs / sizeof *configs; ++i) check_scalar_hardening(&configs[i], log);
        REQUIRE(fclose(log) == 0);
        return 0;
    }
    if (narrow_only) {
        check_narrow_wav();
        FILE *log = fopen(FP_WORK "/m15c-results.tsv", "wb");
        REQUIRE(log != nullptr);
        fputs("configuration\tmode\tcase\texit\n", log);
        for (size_t i = 0; i < sizeof configs / sizeof *configs; ++i) check_narrow_differential(&configs[i], log);
        REQUIRE(fclose(log) == 0);
        return 0;
    }
    make_matrix_source();
    check_cli();
    check_encodings();
    native_build(BOUNDARIES, "tests/m13b/boundaries.sc", &targets[1], true, false);
    check_avx_boundaries(BOUNDARIES);
    Result boundary = run_fixture(avx_runner, BOUNDARIES, nullptr);
    REQUIRE(boundary.status == 89 && boundary.out.size == 0 && boundary.err.size == 0);
    free_result(boundary);
    Blob ranges = command_output((const char *const[]){ argv[2], "--m13c", nullptr });
    fputs(ranges.data, stdout);
    free(ranges.data);
    check_fp_debug();
    FILE *log = fopen(FP_WORK "/results.tsv", "wb");
    REQUIRE(log != nullptr);
    fputs("configuration\tmode\tcase\texit\n", log);
    for (size_t i = 0; i < sizeof configs / sizeof *configs; ++i) check_differential(&configs[i], log);
    REQUIRE(fclose(log) == 0);
    return 0;
}
