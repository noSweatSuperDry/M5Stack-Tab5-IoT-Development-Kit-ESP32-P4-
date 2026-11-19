#pragma once
#include <cstddef>
#include <cstdint>

// Standard base64 (no line breaks). Returns decoded length, or -1 on bad input / overflow.
inline int base64_decode(const char *in, uint8_t *out, size_t cap) {
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z')
            return c - 'A';
        if (c >= 'a' && c <= 'z')
            return c - 'a' + 26;
        if (c >= '0' && c <= '9')
            return c - '0' + 52;
        if (c == '+')
            return 62;
        if (c == '/')
            return 63;
        return -1;
    };
    size_t n = 0;
    uint32_t bits = 0;
    int count = 0;
    for (const char *p = in; *p && *p != '='; ++p) {
        const int v = value(*p);
        if (v < 0)
            return -1;
        bits = (bits << 6) | uint32_t(v);
        if (++count == 4) {
            if (n + 3 > cap)
                return -1;
            out[n++] = uint8_t(bits >> 16);
            out[n++] = uint8_t(bits >> 8);
            out[n++] = uint8_t(bits);
            bits = 0;
            count = 0;
        }
    }
    if (count == 1)
        return -1;
    if (count >= 2) {
        if (n + size_t(count - 1) > cap)
            return -1;
        bits <<= 6 * (4 - count);
        out[n++] = uint8_t(bits >> 16);
        if (count == 3)
            out[n++] = uint8_t(bits >> 8);
    }
    return int(n);
}
