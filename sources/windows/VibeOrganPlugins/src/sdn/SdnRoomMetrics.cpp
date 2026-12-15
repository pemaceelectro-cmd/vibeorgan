#include "SdnRoomMetrics.h"
#include "SdnFilters.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace organ::sdn {

namespace {
constexpr double pi = 3.14159265358979323846;

// Energy decay curve (Schroeder backward integration) from the onset, in dB
// relative to its start. The energy beyond the end of the response is
// estimated from the last 50 ms and the late decay rate (truncation
// compensation), so the curve does not drop to minus infinity at the end.
struct DecayCurve {
    std::vector<double> db; // one value per sample after the onset
    double tailEnergy = 0, total = 0;
    double dynamicRangeDb = 0;
};

SdnRegression fitLine(const std::vector<double> &db, double sampleRate, double top, double bottom) {
    SdnRegression fit;
    double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
    int count = 0;
    for (std::size_t i = 0; i < db.size(); i += 4) {
        const double level = db[i];
        if (level > top)
            continue;
        if (level < bottom)
            break;
        const double t = double(i) / sampleRate;
        sx += t;
        sy += level;
        sxx += t * t;
        sxy += t * level;
        syy += level * level;
        ++count;
    }
    if (count < 8)
        return fit;
    const double n = count, vx = n * sxx - sx * sx, vy = n * syy - sy * sy;
    if (!(vx > 0) || !(vy > 0))
        return fit;
    fit.slope = (n * sxy - sx * sy) / vx;
    fit.intercept = (sy - fit.slope * sx) / n;
    const double r = (n * sxy - sx * sy) / std::sqrt(vx * vy);
    fit.r2 = r * r;
    fit.nonLinearity = 1000 * (1 - fit.r2);
    fit.valid = fit.slope < 0;
    fit.seconds = fit.valid ? -60 / fit.slope : 0;
    return fit;
}

DecayCurve decayCurve(const std::vector<double> &energy, std::size_t onset, double sampleRate) {
    DecayCurve curve;
    if (onset >= energy.size())
        return curve;
    const std::size_t n = energy.size() - onset;
    std::vector<double> remaining(n);
    double sum = 0;
    for (std::size_t i = n; i-- > 0;) {
        sum += energy[onset + i];
        remaining[i] = sum;
    }
    curve.total = sum;
    if (!(sum > 0))
        return curve;
    // Mean power of the last 50 ms and the decay rate between -5 and -25 dB
    // of the uncompensated curve give the missing tail energy.
    const std::size_t last = std::min<std::size_t>(n, std::size_t(.05 * sampleRate));
    double power = 0;
    for (std::size_t i = n - last; i < n; ++i)
        power += energy[onset + i];
    power /= double(last);
    std::vector<double> raw(n);
    for (std::size_t i = 0; i < n; ++i)
        raw[i] = 10 * std::log10(remaining[i] / sum + 1e-300);
    const auto rough = fitLine(raw, sampleRate, -5, -25);
    const double seconds = rough.valid ? rough.seconds : 1;
    // Exponential tail: integral of power e^(-13.8 t / T) per sample.
    curve.tailEnergy = power * seconds * sampleRate / (6 * std::log(10.));
    const double total = sum + curve.tailEnergy;
    curve.db.resize(n);
    for (std::size_t i = 0; i < n; ++i)
        curve.db[i] = 10 * std::log10((remaining[i] + curve.tailEnergy) / total);
    curve.dynamicRangeDb = curve.tailEnergy > 0 ? -10 * std::log10(curve.tailEnergy / total) : 300;
    curve.total = total;
    return curve;
}

SdnMultiSlope multiSlope(const std::vector<double> &db, double sampleRate, double usableDb) {
    SdnMultiSlope result;
    const double bottom = -std::min(55., usableDb - 10);
    if (bottom > -35)
        return result;
    std::vector<double> t, y;
    for (std::size_t i = 0; i < db.size(); i += 8) {
        if (db[i] > -10)
            continue;
        if (db[i] < bottom)
            break;
        t.push_back(double(i) / sampleRate);
        y.push_back(db[i]);
    }
    const std::size_t n = t.size();
    if (n < 40)
        return result;
    // Prefix sums make every split O(1).
    std::vector<double> st(n + 1), sy(n + 1), stt(n + 1), sty(n + 1), syy(n + 1);
    for (std::size_t i = 0; i < n; ++i) {
        st[i + 1] = st[i] + t[i];
        sy[i + 1] = sy[i] + y[i];
        stt[i + 1] = stt[i] + t[i] * t[i];
        sty[i + 1] = sty[i] + t[i] * y[i];
        syy[i + 1] = syy[i] + y[i] * y[i];
    }
    auto segment = [&](std::size_t a, std::size_t b, double &slope) {
        const double m = double(b - a), x = st[b] - st[a], z = sy[b] - sy[a];
        const double xx = stt[b] - stt[a], xz = sty[b] - sty[a], zz = syy[b] - syy[a];
        const double v = m * xx - x * x;
        slope = v > 0 ? (m * xz - x * z) / v : 0;
        const double intercept = (z - slope * x) / m;
        // Residual sum of squares of the fitted line.
        return zz - 2 * slope * xz - 2 * intercept * z + slope * slope * xx +
               2 * slope * intercept * x + intercept * intercept * m;
    };
    double singleSlope = 0;
    result.singleResidual = std::max(0., segment(0, n, singleSlope));
    double best = 1e300;
    std::size_t split = 0;
    double s1 = 0, s2 = 0;
    for (std::size_t k = n / 8; k < n - n / 8; ++k) {
        double a = 0, b = 0;
        const double residual = segment(0, k, a) + segment(k, n, b);
        // Each part must span at least 5 dB.
        if (y[0] - y[k - 1] < 5 || y[k] - y[n - 1] < 5)
            continue;
        if (residual < best) {
            best = residual;
            split = k;
            s1 = a;
            s2 = b;
        }
    }
    if (split == 0 || s1 >= 0 || s2 >= 0)
        return result;
    result.evaluated = true;
    result.doubleResidual = std::max(0., best);
    result.earlySeconds = -60 / s1;
    result.lateSeconds = -60 / s2;
    result.breakDb = y[split];
    result.detected = result.lateSeconds > 1.15 * result.earlySeconds &&
                      result.doubleResidual < .5 * result.singleResidual;
    return result;
}

SdnBandMetrics bandMetrics(const std::vector<double> &energy, std::size_t onset,
                           double sampleRate) {
    SdnBandMetrics m;
    const auto curve = decayCurve(energy, onset, sampleRate);
    if (curve.db.empty())
        return m;
    m.dynamicRangeDb = curve.dynamicRangeDb;
    // A range is usable when the curve still lies 10 dB above its truncated end.
    m.edt = fitLine(curve.db, sampleRate, 0, -10);
    m.edt.valid &= m.dynamicRangeDb >= 20;
    m.t20 = fitLine(curve.db, sampleRate, -5, -25);
    m.t20.valid &= m.dynamicRangeDb >= 35;
    m.t30 = fitLine(curve.db, sampleRate, -5, -35);
    m.t30.valid &= m.dynamicRangeDb >= 45;
    const std::size_t e50 = std::size_t(.05 * sampleRate), e80 = std::size_t(.08 * sampleRate);
    double early50 = 0, early80 = 0;
    for (std::size_t i = 0; i + onset < energy.size(); ++i) {
        if (i < e50)
            early50 += energy[onset + i];
        if (i < e80)
            early80 += energy[onset + i];
    }
    const double late80 = curve.total - early80;
    m.c80 = 10 * std::log10(early80 / std::max(late80, 1e-300));
    m.d50 = early50 / curve.total;
    m.multiSlope = multiSlope(curve.db, sampleRate, m.dynamicRangeDb);
    return m;
}

double correlation(const std::vector<double> &a, const std::vector<double> &b, std::size_t begin,
                   std::size_t end, int lag) {
    double ab = 0, aa = 0, bb = 0;
    for (std::size_t i = begin; i < end; ++i) {
        const long j = long(i) + lag;
        const double y = j >= 0 && j < long(b.size()) ? b[std::size_t(j)] : 0.;
        ab += a[i] * y;
        aa += a[i] * a[i];
        bb += y * y;
    }
    return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0.;
}
} // namespace

std::vector<double> sdnOctaveBand(const std::vector<double> &response, double sampleRate,
                                  double centre) {
    const double omega = 2 * pi * centre / sampleRate;
    const double alpha = std::sin(omega) * std::sinh(std::log(2.) / 2 * omega / std::sin(omega));
    const double a0 = 1 + alpha;
    SdnBiquad first;
    first.c = {alpha / a0, 0, -alpha / a0, -2 * std::cos(omega) / a0, (1 - alpha) / a0};
    SdnBiquad second = first;
    std::vector<double> out(response.size());
    for (std::size_t i = 0; i < response.size(); ++i)
        out[i] = second.tick(first.tick(response[i]));
    return out;
}

SdnImpulseMetrics analyseImpulseResponse(const std::vector<double> &left,
                                         const std::vector<double> &right, double sampleRate,
                                         long onset) {
    SdnImpulseMetrics m;
    const std::size_t n = std::min(left.size(), right.size());
    if (n == 0)
        return m;
    std::vector<double> energy(n);
    for (std::size_t i = 0; i < n; ++i) {
        energy[i] = left[i] * left[i] + right[i] * right[i];
        m.peak = std::max({m.peak, std::abs(left[i]), std::abs(right[i])});
        m.energy += energy[i];
    }
    if (onset < 0) {
        const double peak = *std::max_element(energy.begin(), energy.end());
        std::size_t i = 0;
        while (i < n && energy[i] < peak / 100)
            ++i;
        m.onset = std::min(i, n - 1);
    } else {
        m.onset = std::min<std::size_t>(std::size_t(onset), n - 1);
    }
    m.broadband = bandMetrics(energy, m.onset, sampleRate);
    for (int b = 0; b < sdnBandCount; ++b) {
        const auto l = sdnOctaveBand(left, sampleRate, sdnBandCentres[b]);
        const auto r = sdnOctaveBand(right, sampleRate, sdnBandCentres[b]);
        std::vector<double> e(n);
        for (std::size_t i = 0; i < n; ++i)
            e[i] = l[i] * l[i] + r[i] * r[i];
        m.bands[b] = bandMetrics(e, m.onset, sampleRate);
    }

    // Normalised echo density of the left microphone: fraction of samples
    // outside one standard deviation in a Hann window, divided by the Gaussian
    // expectation erfc(1 / sqrt 2).
    const int window = int(.02 * sampleRate), hop = int(.001 * sampleRate);
    std::vector<double> weights(window);
    double weightSum = 0;
    for (int i = 0; i < window; ++i)
        weightSum += weights[i] = .5 - .5 * std::cos(2 * pi * (i + .5) / window);
    for (auto &w : weights)
        w /= weightSum;
    const double gaussian = std::erfc(1 / std::sqrt(2.));
    for (std::size_t start = m.onset; start + window <= n; start += hop) {
        double variance = 0;
        for (int i = 0; i < window; ++i)
            variance += weights[i] * left[start + i] * left[start + i];
        const double sigma = std::sqrt(variance);
        double outside = 0;
        for (int i = 0; i < window; ++i)
            if (std::abs(left[start + i]) > sigma)
                outside += weights[i];
        const double density = sigma > 0 ? outside / gaussian : 0.;
        m.echoDensity.push_back(density);
        m.echoDensityMaximum = std::max(m.echoDensityMaximum, density);
        if (m.mixingTime < 0 && density >= 1)
            m.mixingTime = double(start - m.onset + window / 2) / sampleRate;
    }

    const std::size_t split = std::min(n, m.onset + std::size_t(.08 * sampleRate));
    const int maxLag = int(.001 * sampleRate);
    m.earlyCorrelation = correlation(left, right, m.onset, split, 0);
    m.lateCorrelation = correlation(left, right, split, n, 0);
    for (int lag = -maxLag; lag <= maxLag; ++lag) {
        const double e = correlation(left, right, m.onset, split, lag);
        const double l = correlation(left, right, split, n, lag);
        if (std::abs(e) > std::abs(m.earlyCorrelationMaximum))
            m.earlyCorrelationMaximum = e;
        if (std::abs(l) > std::abs(m.lateCorrelationMaximum))
            m.lateCorrelationMaximum = l;
    }
    return m;
}

double sdnBassRatio(const SdnBandArray &t) noexcept {
    return (t[1] + t[2]) / (t[3] + t[4]);
}
double sdnTrebleRatio(const SdnBandArray &t) noexcept {
    return (t[5] + t[6]) / (t[3] + t[4]);
}

double SdnBarronEnergies::c80() const noexcept {
    return 10 * std::log10((direct + early) / late);
}
double SdnBarronEnergies::strength() const noexcept {
    return 10 * std::log10(direct + early + late);
}

SdnBarronEnergies barronEnergies(double distance, double reverberationTime,
                                 double volume) noexcept {
    SdnBarronEnergies e;
    const double r = std::max(distance, .1), t = std::max(reverberationTime, .01);
    const double reflected = 31200 * t / volume * std::exp(-.04 * r / t);
    e.direct = 100 / (r * r);
    e.early = reflected * (1 - std::exp(-1.11 / t));
    e.late = reflected * std::exp(-1.11 / t);
    return e;
}

} // namespace organ::sdn
