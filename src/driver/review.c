#define _POSIX_C_SOURCE 200809L

#include "driver/review.h"

#include "driver/options.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

typedef struct ScReviewChoice {
    const ScReviewEdit *edit;
    const ScSourceFile *original;
    char *text;
    size_t length;
    size_t input;
    ScLineCol location;
} ScReviewChoice;

bool sc_review_is_interactive(void) {
    const char *term = getenv("TERM");
    return isatty(STDIN_FILENO) && isatty(STDERR_FILENO) && (term == nullptr || strcmp(term, "dumb") != 0);
}

static void collect_edit(void *context, ScSpan span, const char *title, const char *replacement) {
    ScReview *review = context;
    size_t length = strlen(replacement);
    if (review->count == SC_REVIEW_MAX_EDITS || length >= SC_REVIEW_MAX_REPLACEMENT) return;
    for (size_t i = 0; i < review->count; ++i) {
        const ScReviewEdit *prior = &review->edits[i];
        if (prior->span.file_id == span.file_id && prior->span.offset == span.offset &&
            prior->span.len == span.len && strcmp(prior->replacement, replacement) == 0) return;
    }
    ScReviewEdit *edit = &review->edits[review->count++];
    *edit = (ScReviewEdit){ .span = span, .title = title };
    memcpy(edit->replacement, replacement, length + 1);
}

void sc_review_attach(ScReview *review, ScDiagEngine *diag) {
    diag->offer_edit = collect_edit;
    diag->edit_context = review;
}

static bool check_choice(const ScFrontend *failed, const ScReviewChoice *choice) {
    ScFrontendOptions options = failed->options;
    if (options.source_count > SC_MAX_INPUTS) return false;
    ScFrontendSource *sources = calloc(options.source_count > 0 ? options.source_count : 1, sizeof *sources);
    if (sources == nullptr) return false;
    FILE *quiet = tmpfile();
    if (quiet == nullptr) {
        free(sources);
        return false;
    }
    if (options.source_count > 0) memcpy(sources, options.sources, options.source_count * sizeof *sources);
    sources[choice->input].text = choice->text;
    sources[choice->input].length = choice->length;
    options.sources = sources;
    options.diagnostics = quiet;
    ScFrontend probe;
    sc_frontend_init(&probe, &options);
    bool checked = sc_frontend_run(&probe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED;
    sc_frontend_destroy(&probe);
    fclose(quiet);
    free(sources);
    return checked;
}

static ScReviewChoice make_choice(const ScFrontend *failed, const ScReviewEdit *edit) {
    const ScSourceFile *original = sc_srcmgr_get(&failed->sources, edit->span.file_id);
    if (original == nullptr) return (ScReviewChoice){};
    size_t start = edit->span.offset, length = edit->span.len;
    if (start > original->len || length > original->len - start) return (ScReviewChoice){};
    /* Only inputs supplied directly to the compiler are editable. Headers
     * found through includes and macro expansion sites need a manual edit. */
    for (size_t i = 0; i < failed->options.source_count; ++i) {
        const ScFrontendSource *input = &failed->options.sources[i];
        if (input->text != nullptr || strcmp(input->path, original->path) != 0) continue;
        size_t replacement = strlen(edit->replacement);
        size_t edited_size = original->len - length + replacement;
        if (edited_size > UINT32_MAX) return (ScReviewChoice){};
        char *text = malloc(edited_size + 1);
        if (text == nullptr) return (ScReviewChoice){};
        memcpy(text, original->content, start);
        memcpy(text + start, edit->replacement, replacement);
        memcpy(text + start + replacement, original->content + start + length, original->len - start - length);
        text[edited_size] = '\0';
        return (ScReviewChoice){ .edit = edit, .original = original, .text = text, .length = edited_size,
                                 .input = i, .location = sc_srcmgr_line_col(&failed->sources, edit->span) };
    }
    return (ScReviewChoice){};
}

static bool source_matches(const ScSourceFile *original, struct stat *info) {
    int fd = open(original->path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    if (fstat(fd, info) != 0 || !S_ISREG(info->st_mode) || info->st_nlink != 1 ||
        info->st_size < 0 || (uintmax_t)info->st_size != original->len) {
        close(fd);
        return false;
    }
    char buffer[4096];
    size_t at = 0;
    while (at < original->len) {
        ssize_t n = read(fd, buffer, sizeof buffer);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0 || (size_t)n > original->len - at || memcmp(buffer, original->content + at, (size_t)n) != 0) break;
        at += (size_t)n;
    }
    struct stat current;
    bool unchanged = at == original->len && lstat(original->path, &current) == 0 &&
                     current.st_dev == info->st_dev && current.st_ino == info->st_ino &&
                     current.st_mode == info->st_mode && current.st_nlink == info->st_nlink &&
                     current.st_size == info->st_size &&
                     current.st_mtim.tv_sec == info->st_mtim.tv_sec && current.st_mtim.tv_nsec == info->st_mtim.tv_nsec &&
                     current.st_ctim.tv_sec == info->st_ctim.tv_sec && current.st_ctim.tv_nsec == info->st_ctim.tv_nsec;
    close(fd);
    return unchanged;
}

static bool save_choice(const ScReviewChoice *choice) {
    struct stat original;
    if (!source_matches(choice->original, &original)) return false;
    const char *path = choice->original->path;
    const char suffix[] = ".safec23.XXXXXX";
    size_t path_length = strlen(path);
    char *temporary = malloc(path_length + sizeof suffix);
    if (temporary == nullptr) return false;
    memcpy(temporary, path, path_length);
    memcpy(temporary + path_length, suffix, sizeof suffix);

    bool saved = false;
    int fd = mkstemp(temporary);
    if (fd >= 0) {
        FILE *stream = fdopen(fd, "w");
        if (stream == nullptr) {
            close(fd);
        } else {
            bool ok = fchmod(fd, original.st_mode & 0777) == 0 &&
                      fwrite(choice->text, 1, choice->length, stream) == choice->length &&
                      fflush(stream) == 0 && fsync(fd) == 0;
            if (fclose(stream) != 0) ok = false;
            struct stat current;
            if (ok && source_matches(choice->original, &current) &&
                current.st_ino == original.st_ino && current.st_dev == original.st_dev &&
                current.st_mode == original.st_mode) saved = rename(temporary, path) == 0;
        }
        if (!saved) unlink(temporary);
    }
    free(temporary);
    return saved;
}

static volatile sig_atomic_t review_interrupted;

static void mark_interrupted(int signal_number) {
    (void)signal_number;
    review_interrupted = 1;
}

static int read_key(int timeout) {
    struct pollfd input = { .fd = STDIN_FILENO, .events = POLLIN };
    while (!review_interrupted) {
        int ready = poll(&input, 1, timeout < 0 ? 250 : timeout);
        if (ready < 0 && errno == EINTR) continue;
        if (ready == 0 && timeout < 0) continue;
        if (ready <= 0 || !(input.revents & POLLIN)) return -1;
        unsigned char c;
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n < 0 && errno == EINTR) continue;
        return n == 1 ? c : -1;
    }
    return -1;
}

static void show_options(const ScReviewChoice *choices, size_t count, size_t selected) {
    for (size_t i = 0; i < count; ++i) {
        fprintf(stderr, "\r\033[2K%sApply: %s (line %u)\n", i == selected ? " > " : "   ", choices[i].edit->title,
                choices[i].location.line);
    }
    fprintf(stderr, "\r\033[2K%sReject suggestions\n", selected == count ? " > " : "   ");
    fflush(stderr);
}

static size_t choose_option(const ScReviewChoice *choices, size_t count) {
    struct termios original;
    if (tcgetattr(STDIN_FILENO, &original) != 0) return count;
    struct termios input = original;
    input.c_lflag &= (tcflag_t)~(ICANON | ECHO | ISIG);
    input.c_iflag &= (tcflag_t)~IXON;
    input.c_cc[VMIN] = 1;
    input.c_cc[VTIME] = 0;
    const int signals[] = { SIGINT, SIGTERM, SIGHUP };
    struct sigaction saved[sizeof signals / sizeof *signals];
    struct sigaction action = { .sa_handler = mark_interrupted };
    sigemptyset(&action.sa_mask);
    review_interrupted = 0;
    size_t installed = 0;
    while (installed < sizeof signals / sizeof *signals && sigaction(signals[installed], &action, &saved[installed]) == 0) {
        ++installed;
    }
    size_t result = count;
    if (installed == sizeof signals / sizeof *signals && tcsetattr(STDIN_FILENO, TCSAFLUSH, &input) == 0) {
        fputs("\nMemory safety suggestions\nUse Up and Down to select. Enter confirms. Escape rejects.\n", stderr);
        if (count == 0) fputs("No source edit passed the safety checks. Follow the diagnostic guidance above.\n", stderr);
        size_t selected = 0;
        show_options(choices, count, selected);
        while (!review_interrupted) {
            int key = read_key(-1);
            if (key == '\r' || key == '\n') {
                result = selected;
                break;
            }
            if (key < 0 || key == 3 || key == 4) break;
            if (key != 27) continue;
            int prefix = read_key(120);
            if (prefix < 0) break;
            if (prefix != '[' && prefix != 'O') continue;
            int arrow = read_key(120);
            if (arrow == 'A') selected = selected == 0 ? count : selected - 1;
            else if (arrow == 'B') selected = selected == count ? 0 : selected + 1;
            else continue;
            fprintf(stderr, "\033[%zuA", count + 1);
            show_options(choices, count, selected);
        }
        int rc;
        do { rc = tcsetattr(STDIN_FILENO, TCSANOW, &original); } while (rc != 0 && errno == EINTR);
        if (rc != 0) result = count;
    }
    while (installed != 0) {
        --installed;
        sigaction(signals[installed], &saved[installed], nullptr);
    }
    return review_interrupted ? count : result;
}

bool sc_review_choose(ScReview *review, const ScFrontend *failed) {
    if (!failed->diag.has_safety_error) return false;
    ScReviewChoice choices[SC_REVIEW_MAX_EDITS];
    size_t count = 0;
    for (size_t i = 0; i < review->count; ++i) {
        ScReviewChoice choice = make_choice(failed, &review->edits[i]);
        if (choice.text == nullptr) continue;
        struct stat info;
        if (source_matches(choice.original, &info) && check_choice(failed, &choice)) choices[count++] = choice;
        else free(choice.text);
    }
    size_t selected = choose_option(choices, count);
    bool applied = false;
    if (selected < count) {
        applied = check_choice(failed, &choices[selected]) && save_choice(&choices[selected]);
        if (applied) fputs("Suggestion applied. Restarting the build with the updated source.\n", stderr);
        else fputs("Suggestion could not be applied. Review the source and start a fresh build.\n", stderr);
    } else {
        fputs("Suggestions rejected. Edit the source and start a fresh build.\n", stderr);
    }
    for (size_t i = 0; i < count; ++i) free(choices[i].text);
    return applied;
}
