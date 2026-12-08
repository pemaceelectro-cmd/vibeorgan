#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vpo {
class VpoEngineBridge;

struct AudioPerformance {
    // Since stream start.
    double cpuPercent = 0;
    double averageMs = 0;
    double maximumMs = 0;
    double latencyMs = 0;
    std::uint64_t incidents = 0;
    std::uint64_t blocks = 0;
    // Over the most recent second of callbacks (at most 2048 blocks).
    double recentCpuPercent = 0;
    double recentP95Ms = 0;
    double recentP99Ms = 0;
    double recentMaximumMs = 0;
    double budgetMs = 0;
};

struct VpoAudioDevice {
    int index;
    int driver;
    int channels;
    double defaultRate;
    std::string name;
    std::string driverName;
    // The driver has its own settings window (ASIO), opened with showControlPanel.
    bool controlPanel = false;
};

struct VpoAudioSelection {
    int device = -1;
    int driver = -1;
};

// One control thread owns the host. Destroy it before the bridge.
class VpoAudioHost {
public:
    VpoAudioHost();
    ~VpoAudioHost();
    VpoAudioHost(const VpoAudioHost &) = delete;
    VpoAudioHost &operator=(const VpoAudioHost &) = delete;
    std::vector<VpoAudioDevice> devices() const;
    int defaultRate() const;
    void start(VpoEngineBridge &bridge, VpoAudioSelection selection = {});
    bool active() const;
    AudioPerformance performance() const noexcept;
    void stop() noexcept;
    // Opens the driver's settings window for a device whose controlPanel flag is set. The
    // stream must be stopped. Some drivers return at once, others when the window closes.
    // Device lists and channel counts are read at construction: recreate the host afterwards.
    void showControlPanel(int device, void *window);
    // True once any host has opened a driver window in this process. ASIO4ALL keeps its
    // window thread after PortAudio releases the driver, and its DLL then waits forever for
    // that thread during normal process exit: callers end the process with TerminateProcess
    // after saving everything.
    static bool controlPanelOpened() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
