// Keeps /switch/pksm/log.txt: what PKSM-NX was doing last, and where it crashed if it did. Started afresh every time. The preview has no log.
#pragma once
namespace crash
{
#ifdef __SWITCH__
void start(const char* version);
void step(const char* what);
#else
inline void start(const char*) {}
inline void step(const char*) {}
#endif
}
