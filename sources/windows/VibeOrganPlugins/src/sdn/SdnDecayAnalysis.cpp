#include "SdnDecayAnalysis.h"
#include "SdnFilters.h"
#include <cmath>

namespace organ::sdn {

double measureBandDecay(const std::vector<double> &response, double sampleRate, double centre) {
    constexpr double pi = 3.14159265358979323846;
    const double omega = 2 * pi * centre / sampleRate;
    const double alpha =
        std::sin(omega) * std::sinh(std::log(2.) / 2 * omega / std::sin(omega));
    const double a0 = 1 + alpha;
    SdnBiquad first;
    first.c = {alpha / a0, 0, -alpha / a0, -2 * std::cos(omega) / a0, (1 - alpha) / a0};
    SdnBiquad second = first;
    std::vector<double> energy(response.size());
    for (std::size_t i = 0; i < response.size(); ++i) {
        const double y = second.tick(first.tick(response[i]));
        energy[i] = y * y;
    }
    if (energy.size() < 2)
        return 0;
    for (std::size_t i = energy.size() - 1; i-- > 0;)
        energy[i] += energy[i + 1];
    const double total = energy[0];
    if (!(total > 0))
        return 0;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int count = 0;
    for (std::size_t i = 0; i < energy.size(); i += 8) {
        const double level = 10 * std::log10(energy[i] / total + 1e-300);
        if (level > -5 || level < -25)
            continue;
        const double t = double(i) / sampleRate;
        sx += t;
        sy += level;
        sxx += t * t;
        sxy += t * level;
        ++count;
    }
    if (count < 4)
        return 0;
    const double slope = (count * sxy - sx * sy) / (count * sxx - sx * sx);
    return slope < 0 ? -60 / slope : 0;
}

} // namespace organ::sdn
