#include "CoefficientDesign.h"
#include <complex>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace organ::design {
using Complex = std::complex<double>;
Sos butter(int order, double low, double high, double fs) {
    if (order < 1 || order > 8 || !std::isfinite(fs) || fs <= 0 || low < 0 || high < 0 ||
        low >= fs / 2 || high >= fs / 2 || (low == 0 && high == 0) ||
        (low > 0 && high > 0 && low >= high))
        throw std::runtime_error("Invalid Butterworth design");
    const bool bp = low > 0 && high > 0, hp = high == 0;
    const double l = 2 * fs * std::tan(pi * low / fs), h = 2 * fs * std::tan(pi * high / fs);
    std::vector<Complex> poles;
    for (int i = 0; i < order; ++i) {
        Complex p = -std::polar(1., pi * (2 * i - order + 1) / (2 * order));
        if (bp) {
            auto q = p * (h - l) / 2.;
            auto d = std::sqrt(q * q - l * h);
            poles.push_back(q + d);
            poles.push_back(q - d);
        } else
            poles.push_back(hp ? l / p : h * p);
    }
    for (auto &p : poles)
        p = (2 * fs + p) / (2 * fs - p);
    std::vector<Complex> pairs;
    std::vector<double> real;
    for (auto p : poles) {
        if (p.imag() > 1e-12)
            pairs.push_back(p);
        else if (std::abs(p.imag()) <= 1e-12)
            real.push_back(p.real());
    }
    std::sort(pairs.begin(), pairs.end(), [](auto a, auto b) { return std::abs(a) < std::abs(b); });
    Sos out;
    int plus = bp ? order : hp ? order : 0, minus = bp ? order : hp ? 0 : order;
    auto section = [&](double a1, double a2, Complex p, int n) {
        double z[2] = {0, 0};
        for (int j = 0; j < n; ++j) {
            bool choosePlus = plus > 0 && (minus == 0 || std::abs(p - 1.) < std::abs(p + 1.));
            z[j] = choosePlus ? 1. : -1.;
            if (choosePlus)
                --plus;
            else
                --minus;
        }
        out.push_back({1., -z[0] - z[1], z[0] * z[1], 1., a1, a2});
    };
    // A real first-order pole precedes the second-order sections (SciPy convention).
    if (real.size() % 2) {
        section(-real.back(), 0, Complex(real.back()), 1);
        real.pop_back();
    }
    while (!real.empty()) {
        double a = real.back();
        real.pop_back();
        double b = real.back();
        real.pop_back();
        section(-a - b, a * b, Complex((a + b) / 2), 2);
    }
    for (auto p : pairs)
        section(-2 * p.real(), std::norm(p), p, 2);
    if (plus || minus)
        throw std::runtime_error("Butterworth pole pairing failed");
    // Normalize at the unity-gain point of the analog prototype.
    const double omega = bp ? 2 * std::atan(std::sqrt(l * h) / (2 * fs)) : hp ? pi : 0.;
    Complex z = std::polar(1., -omega), response = 1.;
    for (auto &b : out)
        response *= (b[0] + b[1] * z + b[2] * z * z) / (1. + b[4] * z + b[5] * z * z);
    double gain = 1 / std::abs(response);
    for (int i = 0; i < 3; ++i)
        out.front()[i] *= gain;
    return out;
}
Biquad peak(double f, double q, double fs) {
    double w = 2 * pi * f / fs, g = 1 / (1 + std::tan(w / (2 * q)));
    return {1 - g, 0, g - 1, 1, -2 * g * std::cos(w), 2 * g - 1};
}
}
