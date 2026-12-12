#ifndef SC_DRIVER_REVIEW_H
#define SC_DRIVER_REVIEW_H

#include "driver/frontend.h"

static constexpr size_t SC_REVIEW_MAX_EDITS = 8;
static constexpr size_t SC_REVIEW_MAX_REPLACEMENT = 256;

typedef struct ScReviewEdit {
    ScSpan span;
    const char *title;
    char replacement[SC_REVIEW_MAX_REPLACEMENT];
} ScReviewEdit;

typedef struct ScReview {
    ScReviewEdit edits[SC_REVIEW_MAX_EDITS];
    size_t count;
} ScReview;

bool sc_review_is_interactive(void);
void sc_review_attach(ScReview *review, ScDiagEngine *diag);

/* True only when a checked edit was selected and saved. The caller then
 * discards the old frontend and starts a new compilation from disk. */
bool sc_review_choose(ScReview *review, const ScFrontend *failed);

#endif
