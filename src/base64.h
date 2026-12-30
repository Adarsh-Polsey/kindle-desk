#pragma once

#include <stddef.h>
#include <stdint.h>

// Writes 4 characters for every 3 bytes and a NUL. Returns the length without it.
size_t base64_encode(char *out, const uint8_t *in, size_t len);

// Decodes up to the end or the first character that is not base64. `out` may be `in`.
size_t base64_decode(uint8_t *out, const char *in);
