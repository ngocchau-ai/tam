// Shows a compressed table as an ordinary read-only BF16 GGUF file. Rows are decoded when something reads them; nothing is unpacked to disk.
#include "ztab.h"
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <linux/fuse.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <errno.h>
#include <string>
static ZTable Z; static uint64_t vsize; static const std::string name = "ple.gguf"; static int fd;
static void attr(fuse_attr & a, uint64_t ino) { memset(&a, 0, sizeof a); a.ino = ino; a.mode = ino == 1 ? S_IFDIR | 0555 : S_IFREG | 0444; a.nlink = 1; a.uid = getuid(); a.gid = getgid(); a.blksize = 4096; if (ino == 2) { a.size = vsize; a.blocks = vsize / 512; } }
static void reply(uint64_t id, int err, const void * d = nullptr, size_t n = 0) { fuse_out_header h; h.unique = id; h.error = -err; h.len = sizeof h + n; iovec v[2] = {{&h, sizeof h}, {(void *) d, n}}; if (writev(fd, v, n ? 2 : 1) < 0 && errno != ENOENT) perror("reply"); }
static void serve() { std::vector<uint8_t> buf(1 << 18), out(1 << 18); for (;;) { const ssize_t n = read(fd, buf.data(), buf.size()); if (n < 0) { if (errno == EINTR || errno == ENOENT || errno == EAGAIN) continue; if (errno != ENODEV) perror("fuse"); return; }
        const auto * h = (const fuse_in_header *) buf.data(); const uint8_t * a = buf.data() + sizeof *h; switch (h->opcode) {
        case FUSE_INIT: { const auto * i = (const fuse_init_in *) a; fuse_init_out o = {}; o.major = 7; o.minor = std::min<uint32_t>(i->minor, 31); o.max_readahead = 4096; o.flags = i->flags & (FUSE_ASYNC_READ | FUSE_PARALLEL_DIROPS); o.max_background = 64; o.congestion_threshold = 48; o.max_write = 4096; reply(h->unique, 0, &o, sizeof o); break; }
        case FUSE_GETATTR: { fuse_attr_out o = {}; o.attr_valid = 3600; attr(o.attr, h->nodeid); reply(h->unique, 0, &o, sizeof o); break; }
        case FUSE_LOOKUP: { if (h->nodeid != 1 || name != (const char *) a) { reply(h->unique, ENOENT); break; } fuse_entry_out o = {}; o.nodeid = 2; o.attr_valid = o.entry_valid = 3600; attr(o.attr, 2); reply(h->unique, 0, &o, sizeof o); break; }
        case FUSE_OPEN: case FUSE_OPENDIR: { const auto * i = (const fuse_open_in *) a; if ((i->flags & O_ACCMODE) != O_RDONLY) { reply(h->unique, EROFS); break; } fuse_open_out o = {}; o.open_flags = h->opcode == FUSE_OPEN ? FOPEN_KEEP_CACHE : 0; reply(h->unique, 0, &o, sizeof o); break; }
        case FUSE_READ: { const auto * i = (const fuse_read_in *) a; const size_t len = i->offset >= vsize ? 0 : std::min<size_t>(std::min<size_t>(i->size, out.size()), vsize - i->offset); Z.read(i->offset, len, out.data()); reply(h->unique, 0, out.data(), len); break; }
        case FUSE_READDIR: { const auto * i = (const fuse_read_in *) a; if (i->offset) { reply(h->unique, 0); break; } alignas(8) char b[512] = {}; auto * d = (fuse_dirent *) b; d->ino = 2; d->off = 1; d->type = S_IFREG >> 12; d->namelen = name.size(); memcpy(d->name, name.data(), name.size()); reply(h->unique, 0, b, FUSE_DIRENT_SIZE(d)); break; }
        case FUSE_ACCESS: case FUSE_FLUSH: case FUSE_RELEASE: case FUSE_RELEASEDIR: reply(h->unique, 0); break;
        case FUSE_STATFS: { fuse_statfs_out o = {}; o.st.bsize = 4096; o.st.namelen = 255; reply(h->unique, 0, &o, sizeof o); break; }
        case FUSE_FORGET: case FUSE_BATCH_FORGET: case FUSE_INTERRUPT: break; case FUSE_DESTROY: return; default: reply(h->unique, ENOSYS); } } }
static bool um(const char * d) { const pid_t p = fork(); if (!p) { execlp("fusermount3", "fusermount3", "-u", "-z", d, nullptr); execlp("fusermount", "fusermount", "-u", "-z", d, nullptr); _exit(127); } int s; waitpid(p, &s, 0); return !s; }
int main(int c, char ** v) { const std::string a = c > 2 ? v[2] : ""; if (!(a == "--check" || (a == "--mount" && c == 4) || (a == "--" && c > 3))) { fprintf(stderr, USAGE, v[0], v[0], "empty folder", v[0]); return 2; }
    const int in = open(v[1], O_RDONLY | O_CLOEXEC); struct stat s; if (in < 0 || fstat(in, &s)) return perror(v[1]), 1; void * m = mmap(nullptr, s.st_size, PROT_READ, MAP_SHARED, in, 0); if (m == MAP_FAILED) return perror("mmap"), 1; if (const char * e = Z.open((const uint8_t *) m, s.st_size)) return fprintf(stderr, "%s: %s\n", v[1], e), 1; vsize = Z.vsize;
    if (a == "--check") return Z.check(), 0;
    madvise(m, s.st_size, MADV_RANDOM); char tmp[] = "/tmp/z3-XXXXXX"; const bool run = a == "--"; const char * dir = run ? mkdtemp(tmp) : v[3]; if (!dir) return perror("temporary folder"), 1;
    int sv[2]; if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) return perror("socketpair"), 1; const pid_t p = fork();
    if (!p) { close(sv[1]); char e[16]; snprintf(e, sizeof e, "%d", sv[0]); setenv("_FUSE_COMMFD", e, 1); for (const char * f : {"fusermount3", "fusermount"}) execlp(f, f, "-o", "ro,fsname=z3,subtype=z3", "--", dir, nullptr); fprintf(stderr, "fusermount3 not found: install the fuse3 package\n"); _exit(127); }
    close(sv[0]); char d; alignas(cmsghdr) char cb[CMSG_SPACE(4)]; iovec io = {&d, 1}; msghdr mh = {}; mh.msg_iov = &io; mh.msg_iovlen = 1; mh.msg_control = cb; mh.msg_controllen = sizeof cb; const ssize_t g = recvmsg(sv[1], &mh, MSG_CMSG_CLOEXEC); close(sv[1]); waitpid(p, nullptr, 0); if (g <= 0 || !CMSG_FIRSTHDR(&mh)) { fprintf(stderr, "could not show the table (is /dev/fuse available?)\n"); if (run) rmdir(dir); return 1; } memcpy(&fd, CMSG_DATA(CMSG_FIRSTHDR(&mh)), 4);
    if (!run) { sigset_t ss; sigemptyset(&ss); for (int g : {SIGINT, SIGTERM, SIGHUP}) sigaddset(&ss, g); pthread_sigmask(SIG_BLOCK, &ss, nullptr); }
    for (int i = 0; i < 8; ++i) std::thread(serve).detach(); const std::string file = std::string(dir) + "/" + name; int code = 0;
    if (run) { signal(SIGINT, SIG_IGN); signal(SIGQUIT, SIG_IGN); std::vector<char *> x(v + 3, v + c); std::string o = "--ple"; x.push_back(&o[0]); std::string f = file; x.push_back(&f[0]); x.push_back(nullptr); const pid_t q = fork(); if (!q) { signal(SIGINT, SIG_DFL); signal(SIGQUIT, SIG_DFL); execvp(x[0], x.data()); perror(x[0]); _exit(127); }
        static pid_t kid; kid = q; signal(SIGTERM, [](int) { kill(kid, SIGTERM); }); signal(SIGHUP, [](int) { kill(kid, SIGHUP); }); int st = 0; while (waitpid(q, &st, 0) < 0 && errno == EINTR) {} code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st); }
    else { sigset_t ss; sigemptyset(&ss); for (int g : {SIGINT, SIGTERM, SIGHUP}) sigaddset(&ss, g); printf("table available at %s (Ctrl+C to stop)\n", file.c_str()); fflush(stdout); pthread_sigmask(SIG_BLOCK, &ss, nullptr); int g; sigwait(&ss, &g); }
    um(dir); if (run) rmdir(dir); fflush(stdout); _exit(code); }
