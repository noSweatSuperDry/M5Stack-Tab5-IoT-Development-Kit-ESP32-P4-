// Feeds icon chunks captured from the PC agent through the firmware's base64 decoder, the way
// pc_link.cpp assembles them, and compares with the expected RGB565A8 bytes.
// Usage: icon_decode_test <chunks.txt> <expected.bin>
//   chunks.txt: one "<offset> <base64>" per line, in send order.
#include "base64.hpp"
#include "pc_link.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    FILE *f = fopen(argv[2], "rb");
    if (!f)
        return 2;
    std::vector<uint8_t> expected(pclink::ICON_MAX_BYTES);
    expected.resize(fread(expected.data(), 1, expected.size(), f));
    fclose(f);
    f = fopen(argv[1], "r");
    if (!f)
        return 2;
    std::vector<uint8_t> icon(pclink::ICON_MAX_BYTES);
    size_t received = 0;
    static char line[8192];
    int chunks = 0;
    while (fgets(line, sizeof(line), f)) {
        size_t offset = 0;
        char data[8192];
        if (sscanf(line, "%zu %8191s", &offset, data) != 2 || offset != received) {
            fprintf(stderr, "FAIL: chunk order at %zu\n", received);
            return 1;
        }
        const int n = base64_decode(data, icon.data() + offset, expected.size() - offset);
        if (n <= 0) {
            fprintf(stderr, "FAIL: decode at %zu\n", offset);
            return 1;
        }
        received += size_t(n);
        ++chunks;
    }
    fclose(f);
    if (received != expected.size() || memcmp(icon.data(), expected.data(), received) != 0) {
        fprintf(stderr, "FAIL: icon bytes differ (%zu of %zu)\n", received, expected.size());
        return 1;
    }
    // Decoder edge cases: padding, bad characters, overflow.
    uint8_t out[8];
    if (base64_decode("TWE=", out, sizeof(out)) != 2 || memcmp(out, "Ma", 2) != 0 ||
        base64_decode("TQ==", out, sizeof(out)) != 1 || base64_decode("T!==", out, sizeof(out)) != -1 ||
        base64_decode("TWFuTWFuTWFu", out, 8) != -1) {
        fprintf(stderr, "FAIL: base64 edge cases\n");
        return 1;
    }
    printf("PASS: icon decode (%d chunks, %zu bytes)\n", chunks, received);
    return 0;
}
