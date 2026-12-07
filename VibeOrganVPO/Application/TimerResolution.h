#pragma once

namespace vpo {
// Windows rounds sleeps and timed waits up to the system timer period, typically
// 15.6 ms. The control loops poll MIDI every millisecond, so they hold this object to
// request a 1 ms period for the process. It has no effect on other platforms.
class ScopedTimerResolution {
public:
    ScopedTimerResolution() noexcept;
    ~ScopedTimerResolution();
    ScopedTimerResolution(const ScopedTimerResolution &) = delete;
    ScopedTimerResolution &operator=(const ScopedTimerResolution &) = delete;

private:
    bool active_ = false;
};
}
