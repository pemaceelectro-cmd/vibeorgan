#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace organ {
// Offsets are relative to A, in chromatic order C..B. Historical presets
// specify one conventional spelling of the twelve-note chromatic keyboard.
inline constexpr int temperamentCount = 11;
inline constexpr std::array<const char *, temperamentCount> temperamentNames{
    "Equal",          "Quarter-comma meantone", "Werckmeister III", "Vallotti",
    "Pythagorean",    "Fifth-comma meantone",   "Sixth-comma meantone", "Kirnberger III",
    "Kellner",        "Young II",               "Lehman Bach"};
inline constexpr std::array<std::array<double, 12>, temperamentCount> temperamentCents{
    {{{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
     {{10.265, -13.686, 3.422, 20.530, -3.422, 13.686, -10.265, 6.843, -17.108, 0, 17.108, -6.843}},
     {{11.730, 1.955, 3.910, 5.865, 1.955, 9.775, 0, 7.820, 3.910, 0, 7.820, 3.910}},
     {{5.865, 0, 1.955, 3.910, -1.955, 7.820, -1.955, 3.910, 1.955, 0, 5.865, -3.910}},
     {{-5.865, 7.820, -1.955, -11.730, 1.955, -7.820, 5.865, -3.910, 9.775, 0, -9.775, 3.910}},
     {{7.039, -9.385, 2.346, 14.078, -2.346, 9.385, -7.039, 4.693, -11.731, 0, 11.731, -4.693}},
     {{4.888, -6.518, 1.629, 9.776, -1.629, 6.518, -4.888, 3.259, -8.147, 0, 8.147, -3.259}},
     {{10.265, 0.489, 3.422, 4.399, -3.422, 8.309, -1.466, 6.843, 2.444, 0, 6.354, -1.467}},
     {{8.211, -1.564, 2.737, 2.346, -2.737, 6.256, -3.519, 5.474, 0.391, 0, 4.301, -0.782}},
     {{5.865, -3.910, 1.955, 0, -1.955, 3.910, -5.865, 3.910, -1.955, 0, 1.955, -3.910}},
     {{5.865, 3.910, 1.955, 3.910, -1.955, 7.820, 1.955, 3.910, 3.910, 0, 3.910, 0}}}};
inline double pitchRatio(double a4, int temperament, int pitchClass) noexcept {
    return a4 / 440.0 * std::exp2(temperamentCents[temperament][pitchClass] / 1200.0);
}
// One source clock per pitch class; independent histories preserve spatial zones.
// A shared, immutable bandlimited FIR is prepared on the loading thread.
class PitchResampler {
public:
    static constexpr int taps = 64, phases = 1024, zones = 10, tile = 64;
    static constexpr int capacity = 128;
    using Frame = std::array<double, 2 * zones>;
    using Table = std::array<std::array<double, taps>, phases>;
    static const Table &coefficients() {
        static const Table result = [] {
            Table table{};
            constexpr double pi = 3.14159265358979323846;
            constexpr double halfWidth = taps / 2.0;
            // Fixed cutoff protects the entire supported speed range (392..470 Hz).
            constexpr double cutoff = 0.88;
            for (int phaseIndex = 0; phaseIndex < phases; ++phaseIndex) {
                auto &weights = table[phaseIndex];
                const double phaseOffset = static_cast<double>(phaseIndex) / phases;
                double weightSum = 0;
                for (int tap = 0; tap < taps; ++tap) {
                    const double offset = tap - halfWidth + phaseOffset;
                    const double window = 0.42 + 0.5 * std::cos(pi * offset / halfWidth) +
                                          0.08 * std::cos(2 * pi * offset / halfWidth);
                    const double sinc = std::abs(offset) < 1e-12
                                            ? cutoff
                                            : std::sin(pi * cutoff * offset) / (pi * offset);
                    weights[tap] = std::abs(offset) <= halfWidth ? window * sinc : 0;
                    weightSum += weights[tap];
                }
                for (auto &weight : weights) {
                    weight /= weightSum;
                }
            }
            return table;
        }();
        return result;
    }

    void reset(double speed) noexcept {
        ratio = speed;
        phase = 0;
        pending = 1;
        newest = 0;
        remaining.fill(0);
        history = {};
    }

    int required(int frames) const noexcept {
        if (frames <= 0) {
            return 0;
        }
        int sourceFrames = pending;
        double fraction = phase;
        for (int frame = 1; frame < frames; ++frame) {
            sourceFrames += advancePhase(fraction);
        }
        return sourceFrames;
    }

    // Consume exactly the frames counted by required(), and add the filtered
    // samples to the destination zone mix.
    void mix(const Frame *source, int frames, Frame *destination, const Table &table,
             int channels = zones) noexcept {
        int sourceIndex = 0;
        for (int frame = 0; frame < frames; ++frame) {
            for (int input = 0; input < pending; ++input) {
                newest = (newest + 1) & historyMask;
                for (int zone = 0; zone < channels; ++zone) {
                    const double sample = source[sourceIndex][zone];
                    history[zone][newest] = sample;
                    remaining[zone] = sample != 0 ? taps : std::max(0, remaining[zone] - 1);
                }
                ++sourceIndex;
            }

            const int phaseIndex = std::min(phases - 1, static_cast<int>(phase * phases));
            const auto &weights = table[phaseIndex];
            for (int zone = 0; zone < channels; ++zone) {
                if (remaining[zone] == 0) {
                    continue;
                }
                double filtered = 0;
                for (int tap = 0; tap < taps; ++tap) {
                    const int historyIndex = (newest - tap) & historyMask;
                    filtered += history[zone][historyIndex] * weights[tap];
                }
                destination[frame][zone] += filtered;
            }
            pending = advancePhase(phase);
        }
    }

    // When all zones are silent, the history contains only zeros.
    void advanceSilent(int frames, int sourceFrames) noexcept {
        newest = (newest + sourceFrames) & historyMask;
        for (int frame = 0; frame < frames; ++frame) {
            pending = advancePhase(phase);
        }
    }

    bool hasTail() const noexcept {
        return std::any_of(remaining.begin(), remaining.end(),
                           [](int count) { return count != 0; });
    }

    bool hasSideTail() const noexcept {
        return std::any_of(remaining.begin() + zones, remaining.end(),
                           [](int count) { return count != 0; });
    }

    double speed() const noexcept {
        return ratio;
    }

private:
    static_assert((taps & (taps - 1)) == 0, "History size must be a power of two");
    static constexpr int historyMask = taps - 1;

    // Share the recurrence with required() so the input count and the mixing
    // loop agree even when the source clock lands on an integer boundary.
    int advancePhase(double &fraction) const noexcept {
        const double next = fraction + ratio;
        const int sourceFrames = static_cast<int>(next);
        fraction = next - sourceFrames;
        return sourceFrames;
    }

    double ratio = 1;
    double phase = 0;
    int pending = 1;
    int newest = 0;
    std::array<int, 2 * zones> remaining{};
    std::array<std::array<double, taps>, 2 * zones> history{};
};
}
