// Late reverberation: decay times, levels, stereo, stability, switching, block
// independence and documents written for the retired scattering delay network.
#include "reverb/LateReverb.h"
#include "reverb/LegacySpaces.h"
#include "reverb/Float4.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <nlohmann/json.hpp>
#include <random>
#include <string>
#include <utility>

using namespace organ::reverb;

namespace {
int failures = 0;
void check(bool ok, const std::string &what) {
    if (!ok) {
        ++failures;
        std::cout << "FAIL: " << what << '\n';
    }
}

constexpr double rate = 48000;
const BandArray church{5.2, 5.0, 4.8, 4.5, 4.1, 3.4, 2.3, 1.2};

LateReverbSettings settings() {
    LateReverbSettings s;
    s.rt60 = church;
    s.meanFreePath = 14;
    return s;
}

struct Stereo {
    std::vector<float> left, right;
};
// Response to an impulse of one input, or of both in phase (input 2).
Stereo impulse(LateReverb &reverb, int input, double seconds, int block = 64) {
    const int frames = int(seconds * rate);
    Stereo out{std::vector<float>(frames), std::vector<float>(frames)};
    std::vector<float> l(block), r(block);
    std::vector<char> used(block);
    for (int begin = 0; begin < frames; begin += block) {
        const int n = std::min(block, frames - begin);
        bool sounding[LateReverb::maximumFrames]{};
        std::fill(l.begin(), l.end(), 0.f);
        std::fill(r.begin(), r.end(), 0.f);
        if (begin == 0) {
            sounding[0] = true;
            l[0] = input != 1;
            r[0] = input != 0;
        }
        reverb.process(l.data(), r.data(), sounding, &out.left[begin], &out.right[begin], n);
    }
    return out;
}

// Three cascaded second-order band-passes, a third of an octave wide: the decay
// varies within an octave, and the longest part would dominate a wide band.
std::vector<double> narrow(const std::vector<float> &x, double centre) {
    const double w = 2 * 3.14159265358979323846 * centre / rate, alpha = std::sin(w) / 8.6;
    std::vector<double> y(x.begin(), x.end());
    for (int pass = 0; pass < 3; ++pass) {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto &v : y) {
            const double out = (alpha * (v - x2) + 2 * std::cos(w) * y1 - (1 - alpha) * y2) / (1 + alpha);
            x2 = x1;
            x1 = v;
            y2 = y1;
            y1 = v = out;
        }
    }
    return y;
}

double t30(const std::vector<double> &x) {
    std::vector<double> decay(x.size());
    double sum = 0;
    for (std::size_t i = x.size(); i-- > 0;)
        decay[i] = sum += x[i] * x[i];
    double n = 0, st = 0, sl = 0, stt = 0, stl = 0;
    for (std::size_t i = 0; i < x.size(); i += 16) {
        const double l = 10 * std::log10(decay[i] / sum), t = i / rate;
        if (l > -5 || l < -35)
            continue;
        ++n;
        st += t;
        sl += l;
        stt += t * t;
        stl += t * l;
    }
    return -60 * (n * stt - st * st) / (n * stl - st * sl);
}

template <class T> double energy(const std::vector<T> &x) {
    double sum = 0;
    for (double v : x)
        sum += v * v;
    return sum;
}
double decibels(double ratio) { return 10 * std::log10(ratio); }

void testDecayDesign() {
    check(std::abs(doubleSlopeT30(3, 3, .1) - 3) < 1e-6, "T30 of equal decays");
    const Atmosphere air;
    const auto d = coupledDecay(church, 1.6, -9, air);
    for (int b = 0; b < bandCount; ++b) {
        check(std::abs(doubleSlopeT30(d.fast[b], d.slow[b], std::pow(10., -.9)) / church[b] - 1) < .001,
              "designed T30 of band " + std::to_string(b));
        check(d.fast[b] < church[b] && d.slow[b] > church[b], "order of the two decays");
    }
    check(d.slow[0] / d.fast[0] > 1.5 && d.slow[7] / d.fast[7] < 1.3,
          "air absorption brings the decays together at 8 kHz");
}

void testResponses() {
    for (bool coupled : {false, true}) {
        const std::string name = coupled ? "coupled " : "single ";
        LateReverb reverb;
        reverb.prepare(settings());
        reverb.setCoupled(coupled);
        const auto left = impulse(reverb, 0, 9);
        reverb.reset();
        const auto right = impulse(reverb, 1, 9);
        for (int network = 0; network < 3; ++network)
            for (int line = 0; line < fdnLines; ++line)
                check(reverb.network(network).peakGain(line) < 1, "line gain below 1");
        double level = 0;
        for (int b = 1; b < bandCount; ++b) {
            const auto filtered = narrow(left.left, bandCentres[b]);
            const double measured = t30(filtered);
            std::cout << name << bandCentres[b] << " Hz: T30 " << measured << " s, target "
                      << church[b] << '\n';
            check(std::abs(measured / church[b] - 1) < .08, name + "T30 of band " + std::to_string(b));
        }
        // Documented level: .232 T / 2 per input and microphone (white noise: the
        // bands weigh by width, hence the top octaves dominate).
        for (int b = 2; b < 6; ++b) {
            std::vector<float> unit(left.left.size());
            unit[0] = 1;
            const double reference = energy(narrow(unit, bandCentres[b]));
            const double measured = (energy(narrow(left.left, bandCentres[b])) +
                                     energy(narrow(left.right, bandCentres[b])) +
                                     energy(narrow(right.left, bandCentres[b])) +
                                     energy(narrow(right.right, bandCentres[b]))) / 4;
            level = decibels(measured / reference / (.232 * church[b] / 2));
            std::cout << name << bandCentres[b] << " Hz: level " << level << " dB\n";
            check(std::abs(level) < 1.5, name + "level");
        }
        check(std::abs(decibels(energy(left.left) / energy(left.right))) < 1.5, name + "balance");
        check(std::abs(decibels(energy(left.left) / energy(right.right))) < 1.5, name + "inputs");
        double cross = 0;
        for (std::size_t i = 0; i < left.left.size(); ++i)
            cross += double(left.left[i]) * left.right[i];
        const double correlation = cross / std::sqrt(energy(left.left) * energy(left.right));
        check(std::abs(correlation) < .1, name + "outputs are decorrelated");
    }
}

void testCoherence() {
    auto s = settings();
    s.coherence = 1;
    s.coherenceFrequency = 400;
    LateReverb reverb;
    reverb.prepare(s);
    const auto out = impulse(reverb, 2, 4);
    for (int b : {0, 5}) {
        const auto l = narrow(out.left, bandCentres[b]), r = narrow(out.right, bandCentres[b]);
        double cross = 0;
        for (std::size_t i = 0; i < l.size(); ++i)
            cross += l[i] * r[i];
        cross /= std::sqrt(energy(l) * energy(r));
        std::cout << "coherence at " << bandCentres[b] << " Hz: " << cross << '\n';
        check(b ? std::abs(cross) < .25 : cross > .8, "coherence of close microphones");
    }
    s.width = 0;
    reverb.prepare(s);
    const auto mono = impulse(reverb, 0, 1);
    check(mono.left == mono.right, "zero width is monophonic");
}

void testBlocksAndSwitch() {
    // Random bursts, a network change at sample 20000, arbitrary block sizes.
    const int frames = 60000;
    std::mt19937 random(3);
    std::vector<float> l(frames), r(frames);
    std::vector<char> used(frames);
    for (int i = 0; i < frames; ++i)
        if (i % 15000 < 700) {
            l[i] = float(random() % 2000) / 1000 - 1;
            r[i] = float(random() % 2000) / 1000 - 1;
            used[i] = 1;
        }
    const auto render = [&](int seed) {
        auto s = settings();
        s.rt60 = uniformBands(.2); // short: the networks also go idle
        LateReverb reverb;
        reverb.prepare(s);
        std::mt19937 sizes(seed);
        Stereo out{std::vector<float>(frames), std::vector<float>(frames)};
        for (int i = 0; i < frames;) {
            int n = seed ? 1 + int(sizes() % 64) : 64;
            const int stop = i < 20000 ? 20000 : frames;
            n = std::min(n, stop - i);
            if (i == 20000)
                reverb.setCoupled(false);
            bool sounding[64];
            for (int k = 0; k < n; ++k)
                sounding[k] = used[i + k];
            reverb.process(&l[i], &r[i], sounding, &out.left[i], &out.right[i], n);
            i += n;
        }
        return out;
    };
    const auto a = render(0), b = render(5);
    check(a.left == b.left && a.right == b.right, "output independent of the block size");
    check(energy(a.left) > 0, "bursts are audible");
}

void testStability() {
    auto s = settings();
    s.rt60 = uniformBands(12);
    s.rt60[7] = .15;
    s.rt60[2] = .15; // extreme contrast between bands
    LateReverb reverb;
    reverb.prepare(s);
    const auto out = impulse(reverb, 0, 30);
    double late = 0, early = 0;
    for (std::size_t i = 0; i < out.left.size(); ++i) {
        check(std::isfinite(out.left[i]), "finite");
        (i < out.left.size() / 2 ? early : late) += double(out.left[i]) * out.left[i];
    }
    check(late < .01 * early, "long decays still decay");
}

void testLegacy() {
    using Json = nlohmann::json;
    const Json base{{"width", 20}, {"rt60_bands", {2, 2, 2, 2, 2, 2, 2, 2}}};
    auto room = base;
    check(upgradeLegacyRoom(room).empty() && room == base, "current rooms are unchanged");
    room.update({{"late_engine", "sdn"}, {"sdn_space", "cathedral"}, {"sdn_output_allpass_stages", 2}});
    check(upgradeLegacyRoom(room).empty() && room["rt60_bands"][3] == 8.46 &&
              room["rt60_bands"][0] == 12. && !room.contains("sdn_space") &&
              !room.contains("late_engine") && !room.contains("sdn_output_allpass_stages"),
          "a named space gives its decay");
    room = base;
    room.update({{"late_engine", "sdn"}, {"sdn_space", "church_warm"}, {"sdn_decay", "room"}});
    check(upgradeLegacyRoom(room).empty() && room == base, "room decay is kept");
    room = base;
    room["sdn_space"] = "nowhere";
    check(!upgradeLegacyRoom(room).empty(), "unknown space");
    room = base;
    room["sdn_decay"] = 3;
    check(!upgradeLegacyRoom(room).empty(), "wrong type");
}
} // namespace

void testEarlyField() {
    // The lines return the input only after the shortest of them: the early
    // field fills a share of the start, so the response is diffuse from the
    // first millisecond, below the level of its own decay by that share.
    for (bool coupled : {false, true}) {
        const std::string name = coupled ? "coupled " : "single ";
        LateReverb reverb;
        reverb.prepare(settings());
        reverb.setCoupled(coupled);
        const auto out = impulse(reverb, 2, .2);
        const auto power = [&](double from, double to) {
            double sum = 0;
            const int a = int(from * rate), b = int(to * rate);
            for (int i = a; i < b; ++i)
                sum += .5 * (double(out.left[i]) * out.left[i] + double(out.right[i]) * out.right[i]);
            return sum / (b - a);
        };
        const double reference = power(.06, .1);
        for (auto [from, to] : {std::pair{.001, .01}, {.01, .025}, {.025, .045}}) {
            const double level =
                decibels(power(from, to) / reference / LateReverb::earlyFieldShare);
            std::cout << name << "early field " << from * 1000 << "-" << to * 1000 << " ms: " << level
                      << " dB\n";
            check(level > -1.5 && level < 3, name + "early field level");
        }
        check(reverb.earlyFieldSeconds(coupled) < .3, name + "early field length");
    }
}

int main() {
    testDecayDesign();
    testResponses();
    testEarlyField();
    testCoherence();
    testBlocksAndSwitch();
    testStability();
    testLegacy();
    std::cout << (failures ? "FAILED\n" : "PASS\n");
    return failures ? 1 : 0;
}
