#ifndef SC_FILCC_WORKFLOWS_H
#define SC_FILCC_WORKFLOWS_H

#include "m13c/harness.h"

#include <stdint.h>

typedef struct Args {
    const char *items[96];
    size_t count;
} Args;

typedef char Path[512];

typedef enum TestBackend {
    BACKEND_CC, BACKEND_SSE2, BACKEND_AVX2, BACKEND_NEON, BACKEND_WIN64, BACKEND_FILC, BACKEND_COUNT
} TestBackend;

extern const char *const backend_names[BACKEND_COUNT];
extern const char *const pack_sources[];
void append_args(Args *args, const char *const items[]);
void add_arg(Args *args, const char *item);
void path_format(Path out, const char *format, ...) __attribute__((format(printf, 2, 3)));
void make_dir(const char *path);
void work_dir(Path out, const char *parent, const char *prefix);
void put_blob(const char *path, Blob blob);
bool blob_equal(Blob a, Blob b);
bool tool_available(const char *name);
bool native_avx2(void);
bool backend_available(TestBackend backend);
void print_replay_command(const char *const argv[]);
void require_result(const char *label, Result result, int status, const char *out, const char *err);
void command_ok(const char *const args[]);
void build_test(TestBackend backend, const char *output, const char *const sources[],
                const char *const options[]);
Result run_test(TestBackend backend, const char *binary, const char *const arguments[]);
int trap_status(TestBackend backend);
const char *trap_message(TestBackend backend);
void lifetime_tests(const char *mode);
void type_equality(void);
void expressions(void);
void temporaries(void);
void io_workflow(const char *mode, int argc, char **argv);
void img_workflow(const char *mode, int argc, char **argv);
void pack_workflow(const char *mode, const char *baseline);
void macho_workflow(const char *mode);
void macho_smoke_build(const char *target, const char *directory);
void simd_workflow(const char *mode);
void debug_workflow(const char *mode, const char *location_probe);
void inspector_workflow(bool debug);
void wav_audit(void);
void img_audit(void);
void img_metrics_audit(void);
void oob_oracle(void);
void missing_tools(void);
void missing_corpus(void);
/* The registry (test_plan.c). */
void run_workflow(const char *mode, int argc, char **argv);
int run_suite(const char *self, int argc, char **argv);

#endif
