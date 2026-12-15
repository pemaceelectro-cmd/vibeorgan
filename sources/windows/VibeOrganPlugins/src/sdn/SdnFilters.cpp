#include "SdnFilters.h"
#include <algorithm>
#include <cmath>

namespace organ::sdn {

namespace {
constexpr double pi = 3.14159265358979323846;
constexpr double maximumShelfDb = 30;

double shelfDb(int index, double gainDb, double frequency, double sampleRate) noexcept {
    if (gainDb == 0)
        return 0;
    const auto c = designLowShelf(sdnBandCrossover(index), gainDb, sampleRate);
    return 20 * std::log10(std::abs(biquadResponse(c, 2 * pi * frequency / sampleRate)));
}

// Solve a dense n x n system in place (Gaussian elimination, partial pivoting).
template <std::size_t n>
bool solve(std::array<std::array<double, n + 1>, n> &system, std::array<double, n> &result) {
    for (std::size_t column = 0; column < n; ++column) {
        std::size_t pivot = column;
        for (std::size_t row = column + 1; row < n; ++row)
            if (std::abs(system[row][column]) > std::abs(system[pivot][column]))
                pivot = row;
        if (std::abs(system[pivot][column]) < 1e-12)
            return false;
        std::swap(system[pivot], system[column]);
        for (std::size_t row = column + 1; row < n; ++row) {
            const double factor = system[row][column] / system[column][column];
            for (std::size_t k = column; k <= n; ++k)
                system[row][k] -= factor * system[column][k];
        }
    }
    for (std::size_t row = n; row-- > 0;) {
        double value = system[row][n];
        for (std::size_t k = row + 1; k < n; ++k)
            value -= system[row][k] * result[k];
        result[row] = value / system[row][row];
    }
    return true;
}
} // namespace

SdnBiquadCoefficients designLowShelf(double frequency, double gainDb,
                                     double sampleRate) noexcept {
    const double a = std::pow(10., gainDb / 40);
    const double omega = 2 * pi * frequency / sampleRate;
    const double cosine = std::cos(omega);
    // Slope S = 1: alpha = sin(w0) / 2 * sqrt(2).
    const double alpha = std::sin(omega) * .70710678118654752;
    const double root = 2 * std::sqrt(a) * alpha;
    const double a0 = (a + 1) + (a - 1) * cosine + root;
    SdnBiquadCoefficients c;
    c.b0 = a * ((a + 1) - (a - 1) * cosine + root) / a0;
    c.b1 = 2 * a * ((a - 1) - (a + 1) * cosine) / a0;
    c.b2 = a * ((a + 1) - (a - 1) * cosine - root) / a0;
    c.a1 = -2 * ((a - 1) + (a + 1) * cosine) / a0;
    c.a2 = ((a + 1) + (a - 1) * cosine - root) / a0;
    return c;
}

std::complex<double> biquadResponse(const SdnBiquadCoefficients &c, double omega) noexcept {
    const std::complex<double> z1 = std::polar(1., -omega), z2 = z1 * z1;
    return (c.b0 + c.b1 * z1 + c.b2 * z2) / (1. + c.a1 * z1 + c.a2 * z2);
}

bool biquadStable(const SdnBiquadCoefficients &c) noexcept {
    constexpr double margin = 1e-12;
    return std::abs(c.a2) < 1 - margin && std::abs(c.a1) < 1 + c.a2 - margin;
}

SdnBandFilterDesign designBandFilter(const SdnBandArray &bandGains, double sampleRate,
                                     double *maximumErrorDb) {
    constexpr int n = sdnBandCount;
    SdnBandArray target{};
    for (int b = 0; b < n; ++b)
        target[b] = 20 * std::log10(std::clamp(bandGains[b], 1e-6, 16.));
    // Unknowns: shelf gains 0..6 and the broadband gain (index 7), all in dB.
    std::array<double, n> x{};
    for (int j = 0; j < sdnShelfCount; ++j)
        x[j] = target[j] - target[j + 1];
    x[n - 1] = target[n - 1];
    auto responseDb = [&](const std::array<double, n> &unknowns, int band) {
        double value = unknowns[n - 1];
        for (int j = 0; j < sdnShelfCount; ++j)
            value += shelfDb(j, unknowns[j], sdnBandCentres[band], sampleRate);
        return value;
    };
    // Levenberg-Marquardt on the band errors in dB. Octave-spaced shelves
    // overlap, so an isolated band cannot be matched exactly; damping keeps the
    // shelf gains bounded instead of letting them oscillate to the limits.
    auto errors = [&](const std::array<double, n> &unknowns, std::array<double, n> &out) {
        double cost = 0;
        for (int b = 0; b < n; ++b) {
            out[b] = target[b] - responseDb(unknowns, b);
            cost += out[b] * out[b];
        }
        return std::isfinite(cost) ? cost : 1e300;
    };
    std::array<double, n> error{};
    double cost = errors(x, error), damping = 1e-3;
    for (int iteration = 0; iteration < 40 && cost > 1e-12; ++iteration) {
        std::array<std::array<double, n>, n> jacobian{};
        for (int b = 0; b < n; ++b) {
            const double centre = sdnBandCentres[b];
            for (int j = 0; j < sdnShelfCount; ++j) {
                const double step = x[j] >= 0 ? .01 : -.01;
                jacobian[b][j] = (shelfDb(j, x[j] + step, centre, sampleRate) -
                                  shelfDb(j, x[j], centre, sampleRate)) /
                                 step;
            }
            jacobian[b][n - 1] = 1;
        }
        bool improved = false;
        while (!improved && damping < 1e9) {
            // (J^T J + damping diag(J^T J)) delta = J^T e
            std::array<std::array<double, n + 1>, n> system{};
            for (int i = 0; i < n; ++i) {
                for (int k = 0; k < n; ++k)
                    for (int b = 0; b < n; ++b)
                        system[i][k] += jacobian[b][i] * jacobian[b][k];
                system[i][i] *= 1 + damping;
                for (int b = 0; b < n; ++b)
                    system[i][n] += jacobian[b][i] * error[b];
            }
            std::array<double, n> delta{};
            if (solve<n>(system, delta)) {
                auto trial = x;
                for (int j = 0; j < n; ++j)
                    trial[j] += delta[j];
                for (int j = 0; j < sdnShelfCount; ++j)
                    trial[j] = std::clamp(trial[j], -maximumShelfDb, maximumShelfDb);
                std::array<double, n> trialError{};
                const double trialCost = errors(trial, trialError);
                if (trialCost < cost) {
                    x = trial;
                    error = trialError;
                    cost = trialCost;
                    damping = std::max(damping / 3, 1e-9);
                    improved = true;
                    continue;
                }
            }
            damping *= 10;
        }
        if (!improved)
            break;
    }
    SdnBandFilterDesign design;
    design.gain = std::pow(10., x[n - 1] / 20);
    for (int j = 0; j < sdnShelfCount; ++j)
        if (std::abs(x[j]) > 1e-6)
            design.sections[design.sectionCount++] =
                designLowShelf(sdnBandCrossover(j), x[j], sampleRate);
    if (maximumErrorDb) {
        double worst = 0;
        for (int b = 0; b < n; ++b) {
            const double omega = 2 * pi * sdnBandCentres[b] / sampleRate;
            worst = std::max(worst, std::abs(target[b] - 20 * std::log10(bandFilterMagnitude(
                                                             design, omega))));
        }
        *maximumErrorDb = worst;
    }
    return design;
}

double bandFilterMagnitude(const SdnBandFilterDesign &design, double omega) noexcept {
    double magnitude = std::abs(design.gain);
    for (int s = 0; s < design.sectionCount; ++s)
        magnitude *= std::abs(biquadResponse(design.sections[s], omega));
    return magnitude;
}

double bandFilterPeak(const SdnBandFilterDesign &design, double sampleRate) noexcept {
    double peak = std::max(bandFilterMagnitude(design, 0), bandFilterMagnitude(design, pi));
    constexpr int points = 512;
    const double lowest = 10, highest = sampleRate / 2;
    for (int i = 0; i < points; ++i) {
        const double frequency = lowest * std::pow(highest / lowest, i / (points - 1.));
        peak = std::max(peak, bandFilterMagnitude(design, 2 * pi * frequency / sampleRate));
    }
    return peak;
}

bool bandFilterStable(const SdnBandFilterDesign &design) noexcept {
    for (int s = 0; s < design.sectionCount; ++s)
        if (!biquadStable(design.sections[s]))
            return false;
    return std::isfinite(design.gain);
}

void SdnBandFilter::load(const SdnBandFilterDesign &design) noexcept {
    gain = design.gain;
    sectionCount = design.sectionCount;
    for (int s = 0; s < sdnShelfCount; ++s) {
        sections[s].c = design.sections[s];
        sections[s].reset();
    }
}

} // namespace organ::sdn
