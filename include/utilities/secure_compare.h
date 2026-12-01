#ifndef APP_UTILITIES_SECURE_COMPARE_H
#define APP_UTILITIES_SECURE_COMPARE_H

/* Whether two strings are equal, in time that depends on their lengths and not
 * on where they first differ. Meant for tokens. NULL equals nothing, and so do
 * two empty strings: an empty token is no token. */
int secure_compare(const char *a, const char *b);

#endif
