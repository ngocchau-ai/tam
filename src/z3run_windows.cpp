// Windows reader: shows a compressed table as X:\ple.gguf through the Dokan driver (loaded at run time) and optionally runs llama.cpp with it.
#define UNICODE
#define _UNICODE
#include "dokan/dokan.h"
#include <shellapi.h>
#undef min
#undef max
#include "ztab.h"
static ZTable Z; static const wchar_t * NAME = L"ple.gguf"; static HANDLE ready;
static bool isroot(LPCWSTR p) { return !wcscmp(p, L"\\"); } static bool isfile(LPCWSTR p) { return p[0] == L'\\' && !_wcsicmp(p + 1, NAME); }
static const FILETIME FT = {0xD53E8000, 0x019DB1DE}; // 1970-01-01
static NTSTATUS DOKAN_CALLBACK zcreate(LPCWSTR p, PDOKAN_IO_SECURITY_CONTEXT, ACCESS_MASK acc, ULONG, ULONG, ULONG disp, ULONG opt, PDOKAN_FILE_INFO i) {
    if (isroot(p)) { if (opt & FILE_NON_DIRECTORY_FILE) return STATUS_FILE_IS_A_DIRECTORY; i->IsDirectory = TRUE; return STATUS_SUCCESS; }
    if (!isfile(p)) return disp == FILE_OPEN || disp == FILE_OVERWRITE ? STATUS_OBJECT_NAME_NOT_FOUND : STATUS_ACCESS_DENIED;
    if (acc & (FILE_WRITE_DATA | FILE_APPEND_DATA | GENERIC_WRITE | DELETE)) return STATUS_ACCESS_DENIED; if (opt & FILE_DIRECTORY_FILE) return STATUS_NOT_A_DIRECTORY; if (disp == FILE_CREATE) return STATUS_OBJECT_NAME_COLLISION; return disp == FILE_OPEN || disp == FILE_OPEN_IF ? STATUS_SUCCESS : STATUS_ACCESS_DENIED; }
static void DOKAN_CALLBACK znone(LPCWSTR, PDOKAN_FILE_INFO) {}
static NTSTATUS DOKAN_CALLBACK zread(LPCWSTR p, LPVOID b, DWORD n, LPDWORD got, LONGLONG off, PDOKAN_FILE_INFO) { *got = 0; if (!isfile(p)) return STATUS_INVALID_DEVICE_REQUEST; if (off < 0) return STATUS_INVALID_PARAMETER; if ((uint64_t) off >= Z.vsize) return STATUS_END_OF_FILE;
    const DWORD l = (DWORD) std::min<uint64_t>(n, Z.vsize - off); Z.read(off, l, (uint8_t *) b); *got = l; return STATUS_SUCCESS; }
static NTSTATUS DOKAN_CALLBACK zinfo(LPCWSTR p, LPBY_HANDLE_FILE_INFORMATION o, PDOKAN_FILE_INFO) { memset(o, 0, sizeof *o); const bool r = isroot(p); if (!r && !isfile(p)) return STATUS_OBJECT_NAME_NOT_FOUND; o->dwFileAttributes = r ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_READONLY; o->ftCreationTime = o->ftLastAccessTime = o->ftLastWriteTime = FT; o->nNumberOfLinks = 1; o->dwVolumeSerialNumber = 0x5A33; o->nFileIndexLow = r ? 1 : 2; if (!r) { o->nFileSizeHigh = DWORD(Z.vsize >> 32); o->nFileSizeLow = DWORD(Z.vsize); } return STATUS_SUCCESS; }
static NTSTATUS DOKAN_CALLBACK zfind(LPCWSTR p, PFillFindData add, PDOKAN_FILE_INFO i) { if (!isroot(p)) return STATUS_OBJECT_NAME_NOT_FOUND; WIN32_FIND_DATAW f = {}; f.dwFileAttributes = FILE_ATTRIBUTE_READONLY; f.ftCreationTime = f.ftLastAccessTime = f.ftLastWriteTime = FT; f.nFileSizeHigh = DWORD(Z.vsize >> 32); f.nFileSizeLow = DWORD(Z.vsize); wcscpy(f.cFileName, NAME); add(&f, i); return STATUS_SUCCESS; }
static NTSTATUS DOKAN_CALLBACK zspace(PULONGLONG a, PULONGLONG t, PULONGLONG f, PDOKAN_FILE_INFO) { *a = *f = 0; *t = Z.vsize; return STATUS_SUCCESS; }
static NTSTATUS DOKAN_CALLBACK zvol(LPWSTR n, DWORD ns, LPDWORD sn, LPDWORD ml, LPDWORD fl, LPWSTR fs, DWORD fss, PDOKAN_FILE_INFO) { wcsncpy(n, L"z3", ns); if (sn) *sn = 0x5A33; if (ml) *ml = 255; if (fl) *fl = FILE_READ_ONLY_VOLUME | FILE_UNICODE_ON_DISK | FILE_CASE_PRESERVED_NAMES; wcsncpy(fs, L"NTFS", fss); return STATUS_SUCCESS; }
static NTSTATUS DOKAN_CALLBACK zmounted(LPCWSTR, PDOKAN_FILE_INFO) { SetEvent(ready); return STATUS_SUCCESS; }
static HANDLE stop; static bool running; static BOOL WINAPI onctrl(DWORD) { if (!running) SetEvent(stop); return TRUE; } // while llama.cpp runs it handles Ctrl+C itself
static std::wstring quote(const std::wstring & a) { if (!a.empty() && a.find_first_of(L" \t\"") == a.npos) return a; std::wstring o = L"\""; size_t bs = 0; for (wchar_t c : a) { if (c == L'\\') { ++bs; o += c; continue; } if (c == L'"') o.append(bs + 1, L'\\'); bs = 0; o += c; } o.append(bs, L'\\'); return o + L"\""; }
static int fail(const char * m) { fprintf(stderr, "%s (Windows error %lu)\n", m, GetLastError()); return 1; }
int main() { int c; wchar_t ** v = CommandLineToArgvW(GetCommandLineW(), &c); const std::wstring a = c > 2 ? v[2] : L"";
    if (!(a == L"--check" || (a == L"--mount" && c == 4) || (a == L"--" && c > 3))) { fprintf(stderr, USAGE, "z3run", "z3run", "drive letter, e.g. Z:", "z3run"); return 2; }
    HANDLE f = CreateFileW(v[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr); LARGE_INTEGER sz; if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &sz)) return fail("cannot open the table"); HANDLE mp = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr); const uint8_t * m = mp ? (const uint8_t *) MapViewOfFile(mp, FILE_MAP_READ, 0, 0, 0) : nullptr; if (!m) return fail("cannot map the table");
    if (const char * e = Z.open(m, sz.QuadPart)) return fprintf(stderr, "%s\n", e), 1; if (a == L"--check") return Z.check(), 0;
    HMODULE d = LoadLibraryExW(L"dokan2.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!d) { fprintf(stderr, "The Dokan driver is not installed. Install Dokan 2 from https://github.com/dokan-dev/dokany/releases and try again.\n"); return 1; }
#define FN(n) auto p##n = (decltype(&n)) (void *) GetProcAddress(d, #n); if (!p##n) return fail("unsupported Dokan version")
    FN(DokanInit); FN(DokanShutdown); FN(DokanCreateFileSystem); FN(DokanCloseHandle); FN(DokanWaitForFileSystemClosed);
    std::wstring at; if (a == L"--mount") at = v[3]; else { const DWORD used = GetLogicalDrives(); for (wchar_t l = L'Z'; l >= L'D' && at.empty(); --l) if (!(used >> (l - L'A') & 1)) at = std::wstring(1, l) + L":"; if (at.empty()) return fputs("no free drive letter\n", stderr), 1; } if (at.size() == 2 && at[1] == L':') at += L"\\";
    ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); stop = CreateEventW(nullptr, TRUE, FALSE, nullptr); running = a == L"--"; SetConsoleCtrlHandler(onctrl, TRUE);
    DOKAN_OPERATIONS op = {}; op.ZwCreateFile = zcreate; op.Cleanup = znone; op.CloseFile = znone; op.ReadFile = zread; op.GetFileInformation = zinfo; op.FindFiles = zfind; op.GetDiskFreeSpace = zspace; op.GetVolumeInformation = zvol; op.Mounted = zmounted;
    DOKAN_OPTIONS o = {}; o.Version = DOKAN_VERSION; o.Options = DOKAN_OPTION_WRITE_PROTECT; o.MountPoint = at.c_str(); o.Timeout = 60000; o.AllocationUnitSize = 4096; o.SectorSize = 4096;
    pDokanInit(); DOKAN_HANDLE h = nullptr; const int r = pDokanCreateFileSystem(&o, &op, &h); if (r != DOKAN_SUCCESS) { fprintf(stderr, "Dokan could not show the table (code %d)\n", r); pDokanShutdown(); return 1; } WaitForSingleObject(ready, 10000); const std::wstring file = at + (at.back() == L'\\' ? L"" : L"\\") + NAME; DWORD code = 0;
    if (running) { for (wchar_t * q = v[3]; *q; ++q) if (*q == L'/') *q = L'\\'; std::wstring cmd; for (int i = 3; i < c; ++i) cmd += quote(v[i]) + L" "; cmd += L"--ple " + quote(file); STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi;
        HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
        if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) { code = 1; fail("cannot start the program"); } else { AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &code); } }
    else { wprintf(L"table available at %ls (Ctrl+C to stop)\n", file.c_str()); fflush(stdout); WaitForSingleObject(stop, INFINITE); }
    pDokanCloseHandle(h); pDokanShutdown(); return (int) code; }
