// Offline audit instrumentation. The normal engine has no timing calls.
#pragma once
#ifdef ORGAN_SDN_PROFILE
#include <array>
#include <chrono>
#include <cstdint>

namespace organ::sdn::profile {
enum class Stage {
    SynthesisAndMix, Early, Late, Injection, DelaysAndLineAllpass, Absorption, Scattering,
    Reception, OutputAllpass, PipeSynthesis, PipeMix, Count
};
struct Counter {
    std::uint64_t observations = 0, frames = 0;
    double nanoseconds = 0.;
};
struct Counters {
    std::array<Counter, static_cast<int>(Stage::Count)> stage{};
    bool enabled = false;
    std::uint64_t renderFrames = 0, pipeTiles = 0;
};
inline thread_local Counters counters;

class Sample {
public:
    explicit Sample(bool selected, int frames = 1) noexcept
        : active_(selected && counters.enabled), frames_(frames) {
        if (active_)
            start_ = Clock::now();
    }
    void finish(Stage stage) noexcept {
        if (!active_)
            return;
        const auto now = Clock::now();
        auto &counter = counters.stage[static_cast<int>(stage)];
        ++counter.observations;
        counter.frames += frames_;
        counter.nanoseconds += std::chrono::duration<double, std::nano>(now - start_).count();
        start_ = Clock::now(); // Keep bookkeeping outside the next timed stage.
    }
private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_{};
    bool active_;
    int frames_;
};
} // namespace organ::sdn::profile
#endif
