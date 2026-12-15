#pragma once

namespace vpo {
// Keeps the computer from suspending and the screen from blanking while the organ can be
// played: MIDI notes are not user input, so the idle timers would otherwise suspend the
// computer or blank the console screen during a performance.
//
// Linux: an idle and sleep inhibitor lock from systemd-logind (org.freedesktop.login1,
// listed by `systemd-inhibit --list` with the VPO reason) and, when a desktop session offers
// it, an org.freedesktop.ScreenSaver inhibition for the display. Neither needs elevated
// rights. Failure leaves the power policy unchanged. Control thread only.
class SleepInhibitor {
public:
    SleepInhibitor() noexcept = default;
    ~SleepInhibitor();
    SleepInhibitor(const SleepInhibitor &) = delete;
    SleepInhibitor &operator=(const SleepInhibitor &) = delete;

    // Idempotent. Failure leaves the system's power policy unchanged.
    void acquire() noexcept;
    void release() noexcept;
    bool active() const noexcept { return lock_ >= 0 || screenSaver_ != 0; }
    // Always true on Linux: neither D-Bus service asks for administrator rights.
    static bool permitted() noexcept { return true; }
    static constexpr const char *deniedMessage =
        "Prevent sleep is not available in this session. Sleep stays allowed.";

private:
    int lock_ = -1;              // File descriptor held by logind while the lock lasts.
    unsigned screenSaver_ = 0;   // Cookie returned by org.freedesktop.ScreenSaver.Inhibit.
    void *screenConnection_ = nullptr; // D-Bus connection that holds the inhibition.
};
}
