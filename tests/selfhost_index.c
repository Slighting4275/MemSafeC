#define _XOPEN_SOURCE 700

#include "selfhost_index.h"

#include "index_sc.h"
#include "pkg/index.h"
#include "test_process.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define TREE "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
#define LENGTH(array) (sizeof(array) / sizeof *(array))

/* The scratch file that index.h reads. */
static const char *scratch;

static void ask(FILE *queries, char kind, const char *text, size_t length) {
    REQUIRE(fprintf(queries, "%c %zu\n", kind, length) > 0 && fwrite(text, 1, length, queries) == length);
}

static void save(const char *text, size_t length) {
    FILE *f = fopen(scratch, "wb");
    REQUIRE(f != nullptr && fwrite(text, 1, length, f) == length && fclose(f) == 0);
}

static void require_text(const char *got, const char *expected) {
    if (strcmp(got, expected) != 0) fprintf(stderr, "expected \"%s\", got \"%s\"\n", expected, got);
    REQUIRE(strcmp(got, expected) == 0);
}

/* ==== JSON ==== */

typedef struct Tree {
    const char *text;
    const char *tree; /* As the harness prints it. */
} Tree;

static const Tree TREES[] = {
    { "null", "null" },
    { " \t\r\n true \n", "true" },
    { "{}", "{}" },
    { "[ ]", "[]" },
    { "[0,-0,1,-17,9223372036854775807,-9223372036854775808]", "[0,0,1,-17,9223372036854775807,-9223372036854775808]" },
    { "{ \"a\" : [ 1 , { } , [ [ ] ] ] , \"\" : false }", "{\"a\":[1,{},[[]]],\"\":false}" },
    { "\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "\"\\22\\5c/\\08\\0c\\0a\\0d\\09\"" },
    { "\"\\u0001\\u007F\\u0080\\u07ff\\u0800\\uFFFF\\uD7FF\\uE000\"",
      "\"\\01\\7f\\c2\\80\\df\\bf\\e0\\a0\\80\\ef\\bf\\bf\\ed\\9f\\bf\\ee\\80\\80\"" },
    { "\"\\uD800\\uDC00\\udbff\\udfff\"", "\"\\f0\\90\\80\\80\\f4\\8f\\bf\\bf\"" },
    { "\"\x7f\xc3\xa9\xff\"", "\"\\7f\\c3\\a9\\ff\"" },
    { "{\"a\":1,\"\\u0061b\":2,\"A\":3}", "{\"a\":1,\"ab\":2,\"A\":3}" },
    { "[\",[{\",[[[1,2],3],4]]", "[\",[{\",[[[1,2],3],4]]" },
};

typedef struct JsonError {
    const char *text;
    enum IxStatus status;
    size_t offset;
    const char *message;
} JsonError;

static const JsonError JSON_ERRORS[] = {
    { "", IX_NO_VALUE, 0, "unexpected end of JSON input" },
    { " \n", IX_NO_VALUE, 2, "unexpected end of JSON input" },
    { "[1,", IX_NO_VALUE, 3, "unexpected end of JSON input" },
    { "nul", IX_BAD_TOKEN, 0, "unexpected token in JSON" },
    { "[1,]", IX_BAD_TOKEN, 3, "unexpected token in JSON" },
    { "+1", IX_BAD_TOKEN, 0, "unexpected token in JSON" },
    { "truex", IX_TRAILING_TEXT, 4, "unexpected trailing characters after JSON value" },
    { "{} {}", IX_TRAILING_TEXT, 3, "unexpected trailing characters after JSON value" },
    { "[[[[[[[[[[[[[[[[[", IX_TOO_DEEP, 16, "JSON nesting depth exceeded" },
    { "{a:1}", IX_NO_QUOTE, 1, "expected '\"'" },
    { "{\"a\":1,}", IX_NO_QUOTE, 7, "expected '\"'" },
    { "\"a\nb\"", IX_STRING_CONTROL, 3, "unescaped control character in JSON string" },
    { "\"abc", IX_OPEN_STRING, 4, "unterminated JSON string" },
    { "\"abc\\", IX_OPEN_ESCAPE, 5, "unterminated escape in JSON string" },
    { "\"\\x41\"", IX_BAD_ESCAPE, 3, "unknown JSON escape sequence" },
    { "\"\\u12", IX_BAD_HEX, 3, "invalid \\uXXXX escape" },
    { "\"\\u12G4\"", IX_BAD_HEX, 6, "invalid \\uXXXX escape" },
    { "\"\\ud800\"", IX_LONE_SURROGATE, 7, "unpaired UTF-16 surrogate" },
    { "\"\\ud800\\n\"", IX_LONE_SURROGATE, 7, "unpaired UTF-16 surrogate" },
    { "\"\\ud800\\ud800\"", IX_BAD_SURROGATE, 13, "invalid low UTF-16 surrogate" },
    { "\"\\ud800\\ue000\"", IX_BAD_SURROGATE, 13, "invalid low UTF-16 surrogate" },
    { "\"\\udbff\\udff\"", IX_BAD_SURROGATE, 13, "invalid low UTF-16 surrogate" },
    { "\"\\udc00\"", IX_BAD_CODEPOINT, 7, "invalid or oversized UTF-8 codepoint in JSON string" },
    /* A NUL would end the C string early. */
    { "{\"dl\\u0000\":1}", IX_BAD_CODEPOINT, 10, "invalid or oversized UTF-8 codepoint in JSON string" },
    { "-", IX_BAD_NUMBER, 1, "malformed JSON number" },
    { "-a", IX_BAD_NUMBER, 1, "malformed JSON number" },
    { "-01", IX_LEADING_ZERO, 1, "leading zero in JSON number" },
    { "9223372036854775808", IX_INT_RANGE, 19, "JSON integer overflow" },
    { "18446744073709551616", IX_INT_RANGE, 19, "JSON integer overflow" },
    { "-9223372036854775809", IX_NEGATIVE_RANGE, 20, "JSON integer underflow" },
    { "1.5", IX_FRACTION, 1, "floating-point numbers are unsupported in sparse index JSON" },
    { "1e3", IX_FRACTION, 1, "floating-point numbers are unsupported in sparse index JSON" },
    { "[1 2]", IX_BAD_ARRAY, 3, "expected ',' or ']' in JSON array" },
    { "[1}", IX_BAD_ARRAY, 2, "expected ',' or ']' in JSON array" },
    { "{\"a\":1,\"\\u0061\":2}", IX_DUPLICATE_KEY, 15, "duplicate key in JSON object" },
    { "{\"a\" 1}", IX_NO_COLON, 5, "expected ':' after JSON object key" },
    { "{\"a\":1]", IX_BAD_OBJECT, 6, "expected ',' or '}' in JSON object" },
};

/* `before`, `count` copies of `item` and then of `closing`, with `middle` between
 * and `after` at the end. With a suffix, each item is followed by its number and that. */
typedef struct Limit {
    const char *before, *item, *suffix, *middle, *closing, *after;
    size_t count;  /* The largest that parses; one more fails. */
    size_t values; /* In the largest tree, the root included. */
    enum IxStatus status;
    size_t offset;
    const char *message;
} Limit;

static const Limit LIMITS[] = {
    { "[", "[", nullptr, "", "]", "]", 15, 16, IX_TOO_DEEP, 16, "JSON nesting depth exceeded" },
    { "{\"k\":", "[", nullptr, "1", "]", "}", 15, 17, IX_TOO_DEEP, 20, "JSON nesting depth exceeded" },
    { "[0", ",0", nullptr, "", "", "]", 8191, 8193, IX_LONG_ARRAY, 16385, "JSON array exceeds entry limit" },
    { "{\"\":0", ",\"", "\":0", "", "", "}", 8191, 8193, IX_LONG_OBJECT, 72615, "JSON object exceeds entry limit" },
    { "\"", "v", nullptr, "", "", "\"", 65536, 1, IX_LONG_STRING, 65538, "JSON string exceeds size limit" },
    { "\"\\n", "v", nullptr, "", "", "\"", 65535, 1, IX_LONG_STRING, 65539, "JSON string exceeds size limit" },
    { "\"", "v", nullptr, "\\u00e9", "", "\"", 65534, 1, IX_BAD_CODEPOINT, 65542,
      "invalid or oversized UTF-8 codepoint in JSON string" },
    { "\"", "v", nullptr, "\\u20ac", "", "\"", 65533, 1, IX_BAD_CODEPOINT, 65541,
      "invalid or oversized UTF-8 codepoint in JSON string" },
    { "\"", "v", nullptr, "\\ud83d\\ude00", "", "\"", 65532, 1, IX_BAD_CODEPOINT, 65546,
      "invalid or oversized UTF-8 codepoint in JSON string" },
};

static Blob limit_text(const Limit *l, size_t count) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr);
    fputs(l->before, out);
    for (size_t i = 0; i < count; ++i) {
        fputs(l->item, out);
        if (l->suffix != nullptr) fprintf(out, "%zu%s", i, l->suffix);
    }
    fputs(l->middle, out);
    for (size_t i = 0; i < count; ++i) fputs(l->closing, out);
    fputs(l->after, out);
    REQUIRE(fclose(out) == 0);
    return text;
}

/* config.json goes through the same parser, so index.h gives a JSON error for it. */
static void require_config_error(const char *text, size_t length, bool files, const char *expected) {
    save(text, length);
    ScPkgIndexConfig config = {};
    char err[512], cut[8];
    REQUIRE(!sc_pkg_index_parse_config_file(scratch, files, &config, err, sizeof err) && config.dl == nullptr);
    require_text(err, expected);
    REQUIRE(!sc_pkg_index_parse_config_file(scratch, files, &config, cut, sizeof cut));
    REQUIRE(strlen(cut) == sizeof cut - 1 && memcmp(cut, expected, sizeof cut - 1) == 0);
    REQUIRE(!sc_pkg_index_parse_config_file(scratch, files, &config, nullptr, 0));
}

static void expect_json_error(FILE *answers, const char *text, size_t length, enum IxStatus status, size_t offset,
                              const char *message) {
    char expected[256];
    snprintf(expected, sizeof expected, "JSON parse error at offset %zu: %s", offset, message);
    require_config_error(text, length, false, expected);
    fprintf(answers, "!%d %zu\n", (int)status, offset);
}

static void json_cases(FILE *queries, FILE *answers) {
    for (size_t i = 0; i < LENGTH(TREES); ++i) {
        const Tree *t = &TREES[i];
        ask(queries, 'j', t->text, strlen(t->text));
        ask(queries, 'r', t->text, strlen(t->text));
        fprintf(answers, "%s\nroom\n", t->tree);
    }
    for (size_t i = 0; i < LENGTH(JSON_ERRORS); ++i) {
        const JsonError *e = &JSON_ERRORS[i];
        ask(queries, 'j', e->text, strlen(e->text));
        expect_json_error(answers, e->text, strlen(e->text), e->status, e->offset, e->message);
    }
    for (size_t i = 0; i < LENGTH(LIMITS); ++i) {
        const Limit *l = &LIMITS[i];
        Blob text = limit_text(l, l->count);
        ask(queries, 'n', text.data, text.size);
        fprintf(answers, "%zu\n", l->values);
        free(text.data);
        text = limit_text(l, l->count + 1);
        ask(queries, 'n', text.data, text.size);
        expect_json_error(answers, text.data, text.size, l->status, l->offset, l->message);
        free(text.data);
    }
}

/* ==== config.json ==== */

typedef struct Config {
    const char *text;
    bool files;
    enum IxStatus status;
    const char *result; /* The template, or the message. */
} Config;

static const Config CONFIGS[] = {
    { "{\"dl\":\"https://h/{crate}\"}", false, IX_OK, "https://h/{crate}" },
    { "{\"api\":null,\"index_version\":1,\"dl\":\"https://h\",\"more\":[{}]}", false, IX_OK, "https://h" },
    { "{\"dl\":\"https:\\/\\/h/..a\",\"api\":\"x\"}", false, IX_OK, "https://h/..a" },
    { "{\"dl\":\"file:///srv\"}", true, IX_OK, "file:///srv" },
    { "[]", false, IX_CONFIG_NOT_OBJECT, "index config.json must be a JSON object" },
    { "{}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":1}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"\"}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"https://h/a b\"}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"https://h/\\\\a\"}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"https://h/\x7f\"}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"https://h/../a\"}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"https://h/..\"}", false, IX_BAD_TEMPLATE, "index config.json missing or malformed 'dl' string" },
    { "{\"dl\":\"file:///srv\"}", false, IX_FILE_TEMPLATE,
      "non-HTTPS 'dl' template in config.json forbidden without --allow-file-url" },
    { "{\"dl\":\"file://\"}", true, IX_TEMPLATE_NOT_HTTPS, "non-HTTPS 'dl' template forbidden in config.json: 'file://'" },
    { "{\"dl\":\"https://\"}", true, IX_TEMPLATE_NOT_HTTPS, "non-HTTPS 'dl' template forbidden in config.json: 'https://'" },
    { "{\"dl\":\"http://h\",\"api\":1}", true, IX_TEMPLATE_NOT_HTTPS,
      "non-HTTPS 'dl' template forbidden in config.json: 'http://h'" },
    { "{\"dl\":\"https://h\",\"api\":1}", false, IX_BAD_API, "index config.json 'api' must be null or string" },
    { "{\"dl\":\"https://h\",\"index_version\":2}", false, IX_BAD_INDEX_VERSION, "unsupported sparse index_version (expected 1)" },
    { "{\"dl\":\"https://h\",\"index_version\":null}", false, IX_BAD_INDEX_VERSION,
      "unsupported sparse index_version (expected 1)" },
};

static void config_cases(FILE *queries, FILE *answers) {
    for (size_t i = 0; i < LENGTH(CONFIGS); ++i) {
        const Config *c = &CONFIGS[i];
        size_t length = strlen(c->text);
        ask(queries, c->files ? 'C' : 'c', c->text, length);
        if (c->status != IX_OK) {
            require_config_error(c->text, length, c->files, c->result);
            fprintf(answers, "!%d\n", (int)c->status);
            continue;
        }
        save(c->text, length);
        ScPkgIndexConfig config = {};
        char err[256];
        REQUIRE(sc_pkg_index_parse_config_file(scratch, c->files, &config, err, sizeof err) && err[0] == '\0');
        require_text(config.dl, c->result);
        REQUIRE(config.index_version == 1);
        sc_pkg_index_config_destroy(&config);
        fprintf(answers, "\"%s\"\n", c->result);
    }
}

/* ==== Package files ==== */

#define START "{\"name\":\"demo\",\"vers\":\"1.0.0\",\"cksum\":\"" SHA "\""
#define PURE START ",\"safety_tier\":\"pure\""
#define ENTRY PURE "}"
#define VERSION(v) "{\"name\":\"demo\",\"vers\":" v ",\"cksum\":\"" SHA "\",\"safety_tier\":\"pure\"}"
#define SHOWN(v) "\"" v "\" \"" SHA "\" \"\" pure  []"
#define FOR " in sparse index for 'demo 1.0.0'"
#define REGISTRY(value) PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\",\"registry\":" value "}]}"
#define OWN_REGISTRY_TEXT "dep must not name another 'registry' (only null or none is supported)"
#define OWN_REGISTRY "\"1.0.0\" \"" SHA "\" \"\" pure  [!51 " OWN_REGISTRY_TEXT
#define OWN_REGISTRY_ERROR OWN_REGISTRY_TEXT FOR
#define V128 "1.0.0-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"

typedef struct Package {
    const char *text;
    const char *lines;   /* What the harness prints, or null for a line with only !STATUS. */
    const char *message; /* What index.h gives, or null if it accepts the entries in `lines`. */
    enum IxStatus status;
} Package;

static const Package PACKAGES[] = {
    { ENTRY, SHOWN("1.0.0"), nullptr, IX_OK },
    { "\n \t\r\n  " ENTRY " \r\n\n" VERSION("\"1.0.1\""), SHOWN("1.0.0") "\n" SHOWN("1.0.1"), nullptr, IX_OK },
    { VERSION("\"" V128 "\""), SHOWN(V128), nullptr, IX_OK },
    { START ",\"tree_cksum\":\"" TREE "\",\"safety_tier\":\"filc-c\",\"min_compiler\":\"20.5.0\",\"yanked\":true,\"deps\":["
      "{\"name\":\"a\",\"req\":\"^1.2\",\"kind\":\"dev\"},{\"req\":\"*\",\"name\":\"b-2\",\"kind\":null},{\"name\":\"c\",\"req\":\">=1, <2\"}]}",
      "\"1.0.0\" \"" SHA "\" \"" TREE "\" filc-c \"20.5.0\" yanked [\"a\" \"^1.2\" \"dev\", \"b-2\" \"*\" \"normal\", "
      "\"c\" \">=1, <2\" \"normal\"]", nullptr, IX_OK },
    { PURE ",\"tree_cksum\":null,\"min_compiler\":null,\"yanked\":false,\"deps\":[],\"links\":{\"name\":\"x\"}}", SHOWN("1.0.0"),
      nullptr, IX_OK },
    /* Lines. */
    { "", "", "sparse index contains no versions for 'demo'", IX_OK },
    { "\n  \r\n\t", "", "sparse index contains no versions for 'demo'", IX_OK },
    { "  {} x", "!6 3", "JSON parse error at offset 3: unexpected trailing characters after JSON value", IX_OK },
    /* Entries. */
    { "[]", nullptr, "sparse index line must be a JSON object", IX_ENTRY_NOT_OBJECT },
    { "{}", nullptr, "sparse index entry name mismatch (expected 'demo')", IX_WRONG_NAME },
    { "{\"name\":\"demo2\"}", nullptr, "sparse index entry name mismatch (expected 'demo')", IX_WRONG_NAME },
    { "{\"name\":[\"demo\"]}", nullptr, "sparse index entry name mismatch (expected 'demo')", IX_WRONG_NAME },
    { "{\"name\":\"demo\"}", nullptr, "sparse index entry for 'demo' has missing or invalid 'vers'", IX_BAD_VERSION },
    { VERSION("1"), nullptr, "sparse index entry for 'demo' has missing or invalid 'vers'", IX_BAD_VERSION },
    { VERSION("\"\""), nullptr, "sparse index entry for 'demo' has missing or invalid 'vers'", IX_BAD_VERSION },
    { VERSION("\"1.0.0/..\""), nullptr, "sparse index entry for 'demo' has missing or invalid 'vers'", IX_BAD_VERSION },
    { VERSION("\"" V128 "a\""), nullptr, "sparse index entry for 'demo' has missing or invalid 'vers'", IX_BAD_VERSION },
    { "{\"name\":\"demo\",\"vers\":\"1.0.0\"}", nullptr, "sparse index entry 'demo 1.0.0' has invalid 'cksum'", IX_BAD_CHECKSUM },
    { "{\"name\":\"demo\",\"vers\":\"1.0.0\",\"cksum\":\"" SHA "0\"}", nullptr,
      "sparse index entry 'demo 1.0.0' has invalid 'cksum'", IX_BAD_CHECKSUM },
    { START ",\"tree_cksum\":\"\"}", nullptr, "sparse index entry 'demo 1.0.0' has invalid 'tree_cksum'", IX_BAD_TREE_CHECKSUM },
    { START ",\"tree_cksum\":0}", nullptr, "sparse index entry 'demo 1.0.0' has invalid 'tree_cksum'", IX_BAD_TREE_CHECKSUM },
    { START "}", nullptr, "sparse index entry 'demo 1.0.0' missing 'safety_tier'", IX_NO_TIER },
    { START ",\"safety_tier\":\"Pure\"}", nullptr, "invalid safety_tier 'Pure'" FOR, IX_BAD_TIER },
    { PURE ",\"min_compiler\":20}", nullptr, "invalid min_compiler" FOR, IX_BAD_MIN_COMPILER },
    { PURE ",\"yanked\":null}", nullptr, "invalid 'yanked' boolean" FOR, IX_BAD_YANKED },
    { PURE ",\"deps\":{}}", nullptr, "invalid 'deps' array" FOR, IX_BAD_DEPS },
    /* Dependencies. */
    { PURE ",\"deps\":[1]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [!48 dep must be a JSON object",
      "dep must be a JSON object" FOR, IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\"}]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [!49 malformed dep", "malformed dep" FOR, IX_OK },
    { PURE ",\"deps\":[{\"req\":\"1\"}]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [!49 malformed dep", "malformed dep" FOR, IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\",\"kind\":1}]}",
      "\"1.0.0\" \"" SHA "\" \"\" pure  [!50 dep 'kind' must be null or string", "dep 'kind' must be null or string" FOR, IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\"},null]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [\"a\" \"1\" \"normal\"!48 dep must be a JSON object",
      "dep must be a JSON object" FOR, IX_OK },
    { PURE ",\"deps\":[[\"a\",\"1\"]]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [!48 dep must be a JSON object",
      "dep must be a JSON object" FOR, IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\",\"kind\":{}}]}",
      "\"1.0.0\" \"" SHA "\" \"\" pure  [!50 dep 'kind' must be null or string", "dep 'kind' must be null or string" FOR, IX_OK },
    /* A dependency has no registry of its own: null says so, and anything else is refused. */
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\",\"registry\":null},{\"registry\":null,\"name\":\"b\",\"req\":\"2\",\"kind\":\"dev\"}]}",
      "\"1.0.0\" \"" SHA "\" \"\" pure  [\"a\" \"1\" \"normal\", \"b\" \"2\" \"dev\"]", nullptr, IX_OK },
    { PURE ",\"registry\":\"other\"}", SHOWN("1.0.0"), nullptr, IX_OK },
    { REGISTRY("\"https://registry.invalid\""), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { REGISTRY("\"other\""), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { REGISTRY("\"\""), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { REGISTRY("false"), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { REGISTRY("0"), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { REGISTRY("[]"), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { REGISTRY("{}"), OWN_REGISTRY, OWN_REGISTRY_ERROR, IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\"},{\"registry\":\"other\",\"name\":\"b\",\"req\":\"1\"}]}",
      "\"1.0.0\" \"" SHA "\" \"\" pure  [\"a\" \"1\" \"normal\"!51 " OWN_REGISTRY_TEXT, OWN_REGISTRY_ERROR, IX_OK },
    /* The core leaves names and SemVer to index.c. */
    { PURE ",\"deps\":[{\"name\":\"A\",\"req\":\"1\"}]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [\"A\" \"1\" \"normal\"]",
      "malformed dep" FOR, IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"\"}]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [\"a\" \"\" \"normal\"]",
      "empty SemVer requirement", IX_OK },
    { VERSION("\"1.0\""), SHOWN("1.0"), "invalid SemVer 2.0.0 version '1.0'", IX_OK },
    { PURE ",\"min_compiler\":\"\"}", "\"1.0.0\" \"" SHA "\" \"\" pure \"\" []", "empty SemVer string", IX_OK },
    /* The first problem in the order of the checks is the one reported. */
    { "{\"name\":\"demo\",\"vers\":\"01.0.0\"}", nullptr, "invalid SemVer 2.0.0 version '01.0.0'", IX_BAD_CHECKSUM },
    { PURE ",\"min_compiler\":\"x\",\"yanked\":1}", nullptr, "invalid SemVer 2.0.0 version 'x'", IX_BAD_YANKED },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"!\",\"kind\":1}]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [!50 dep 'kind' must be null or string",
      "invalid SemVer operator in '!'", IX_OK },
    { PURE ",\"deps\":[{\"name\":\"a\",\"req\":\"1\",\"registry\":\"other\",\"kind\":1}]}",
      "\"1.0.0\" \"" SHA "\" \"\" pure  [!50 dep 'kind' must be null or string", "dep 'kind' must be null or string" FOR, IX_OK },
    { PURE ",\"deps\":[{\"registry\":\"other\",\"req\":\"1\"}]}", "\"1.0.0\" \"" SHA "\" \"\" pure  [!49 malformed dep", "malformed dep" FOR, IX_OK },
};

/* The entries as the harness prints them. */
static void require_entries(const ScPkgIndexPkg *pkg, const char *expected) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr);
    for (size_t i = 0; i < pkg->count; ++i) {
        const ScPkgIndexEntry *e = &pkg->entries[i];
        REQUIRE(strcmp(e->name, "demo") == 0);
        fprintf(out, "%s\"%s\" \"%s\" \"%s\" %s ", i > 0 ? "\n" : "", e->vers, e->cksum, e->tree_cksum,
                sc_pkg_safety_str(e->safety_tier));
        if (e->min_compiler != nullptr) fprintf(out, "\"%s\"", e->min_compiler);
        fputs(e->yanked ? " yanked [" : " [", out);
        for (size_t d = 0; d < e->dep_count; ++d) {
            fprintf(out, "%s\"%s\" \"%s\" \"%s\"", d > 0 ? ", " : "", e->deps[d].name, e->deps[d].req, e->deps[d].kind);
        }
        fputs("]", out);
    }
    REQUIRE(fclose(out) == 0);
    require_text(text.data, expected);
    free(text.data);
}

static void require_package(const char *text, size_t length, bool unique, const char *entries, const char *message) {
    save(text, length);
    ScPkgIndexPkg pkg = {};
    char err[512];
    bool ok = sc_pkg_index_parse_pkg_file(scratch, "demo", unique, &pkg, err, sizeof err);
    require_text(err, message != nullptr ? message : "");
    REQUIRE(ok == (message == nullptr) && ok == (pkg.count > 0));
    REQUIRE(ok || err[0] != '\0');
    if (ok && entries != nullptr) require_entries(&pkg, entries);
    sc_pkg_index_pkg_destroy(&pkg);
    REQUIRE(sc_pkg_index_parse_pkg_file(scratch, "demo", unique, &pkg, nullptr, 0) == ok);
    sc_pkg_index_pkg_destroy(&pkg);
}

static void package_cases(FILE *queries, FILE *answers) {
    for (size_t i = 0; i < LENGTH(PACKAGES); ++i) {
        const Package *p = &PACKAGES[i];
        ask(queries, 'p', p->text, strlen(p->text));
        if (p->lines != nullptr) fprintf(answers, "%s\n", p->lines);
        else fprintf(answers, "!%d\n", (int)p->status);
        require_package(p->text, strlen(p->text), true, p->lines, p->message);
    }
    /* A later line replaces an earlier one with its version, unless versions must be unique. */
    static const char AGAIN[] = ENTRY "\n" VERSION("\"2.0.0\"") "\n" PURE ",\"yanked\":true}\n";
    require_package(AGAIN, sizeof AGAIN - 1, true, nullptr, "duplicate version '1.0.0' for package 'demo' in sparse index");
    require_package(AGAIN, sizeof AGAIN - 1, false, "\"1.0.0\" \"" SHA "\" \"\" pure  yanked []\n" SHOWN("2.0.0"), nullptr);
}

/* `count` lines, whose versions repeat after `versions`. */
static Blob many_lines(size_t count, size_t versions) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr);
    for (size_t i = 0; i < count; ++i) {
        fprintf(out, "{\"name\":\"demo\",\"vers\":\"1.0.%zu\",\"cksum\":\"" SHA "\",\"safety_tier\":\"pure\"}\n", i % versions);
    }
    REQUIRE(fclose(out) == 0);
    return text;
}

static size_t file_limits(FILE *queries, FILE *answers) {
    static constexpr size_t LINE = 131072, LINES = 16384, ENTRIES = 8192, FILE_BYTES = 4194304;
    static const char LONG_LINE[] = "sparse index line exceeds 131072-byte limit for 'demo'";
    static const char MANY[] = "too many index entries for 'demo'";
    static const char SIZE[] = "' exceeds size limit";
    char *text = malloc(FILE_BYTES + 1);
    REQUIRE(text != nullptr);

    /* The blanks of a line count. */
    memset(text, ' ', LINE + 1);
    memcpy(text, ENTRY, sizeof ENTRY - 1);
    text[LINE + 1] = '\n';
    ask(queries, 'l', text + 1, LINE);
    ask(queries, 'l', text, LINE + 1);
    fprintf(answers, "1\n!%d\n", (int)IX_LONG_LINE);
    require_package(text, LINE, true, SHOWN("1.0.0"), nullptr);
    require_package(text, LINE + 1, true, nullptr, LONG_LINE);
    require_package(text, LINE + 2, true, nullptr, LONG_LINE);

    for (size_t i = 0; i <= LINES; ++i) memcpy(text + 2 * i, "x\n", 2);
    ask(queries, 'l', text, 2 * LINES);
    ask(queries, 'l', text, 2 * LINES + 1);
    fprintf(answers, "%zu\n!%d\n", LINES, (int)IX_TOO_MANY_LINES);
    for (size_t more = 0; more < 2; ++more) {
        Blob lines = many_lines(LINES + more, 2);
        require_package(lines.data, lines.size, false, nullptr, more == 0 ? nullptr : MANY);
        free(lines.data);
        lines = many_lines(ENTRIES + more, ENTRIES + more);
        require_package(lines.data, lines.size, true, nullptr, more == 0 ? nullptr : MANY);
        free(lines.data);
    }

    memset(text, ' ', FILE_BYTES + 1);
    struct IxNode node = {};
    size_t offset = 1;
    sc_slice_struct_IxNode nodes = { .ptr = &node, .len = 1 };
    REQUIRE(sc_index_core_parse((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)text, .len = FILE_BYTES }, nodes,
                                (sc_slice_uint8_t){}, &offset) == IX_NO_VALUE && offset == FILE_BYTES);
    REQUIRE(sc_index_core_parse((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)text, .len = FILE_BYTES + 1 }, nodes,
                                (sc_slice_uint8_t){}, &offset) == IX_INPUT_TOO_LONG && offset == 0);
    require_config_error(text, FILE_BYTES, false, "JSON parse error at offset 4194304: unexpected end of JSON input");
    save(text, FILE_BYTES + 1);
    ScPkgIndexConfig config = {};
    char err[1024];
    REQUIRE(!sc_pkg_index_parse_config_file(scratch, false, &config, err, sizeof err));
    size_t used = strlen(err);
    REQUIRE(used > sizeof SIZE - 1 && strcmp(err + used - (sizeof SIZE - 1), SIZE) == 0);
    free(text);

    /* No byte may be a NUL. index.c sees it first, so ask the core as well. */
    static const char WHOLE[] = ENTRY;
    char cut[sizeof WHOLE];
    for (size_t i = 0; i < sizeof WHOLE - 1; ++i) {
        memcpy(cut, WHOLE, sizeof cut);
        cut[i] = '\0';
        REQUIRE(sc_index_core_parse((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)cut, .len = sizeof cut - 1 }, nodes,
                                    (sc_slice_uint8_t){}, &offset) == IX_NUL_BYTE);
    }
    save(cut, sizeof cut - 1);
    ScPkgIndexPkg pkg = {};
    REQUIRE(!sc_pkg_index_parse_pkg_file(scratch, "demo", true, &pkg, err, sizeof err) &&
            strncmp(err, "NUL byte forbidden in sparse index file '", 41) == 0);
    return 5; /* Line, lines, entries, bytes, and the NUL. */
}

/* ==== URLs, paths and ETags ==== */

typedef struct Url {
    const char *text;
    bool files;
    enum IxStatus status;
    const char *result; /* The index, or the message. */
} Url;

static const Url URLS[] = {
    { "https://h", false, IX_OK, "https://h" },
    { "sparse+https://h/i//", false, IX_OK, "https://h/i" },
    { "https:///h", false, IX_OK, "https:///h" },
    { "sparse+file:///srv/", true, IX_OK, "file:///srv" },
    { "", false, IX_EMPTY_URL, "empty registry index URL" },
    { "sparse+http://h", true, IX_HTTP_URL,
      "plain http:// registry URLs are forbidden (use sparse+https://): 'sparse+http://h'" },
    { "file:///srv", false, IX_FILE_URL, "file:// registry URLs require --allow-file-url: 'file:///srv'" },
    { "sparse+", false, IX_UNKNOWN_SCHEME, "unsupported registry URL scheme (expected sparse+https://): 'sparse+'" },
    { "https://", false, IX_UNKNOWN_SCHEME, "unsupported registry URL scheme (expected sparse+https://): 'https://'" },
    { "file://", true, IX_UNKNOWN_SCHEME, "unsupported registry URL scheme (expected sparse+https://): 'file://'" },
    { "HTTPS://h", false, IX_UNKNOWN_SCHEME, "unsupported registry URL scheme (expected sparse+https://): 'HTTPS://h'" },
    { "sparse+sparse+https://h", false, IX_UNKNOWN_SCHEME,
      "unsupported registry URL scheme (expected sparse+https://): 'sparse+sparse+https://h'" },
    { "https:////", false, IX_NO_HOST, "malformed registry URL 'https:////'" },
    { "file:///", true, IX_NO_HOST, "malformed registry URL 'file:///'" },
};

typedef struct Download {
    const char *text; /* TEMPLATE\nNAME\nVERSION */
    bool files;
    enum IxStatus status;
    const char *result; /* The URL, or the message. */
} Download;

static const Download DOWNLOADS[] = {
    { "https://h/d\ndemo\n1.0.0", false, IX_OK, "https://h/d/demo/1.0.0/download" },
    { "https://h/d//\ndemo\n1.0.0", false, IX_OK, "https://h/d/demo/1.0.0/download" },
    { "https://h/{crate}/{version}.tgz\ndemo\n1.0.0", false, IX_OK, "https://h/demo/1.0.0.tgz" },
    { "https://h/{crate}{crate}\ndemo\n1.0.0", false, IX_OK, "https://h/demodemo" },
    { "https://h/{version}/{crat}/{Version}{\ndemo\n1.0.0-a+b", false, IX_OK, "https://h/1.0.0-a+b/{crat}/{Version}{" },
    { "file:///srv/{crate}\ndemo\n1.0.0", true, IX_OK, "file:///srv/demo" },
    { "https://h/ {crate}\ndemo\n1.0.0", false, IX_BAD_TEMPLATE, "malformed 'dl' template in config.json" },
    { "\ndemo\n1.0.0", false, IX_BAD_TEMPLATE, "malformed 'dl' template in config.json" },
    { "file:///srv\ndemo\n1.0.0", false, IX_URL_NOT_HTTPS,
      "expanded download URL 'file:///srv/demo/1.0.0/download' is not HTTPS" },
    { "http://h/{crate}\ndemo\n1.0.0", true, IX_URL_NOT_HTTPS, "expanded download URL 'http://h/demo' is not HTTPS" },
    { "{crate}\ndemo\n1.0.0", true, IX_URL_NOT_HTTPS, "expanded download URL 'demo' is not HTTPS" },
};

/* Names and versions that index.h refuses before it expands the template. */
static const Download REFUSED[] = {
    { "\n1.0.0", false, IX_OK, "invalid package name '' for download URL substitution" },
    { "../x\n1.0.0", false, IX_OK, "invalid package name '../x' for download URL substitution" },
    { "demo\n", false, IX_OK, "invalid version '' for download URL substitution" },
    { "demo\n1.0.0/x", false, IX_OK, "invalid version '1.0.0/x' for download URL substitution" },
    { "demo\n1.0..0", false, IX_OK, "invalid version '1.0..0' for download URL substitution" },
    { "demo\n1.0.0%2f", false, IX_OK, "invalid version '1.0.0%2f' for download URL substitution" },
    { "demo\n" V128 "a", false, IX_OK, "invalid version '" V128 "a' for download URL substitution" },
    { "demo\n1.0", false, IX_OK, "invalid SemVer 2.0.0 version '1.0'" },
};

static const Tree BUCKETS[] = {
    { "a", "1/a" }, { "ab", "2/ab" }, { "abc", "3/a/abc" }, { "abcd", "ab/cd/abcd" }, { "demo-pkg_9", "de/mo/demo-pkg_9" },
};

/* The kind of query, its text, and the ETag. */
static const struct { char kind; Tree etag; } ETAGS[] = {
    { 'e', { "\"abc\"", "\"abc\"" } },
    { 'e', { " W/\"a b\" \r\n \n", " W/\"a b\"" } },
    { 'e', { "", "" } },
    { 'e', { " \n", "" } },
    { 'e', { "a\r\nX-Other: b", "" } }, /* Would add a header to the next request. */
    { 'e', { "a\x7f", "" } },
    { 'e', { "a\t", "" } },
    { 'h', { "ETag: \"abc\"\r\n", "\"abc\"" } },
    { 'h', { "eTAG:\t \"a b\"  \r\n", "\"a b\"" } },
    { 'h', { "etag:x", "x" } },
    { 'h', { "etag:", "" } },
    { 'h', { "etag: \r\n", "" } },
    { 'h', { "etag", "" } },
    { 'h', { "x-etag: a", "" } },
    { 'h', { "etag : a", "" } },
    { 'h', { "etag: \xc3\xa9", "" } },
};

static void check_url(const Url *u) {
    char base[64], source[64], err[256];
    bool ok = sc_pkg_index_normalize_url(u->text, u->files, base, sizeof base, source, sizeof source, err, sizeof err);
    REQUIRE(ok == (u->status == IX_OK));
    if (!ok) {
        require_text(err, u->result);
        return;
    }
    require_text(base, u->result);
    REQUIRE(strncmp(source, "sparse+", 7) == 0);
    require_text(source + 7, u->result);
    size_t need = strlen(u->result) + 1;
    REQUIRE(sc_pkg_index_normalize_url(u->text, u->files, nullptr, 0, nullptr, 0, err, sizeof err));
    REQUIRE(sc_pkg_index_normalize_url(u->text, u->files, base, need, source, need + 7, err, sizeof err));
    REQUIRE(!sc_pkg_index_normalize_url(u->text, u->files, base, need - 1, nullptr, 0, err, sizeof err));
    require_text(err, "registry URL too long");
    REQUIRE(!sc_pkg_index_normalize_url(u->text, u->files, nullptr, 0, source, need + 6, err, sizeof err));
    require_text(err, "registry source string too long");
}

/* The parts of a query, each ending in a NUL in place of its line end. */
static void split(const char *text, char out[static 512], const char *parts[], size_t count) {
    REQUIRE(snprintf(out, 512, "%s", text) < 512);
    for (size_t i = 0; i < count; ++i) {
        parts[i] = out;
        out += strcspn(out, "\n");
        if (i + 1 < count) *out++ = '\0';
    }
}

static void check_download(const Download *d) {
    char text[512], url[256], err[512];
    const char *part[3];
    split(d->text, text, part, 3);
    const ScPkgIndexConfig config = { .dl = (char *)part[0], .index_version = 1 };
    bool ok = sc_pkg_index_dl_url(&config, part[1], part[2], d->files, url, sizeof url, err, sizeof err);
    REQUIRE(ok == (d->status == IX_OK));
    require_text(ok ? url : err, d->result);
    if (!ok) return;
    size_t need = strlen(url) + 1;
    REQUIRE(sc_pkg_index_dl_url(&config, part[1], part[2], d->files, url, need, err, sizeof err));
    for (size_t cap = 0; cap < need; ++cap) {
        REQUIRE(!sc_pkg_index_dl_url(&config, part[1], part[2], d->files, url, cap, err, sizeof err));
        require_text(err, "download URL too long");
    }
}

static void check_bucket(const char *name, const char *path) {
    char got[64], err[128];
    size_t need = strlen(path) + 1;
    REQUIRE(sc_pkg_index_bucket_path(name, got, need, err, sizeof err));
    require_text(got, path);
    for (size_t cap = 0; cap < need; ++cap) {
        REQUIRE(!sc_pkg_index_bucket_path(name, got, cap, err, sizeof err));
        require_text(err, "index bucket path too long");
    }
}

static void url_cases(FILE *queries, FILE *answers) {
    char err[512], out[256];
    for (size_t i = 0; i < LENGTH(URLS); ++i) {
        const Url *u = &URLS[i];
        check_url(u);
        ask(queries, u->files ? 'U' : 'u', u->text, strlen(u->text));
        if (u->status == IX_OK) fprintf(answers, "\"%s\"\n", u->result);
        else fprintf(answers, "!%d\n", (int)u->status);
    }
    for (size_t i = 0; i < LENGTH(DOWNLOADS); ++i) {
        const Download *d = &DOWNLOADS[i];
        check_download(d);
        ask(queries, d->files ? 'D' : 'd', d->text, strlen(d->text));
        if (d->status == IX_OK) fprintf(answers, "%s\n", d->result);
        else fprintf(answers, "!%d\n", (int)d->status);
    }
    const ScPkgIndexConfig config = { .dl = (char *)"https://h", .index_version = 1 };
    for (size_t i = 0; i < LENGTH(REFUSED); ++i) {
        char text[512];
        const char *part[2];
        split(REFUSED[i].text, text, part, 2);
        REQUIRE(!sc_pkg_index_dl_url(&config, part[0], part[1], false, out, sizeof out, err, sizeof err));
        require_text(err, REFUSED[i].result);
    }
    for (size_t i = 0; i < LENGTH(BUCKETS); ++i) {
        check_bucket(BUCKETS[i].text, BUCKETS[i].tree);
        ask(queries, 'b', BUCKETS[i].text, strlen(BUCKETS[i].text));
        fprintf(answers, "%s\n", BUCKETS[i].tree);
    }
    REQUIRE(!sc_pkg_index_bucket_path("", out, sizeof out, err, sizeof err));
    require_text(err, "invalid package name ''");
    REQUIRE(!sc_pkg_index_normalize_url(nullptr, true, out, sizeof out, nullptr, 0, err, sizeof err));
    require_text(err, "empty registry index URL");
    for (size_t i = 0; i < LENGTH(ETAGS); ++i) {
        const Tree *e = &ETAGS[i].etag;
        ask(queries, ETAGS[i].kind, e->text, strlen(e->text));
        fputc('"', answers);
        for (const char *c = e->tree; *c != '\0'; ++c) fprintf(answers, *c == '"' ? "\\22" : "%c", *c);
        fputs("\"\n", answers);
    }
}

IndexCounts selfhost_index_cases(const char *path, FILE *queries, FILE *answers) {
    scratch = path;
    json_cases(queries, answers);
    config_cases(queries, answers);
    package_cases(queries, answers);
    size_t limits = file_limits(queries, answers);
    url_cases(queries, answers);
    return (IndexCounts){ .trees = LENGTH(TREES), .json_errors = LENGTH(JSON_ERRORS), .limits = LENGTH(LIMITS) + limits,
                          .files = LENGTH(CONFIGS) + LENGTH(PACKAGES) + 2,
                          .urls = LENGTH(URLS) + LENGTH(DOWNLOADS) + LENGTH(REFUSED) + LENGTH(BUCKETS) + LENGTH(ETAGS) + 2 };
}
