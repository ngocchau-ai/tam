// Decoder of the third block format (files starting with ZTAB5): one row of S bytes -> `width` small integers.
// For tables whose rows the model normalises after lookup, so no scale is stored. Plain C++17, no SIMD, no platform code. The format is described in docs/FORMAT.md.
#pragma once
#include "codec4.h"

struct Head5 { char magic[8]; uint32_t width, S, ghead, zero; uint64_t rows; uint16_t f[2][32]; }; // values per row, bytes per row, ...; then ghead bytes of GGUF header, then rows * S bytes
static_assert(sizeof(Head5) == 160, "unexpected padding");

struct Tab5 {
    uint16_t f[2][32]; uint32_t cum[2][33]; uint8_t look[2][16384];

    // false if the header is damaged
    bool init(const Head5 & h) {
        memcpy(f, h.f, sizeof f);
        for (int q = 0; q < 2; ++q) {
            uint32_t c = 0;
            for (int y = 0; y < 32; ++y) {
                cum[q][y] = c;
                if (c + f[q][y] > 16384) return false;
                for (int i = 0; i < f[q][y]; ++i) look[q][c++] = uint8_t(y);
            }
            cum[q][32] = c;
            if (c != 16384) return false;
        }
        return true;
    }

    void decode(const uint8_t * b, int S, int width, float * y) const {
        uint64_t range = ~0ull, code = 0; int state = 0, pos = 0;
        auto next = [&] { const uint64_t v = pos < S ? b[pos] : 0; ++pos; return v; }; // zeros after the end
        for (int i = 0; i < 8; ++i) code = code << 8 | next();
        for (int p = 0; p < width; ++p) {
            const int q = state & 1;
            const uint64_t r = range >> 14, v = std::min<uint64_t>(code / r, 16383);
            const int i = look[q][v];
            code -= r * cum[q][i]; range = r * f[q][i];
            while (range < 1ull << 56) { code = code << 8 | next(); range <<= 8; }
            y[p] = float(2 * (i - 16) + q);
            state = next4(state, i & 1);
        }
    }
};
