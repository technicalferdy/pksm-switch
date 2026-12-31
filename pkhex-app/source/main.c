// Starts the C# program, and writes each step to /switch/pksm/pkhex-log-<kind>.txt as it happens, so that a crash leaves its place behind.
// Based on main.c of mono-nx (github.com/exelix11/mono-nx).
#include "core.h"
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>
#ifndef KIND
#define KIND "unknown"
#endif
static FILE* logFile; static int lines;
void pk_log(const char* f, ...)
{
    if (!logFile || lines > 4000) return;
    lines++; va_list a; va_start(a, f); vfprintf(logFile, f, a); va_end(a); fputc('\n', logFile); fflush(logFile); fsync(fileno(logFile));
}
void pk_mark(int n) { pk_log("C# step %d", n); }
static void monoLog(const char* domain, const char* level, const char* text, mono_bool fatal, void* data)
{
    pk_log("mono %s %s%s: %s", domain ? domain : "", level ? level : "", fatal ? " FATAL" : "", text);
}
static void monoPrint(const char* text, mono_bool isOut) { pk_log("mono says: %s", text); }

static uint64_t base;
static uint64_t regionOf(uint64_t at, uint32_t* perm)
{
    MemoryInfo m; u32 page; if (R_FAILED(svcQueryMemory(&m, &page, at))) return 0;
    if (perm) *perm = m.perm;
    return m.addr;
}
alignas(16) u8 __nx_exception_stack[0x10000]; u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);
#ifndef NO_HANDLER
void __libnx_exception_handler(ThreadExceptionDump* e)
{
    lines = 0; pk_log("CRASH: kind %x, pc %lx (+%lx), lr %lx (+%lx), sp %lx, address %lx, esr %x, base %lx", e->error_desc, e->pc.x, e->pc.x - base, e->lr.x, e->lr.x - base, e->sp.x, e->far.x, e->esr, base);
    for (int i = 0; i < 29; i += 4) pk_log("x%d: %lx %lx %lx %lx", i, e->cpu_gprs[i].x, i + 1 < 29 ? e->cpu_gprs[i + 1].x : 0, i + 2 < 29 ? e->cpu_gprs[i + 2].x : 0, i + 3 < 29 ? e->cpu_gprs[i + 3].x : 0);
    uint64_t fp = e->fp.x;
    for (int i = 0; i < 60 && fp && !(fp & 7); i++)
    {
        uint32_t perm = 0; regionOf(fp, &perm); if (!(perm & Perm_R)) break;
        uint64_t next = ((uint64_t*)fp)[0], back = ((uint64_t*)fp)[1];
        pk_log("from +%lx", back - base); if (next <= fp) break; fp = next;
    }
    fclose(logFile); logFile = NULL;
}
#endif

#define STATIC_MONO_SYM(x) do { extern void* x; mono_aot_register_module(x); } while (0)
int main(int argc, char* argv[])
{
    mkdir("sdmc:/switch/pksm", 0777); logFile = fopen("sdmc:/switch/pksm/pkhex-log-" KIND ".txt", "wb");
    base = regionOf((uint64_t)&main, NULL);
    u64 total = 0, used = 0; svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0); svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    const u32 v = hosversionGet();
    pk_log("PKHeX test 3, " KIND "\nfirmware %u.%u.%u, applet type %d, memory %lu of %lu MB, base %lx, args %d", HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v), (int)appletGetAppletType(), used >> 20, total >> 20, base, argc);
    pk_log("romfs %x", romfsInit());
    pk_log("chdir %d", chdir("romfs:/"));
    if (!application_initialize("romfs:/aot_config.ini")) { pk_log("application_initialize failed"); return 1; }
    pk_log("settings read");
#ifdef PK_INTERP
    mono_jit_set_aot_mode(MONO_AOT_MODE_INTERP_ONLY);
#else
    #include "mono_symbols.h"
    pk_log("compiled code registered");
    mono_jit_set_aot_mode(MONO_AOT_MODE_FULL);
#endif
    application_configure_mono();
    mono_trace_set_log_handler(monoLog, NULL); mono_trace_set_print_handler(monoPrint); mono_trace_set_printerr_handler(monoPrint);
    mono_trace_set_mask_string("asm,aot,dll"); mono_trace_set_level_string("info");
    pk_log("starting mono");
    MonoDomain* domain = mono_jit_init("embedded_mono");
    pk_log("mono started: %d", domain != NULL); if (!domain) return 1;
    MonoAssembly* assembly = mono_domain_assembly_open(domain, g_config.default_assembly);
    pk_log("program loaded: %d", assembly != NULL); if (!assembly) fatal_error("Failed to load the program");
    char* args[] = {g_config.default_assembly};
    const int result = mono_jit_exec(domain, assembly, 1, args);
    pk_log("program ended: %d", result);
    mono_jit_cleanup(domain); romfsExit(); application_terminate(); return 0;
}
