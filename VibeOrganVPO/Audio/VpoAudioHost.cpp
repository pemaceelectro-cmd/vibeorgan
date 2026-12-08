#include "VpoAudioHost.h"

#include "Engine/VpoEngineBridge.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <stdexcept>

#ifdef VPO_PORTAUDIO
#include "PortAudioApi.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#endif

namespace vpo {
namespace {
std::atomic<bool> panelOpened{false};
}

bool VpoAudioHost::controlPanelOpened() noexcept {
    return panelOpened.load();
}

#ifdef VPO_PORTAUDIO
namespace {
void check(int result) {
    if (result < 0)
        throw std::runtime_error(Pa_GetErrorText(result));
}

// PortAudio's host API type for ASIO (PaHostApiTypeId paASIO).
constexpr int asioHostApiType = 3;

// PaAsio_ShowControlPanel exists only in PortAudio builds with ASIO. Look it up at run time
// so that a DLL without ASIO still loads.
using ShowControlPanel = int (*)(int device, void *window);

ShowControlPanel asioControlPanel() {
#ifdef _WIN32
    for (const auto *name : {L"libportaudio64bit.dll", L"portaudio.dll", L"portaudio_x64.dll"})
        if (const auto module = GetModuleHandleW(name))
            if (const auto symbol = GetProcAddress(module, "PaAsio_ShowControlPanel"))
                return reinterpret_cast<ShowControlPanel>(reinterpret_cast<void *>(symbol));
#endif
    return nullptr;
}

bool isAsio(int hostApi) {
    const auto *driver = Pa_GetHostApiInfo(hostApi);
    return driver && driver->type == asioHostApiType;
}

}
#endif

struct VpoAudioHost::Impl {
#ifdef VPO_PORTAUDIO
    PaStream *stream = nullptr;
    VpoEngineBridge *bridge = nullptr;
    int sampleRate = 48000;
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,
                  "Audio telemetry must be lock-free");
    std::atomic<std::uint64_t> blocks{0}, elapsedNs{0}, budgetNs{0}, maximumNs{0};
    std::atomic<std::uint64_t> incidents{0}, latencyUs{0};
    // Per-block history: budget ns in the high 32 bits, elapsed ns in the low 32 bits. The
    // callback writes one slot and then publishes it with blocks.
    static constexpr std::size_t historySize = 2048;
    std::array<std::atomic<std::uint64_t>, historySize> history{};

    static int render(const void *, void *output, unsigned long frames,
                      const PaStreamCallbackTimeInfo *time, PaStreamCallbackFlags flags,
                      void *instance) noexcept {
        using namespace std::chrono;
        auto &self = *static_cast<Impl *>(instance);
        const auto start = steady_clock::now();
        self.bridge->render(static_cast<float *>(output), frames);
        const auto elapsed =
            static_cast<std::uint64_t>(duration_cast<nanoseconds>(steady_clock::now() - start).count());
        const auto budget = frames * 1000000000ULL / self.sampleRate;
        self.elapsedNs.fetch_add(elapsed, std::memory_order_relaxed);
        self.budgetNs.fetch_add(budget, std::memory_order_relaxed);
        if (elapsed > self.maximumNs.load(std::memory_order_relaxed))
            self.maximumNs.store(elapsed, std::memory_order_relaxed);
        if (elapsed > budget || (flags & (paOutputUnderflow | paOutputOverflow)))
            self.incidents.fetch_add(1, std::memory_order_relaxed);
        const auto clamp32 = [](std::uint64_t value) {
            return std::min<std::uint64_t>(value, 0xffffffffULL);
        };
        const auto block = self.blocks.load(std::memory_order_relaxed);
        self.history[block % historySize].store(clamp32(budget) << 32 | clamp32(elapsed),
                                                std::memory_order_relaxed);
        if (time) {
            const double seconds = time->outputBufferDacTime - time->currentTime;
            if (std::isfinite(seconds) && seconds >= 0. && seconds < 10.)
                self.latencyUs.store(static_cast<std::uint64_t>(seconds * 1e6),
                                     std::memory_order_relaxed);
        }
        self.blocks.fetch_add(1, std::memory_order_release);
        return paContinue;
    }

    void resetStats() noexcept {
        blocks = elapsedNs = budgetNs = maximumNs = incidents = latencyUs = 0;
    }
#endif
};

VpoAudioHost::VpoAudioHost() : impl_(std::make_unique<Impl>()) {
#ifdef VPO_PORTAUDIO
    check(Pa_Initialize());
#else
    throw std::runtime_error("Live audio requires a PortAudio-enabled VPO build");
#endif
}

VpoAudioHost::~VpoAudioHost() {
    stop();
#ifdef VPO_PORTAUDIO
    Pa_Terminate();
#endif
}

std::vector<VpoAudioDevice> VpoAudioHost::devices() const {
    std::vector<VpoAudioDevice> devices;
#ifdef VPO_PORTAUDIO
    const auto count = Pa_GetDeviceCount();
    check(count);
    const bool panels = asioControlPanel() != nullptr;
    for (int i = 0; i < count; ++i) {
        const auto *device = Pa_GetDeviceInfo(i);
        if (!device || device->maxOutputChannels < 2)
            continue;
        const auto *driver = Pa_GetHostApiInfo(device->hostApi);
        devices.push_back({i, device->hostApi, device->maxOutputChannels, device->defaultSampleRate,
                           device->name, driver ? driver->name : "",
                           panels && isAsio(device->hostApi)});
    }
#endif
    return devices;
}

int VpoAudioHost::defaultRate() const {
#ifdef VPO_PORTAUDIO
    const auto *device = Pa_GetDeviceInfo(Pa_GetDefaultOutputDevice());
    if (device && device->defaultSampleRate > 0 && device->defaultSampleRate <= 192000)
        return static_cast<int>(device->defaultSampleRate);
#endif
    return 0;
}

void VpoAudioHost::start(VpoEngineBridge &bridge, VpoAudioSelection selection) {
#ifdef VPO_PORTAUDIO
    const auto &format = bridge.format();
    auto index = selection.device;
    if (selection.driver < -1 || index < -1)
        throw std::invalid_argument("Invalid audio driver or device index");
    if (selection.driver >= 0) {
        const auto *driver = Pa_GetHostApiInfo(selection.driver);
        if (!driver)
            throw std::invalid_argument("Unknown PortAudio driver");
        if (index == -1)
            index = driver->defaultOutputDevice;
    } else if (index == -1) {
        index = Pa_GetDefaultOutputDevice();
    }
    const auto *device = Pa_GetDeviceInfo(index);
    if (!device || device->maxOutputChannels < format.channels())
        throw std::runtime_error(
            "The selected audio output does not provide the requested channels");
    if (selection.driver >= 0 && selection.driver != device->hostApi)
        throw std::invalid_argument("The audio device does not belong to the requested driver");
    PaStreamParameters output{index, format.channels(), paFloat32, device->defaultLowOutputLatency,
                              nullptr};
    check(Pa_IsFormatSupported(nullptr, &output, format.sampleRate));
    stop();
    PaStream *stream = nullptr;
    impl_->bridge = &bridge;
    impl_->sampleRate = format.sampleRate;
    impl_->resetStats();
    check(Pa_OpenStream(&stream, nullptr, &output, format.sampleRate, format.bufferFrames, paNoFlag,
                        Impl::render, impl_.get()));
    impl_->stream = stream;
    try {
        check(Pa_StartStream(stream));
    } catch (...) {
        stop();
        throw;
    }
#else
    (void)bridge;
    (void)selection;
#endif
}

bool VpoAudioHost::active() const {
#ifdef VPO_PORTAUDIO
    if (impl_->stream) {
        const auto state = Pa_IsStreamActive(impl_->stream);
        check(state);
        return state == 1;
    }
#endif
    return false;
}

AudioPerformance VpoAudioHost::performance() const noexcept {
    AudioPerformance result;
#ifdef VPO_PORTAUDIO
    result.blocks = impl_->blocks.load(std::memory_order_acquire);
    const auto elapsed = impl_->elapsedNs.load(std::memory_order_relaxed);
    const auto budget = impl_->budgetNs.load(std::memory_order_relaxed);
    if (result.blocks && budget) {
        result.cpuPercent = 100. * elapsed / budget;
        result.averageMs = elapsed / (1e6 * result.blocks);
        result.maximumMs = impl_->maximumNs.load(std::memory_order_relaxed) / 1e6;
        result.incidents = impl_->incidents.load(std::memory_order_relaxed);
        result.latencyMs = impl_->latencyUs.load(std::memory_order_relaxed) / 1e3;
        // Control thread: copy the last second of blocks, then sort the copy.
        const auto perBlock = budget / result.blocks;
        const auto wanted = perBlock ? 1000000000ULL / perBlock + 1 : 1;
        const auto count = static_cast<std::size_t>(
            std::min<std::uint64_t>({result.blocks, wanted, Impl::historySize}));
        std::array<double, Impl::historySize> times{}; // No allocation: performance() is noexcept.
        std::uint64_t recentElapsed = 0, recentBudget = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto slot = impl_->history[(result.blocks - 1 - i) % Impl::historySize].load(
                std::memory_order_relaxed);
            recentElapsed += slot & 0xffffffffULL;
            recentBudget += slot >> 32;
            times[i] = (slot & 0xffffffffULL) / 1e6;
        }
        if (recentBudget) {
            result.recentCpuPercent = 100. * recentElapsed / recentBudget;
            result.budgetMs = recentBudget / (1e6 * count);
            std::sort(times.begin(), times.begin() + count);
            const auto at = [&](double q) {
                return times[std::min(count - 1, static_cast<std::size_t>(q * count))];
            };
            result.recentP95Ms = at(.95);
            result.recentP99Ms = at(.99);
            result.recentMaximumMs = times[count - 1];
        }
    }
#endif
    return result;
}

void VpoAudioHost::showControlPanel(int device, void *window) {
#ifdef VPO_PORTAUDIO
    if (impl_->stream)
        throw std::logic_error("Stop the audio stream before opening the driver settings");
    const auto *info = Pa_GetDeviceInfo(device);
    const auto show = asioControlPanel();
    if (!info || !isAsio(info->hostApi) || !show)
        throw std::invalid_argument("This audio device has no driver settings window");
    panelOpened = true;
    check(show(device, window));
#else
    (void)device;
    (void)window;
#endif
}

void VpoAudioHost::stop() noexcept {
#ifdef VPO_PORTAUDIO
    if (impl_->stream) {
        Pa_CloseStream(impl_->stream);
        impl_->stream = nullptr;
    }
#endif
}
}
