#ifndef SC_PKG_TOML_H
#define SC_PKG_TOML_H

/*
 * Bounded, strict TOML subset parser for safec23.toml and safec23.lock.
 * Supports tables ([a], [a.b]), array-of-tables ([[bin]], [[package]]),
 * strings (basic with strict escapes and literal), booleans, signed 64-bit
 * decimal integers, arrays, and inline tables.
 *
 * Fail-closed: rejects duplicate keys, redefined tables, malformed escapes, NUL
 * characters (also as \u0000, so a C string is always the whole key or value),
 * trailing tokens, and inputs exceeding hard resource limits.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr size_t SC_TOML_MAX_FILE_BYTES = 1024 * 1024;
static constexpr size_t SC_TOML_MAX_DEPTH = 16;
static constexpr size_t SC_TOML_MAX_KEYS = 4096;
static constexpr size_t SC_TOML_MAX_STRING = 4096;
static constexpr size_t SC_TOML_MAX_ARRAY_ELEMS = 1024;
static constexpr size_t SC_TOML_MAX_TABLES = 512;

typedef enum ScTomlKind : uint8_t {
    SC_TOML_STRING = 0,
    SC_TOML_BOOL,
    SC_TOML_INT,
    SC_TOML_ARRAY,
    SC_TOML_TABLE,
} ScTomlKind;

typedef struct ScTomlValue ScTomlValue;

typedef struct ScTomlEntry {
    char *key;
    ScTomlValue *val;
} ScTomlEntry;

typedef struct ScTomlTable {
    ScTomlEntry *entries;
    size_t count;
    size_t cap;
    bool explicit_header; /* Declared via [table] or inline {...}. */
    bool inline_closed;   /* Inline table: cannot be extended later. */
} ScTomlTable;

struct ScTomlValue {
    ScTomlKind kind;
    bool is_aot; /* True for arrays created by [[...]] array-of-tables. */
    union {
        char *str;
        bool boolean;
        int64_t integer;
        struct {
            ScTomlValue **items;
            size_t count;
            size_t cap;
        } array;
        ScTomlTable table;
    };
};

[[nodiscard]] bool sc_toml_parse(const char *text, size_t len, ScTomlValue **out_root,
                                 char *err, size_t err_cap);
[[nodiscard]] bool sc_toml_parse_file(const char *path, ScTomlValue **out_root,
                                      char *err, size_t err_cap);
void sc_toml_free(ScTomlValue *v);

const ScTomlValue *sc_toml_table_get(const ScTomlTable *t, const char *key);

#endif /* SC_PKG_TOML_H */
