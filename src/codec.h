// Tam block decoder: one compressed block -> 128 floats. Plain C++17, no SIMD, no platform code. The format is described in docs/FORMAT.md.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Fixed sign pattern applied after the transform.
static const float SIGN[128] = {
    1, -1, 1, 1, -1, 1, -1, 1, -1, 1, 1, 1, 1, 1, 1, -1, 1, -1, -1, 1, 1, 1, -1, 1, 1, 1, 1, 1, 1, 1, -1, -1, 1, 
    -1, 1, -1, 1, -1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, 1, 1, -1, -1, -1, 1, -1, 1, 1, 1, -1, 1, -1, 1, 1, -1, -1, 
    -1, 1, -1, 1, -1, -1, -1, 1, 1, 1, 1, 1, -1, 1, 1, -1, 1, 1, -1, 1, -1, -1, 1, -1, -1, -1, -1, 1, -1, 1, 1, 
    -1, 1, -1, 1, 1, 1, -1, 1, -1, -1, 1, -1, -1, 1, 1, -1, -1, 1, 1, -1, -1, 1, -1, 1, 1, 1, 1, -1, -1, -1, -1, 
    -1};

// Four-state trellis: the next state depends on the parity of the symbol.
static const uint8_t NEXT[4][2] = {{0, 2}, {2, 0}, {1, 3}, {3, 1}};

static inline float fp16_to_fp32(uint16_t h) {
    const uint32_t s = uint32_t(h & 0x8000) << 16; uint32_t e = h >> 10 & 31, m = h & 1023, f;
    if (e == 31) f = s | 0x7F800000u | m << 13;
    else if (e) f = s | (e + 112) << 23 | m << 13;
    else if (!m) f = s;
    else { e = 1; while (!(m & 1024)) { m <<= 1; --e; } f = s | (e + 112) << 23 | (m & 1023) << 13; }
    float o; memcpy(&o, &f, 4); return o;
}

// Orthonormal 64-point Walsh-Hadamard transform.
static inline void hadamard64(float * a) {
    for (int h = 1; h < 64; h <<= 1)
        for (int i = 0; i < 64; i += h << 1)
            for (int j = i; j < i + h; ++j) { const float u = a[j], v = a[j + h]; a[j] = u + v; a[j + h] = u - v; }
    for (int i = 0; i < 64; ++i) a[i] *= 0.125f;
}

// Decoding tables. f comes from the file header: 31 symbol frequencies for each of the 4 states, each set summing to 16384.
struct Tab {
    uint16_t f[4][31]; uint32_t cum[4][32]; uint8_t look[4][16384];

    void init() {
        for (int s = 0; s < 4; ++s) {
            uint32_t c = 0;
            for (int y = 0; y < 31; ++y) { cum[s][y] = c; for (int i = 0; i < f[s][y] && c < 16384; ++i) look[s][c++] = uint8_t(y); }
            cum[s][31] = c;
            if (c != 16384) { fprintf(stderr, "bad table\n"); exit(1); }
        }
    }

    // b: 2 bytes of half-precision scale, then S bytes of range-coded symbols
    void decode(const uint8_t * b, int S, float * y) const {
        uint16_t h; memcpy(&h, b, 2);
        const float scale = fp16_to_fp32(h);
        const uint8_t * q = b + 2;
        uint64_t range = ~0ull, code = 0; int state = 0, pos = 0;
        auto next = [&] { const uint64_t v = pos < S ? q[pos] : 0; ++pos; return v; }; // zeros after the end
        for (int i = 0; i < 8; ++i) code = code << 8 | next();
        for (int p = 0; p < 128; ++p) {
            const uint64_t r = range >> 14, v = std::min<uint64_t>(code / r, 16383);
            const int i = look[state][v];
            code -= r * cum[state][i]; range = r * f[state][i];
            while (range < 1ull << 56) { code = code << 8 | next(); range <<= 8; }
            const int k = i - 15;
            y[p] = float(2*k - (state >= 2 ? (k > 0) - (k < 0) : 0));
            state = NEXT[state][k & 1];
        }
        hadamard64(y); hadamard64(y + 64);
        for (int j = 0; j < 128; ++j) y[j] *= scale * SIGN[j];
    }
};

struct Head { char magic[8]; uint32_t S, ghead; uint64_t rows; uint16_t f[4][31]; }; // then ghead bytes of GGUF header, then rows * (2 + S) bytes
static_assert(sizeof(Head) == 272, "unexpected padding");
