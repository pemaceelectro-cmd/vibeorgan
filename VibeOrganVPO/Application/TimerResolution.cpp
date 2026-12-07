#include "TimerResolution.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <timeapi.h>
#endif

namespace vpo {
namespace {
#ifdef _WIN32
constexpr UINT periodMs = 1;
#endif
}

ScopedTimerResolution::ScopedTimerResolution() noexcept {
#ifdef _WIN32
    active_ = timeBeginPeriod(periodMs) == TIMERR_NOERROR;
#endif
}

ScopedTimerResolution::~ScopedTimerResolution() {
#ifdef _WIN32
    if (active_)
        timeEndPeriod(periodMs);
#endif
}
}
