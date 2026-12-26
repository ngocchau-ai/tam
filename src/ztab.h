// Shared by every reader: maps a compressed table and produces any byte range of the BF16 GGUF file it stands for.
#pragma once
#include "codec5.h"
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>
#ifdef __AVX2__ // only builds that use AVX2 need this check
#include <cpuid.h>
#include <immintrin.h>
__attribute__((target("xsave"))) static bool cpu_ok() {
    unsigned a, b, c, d; if (!__get_cpuid(1, &a, &b, &c, &d)) return false;
    const unsigned need = 1u << 12 | 1u << 27 | 1u << 28 | 1u << 29; // FMA, OSXSAVE, AVX, F16C
    if ((c & need) != need || (_xgetbv(0) & 6) != 6) return false;
    return __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & 1u << 5); // AVX2
}
#else
static bool cpu_ok() { return true; }
#endif

struct ZTable {
    Tab T; Tab4 T4[2]; Tab5 T5; Head H; Head4 H4; Head5 H5; int version = 3; uint32_t width = 128; // values per row
    const uint8_t * M = nullptr; uint64_t hsize = 0, start = 0, vsize = 0;

    // returns null on success, otherwise a message
    const char * open(const uint8_t * m, uint64_t size) {
        if (!cpu_ok()) return "this program needs a CPU with AVX2, FMA and F16C";
        if (size < sizeof H) return "not a table file";
        if (!memcmp(m, "ZTAB4\0\0", 8)) return open4(m, size);
        if (!memcmp(m, "ZTAB5\0\0", 8)) return open5(m, size);
        memcpy(&H, m, sizeof H);
        if (memcmp(H.magic, "ZTAB3\0", 6)) return "not a table file";
        if (H.S < 16 || H.S > 158 || H.ghead < 24 || H.ghead > 1 << 20 || !H.rows || H.rows > 1ull << 40) return "damaged table header";
        for (auto & f : H.f) { uint32_t s = 0; for (uint16_t x : f) { if (!x) return "damaged table header"; s += x; } if (s != 16384) return "damaged table header"; }
        hsize = sizeof H; start = hsize + H.ghead;
        if (size != start + H.rows * (H.S + 2)) return "the table file is incomplete, download it again";
        if (memcmp(m + sizeof H, "GGUF", 4)) return "damaged table header";
        memcpy(T.f, H.f, sizeof T.f); T.init(); M = m; vsize = H.ghead + H.rows * 256;
        return nullptr;
    }

    const char * open4(const uint8_t * m, uint64_t size) {
        const char * bad = "damaged table header";
        if (size < sizeof H4) return "not a table file";
        memcpy(&H4, m, sizeof H4);
        if (H4.groups < 1 || H4.groups > 2 || H4.ghead < 24 || H4.ghead > 1 << 20 || !H4.rows || H4.rows > 1ull << 40) return bad;
        uint64_t n = 0, body = 0;
        for (uint32_t i = 0; i < H4.groups; ++i) {
            const Group4 & g = H4.g[i];
            if (g.S < 16 || g.S > 160 || !g.rows || g.rows > H4.rows || !T4[i].init(g)) return bad;
            n += g.rows; body += g.rows * g.S;
        }
        if (n != H4.rows) return bad;
        hsize = sizeof H4; start = hsize + H4.ghead;
        if (size != start + body) return "the table file is incomplete, download it again";
        if (memcmp(m + hsize, "GGUF", 4)) return bad;
        H.ghead = H4.ghead; H.rows = H4.rows; version = 4; M = m; vsize = H.ghead + H.rows * 256;
        return nullptr;
    }

    const char * open5(const uint8_t * m, uint64_t size) {
        const char * bad = "damaged table header";
        memcpy(&H5, m, sizeof H5);
        if (H5.width < 16 || H5.width > 128 || H5.S < 8 || H5.S > 160 || H5.ghead < 24 || H5.ghead > 1 << 20 || H5.zero || !H5.rows || H5.rows > 1ull << 40 || !T5.init(H5)) return bad;
        hsize = sizeof H5; start = hsize + H5.ghead;
        if (size != start + H5.rows * H5.S) return "the table file is incomplete, download it again";
        if (memcmp(m + hsize, "GGUF", 4)) return bad;
        H.ghead = H5.ghead; H.rows = H5.rows; width = H5.width; version = 5; M = m; vsize = H.ghead + H.rows * width * 2;
        return nullptr;
    }

    void row(uint64_t r, float * y) const {
        if (version == 5) { T5.decode(M + start + r * H5.S, H5.S, width, y); return; }
        if (version == 3) { T.decode(M + start + r * (H.S + 2), H.S, y); return; }
        const Group4 & a = H4.g[0], & b = H4.g[1];
        if (r < a.rows) T4[0].decode(M + start + r * a.S, a.S, y);
        else T4[1].decode(M + start + a.rows * a.S + (r - a.rows) * b.S, b.S, y);
    }

    // bytes [off, off + len) of the virtual BF16 GGUF file
    void read(uint64_t off, size_t len, uint8_t * o) const {
        while (len) {
            size_t n;
            if (off < H.ghead) { n = std::min<uint64_t>(len, H.ghead - off); memcpy(o, M + hsize + off, n); }
            else {
                const size_t w = width * 2; const uint64_t p = off - H.ghead, r = p / w; const size_t i = p % w; n = std::min(len, w - i);
                float y[128]; uint16_t b[128];
                row(r, y);
                for (uint32_t j = 0; j < width; ++j) { uint32_t u; memcpy(&u, &y[j], 4); u += 0x7fff + ((u >> 16) & 1); b[j] = uint16_t(u >> 16); } // round to nearest, ties to even
                memcpy(o, (uint8_t *) b + i, n);
            }
            off += n; o += n; len -= n;
        }
    }

    // decodes everything and prints a fingerprint of the virtual file; the same on every machine
    void check() const {
        const uint64_t C = 1 << 20, n = (vsize + C - 1) / C; std::atomic<uint64_t> nx{0}, sum{0}; std::vector<std::thread> th;
        const auto t0 = std::chrono::steady_clock::now();
        for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); ++t) th.emplace_back([&] {
            std::vector<uint64_t> b(C / 8);
            for (uint64_t i; (i = nx++) < n;) {
                const size_t l = std::min(C, vsize - i * C); std::fill(b.begin(), b.end(), 0); read(i * C, l, (uint8_t *) b.data());
                uint64_t h = 1469598103934665603ull ^ i; for (uint64_t x : b) { h = (h ^ x) * 1099511628211ull; h ^= h >> 29; }
                sum += h;
            } });
        for (auto & t : th) t.join();
        printf("fingerprint %016llx, %llu rows, %.0fs\n", (unsigned long long) sum.load(), (unsigned long long) H.rows, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
};
static const char * USAGE = "usage:\n  %s <table.z3> -- <llama.cpp program> [its options]   run llama.cpp with this table\n  %s <table.z3> --mount <%s>                  only show the table as ple.gguf until Ctrl+C\n  %s <table.z3> --check                               read the whole table and print its fingerprint\n";
