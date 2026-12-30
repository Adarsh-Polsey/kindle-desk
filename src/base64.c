#include "base64.h"

static const char SET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t base64_encode(char *out, const uint8_t *in, size_t len)
{
    char *o = out;
    for (size_t i = 0; i < len; i += 3) {
        size_t left = len - i;
        uint32_t v = (uint32_t)in[i] << 16 | (left > 1 ? (uint32_t)in[i + 1] << 8 : 0) | (left > 2 ? in[i + 2] : 0);
        *o++ = SET[v >> 18];
        *o++ = SET[v >> 12 & 63];
        *o++ = left > 1 ? SET[v >> 6 & 63] : '=';
        *o++ = left > 2 ? SET[v & 63] : '=';
    }
    *o = 0;
    return (size_t)(o - out);
}

static int value(char c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A'
         : c >= 'a' && c <= 'z' ? c - 'a' + 26
         : c >= '0' && c <= '9' ? c - '0' + 52
         : c == '+'             ? 62
         : c == '/'             ? 63
                                : -1;
}

size_t base64_decode(uint8_t *out, const char *in)
{
    size_t n = 0;
    uint32_t bits = 0;
    int have = 0;
    for (int v; (v = value(*in)) >= 0; in++) {
        bits = bits << 6 | (uint32_t)v;
        have += 6;
        if (have >= 8) {
            have -= 8;
            out[n++] = (uint8_t)(bits >> have);
        }
    }
    return n;
}
