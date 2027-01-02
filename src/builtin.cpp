#include "builtin.hpp"
#if defined(BUILTIN_CHECKER) && defined(__SWITCH__)
#include "crash.hpp"
#include <cstdio>
#include <switch.h>
#include <unistd.h>
extern "C" { const char* pkhex_start(void); const char* pkhex_ask(const void*, int, const void**, int*); void pkhex_stop(void); }
// Exists only while the checker starts. Still there the next time PKSM opens means that starting it ended the program.
static const char* FLAG = "sdmc:/switch/pksm/checker-starting"; static bool running = false, broken = false, touched = false;
bool builtin::made() { return true; }
const char* builtin::version() { return PKHEX_VERSION; }
bool builtin::there()
{
    static const bool failed = access(FLAG, F_OK) == 0; static bool first = true; if (first) { first = false; broken = failed; }
    return !broken && appletGetAppletType() == AppletType_Application;
}
void builtin::allow() { there(); remove(FLAG); broken = false; }
std::string builtin::ask(const std::string& request, std::string& answer)
{
    if (!there()) return "The built-in checker can't run here.";
    appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad); // what games use while loading: the processor runs faster, and the picture is standing still anyway
    chdir("romfs:/"); const char* e = nullptr; // .NET looks for its files there
    if (!running)
    {
        crash::step("checker: starting"); if (FILE* f = fopen(FLAG, "wb")) fclose(f);
        touched = true; e = pkhex_start(); if (e) broken = true; else running = true;
        remove(FLAG); crash::step(e ? e : "checker: started");
    }
    const void* d = nullptr; int n = 0; if (!e) e = pkhex_ask(request.data(), int(request.size()), &d, &n);
    chdir("sdmc:/"); appletSetCpuBoostMode(ApmCpuBoostMode_Normal); if (!e) { answer.assign(static_cast<const char*>(d), n); return ""; }
    crash::step(e); return std::string("The built-in checker had a problem. ") + e;
}
bool builtin::used() { return touched; }
void builtin::stop() { if (running) pkhex_stop(); running = false; }
#else
bool builtin::made() { return false; }
const char* builtin::version() { return ""; }
bool builtin::there() { return false; }
void builtin::allow() {}
std::string builtin::ask(const std::string&, std::string&) { return "This build has no checker of its own."; }
bool builtin::used() { return false; }
void builtin::stop() {}
#endif
