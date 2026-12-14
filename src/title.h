#ifndef MONHOP_TITLE_H
#define MONHOP_TITLE_H

#include <stddef.h>
#include <stdio.h>
#include <unicode/utypes.h>

typedef struct {
    UChar *text;
    int32_t length;
} FoldedTitle;

// The caller frees result->text with free() after a successful conversion.
bool title_fold(const char *utf8, size_t bytes, FoldedTitle *result);
bool title_contains(FoldedTitle title, FoldedTitle query);
// Print a UTF-8 title on one line, quoting it and escaping controls.
void title_print(FILE *stream, const unsigned char *utf8, size_t bytes);

#endif
