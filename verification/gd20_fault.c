#include <stdlib.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "mir/lower.h"

static ScMirProgram program;
static void *fail_table(size_t n, size_t width) {
    if (n != 1 || width != sizeof(ScMirFunc) || program.func_count || program.funcs)
        _Exit(5);
    return nullptr;
}
[[noreturn]] static void observe_abort(void) { _Exit(program.func_count || program.funcs ? 6 : 77); }
#define calloc fail_table
#define abort observe_abort
#include "mir/lower.c"
#undef calloc
#undef abort

int main(void) {
    ScDiagEngine diag = {};
    ScTranslationUnit tu = {};
    if (!sc_lower_to_mir(nullptr, nullptr, &diag, nullptr, &tu, &program) || program.func_count ||
        program.funcs)
        return 1;
    ScStmt body = {};
    ScDecl decl = {.kind = SC_DECL_FUNC, .func.body = &body};
    ScDecl *ptr = &decl;
    tu.decls = &ptr;
    tu.decl_count = 1;
    pid_t pid = fork();
    if (pid < 0)
        return 4;
    if (!pid) {
        bool returned = sc_lower_to_mir(nullptr, nullptr, &diag, nullptr, &tu, &program);
        _Exit(returned ? 2 : 3);
    }
    int status;
    return waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 77;
}
