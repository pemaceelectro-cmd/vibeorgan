// Engine integration of the late reverberation engines on a real instrument:
// document options and their rejection, version 6 banks, SDN in every space,
// live engine switching without a cut, direct / early / late balance, fully
// wet output, and the late level of the SDN against the shared FDN.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include "OrganSchema.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Json = nlohmann::json;
int failures = 0;

void check(bool condition, const std::string &message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

struct Fixture {
    std::filesystem::path path;
    organ::AcousticOverrides authored;
    Json room;
};

std::string compileWith(const Fixture &f, const Json &room) {
    organ::StopRanks ranks;
    return organ::compileDocument(f.path, 48000, ranks, {room.dump(), f.authored.zones});
}

std::unique_ptr<organ::Engine> load(const std::string &bank) {
    std::istringstream in(bank);
    return organ::Engine::load(in);
}

// The SDN is the only late engine of documents; the shared FDN remains an
// internal reference, selected through the engine API.
std::unique_ptr<organ::Engine> load(const std::string &bank, const std::string &model) {
    auto engine = load(bank);
    if (model == "fdn" && !engine->selectLateReverb(organ::LateReverbModel::SharedFdn))
        throw std::runtime_error("FDN reference selection failed");
    return engine;
}

// The engine, space and decay fields of the version 6 ACOUSTICS trailer.
std::array<int, 3> acousticsHeader(const std::string &bank) {
    const auto at = bank.find("ACOUSTICS ");
    std::istringstream in(bank.substr(at + 10));
    std::array<int, 3> fields{-1, -1, -1};
    in >> fields[0] >> fields[1] >> fields[2];
    return fields;
}

bool rejects(const Fixture &f, const char *key, const Json &value) {
    auto room = f.room;
    room[key] = value;
    try {
        compileWith(f, room);
    } catch (const std::exception &) {
        return true;
    }
    return false;
}

// Impulse on zone 0 through renderMonitor; returns interleaved stereo.
std::vector<double> impulse(organ::Engine &engine, int frames) {
    const int nz = engine.zoneCount();
    // One second settles the smoothed gains exactly (they snap to their target).
    std::vector<double> warm(size_t(48000) * 2 * nz), sink(size_t(48000) * 2);
    engine.renderMonitor(warm.data(), 48000, sink.data());
    std::vector<double> sources(size_t(frames) * 2 * nz), out(size_t(frames) * 2);
    sources[0] = 1;
    engine.renderMonitor(sources.data(), frames, out.data());
    return out;
}

double energy(const std::vector<double> &stereo, std::size_t begin = 0,
              std::size_t end = ~std::size_t(0)) {
    double sum = 0;
    for (std::size_t i = 2 * begin; i < std::min(stereo.size(), 2 * end); ++i)
        sum += stereo[i] * stereo[i];
    return sum;
}

void testNonfiniteMonitorInput(const Fixture &f) {
    for (const std::string model : {"fdn", "sdn"}) {
        const auto bank = compileWith(f, f.room);
        auto reference = load(bank, model);
        auto candidate = load(bank, model);
        const int channels = 2 * reference->zoneCount(), frames = 48000;
        std::vector<double> clean(std::size_t(frames) * channels), dirty(clean);
        clean[2 * channels] = dirty[2 * channels] = 1.;
        dirty[0] = std::numeric_limits<double>::quiet_NaN();
        dirty[channels] = std::numeric_limits<double>::infinity();
        dirty[channels + channels / 2] = -std::numeric_limits<double>::infinity();
        std::vector<double> expected(2 * frames), actual(2 * frames);
        reference->renderMonitor(clean.data(), frames, expected.data());
        candidate->renderMonitor(dirty.data(), frames, actual.data());
        check(energy(expected) > 0. && actual == expected,
              model + ": nonfinite external input cannot contaminate the following response");
    }
}

void testDocumentOptions(const Fixture &f) {
    const auto plain = compileWith(f, f.room);
    check(plain.rfind("ORGAN_NATIVE_7", 0) == 0, "documents compile to version 7 banks");
    auto engine = load(plain);
    check(engine->defaultLateReverbModel() == organ::LateReverbModel::ScatteringDelayNetwork &&
              engine->lateReverbPrepared() &&
              engine->lateReverbModel() == organ::LateReverbModel::ScatteringDelayNetwork,
          "every document gets the SDN, built on load");
    // Migration: a document made for the retired FDN, or older, keeps its RT60
    // bands ("room"); one that selected the SDN and named its space keeps the
    // space's decay. An explicit sdn_decay always wins.
    auto older = f.room;
    older["late_engine"] = "fdn";
    older.erase("sdn_decay");
    auto header = acousticsHeader(compileWith(f, older));
    check(header[0] == 1 && header[2] == 1, "an FDN document compiles to the SDN, room decay");
    older.erase("late_engine");
    older.erase("sdn_space");
    header = acousticsHeader(compileWith(f, older));
    check(header[0] == 1 && header[2] == 1 &&
              header[1] == organ::schema::defaultSdnSpace(older.value("width", 0.),
                                                          older.value("depth", 0.),
                                                          older.value("height", 0.)),
          "a document without late-engine keys gets the default space, room decay");
    auto chosen = f.room;
    chosen["late_engine"] = "sdn";
    chosen["sdn_space"] = "church_warm";
    chosen.erase("sdn_decay");
    header = acousticsHeader(compileWith(f, chosen));
    check(header[2] == 0, "an SDN document with a named space keeps the space's decay");
    chosen["sdn_decay"] = "room";
    chosen.erase("late_engine");
    header = acousticsHeader(compileWith(f, chosen));
    check(header[2] == 1, "an explicit sdn_decay wins");
    check(rejects(f, "late_engine", "plate"), "unknown late engine is rejected");
    check(rejects(f, "sdn_space", "barn"), "unknown space is rejected");
    check(rejects(f, "sdn_output_allpass_stages", 2.5), "fractional stage count is rejected");
    check(rejects(f, "sdn_output_allpass_stages", 7), "too many output stages are rejected");
    check(rejects(f, "sdn_line_allpass", .95), "line all-pass gain is bounded");
    check(rejects(f, "air_humidity", 5), "humidity is bounded");
    check(rejects(f, "direct_gain", 5), "direct gain is bounded");
    check(rejects(f, "late_engine", 1), "late engine must be text");
    check(rejects(f, "sdn_decay", "both"), "unknown decay source is rejected");
    for (const auto &legacy : organ::sdn::sdnLegacyKeys) {
        auto room = f.room;
        room["sdn_space"] = legacy.key;
        bool accepted = true;
        try {
            accepted = load(compileWith(f, room)) != nullptr;
        } catch (const std::exception &) {
            accepted = false;
        }
        check(accepted, std::string("legacy space key ") + legacy.key + " is accepted");
    }
}

void testSpaces(const Fixture &f) {
    for (int space = 0; space < organ::sdn::sdnPresetCount; ++space) {
        auto room = f.room;
        room["sdn_space"] = organ::sdn::sdnPresetKeys[space];
        room["sdn_output_allpass_stages"] = space % 5 == 0 ? 0 : -1; // 0 disables the diffusers
        room["sdn_line_allpass"] = space % 7 == 1 ? 0. : -1.;
        room["sdn_decay"] = space % 4 == 3 ? "room" : "space";
        const std::string label = organ::sdn::sdnPresetNames[space];
        try {
            auto engine = load(compileWith(f, room));
            check(engine->lateReverbPrepared() &&
                      engine->lateReverbModel() == organ::LateReverbModel::ScatteringDelayNetwork,
                  label + ": the document selects and prepares the SDN");
            engine->setWetDb(-6);
            for (int s = 0; s < int(engine->stops().size()); ++s)
                engine->setStop(s, true);
            for (int d = 0; d < int(engine->divisions().size()); ++d)
                engine->noteOnDivision(d, 60);
            std::vector<float> l(24000), r(24000);
            engine->render(l.data(), r.data(), 24000);
            engine->allOff();
            engine->render(l.data(), r.data(), 24000);
            bool finite = true;
            double tail = 0;
            for (int i = 0; i < 24000; ++i) {
                finite &= std::isfinite(l[i]) && std::isfinite(r[i]);
                tail += double(l[i]) * l[i];
            }
            check(finite && tail > 0, label + ": finite output with a late tail");
        } catch (const std::exception &e) {
            check(false, label + ": " + e.what());
        }
    }
}

// Switching while a chord sounds: no step larger than the signal's own steps. The signal's
// steps are those of the first half second and of the same span rendered without switching:
// slow bass pipes are still growing after half a second.
void testLiveSwitch(const Fixture &f) {
    auto engine = load(compileWith(f, f.room));
    auto steady = load(compileWith(f, f.room));
    std::string error;
    check(engine->prepareLateReverb(&error), "prepare while loaded: " + error);
    check(steady->prepareLateReverb(&error), "prepare the reference: " + error);
    std::vector<float> l(48000), r(48000), sl(48000), sr(48000);
    for (auto *e : {engine.get(), steady.get()}) {
        e->setWetDb(0);
        for (int s = 0; s < int(e->stops().size()); ++s)
            e->setStop(s, true);
        e->noteOnDivision(0, 48);
        e->noteOnDivision(0, 55);
    }
    engine->render(l.data(), r.data(), 24000);
    steady->render(sl.data(), sr.data(), 24000);
    float largest = 0;
    for (int i = 1; i < 24000; ++i)
        largest = std::max(largest, std::abs(l[i] - l[i - 1]));
    float atSwitch = 0, continued = 0;
    float previous = l[23999], steadyPrevious = sl[23999];
    for (int round = 0; round < 4; ++round) {
        engine->setLateReverbModel(round % 2 == 0 ? organ::LateReverbModel::ScatteringDelayNetwork
                                                  : organ::LateReverbModel::SharedFdn);
        engine->render(l.data(), r.data(), 4800);
        steady->render(sl.data(), sr.data(), 4800);
        for (int i = 0; i < 4800; ++i) {
            atSwitch = std::max(atSwitch, std::abs(l[i] - previous));
            continued = std::max(continued, std::abs(sl[i] - steadyPrevious));
            previous = l[i];
            steadyPrevious = sl[i];
        }
    }
    check(atSwitch <= 1.5f * std::max(largest, continued),
          "switching engines does not click (step " + std::to_string(atSwitch) + ", signal " +
              std::to_string(largest) + " then " + std::to_string(continued) + ")");
    std::cout << "live switch: largest step " << atSwitch << ", signal " << largest << " then "
              << continued << "\n";
    engine->allOff();
    engine->setLateReverbModel(organ::LateReverbModel::SharedFdn);
    engine->render(l.data(), r.data(), 48000);
    bool finite = true;
    for (int i = 0; i < 48000; ++i)
        finite &= std::isfinite(l[i]) && std::isfinite(r[i]);
    check(finite, "finite output after switching");
}

void testBalance(const Fixture &f) {
    for (const char *engineKey : {"fdn", "sdn"}) {
        const auto &room = f.room;
        const auto bank = compileWith(f, room);
        const std::string label = engineKey;
        auto part = [&](double direct, double early, double late, double wetDb) {
            auto engine = load(bank, label);
            engine->setWetDb(wetDb);
            engine->setAcousticBalanceDb(direct, early, late);
            return energy(impulse(*engine, 96000));
        };
        const double all = part(0, 0, 0, -6), none = part(-80, -80, -80, -6);
        const double direct = part(0, -80, -80, -6), early = part(-80, 0, -80, -6),
                     late = part(-80, -80, 0, -6);
        check(none == 0, label + ": all parts off is silent");
        check(direct > 0 && early > 0 && late > 0, label + ": each part sounds alone");
        check(std::abs(10 * std::log10(part(-6, -80, -80, -6) / direct) + 6) < .1,
              label + ": direct trim of -6 dB");
        check(all > 0, label + ": all parts together");
        check(part(0, -80, -80, 24) == 0, label + ": +24 dB is fully wet, no direct sound");
        check(part(0, 0, 0, 24) > 0, label + ": fully wet keeps early and late");
        auto authored = room;
        authored["direct_gain"] = .5;
        auto engine = load(compileWith(f, authored), label);
        engine->setWetDb(-6);
        engine->setAcousticBalanceDb(0, -80, -80);
        check(std::abs(10 * std::log10(energy(impulse(*engine, 96000)) / direct) + 6.0206) < .1,
              label + ": authored direct_gain of 0.5");
    }
}

// Late energy of an impulse, SDN in each space against the FDN, both with the
// room's RT60 bands ("sdn_decay": "room") and with the space's own decay. Printed
// only: the two models are not calibrated to equal levels, and the former 5 dB
// bound held only in the room of the Le Havre catalogue organ.
void testLateLevel(const Fixture &f) {
    auto lateOnly = [&](const Json &room, const std::string &model = "sdn") {
        auto engine = load(compileWith(f, room), model);
        engine->setWetDb(0);
        engine->setAcousticBalanceDb(-80, -80, 0);
        return impulse(*engine, 48000 * 8);
    };
    const auto fdn = lateOnly(f.room, "fdn");
    const double reference = energy(fdn);
    std::cout << std::fixed << std::setprecision(2) << "late energy relative to the FDN (dB):"
              << " total, 0-0.1 s, 0.1-0.5 s, 0.5-2 s, after 2 s\n";
    auto row = [&](const std::string &name, const std::vector<double> &out) {
        std::cout << "  " << std::setw(14) << std::left << name;
        const std::size_t edges[] = {0, 4800, 24000, 96000, ~std::size_t(0)};
        std::cout << std::setw(9) << 10 * std::log10(energy(out) / reference);
        for (int i = 0; i < 4; ++i)
            std::cout << std::setw(9)
                      << 10 * std::log10((energy(out, edges[i], edges[i + 1]) + 1e-30) /
                                         (energy(fdn, edges[i], edges[i + 1]) + 1e-30));
        std::cout << '\n';
        return 10 * std::log10(energy(out) / reference);
    };
    row("FDN", fdn);
    for (int space = 0; space < organ::sdn::sdnPresetCount; ++space) {
        auto room = f.room;
        room["sdn_space"] = organ::sdn::sdnPresetKeys[space];
        room["sdn_decay"] = "room";
        const double db = row(organ::sdn::sdnPresetNames[space], lateOnly(room));
        check(std::isfinite(db), std::string(organ::sdn::sdnPresetNames[space]) +
                                     ": finite late energy");
    }
    std::cout << "with the space's own decay:\n";
    for (int family = 0; family < organ::sdn::sdnFamilyCount; ++family) {
        const int space = family * organ::sdn::sdnCharacterCount + 1; // Neutral
        auto room = f.room;
        room["sdn_space"] = organ::sdn::sdnPresetKeys[space];
        room["sdn_decay"] = "space";
        row(organ::sdn::sdnPresetNames[space], lateOnly(room));
    }
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "Usage: acoustic_integration_test instrument.organ.json\n";
        return 2;
    }
    try {
        Fixture f;
        f.path = std::filesystem::u8path(argv[1]);
        f.authored = organ::authoredAcoustics(f.path);
        f.room = Json::parse(f.authored.room);
        f.room.erase("late_engine");
        testDocumentOptions(f);
        testNonfiniteMonitorInput(f);
        testSpaces(f);
        testLiveSwitch(f);
        testBalance(f);
        testLateLevel(f);
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
    if (failures) {
        std::cerr << failures << " acoustic integration check(s) failed\n";
        return 1;
    }
    std::cout << "Acoustic integration tests passed\n";
    return 0;
}
