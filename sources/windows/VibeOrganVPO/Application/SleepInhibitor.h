#pragma once

namespace vpo {
// Keeps Windows from entering sleep or turning the display off while the organ can be played:
// MIDI notes are not user input, so the idle timers would otherwise suspend the computer or
// blank the console screen during a performance. It uses a power request, which `powercfg /requests` lists with
// the VPO reason. It has no effect on other platforms. Control thread only.
class SleepInhibitor {
public:
    SleepInhibitor() noexcept = default;
    ~SleepInhibitor();
    SleepInhibitor(const SleepInhibitor &) = delete;
    SleepInhibitor &operator=(const SleepInhibitor &) = delete;

    // Idempotent. Failure leaves the system's power policy unchanged.
    void acquire() noexcept;
    void release() noexcept;
    bool active() const noexcept { return request_ != nullptr; }
    // The option is offered only to an elevated process (product decision): without
    // administrator rights the session setting reverts to allowing sleep. Always true on
    // other platforms.
    static bool permitted() noexcept;
    static constexpr const char *deniedMessage =
        "Prevent sleep needs administrator rights: run VibeOrgan VPO as administrator. "
        "Sleep stays allowed.";

private:
    void *request_ = nullptr;
    bool display_ = false;
};
}
