#include "title.h"

#include <stdckdint.h>
#include <stdlib.h>
#include <unicode/stringoptions.h>
#include <unicode/ustring.h>

static UChar *allocate_chars(size_t count)
{
    size_t bytes;
    return ckd_mul(&bytes, count, sizeof(UChar)) ? nullptr : malloc(bytes);
}

bool title_fold(const char *utf8, size_t bytes, FoldedTitle *result)
{
    if (bytes >= INT32_MAX) {
        return false;
    }
    // UTF-16 uses at most one code unit per input byte, even with substitution.
    const int32_t capacity = (int32_t)bytes + 1;
    UChar *decoded = allocate_chars((size_t)capacity);
    if (!decoded) {
        return false;
    }
    UErrorCode status = U_ZERO_ERROR;
    int32_t length = 0;
    u_strFromUTF8WithSub(decoded, capacity, &length, utf8, (int32_t)bytes,
                         0xfffd, nullptr, &status);
    if (U_FAILURE(status)) {
        free(decoded);
        return false;
    }

    status = U_ZERO_ERROR;
    const int32_t needed = u_strFoldCase(nullptr, 0, decoded, length,
                                        U_FOLD_CASE_DEFAULT, &status);
    if ((U_FAILURE(status) && status != U_BUFFER_OVERFLOW_ERROR)
        || needed < 0 || needed == INT32_MAX) {
        free(decoded);
        return false;
    }
    UChar *folded = allocate_chars((size_t)needed + 1);
    if (!folded) {
        free(decoded);
        return false;
    }
    status = U_ZERO_ERROR;
    length = u_strFoldCase(folded, needed + 1, decoded, length,
                           U_FOLD_CASE_DEFAULT, &status);
    free(decoded);
    if (U_FAILURE(status)) {
        free(folded);
        return false;
    }
    *result = (FoldedTitle){.text = folded, .length = length};
    return true;
}

bool title_contains(FoldedTitle title, FoldedTitle query)
{
    return u_strFindFirst(title.text, title.length, query.text, query.length) != nullptr;
}
