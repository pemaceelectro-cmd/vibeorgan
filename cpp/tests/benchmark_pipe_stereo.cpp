// Run the same source against the baseline and current organ_core libraries.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <fstream>
#ifdef __linux__
#include <unistd.h>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#endif

namespace {
std::size_t workingSet() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return counters.WorkingSetSize;
#elif defined(__linux__)
    std::ifstream stat("/proc/self/statm");
    std::size_t pages=0,resident=0;
    if (stat>>pages>>resident) return resident*std::size_t(sysconf(_SC_PAGESIZE));
#endif
    return 0;
}

void play(organ::Engine &engine, int limit, const std::string &registration) {
    for (int i = 0; i < int(engine.stops().size()); ++i)
        if (registration == "all")
            engine.setStop(i, true);
    // Rotate divisions across the compass. Rejected keys have already created
    // release tails, so discover the final key set before timing any audio.
    std::vector<std::pair<int, int>> keys;
    for (int n = 48; n <= 127 && engine.activePipes() < limit; ++n) {
        for (int d = 0; d < int(engine.divisions().size()) && engine.activePipes() < limit; ++d) {
            engine.noteOnDivision(d, n);
            if (engine.activePipes() <= limit) {
                keys.emplace_back(d, n);
            } else {
                engine.reset();
                for (auto [division, note] : keys)
                    engine.noteOnDivision(division, note);
            }
        }
    }
}

void measure(const std::string &bank, const std::string &registration, int requested, int frames,
             int wet, int pitch, int temperament, int workers, int repetitions) {
    std::istringstream input(bank);
    auto engine = organ::Engine::load(input);
    engine->prepareWorkers(workers);
    if (!engine->setTuning(pitch, temperament))
        throw std::runtime_error("Tuning setup failed");
    engine->setWetDb(wet);
    const auto memory = workingSet();
    play(*engine, requested, registration);
    if (!engine->activePipes())
        return;

    std::vector<float> left(frames), right(frames);
    for (int n = 0; n < 4096; n += frames)
        engine->render(left.data(), right.data(), frames);
    std::vector<double> times(repetitions);
    int overruns = 0, clipped = 0;
    double leftEnergy = 0, rightEnergy = 0, crossEnergy = 0;
    const double budgetUs = frames * 1e6 / 48000.;
    for (auto &time : times) {
        const auto start = std::chrono::steady_clock::now();
        engine->render(left.data(), right.data(), frames);
        time = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        overruns += time > budgetUs;
        for (int i = 0; i < frames; ++i) {
            const double l = left[i], r = right[i];
            if (!std::isfinite(l) || !std::isfinite(r))
                throw std::runtime_error("Non-finite output");
            clipped += std::abs(l) >= 1 || std::abs(r) >= 1;
            leftEnergy += l * l;
            rightEnergy += r * r;
            crossEnergy += l * r;
        }
    }
    std::sort(times.begin(), times.end());
    const double mean = std::accumulate(times.begin(), times.end(), 0.) / repetitions;
    const double median = (times[repetitions / 2 - 1] + times[repetitions / 2]) * .5;
    auto percentile = [&](double q) {return times[std::min(repetitions-1,int(std::ceil(q*repetitions))-1)];};
    std::cout << workers << ',' << repetitions << ',' << registration << ',' << requested << ',' << engine->activePipes() << ','
              << engine->divisions().size() * 2 << ',' << frames << ',' << wet << ',' << pitch << ','
              << temperament << ',' << mean << ',' << median << ',' << percentile(.95) << ',' << percentile(.99) << ',' << percentile(.999) << ',' << times.back() << ','
              << overruns << ',' << memory << ',' << clipped << ',' << leftEnergy << ','
              << rightEnergy << ',' << crossEnergy << '\n';
}
} // namespace

int main(int argc, char **argv) {
    try {
        if ((argc != 3 && argc != 5 && argc != 7) ||
            (std::string(argv[2]) != "all" && std::string(argv[2]) != "default")) {
            std::cerr << "Usage: benchmark_pipe_stereo instrument.organ.json all|default [pipes frames [workers repetitions]]\n";
            return 2;
        }
        const auto bank = organ::compileDocument(std::filesystem::u8path(argv[1]), 48000);
        std::cout << std::setprecision(9)
                  << "workers,repetitions,registration,requested,active,zones,frames,wet_db,a4,temperament,mean_us,"
                     "median_us,p95_us,p99_us,p999_us,max_us,overruns,working_set_bytes,clipped_frames,left_energy,"
                     "right_energy,cross_energy\n";
        const std::vector<int> sizes = argc >= 5 ? std::vector<int>{std::stoi(argv[3])}
                                                 : std::vector<int>{1, 16, 32, 64, 128, 256, 512, 1024};
        const std::vector<int> blocks = argc >= 5 ? std::vector<int>{std::stoi(argv[4])}
                                                  : std::vector<int>{32, 64, 128, 256, 512, 1024};
        if (sizes.front() <= 0 || blocks.front() <= 0 || blocks.front() > 1024)
            throw std::runtime_error("Invalid pipe count or block size");
        const int workers=argc==7?std::stoi(argv[5]):1;
        const int repetitions=argc==7?std::stoi(argv[6]):100;
        if(workers<1||workers>8||repetitions<2||repetitions>100000) throw std::runtime_error("Invalid workers or repetitions");
        for (int requested : sizes)
            for (int frames : blocks)
                for (int wet : {-80, -6})
                    for (int tuning = 0; tuning < 3; ++tuning)
                        measure(bank, argv[2], requested, frames, wet, tuning == 1 ? 415 : 440,
                                tuning == 2 ? 2 : 0, workers, repetitions);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

