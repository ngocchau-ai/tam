// Shared by every reader: maps a compressed table and produces any byte range of the BF16 GGUF file it stands for.
#pragma once
#include "codec.h"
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
    Tab T; Head H; const uint8_t * M = nullptr; uint64_t start = 0, vsize = 0;

    // returns null on success, otherwise a message
    const char * open(const uint8_t * m, uint64_t size) {
        if (!cpu_ok()) return "this program needs a CPU with AVX2, FMA and F16C";
        if (size < sizeof H) return "not a table file";
        memcpy(&H, m, sizeof H);
        if (memcmp(H.magic, "ZTAB3\0", 6)) return "not a table file";
        if (H.S < 16 || H.S > 158 || H.ghead < 24 || H.ghead > 1 << 20 || !H.rows || H.rows > 1ull << 40) return "damaged table header";
        for (auto & f : H.f) { uint32_t s = 0; for (uint16_t x : f) { if (!x) return "damaged table header"; s += x; } if (s != 16384) return "damaged table header"; }
        start = sizeof H + H.ghead;
        if (size != start + H.rows * (H.S + 2)) return "the table file is incomplete, download it again";
        if (memcmp(m + sizeof H, "GGUF", 4)) return "damaged table header";
        memcpy(T.f, H.f, sizeof T.f); T.init(); M = m; vsize = H.ghead + H.rows * 256;
        return nullptr;
    }

    // bytes [off, off + len) of the virtual BF16 GGUF file
    void read(uint64_t off, size_t len, uint8_t * o) const {
        while (len) {
            size_t n;
            if (off < H.ghead) { n = std::min<uint64_t>(len, H.ghead - off); memcpy(o, M + sizeof H + off, n); }
            else {
                const uint64_t p = off - H.ghead, r = p / 256; const size_t i = p % 256; n = std::min(len, 256 - i);
                float y[128]; uint16_t b[128];
                T.decode(M + start + r * (H.S + 2), H.S, y);
                for (int j = 0; j < 128; ++j) { uint32_t u; memcpy(&u, &y[j], 4); u += 0x7fff + ((u >> 16) & 1); b[j] = uint16_t(u >> 16); } // round to nearest, ties to even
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
