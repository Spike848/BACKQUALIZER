// Funzioni di Windows tenute fuori da JUCE (windows.h qui non si mescola con il resto)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#pragma comment (lib, "psapi.lib")

/** Memoria privata del processo in MB (per gli autotest). */
double bqProcessMemoryMB()
{
    PROCESS_MEMORY_COUNTERS_EX pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*) &pmc, sizeof (pmc)))
        return (double) pmc.PrivateUsage / (1024.0 * 1024.0);
    return 0.0;
}
