#include "utilities/secure_compare.h"

#include <string.h>

int secure_compare(const char *a, const char *b) {
    if (!a || !b) return 0;
    size_t n = strlen(a), k = strlen(b);
    size_t longest = n > k ? n : k;
    unsigned char diff = (unsigned char)(n != k);
    /* Every byte of the longer string is looked at, whatever the bytes are: no early return. */
    for (size_t i = 0; i < longest; i++) {
        unsigned char x = i < n ? (unsigned char)a[i] : 0;
        unsigned char y = i < k ? (unsigned char)b[i] : 0;
        diff |= (unsigned char)(x ^ y);
    }
    return longest > 0 && diff == 0;
}
