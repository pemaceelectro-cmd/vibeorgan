#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace organ {

enum class PipeLayout { Centered, Chromatic, ReverseChromatic, Diatonic, Symmetrical, Custom };
inline constexpr std::array<const char *, 6> pipeLayoutNames{
    "Centered", "Chromatic", "Reverse chromatic", "C / C-sharp sides", "Symmetrical", "Custom"};

struct PipePlacement {
    PipeLayout layout = PipeLayout::Centered;
    double width = 100;
    std::array<double, 128> positions{};
    std::array<double, 32> rankOffsets{};

    double angle(int note, int low, int high, int rank) const noexcept {
        if (layout == PipeLayout::Centered)
            return 0.;
        const double t = double(note - low) / std::max(1, high - low);
        const double sign = note % 2 ? 1. : -1.;
        double position = 0;
        switch (layout) {
        case PipeLayout::Chromatic: position = 2 * t - 1; break;
        case PipeLayout::ReverseChromatic: position = 1 - 2 * t; break;
        case PipeLayout::Diatonic: position = sign * (.15 + .65 * (1 - t)); break;
        case PipeLayout::Symmetrical: position = sign * (.15 + .65 * t); break;
        case PipeLayout::Custom: position = positions[note]; break;
        case PipeLayout::Centered: break;
        }
        constexpr double quarterPi = .78539816339744830962;
        return std::clamp(position + rankOffsets[rank], -1., 1.) * quarterPi;
    }
};

// A shared quarter-wave lookup is warmed by the loader. Linear interpolation
// bounds gain error below 2e-8 and keeps width changes free of audio-thread trig.
class PipePanTable {
public:
    static const PipePanTable &get() {
        static const PipePanTable table;
        return table;
    }

    std::pair<double, double> gains(double angle) const noexcept {
        const double index = std::abs(angle) * (steps / halfPi);
        const int i = static_cast<int>(index);
        const double t = index - i;
        const double sin = values[i] + t * (values[i + 1] - values[i]);
        const int j = steps - i;
        const double cos = values[j] + t * (values[j - 1] - values[j]);
        return {cos, angle > 0 ? -sin : sin};
    }

private:
    static constexpr int steps = 4096;
    static constexpr double halfPi = 1.57079632679489661923;
    std::array<double, steps + 1> values{};

    PipePanTable() {
        for (int i = 0; i <= steps; ++i)
            values[i] = std::sin(i * halfPi / steps);
    }
};

} // namespace organ

