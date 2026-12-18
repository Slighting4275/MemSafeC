#ifndef MSC_VERIFICATION_EVIDENCE_H
#define MSC_VERIFICATION_EVIDENCE_H

#include <stddef.h>

enum { EVIDENCE_PATH_CAPACITY = 4096 };

bool evidence_path(char *out, size_t size, const char *dir, const char *name);
bool evidence_seal(const char *dir, const char *compiler, const char *producer);
bool evidence_verify(const char *dir, const char *compiler, const char *producer);
bool evidence_same_file(const char *first, const char *second);
bool translation_evidence_seal(const char *dir, const char *compiler, const char *producer, const char *commit);
bool translation_evidence_verify(const char *dir, const char *compiler, const char *producer, const char *commit);
bool allocation_evidence(const char *dir, const char *compiler, const char *producer, const char *commit, bool write);
bool arena_lir_evidence(const char *dir, const char *compiler, const char *producer, const char *commit, bool write);

#endif
