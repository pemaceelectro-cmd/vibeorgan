// One feedback delay network against coupled volumes on a real instrument:
// render cost (with and without pipes), output level and finite output.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::unique_ptr<organ::Engine> load(const std::string &bank, organ::LateNetwork network) {
    std::istringstream input(bank);
    auto engine = organ::Engine::load(input);
    engine->setLateNetwork(network);
    return engine;
}

double rms(const std::vector<float> &l, const std::vector<float> &r) {
    double sum = 0;
    for (std::size_t i = 0; i < l.size(); ++i)
        sum += double(l[i]) * l[i] + double(r[i]) * r[i];
    return std::sqrt(sum / (2. * l.size()));
}

using Clock = std::chrono::steady_clock;
double percent(Clock::time_point start, double seconds) {
    return 100 * std::chrono::duration<double>(Clock::now() - start).count() / seconds;
}

void measure(const std::string &bank, organ::LateNetwork network, const char *name) {
    auto engine = load(bank, network);
    for (int i = 0; i < int(engine->stops().size()); ++i)
        engine->setStop(i, true);
    for (int d = 0; d < int(engine->divisions().size()); ++d)
        for (int note : {48, 60, 67})
            engine->noteOnDivision(d, note);
    std::vector<float> left(48000), right(48000);
    double held = 0, tail = 0, cost = 0;
    for (int second = 0; second < 4; ++second) {
        if (second == 2)
            engine->allOff();
        const auto start = Clock::now();
        engine->render(left.data(), right.data(), 48000);
        if (second == 1) {
            cost = percent(start, 1);
            held = rms(left, right);
        }
        if (second == 3)
            tail = rms(left, right);
        for (int i = 0; i < 48000; ++i)
            if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                throw std::runtime_error("Nonfinite output");
    }
    // Acoustics alone: noise in every zone, without pipes. Median of 7 runs.
    auto monitor = load(bank, network);
    const int channels = 2 * monitor->zoneCount(), frames = 48000;
    std::vector<double> sources(std::size_t(frames) * channels), out(2 * frames), costs;
    std::mt19937 random(1);
    std::normal_distribution<double> noise(0, .1);
    for (auto &x : sources)
        x = noise(random);
    for (int run = 0; run < 8; ++run) {
        const auto start = Clock::now();
        monitor->renderMonitor(sources.data(), frames, out.data());
        if (run)
            costs.push_back(percent(start, 1));
    }
    std::sort(costs.begin(), costs.end());
    std::cout << std::setw(10) << name << std::setw(16) << costs[3] << std::setw(18) << cost
              << std::setw(12) << held << tail << '\n';
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "Usage: organ_late_reverb_benchmark instrument.organ.json\n";
        return 2;
    }
    try {
        const auto bank = organ::compileDocument(std::filesystem::u8path(argv[1]), 48000);
        std::cout << "Cost in % of one core, real time at 48 kHz\n"
                  << std::left << std::setprecision(4) << std::setw(10) << "network"
                  << std::setw(16) << "room alone" << std::setw(18) << "tutti, 3 notes"
                  << std::setw(12) << "rms held" << "rms 1 s after release\n";
        measure(bank, organ::LateNetwork::Single, "single");
        measure(bank, organ::LateNetwork::Coupled, "coupled");
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
