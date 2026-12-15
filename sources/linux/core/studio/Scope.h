#pragma once
#include <array>
#include <atomic>
#include <vector>
#include <cstddef>
namespace studio {
struct ScopeFrame {
    std::vector<float> dry, left, right;
    unsigned count=0;
    float peak=0;
    double target=0;
    bool hasDry=false, settled=false;
};
// One audio producer and one UI consumer. The producer owns the rolling
// history; the published snapshot is immutable until the consumer releases it.
class ScopeCapture {
public:
    static constexpr unsigned capacity=131072;
    ScopeCapture();
    void reset(double target=0, bool hasDry=false, double settleSeconds=.65) noexcept;
    void clear() noexcept; // only after audio stream has stopped
    void push(const float* dry, const float* stereo, unsigned count) noexcept;
    void publish(float peak) noexcept;
    bool read(ScopeFrame& frame);
private:
    std::array<std::vector<float>,3> history_, snapshot_;
    unsigned position_=0, filled_=0, desired_=16384;
    unsigned snapshotCount_=0;
    unsigned long long elapsed_=0, settleSamples_=0;
    double target_=0, snapshotTarget_=0;
    bool hasDry_=false, snapshotDry_=false, snapshotSettled_=false;
    float snapshotPeak_=0;
    std::atomic<bool> ready_{false};
    std::atomic<unsigned> generation_{0};
    unsigned snapshotGeneration_=0;
};
struct ScopeWindow {
    double frequency=0, start=0, span=0;
    bool locked=false;
};
ScopeWindow scopeWindow(const ScopeFrame&, double measured);
double scopePitch(const ScopeFrame&);
}
