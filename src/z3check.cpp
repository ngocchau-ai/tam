// Portable command-line decoder for ports and tests: no FUSE, no Dokan, no SIMD. Builds on any little-endian POSIX system, including macOS and ARM.
//   z3check <table.z3>              decode everything and print the fingerprint
//   z3check <table.z3> <out.gguf>   also write the BF16 GGUF file (large: 256 bytes per block)
#include "ztab.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
int main(int c, char ** v) {
    if (c < 2 || c > 3) { fprintf(stderr, "usage: %s <table.z3> [out.gguf]\n", v[0]); return 2; }
    const int fd = open(v[1], O_RDONLY); struct stat s;
    if (fd < 0 || fstat(fd, &s) || !s.st_size) { fprintf(stderr, "cannot open %s\n", v[1]); return 1; }
    void * m = mmap(nullptr, s.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (m == MAP_FAILED) { perror("mmap"); return 1; }
    static ZTable Z;
    if (const char * e = Z.open((const uint8_t *) m, s.st_size)) { fprintf(stderr, "%s: %s\n", v[1], e); return 1; }
    Z.check();
    if (c == 3) {
        FILE * o = fopen(v[2], "wb"); if (!o) { perror(v[2]); return 1; }
        std::vector<uint8_t> b(1 << 20);
        for (uint64_t a = 0; a < Z.vsize; a += b.size()) { const size_t n = std::min<uint64_t>(b.size(), Z.vsize - a); Z.read(a, n, b.data()); if (fwrite(b.data(), 1, n, o) != n) { fprintf(stderr, "write failed\n"); return 1; } }
        if (fclose(o)) { fprintf(stderr, "write failed\n"); return 1; }
    }
    return 0;
}
