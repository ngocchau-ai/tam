// Decoder of the second block format (files starting with ZTAB4): one row of S bytes -> 128 floats.
// Plain C++17, no SIMD, no platform code. The format is described in docs/FORMAT.md.
#pragma once
#include "codec.h"

// 256-state trellis. Bit 0 of the state selects even or odd values; bit 0 of the symbol selects the next state.
static inline uint8_t next4(int state, int bit) { return uint8_t((state >> 1) ^ ((state & 1) ? 0xA6 : 0) ^ (bit ? 0x79 : 0)); }

struct Group4 { uint64_t rows; uint32_t S, pad; float scale[16]; uint16_t f[2][32]; }; // rows of this group, bytes per row, scales, symbol frequencies
struct Head4 { char magic[8]; uint32_t groups, ghead; uint64_t rows; Group4 g[2]; };    // then ghead bytes of GGUF header, then the rows of each group
static_assert(sizeof(Group4) == 208 && sizeof(Head4) == 440, "unexpected padding");

struct Tab4 {
    uint16_t f[2][32]; uint32_t cum[2][33]; uint8_t look[2][16384]; float scale[16];

    // false if the header is damaged
    bool init(const Group4 & g) {
        memcpy(f, g.f, sizeof f); memcpy(scale, g.scale, sizeof scale);
        for (float x : scale) if (!(x > 0 && x < 1e6f)) return false;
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

    void decode(const uint8_t * b, int S, float * y) const {
        uint64_t range = 1ull << 60, code = 0; int state = 0, pos = 0;
        auto next = [&] { const uint64_t v = pos < S ? b[pos] : 0; ++pos; return v; }; // zeros after the end
        for (int i = 0; i < 8; ++i) code = code << 8 | next();
        const float s = scale[code >> 60]; code &= (1ull << 60) - 1; // the first 4 bits select the scale
        for (int p = 0; p < 128; ++p) {
            const int q = state & 1;
            const uint64_t r = range >> 14, v = std::min<uint64_t>(code / r, 16383);
            const int i = look[q][v];
            code -= r * cum[q][i]; range = r * f[q][i];
            while (range < 1ull << 56) { code = code << 8 | next(); range <<= 8; }
            y[p] = float(2 * (i - 16) + q);
            state = next4(state, i & 1);
        }
        hadamard64(y); hadamard64(y + 64);
        for (int j = 0; j < 128; ++j) y[j] *= s * SIGN[j];
    }
};
