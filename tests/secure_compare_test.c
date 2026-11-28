/* Token comparison: equal strings match, any difference does not. */
#include "utilities/secure_compare.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    char a[65], b[65];
    memset(a, 'a', 64); a[64] = '\0';
    memcpy(b, a, sizeof(a));
    CHECK(secure_compare(a, b), "equal tokens match");
    b[63] = 'b';
    CHECK(!secure_compare(a, b), "a difference in the last byte does not");
    memcpy(b, a, sizeof(a));
    b[0] = 'b';
    CHECK(!secure_compare(a, b), "a difference in the first byte does not");
    CHECK(!secure_compare(a, "aaaa") && !secure_compare("aaaa", a), "a different length does not, either way round");
    CHECK(!secure_compare("abc", "abc\n"), "a trailing newline is a difference");
    CHECK(!secure_compare("", "") && !secure_compare(a, "") && !secure_compare("", a), "an empty token matches nothing, not even another empty one");
    CHECK(!secure_compare(NULL, a) && !secure_compare(a, NULL) && !secure_compare(NULL, NULL), "NULL matches nothing");
    CHECK(secure_compare("0123456789abcdef", "0123456789abcdef"), "a short token matches itself");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("secure compare: all passed\n");
    return 0;
}
