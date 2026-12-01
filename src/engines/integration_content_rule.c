#include "engines/integration_content_rule.h"

#include <string.h>

/* Length in bytes of the well-formed UTF-8 sequence at `p` (no overlong forms, no surrogates, nothing above U+10FFFF), or 0. */
static int sequence_length(const unsigned char *p, size_t left, unsigned *code) {
    unsigned c = p[0];
    if (c < 0x80) { *code = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF && left >= 2 && (p[1] & 0xC0) == 0x80) { *code = ((c & 0x1Fu) << 6) | (p[1] & 0x3Fu); return 2; }
    if (c >= 0xE0 && c <= 0xEF && left >= 3 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        unsigned u = ((c & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
        if (u < 0x800 || (u >= 0xD800 && u <= 0xDFFF)) return 0;
        *code = u;
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4 && left >= 4 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        unsigned u = ((c & 0x07u) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3Fu);
        if (u < 0x10000 || u > 0x10FFFF) return 0;
        *code = u;
        return 4;
    }
    return 0;
}

IntegrationContentVerdict integration_content_check(const char *op, const char *text, const char **reason) {
    const char *why = NULL;
    if (!op || strcmp(op, "send_message") != 0) why = "only a text message goes out unattended";
    else if (!text || !*text) why = "the message is empty";
    else if (strlen(text) > INTEGRATION_TEXT_MAX_BYTES) why = "the message is longer than 4096 bytes";
    else {
        const unsigned char *p = (const unsigned char *)text;
        size_t left = strlen(text);
        while (left > 0 && !why) {
            unsigned code = 0;
            int n = sequence_length(p, left, &code);
            if (n == 0) why = "the message is not valid UTF-8";
            else if ((code < 0x20 && code != '\n' && code != '\t') || code == 0x7F || (code >= 0x80 && code < 0xA0)) why = "the message holds a control character";
            p += n;
            left -= (size_t)n;
        }
    }
    if (reason) *reason = why;
    return why ? INTEGRATION_CONTENT_ASK : INTEGRATION_CONTENT_UNATTENDED;
}
