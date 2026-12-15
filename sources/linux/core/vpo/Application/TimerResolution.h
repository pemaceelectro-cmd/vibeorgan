#pragma once

namespace vpo {
// The Windows build raises the system timer resolution to 1 ms while the control loops poll
// MIDI. Linux sleeps already have sub-millisecond resolution (high-resolution timers), so this
// object only keeps the same interface for the shared control code.
class ScopedTimerResolution {
public:
    ScopedTimerResolution() noexcept = default;
    ScopedTimerResolution(const ScopedTimerResolution &) = delete;
    ScopedTimerResolution &operator=(const ScopedTimerResolution &) = delete;
};
}
