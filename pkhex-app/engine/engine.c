// PKHeX inside PKSM-NX: starts .NET (mono-nx) once, and then hands requests to the checker. Everything runs on the thread that asks.
// Based on main.c, core.c and heap.c of mono-nx (github.com/exelix11/mono-nx).
#include "core.h"
#include <switch.h>
extern u32 __nx_applet_exit_mode;
void mono_nx_jit_force_dispose(void); void mono_nx_fakemmap_release(void); void mono_nx_fakemmap_init(intptr_t, intptr_t);

// .NET needs memory of its own, set aside before anything else runs. In the Album there is too little for that, so it gets none there.
void __libnx_initheap(void)
{
    void* addr; size_t size = 0, total = 0, used = 0;
    if (envHasHeapOverride()) { addr = envGetHeapOverrideAddr(); size = envGetHeapOverrideSize(); }
    else
    {
        svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0); svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
        if (total > used + 0x200000) size = (total - used - 0x200000) & ~0x1FFFFF;
        if (!size) size = 0x20000000;
        if (R_FAILED(svcSetHeapSize(&addr, size))) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
    }
    intptr_t end = (intptr_t)addr + size, split = end;
    if (size >= 0x60000000) split = (end - 0x40000000) & ~(intptr_t)0x3FFFFF; // 1 GB of the 3
    extern char *fake_heap_start, *fake_heap_end; fake_heap_start = addr; fake_heap_end = (char*)split;
    if (split != end) mono_nx_fakemmap_init(split, end);
}
void heap_debug(void) {}

static const void* asked; static int askedSize; static uint8_t* answer; static int answerSize; static char problem[300];
static MonoMethod* handle; static MonoDomain* domain;
// The checker calls these.
int pk_asked(uint8_t* to) { if (to) memcpy(to, asked, askedSize); return askedSize; }
void pk_answer(const uint8_t* from, int size) { free(answer); answer = malloc(size ? size : 1); answerSize = answer ? size : 0; if (answer) memcpy(answer, from, size); }

static void onLog(const char* domainName, const char* level, const char* text, mono_bool fatal, void* data)
{
    if (!fatal) return; // the last words before .NET ends the program
    FILE* f = fopen("sdmc:/switch/pksm/checker-log.txt", "ab"); if (f) { fprintf(f, "%s\n", text); fclose(f); }
}
static const char* say(MonoObject* exception)
{
    MonoObject* second = NULL; MonoString* s = mono_object_to_string(exception, &second); char* t = s && !second ? mono_string_to_utf8(s) : NULL;
    snprintf(problem, sizeof problem, "%s", t ? t : "It gave no reason."); if (t) mono_free(t);
    return problem;
}
const char* pkhex_start(void)
{
    csrngInitialize();
    if (!io_init_libicu("romfs:/pkhex/icudt77l.dat", false)) return "Its language data didn't load.";
    mono_set_dirs("/pkhex", "/pkhex"); // on romfs, which the caller has made the current device
    mono_jit_set_aot_mode(MONO_AOT_MODE_INTERP_ONLY);
    mono_dl_fallback_register(dlshim_loadLibrary, dlshim_getSymbol, dlshim_closeLibrary, NULL);
    mono_trace_set_log_handler(onLog, NULL); mono_trace_set_level_string("error");
    if (!(domain = mono_jit_init("pksm"))) return ".NET didn't start.";
    MonoAssembly* a = mono_domain_assembly_open(domain, "/pkhex/program.dll"); if (!a) return "Its program didn't load.";
    char* args[] = {"/pkhex/program.dll"}; if (mono_jit_exec(domain, a, 1, args) != 7) return "Its program didn't start.";
    MonoClass* c = mono_class_from_name(mono_assembly_get_image(a), "", "Built"); handle = c ? mono_class_get_method_from_name(c, "Handle", 0) : NULL;
    return handle ? NULL : "Its program is a different version.";
}
const char* pkhex_ask(const void* request, int size, const void** result, int* resultSize)
{
    asked = request; askedSize = size; answerSize = -1; MonoObject* exception = NULL;
    mono_runtime_invoke(handle, NULL, NULL, &exception); if (exception) return say(exception);
    if (answerSize < 0) return "It gave no answer.";
    *result = answer; *resultSize = answerSize; return NULL;
}
// .NET can't be started a second time in the same program, so the Homebrew Menu, which would stay open behind it, ends too.
void pkhex_stop(void) { mono_nx_jit_force_dispose(); mono_nx_fakemmap_release(); csrngExit(); __nx_applet_exit_mode = 1; }
