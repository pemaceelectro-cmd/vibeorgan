#pragma once

#include <array>
#include <atomic>
#include <limits>

namespace studio {

// Single producer and single audio consumer. Positions count stereo frames.
class MidiStream {
public:
    bool write(const float* left, const float* right, unsigned frames,
               const std::atomic<bool>& cancel);
    unsigned read(float* output, unsigned frames) noexcept;
    std::atomic<bool> finished{false};
    // NaN retains the original project setting. Infinity selects the room default.
    std::atomic<double> wetDb{std::numeric_limits<double>::quiet_NaN()};

private:
    static constexpr unsigned capacity = 8192;
    std::array<float, 2 * capacity> samples_{};
    std::atomic<unsigned> head_{0}, tail_{0};
};

} // namespace studio
