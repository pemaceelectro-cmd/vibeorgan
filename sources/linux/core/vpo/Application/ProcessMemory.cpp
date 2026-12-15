#include "ProcessMemory.h"

#include <cstdio>
#include <cstring>

namespace vpo {
double processMemoryMb() noexcept {
    // RssAnon is the resident memory private to the process (heap, stacks, organ data),
    // the closest Linux figure to the private bytes reported on Windows.
    std::FILE *status = std::fopen("/proc/self/status", "r");
    if (!status)
        return 0;
    char line[256];
    double result = 0;
    while (std::fgets(line, sizeof line, status)) {
        unsigned long kb = 0;
        if (std::strncmp(line, "RssAnon:", 8) == 0 && std::sscanf(line + 8, "%lu", &kb) == 1) {
            result = kb / 1024.;
            break;
        }
    }
    std::fclose(status);
    return result;
}
}
