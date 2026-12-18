#include "evidence.h"
#include "backend/sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const artifacts[] = {
    "source.sc", "typed-ast.txt", "mir.txt", "lowered-lir.txt",
    "optimized-lir.txt", "native-code.bin", "native-image", "driver-image", "compiler-version.txt", "accepted",
};

bool evidence_path(char *out, size_t size, const char *dir, const char *name) {
    const int n = snprintf(out, size, "%s/%s", dir, name);
    return n > 0 && (size_t)n < size;
}

static bool hash_file(const char *name, char hex[65]) {
    FILE *file = fopen(name, "rb");
    if (file == nullptr) return false;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    const long length = ftell(file);
    if (length <= 0 || length > 64 * 1024 * 1024 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    uint8_t *bytes = malloc((size_t)length);
    if (bytes == nullptr) {
        fclose(file);
        return false;
    }
    const bool read = fread(bytes, 1, (size_t)length, file) == (size_t)length && fgetc(file) == EOF && !ferror(file);
    const bool closed = fclose(file) == 0;
    if (read && closed) {
        uint8_t hash[32];
        sc_sha256(bytes, (size_t)length, hash);
        for (size_t i = 0; i < sizeof hash; ++i) snprintf(hex + 2 * i, 3, "%02x", (unsigned)hash[i]);
    }
    free(bytes);
    return read && closed;
}

static bool record(FILE *manifest, bool write, const char *label, const char *path) {
    char digest[65];
    if (!hash_file(path, digest)) return false;
    char expected[128];
    const int n = snprintf(expected, sizeof expected, "%s %s\n", label, digest);
    if (n < 0 || (size_t)n >= sizeof expected) return false;
    if (write) return fputs(expected, manifest) >= 0;
    char line[128];
    return fgets(line, sizeof line, manifest) != nullptr && strcmp(expected, line) == 0;
}

bool evidence_same_file(const char *first, const char *second) {
    char a[65], b[65];
    return hash_file(first, a) && hash_file(second, b) && strcmp(a, b) == 0;
}

static bool manifest(const char *dir, const char *compiler, const char *producer, bool write) {
    char path[EVIDENCE_PATH_CAPACITY];
    if (!evidence_path(path, sizeof path, dir, "sha256.manifest")) return false;
    FILE *file = fopen(path, write ? "w" : "r");
    if (file == nullptr) return false;
    bool valid = record(file, write, "compiler", compiler) && record(file, write, "producer", producer);
    for (size_t i = 0; valid && i < sizeof artifacts / sizeof artifacts[0]; ++i) {
        valid = evidence_path(path, sizeof path, dir, artifacts[i]) && record(file, write, artifacts[i], path);
    }
    if (!write && valid) valid = fgetc(file) == EOF && !ferror(file);
    return fclose(file) == 0 && valid;
}

bool evidence_seal(const char *dir, const char *compiler, const char *producer) {
    return manifest(dir, compiler, producer, true);
}

bool evidence_verify(const char *dir, const char *compiler, const char *producer) {
    return manifest(dir, compiler, producer, false);
}

static bool bundle_manifest(const char *dir, const char *compiler, const char *producer,
                            const char *commit, bool write, const char *name, const char *configuration,
                            const char *const files[], size_t count) {
    if (strcmp(commit, "unbound") != 0 &&
        (strlen(commit) != 40 || strspn(commit, "0123456789abcdef") != 40)) return false;
    char path[EVIDENCE_PATH_CAPACITY];
    if (!evidence_path(path, sizeof path, dir, name)) return false;
    FILE *file = fopen(path, write ? "w" : "r");
    if (file == nullptr) return false;
    char expected[128], line[128];
    snprintf(expected, sizeof expected, "%s %s\n", configuration, commit);
    bool ok = write ? fputs(expected, file) >= 0 :
                      fgets(line, sizeof line, file) != nullptr && strcmp(expected, line) == 0;
    ok = ok && record(file, write, "compiler", compiler) && record(file, write, "producer", producer);
    for (size_t i = 0; ok && i < count; ++i) {
        ok = evidence_path(path, sizeof path, dir, files[i]) && record(file, write, files[i], path);
    }
    if (!write && ok) ok = fgetc(file) == EOF && !ferror(file);
    return fclose(file) == 0 && ok;
}

static bool translation_manifest(const char *dir, const char *compiler, const char *producer,
                                 const char *commit, bool write) {
    static const char *const files[] = { "source.sc", "before.lir", "after.lir", "compiler-version.txt",
                                         "native-image", "driver-image", "machine-span.txt", "typed-interface.txt" };
    return bundle_manifest(dir, compiler, producer, commit, write, "translation.manifest",
                           "tv-bundle-v1 x86_64-linux-gnu first-fold default", files, sizeof files / sizeof files[0]);
}

bool allocation_evidence(const char *dir, const char *compiler, const char *producer,
                         const char *commit, bool write) {
    static const char *const files[] = {
        "source.sc",
        "affine/before-allocation.lir", "affine/after-allocation.lir", "affine/allocation.homes",
        "pressure/before-allocation.lir", "pressure/after-allocation.lir", "pressure/allocation.homes",
        "counter/before-allocation.lir", "counter/after-allocation.lir", "counter/allocation.homes",
        "relay/before-allocation.lir", "relay/after-allocation.lir",
        "affine/native-image", "affine/driver-image", "affine/machine-span.txt",
    };
    return bundle_manifest(dir, compiler, producer, commit, write, "allocation.manifest",
                           "ra-bundle-v1 x86_64-linux-gnu native default", files, sizeof files / sizeof files[0]);
}

bool arena_lir_evidence(const char *dir,const char *compiler,const char *producer,const char *commit,bool write) {
    static const char *const files[]={"source.sc","before.lir","after.lir","pass-fold.lir","pass-promote.lir",
                                      "pass-refold.lir","pass-inline.lir","pass-hoist.lir","pass-hoist-fold.lir",
                                      "pass-rotate.lir","native-image","driver-image"};
    return bundle_manifest(dir,compiler,producer,commit,write,"arena-lir.manifest",
                           "arena-lir-v1 x86_64-linux-gnu optimization-pipeline default",files,sizeof files/sizeof files[0]);
}

bool translation_evidence_seal(const char *dir, const char *compiler, const char *producer, const char *commit) {
    return translation_manifest(dir, compiler, producer, commit, true);
}

bool translation_evidence_verify(const char *dir, const char *compiler, const char *producer, const char *commit) {
    return translation_manifest(dir, compiler, producer, commit, false);
}
