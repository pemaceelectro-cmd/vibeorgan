// Shared late FDN (reference) versus the scattering delay network presets on a
// real instrument: render cost, output level and finite output. Not calibrated.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Measurement {
    double prepare = 0, seconds = 0, rmsHeld = 0, rmsTail = 0;
};

double rms(const std::vector<float> &l, const std::vector<float> &r) {
    double sum = 0;
    for (std::size_t i = 0; i < l.size(); ++i)
        sum += double(l[i]) * l[i] + double(r[i]) * r[i];
    return std::sqrt(sum / (2. * l.size()));
}

Measurement measure(const std::string &bank, organ::LateReverbModel model,
                    organ::sdn::SdnPreset preset, std::ofstream *raw) {
    std::istringstream input(bank);
    auto engine = organ::Engine::load(input);
    const auto selected = std::chrono::steady_clock::now();
    if (!engine->selectLateReverb(model, preset))
        throw std::runtime_error("Late reverb selection failed");
    Measurement result;
    result.prepare =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - selected).count();
    for (int i = 0; i < int(engine->stops().size()); ++i)
        engine->setStop(i, true);
    for (int d = 0; d < int(engine->divisions().size()); ++d) {
        engine->noteOnDivision(d, 48);
        engine->noteOnDivision(d, 60);
        engine->noteOnDivision(d, 67);
    }
    engine->setWetDb(-6);
    std::vector<float> left(48000), right(48000);
    for (int second = 0; second < 4; ++second) {
        if (second == 2)
            engine->allOff();
        const auto start = std::chrono::steady_clock::now();
        engine->render(left.data(), right.data(), 48000);
        result.seconds +=
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        for (int i = 0; i < 48000; ++i)
            if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                throw std::runtime_error("Nonfinite output");
        if (second == 1)
            result.rmsHeld = rms(left, right);
        if (second == 3)
            result.rmsTail = rms(left, right);
        if (raw)
            for (int i = 0; i < 48000; ++i) {
                raw->write(reinterpret_cast<const char *>(&left[i]), sizeof(float));
                raw->write(reinterpret_cast<const char *>(&right[i]), sizeof(float));
            }
    }
    return result;
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 2 && argc != 3) {
            std::cerr << "Usage: organ_late_reverb_benchmark instrument.organ.json "
                         "[output_prefix]\n"
                         "Writes interleaved stereo float32 at 48 kHz per model when a prefix "
                         "is given.\n";
            return 2;
        }
        const auto bank = organ::compileDocument(std::filesystem::u8path(argv[1]), 48000);
        struct Case {
            const char *name;
            organ::LateReverbModel model;
            organ::sdn::SdnPreset preset;
        };
        const Case cases[] = {
            {"fdn", organ::LateReverbModel::SharedFdn, organ::sdn::SdnPreset::ChapelNeutral},
            {"sdn_chamber", organ::LateReverbModel::ScatteringDelayNetwork,
             organ::sdn::SdnPreset::ChamberNeutral},
            {"sdn_chapel", organ::LateReverbModel::ScatteringDelayNetwork,
             organ::sdn::SdnPreset::ChapelNeutral},
            {"sdn_small_church", organ::LateReverbModel::ScatteringDelayNetwork,
             organ::sdn::SdnPreset::ChurchClear},
            {"sdn_large_church", organ::LateReverbModel::ScatteringDelayNetwork,
             organ::sdn::SdnPreset::ChurchNeutral},
            {"sdn_cathedral", organ::LateReverbModel::ScatteringDelayNetwork,
             organ::sdn::SdnPreset::CathedralNeutral},
        };
        std::cout << std::left << std::setw(18) << "model" << std::setw(12) << "prepare s"
                  << std::setw(16) << "s per 4 s"
                  << std::setw(14) << "rms held" << "rms tail (2 s after release)\n";
        for (const auto &c : cases) {
            std::ofstream raw;
            if (argc == 3) {
                raw.open(std::string(argv[2]) + c.name + ".f32", std::ios::binary);
                if (!raw)
                    throw std::runtime_error("Cannot open output");
            }
            const auto m = measure(bank, c.model, c.preset, argc == 3 ? &raw : nullptr);
            std::cout << std::setw(18) << c.name << std::setw(12) << m.prepare << std::setw(16)
                      << m.seconds << std::setw(14)
                      << m.rmsHeld << m.rmsTail << '\n';
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
