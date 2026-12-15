#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <cstddef>
#include <limits>

namespace organ {
// The pipe models are calibrated at 48 kHz. A causal, rational polyphase FIR
// converts only the final stereo mix; no oscillator coefficients depend on the host.
// Fixed storage, integer phase accumulator and no allocations in render().
class OutputRateConverter {
public:
    static constexpr int calibratedRate = 48000;
    static constexpr int taps = 96;
    static constexpr int sourceDelay = taps / 2;
    static bool supported(int rate) noexcept {
        return rate == 44100 || rate == 48000 || rate == 88200 || rate == 96000 || rate == 176400 ||
               rate == 192000;
    }
    // Construct on the control/loading thread. All coefficient tables are
    // immutable and shared, including when a host changes rate during playback.
    OutputRateConverter() : tables_(&tables()) {}
    bool configure(int rate) noexcept {
        if (!supported(rate))
            return false;
        if (rate == rate_)
            return true;
        rate_ = rate;
        const int g = std::gcd(calibratedRate, rate);
        step_ = calibratedRate / g;
        phases_ = rate / g;
        for (std::size_t i = 0; i < rates_.size(); ++i)
            if (rates_[i] == rate)
                table_ = &(*tables_)[i];
        reset();
        return true;
    }
    int rate() const noexcept {
        return rate_;
    }
    // Round fractional host-sample group delay for the host's PDC.
    int latency() const noexcept {
        return rate_ == calibratedRate
                   ? 0
                   : (sourceDelay * rate_ + calibratedRate / 2) / calibratedRate;
    }
    void reset() noexcept {
        left_.fill(0);
        right_.fill(0);
        phase_ = 0;
        pending_ = 1;
        newest_ = 0;
    }
    template <class Source> void render(float *l, float *r, int n, Source &&source) noexcept {
        if (rate_ == calibratedRate) {
            source(l, r, n);
            return;
        }
        // Never synthesize source samples past the final output timestamp of
        // this segment: MIDI events may arrive at the next segment boundary.
        while (n > 0) {
            const int count = std::min(n, 128);
            const int need = pending_ + (phase_ + (count - 1) * step_) / phases_;
            std::array<float, 256> a{}, b{};
            if (need)
                source(a.data(), b.data(), need);
            int cursor = 0;
            for (int i = 0; i < count; ++i) {
                for (int j = 0; j < pending_; ++j) {
                    newest_ = (newest_ + 1) & mask;
                    left_[newest_] = a[cursor];
                    right_[newest_] = b[cursor++];
                }
                double x = 0, y = 0;
                const auto &c = (*table_)[phase_];
                for (int j = 0; j < taps; ++j) {
                    const auto k = (newest_ - static_cast<unsigned>(j)) & mask;
                    x += left_[k] * c[j];
                    y += right_[k] * c[j];
                }
                l[i] = float(std::isfinite(x) && std::abs(x) <= std::numeric_limits<float>::max() ? x : 0.);
                r[i] = float(std::isfinite(y) && std::abs(y) <= std::numeric_limits<float>::max() ? y : 0.);
                const int next = phase_ + step_;
                pending_ = next / phases_;
                phase_ = next % phases_;
            }
            l += count;
            r += count;
            n -= count;
        }
    }

private:
    // For the six supported sample rates, the reduced denominator is <=147.
    static constexpr unsigned mask = 127;
    using Table = std::array<std::array<double, taps>, 147>;
    using Tables = std::array<Table, 6>;
    inline static constexpr std::array<int, 6> rates_{44100, 48000, 88200, 96000, 176400, 192000};
    static const Tables &tables() {
        struct TableStore {
            Tables all{};
            TableStore() {
                constexpr double pi = 3.1415926535897932384626433832795;
                for (std::size_t i = 0; i < rates_.size(); ++i) {
                    const int rate = rates_[i];
                    if (rate == calibratedRate)
                        continue;
                    const int phases = rate / std::gcd(calibratedRate, rate);
                    const double cutoff = std::min(1.0, double(rate) / calibratedRate) * .95;
                    for (int q = 0; q < phases; ++q) {
                        double sum = 0;
                        const double frac = double(q) / phases;
                        for (int j = 0; j < taps; ++j) {
                            const double x = j + frac - sourceDelay;
                            const double w = std::abs(x) >= sourceDelay
                                                 ? 0.0
                                                 : .42 + .5 * std::cos(pi * x / sourceDelay) +
                                                       .08 * std::cos(2 * pi * x / sourceDelay);
                            const double sinc =
                                std::abs(x) < 1e-12 ? cutoff : std::sin(pi * cutoff * x) / (pi * x);
                            all[i][q][j] = w * sinc;
                            sum += all[i][q][j];
                        }
                        for (auto &c : all[i][q])
                            c /= sum;
                    }
                }
            }
        };
        static const TableStore result;
        return result.all;
    }
    const Tables *tables_;
    const Table *table_ = nullptr;
    std::array<double, 128> left_{}, right_{};
    int rate_ = calibratedRate, step_ = 1, phases_ = 1, phase_ = 0, pending_ = 1;
    unsigned newest_ = 0;
};
}
