#ifdef __SWITCH__
#include "crash.hpp"
#include <cstdarg>
#include <cstdio>
#include <unistd.h>
#include <switch.h>
static FILE* file = nullptr; static u64 base = 0;
int main(int, char**);
static void line(const char* f, ...)
{
    if (!file) return;
    va_list a; va_start(a, f); vfprintf(file, f, a); va_end(a); fputc('\n', file); fflush(file); fsync(fileno(file)); // straight to the card, so a crash can't lose it
}
void crash::start(const char* version)
{
    file = fopen("sdmc:/switch/pksm/log.txt", "wb");
    MemoryInfo m; u32 page; if (R_SUCCEEDED(svcQueryMemory(&m, &page, u64(&main)))) base = m.addr;
    const u32 v = hosversionGet(); u64 total = 0; svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    line("%s, firmware %u.%u.%u, applet type %d, %lu MB", version, HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v), int(appletGetAppletType()), total >> 20);
}
void crash::step(const char* what) { line("%s", what); }

extern "C"
{
alignas(16) u8 __nx_exception_stack[0x8000]; u64 __nx_exception_stack_size = sizeof __nx_exception_stack;
void __libnx_exception_handler(ThreadExceptionDump* e)
{
    // Every address is given from the start of the program, to look up in the symbols file of the same release.
    line("CRASH: kind %x, at +%lx, called from +%lx, address %lx, start %lx", e->error_desc, e->pc.x - base, e->lr.x - base, e->far.x, base);
    u64 fp = e->fp.x;
    for (int i = 0; i < 40 && fp && !(fp & 7); i++)
    {
        MemoryInfo m; u32 page; if (R_FAILED(svcQueryMemory(&m, &page, fp)) || !(m.perm & Perm_R)) break;
        const u64 next = reinterpret_cast<u64*>(fp)[0], back = reinterpret_cast<u64*>(fp)[1];
        line("  +%lx", back - base); if (next <= fp) break; fp = next;
    }
}
}
#endif
