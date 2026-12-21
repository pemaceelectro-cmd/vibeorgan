// Acoustics on a real instrument: document options and their rejection, documents
// of the retired scattering delay network, older banks, the stereo image sources of
// each zone, live switching of the late network, direct / early / late balance.
#include "OrganDocument.h"
#include "OrganDocumentInternal.h"
#include "OrganEngine.h"
#include "OrganSchema.h"
#include "reverb/LegacySpaces.h"
#include "dsp/RoomAcoustics.h"
#include <nlohmann/json.hpp>
#include <algorithm>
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

std::unique_ptr<organ::Engine> load(const std::string &bank, organ::LateNetwork network) {
    auto engine = load(bank);
    engine->setLateNetwork(network);
    return engine;
}
const char *label(organ::LateNetwork network) {
    return network == organ::LateNetwork::Coupled ? "coupled" : "single";
}
constexpr organ::LateNetwork networks[] = {organ::LateNetwork::Single, organ::LateNetwork::Coupled};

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

// Impulse on one zone through renderMonitor; returns interleaved stereo. The
// impulse feeds the mid signal, and the side signal with the given gain: 1 is the
// left end of the windchest, -1 its right end.
std::vector<double> impulse(organ::Engine &engine, int frames, int zone = 0, double side = 0) {
    const int nz = engine.zoneCount();
    // One second settles the smoothed gains exactly (they snap to their target).
    std::vector<double> warm(size_t(48000) * 2 * nz), sink(size_t(48000) * 2);
    engine.renderMonitor(warm.data(), 48000, sink.data());
    std::vector<double> sources(size_t(frames) * 2 * nz), out(size_t(frames) * 2);
    sources[zone] = 1;
    sources[nz + zone] = side;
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
    for (const auto network : networks) {
        const auto bank = compileWith(f, f.room);
        auto reference = load(bank, network);
        auto candidate = load(bank, network);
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
              std::string(label(network)) + ": nonfinite external input cannot contaminate the following response");
    }
}

void testDocumentOptions(const Fixture &f) {
    const auto plain = compileWith(f, f.room);
    check(plain.rfind("ORGAN_NATIVE_8", 0) == 0, "documents compile to version 8 banks");
    for (const auto network : networks) {
        auto room = f.room;
        room["late_network"] = label(network);
        auto engine = load(compileWith(f, room));
        check(engine->defaultLateNetwork() == network && engine->lateNetwork() == network,
              std::string("the document selects the network: ") + label(network));
    }
    auto room = f.room;
    room.erase("late_network");
    room["width"] = 14;
    room["depth"] = 20;
    room["height"] = 8.5; // 2380 m3
    for (const char *key : {"mx", "my"})
        room[key] = 7;
    try {
        check(load(compileWith(f, room))->defaultLateNetwork() == organ::LateNetwork::Single,
              "a chapel defaults to one network");
    } catch (const std::exception &) {
        std::cout << "default network of a chapel: zones outside the small room, skipped\n";
    }
    check(rejects(f, "late_network", "plate") && rejects(f, "late_network", 1),
          "unknown network is rejected");
    check(rejects(f, "coupled_decay_ratio", .9), "decay ratio is bounded");
    check(rejects(f, "coupled_level_db", 1), "coupled level is bounded");
    check(rejects(f, "air_humidity", 5), "humidity is bounded");
    check(rejects(f, "direct_gain", 5), "direct gain is bounded");
    check(rejects(f, "late_engine", "plate") && rejects(f, "late_engine", 1),
          "unknown value of an obsolete key is rejected");
    check(rejects(f, "sdn_space", "barn"), "unknown space is rejected");
    check(rejects(f, "sdn_decay", "both"), "unknown decay source is rejected");
    // A document that used the decay of an SDN space keeps it as RT60 bands.
    auto old = f.room;
    old["late_engine"] = "sdn";
    old["sdn_space"] = "church_warm";
    old["sdn_output_allpass_stages"] = 2;
    auto bands = f.room;
    bands["rt60_bands"] = {9.23, 7.89, 8.19, 6.4, 5.22, 3.86, 2.37, 1.14};
    check(compileWith(f, old) == compileWith(f, bands), "the decay of an SDN space is kept");
    old["sdn_decay"] = "room";
    check(compileWith(f, old) == plain, "a document with its own decay keeps it");
}

// A version 7 bank (the trailer of the retired network, filters in the room
// records) still loads, as in projects saved by the plug-ins.
void testOlderBank(const Fixture &f) {
    const auto bank = compileWith(f, f.room);
    auto engine = load(bank);
    const int nz = engine->zoneCount();
    std::istringstream in(bank.substr(bank.find("ACOUSTICS ") + 10));
    std::string skipped, layout;
    for (int i = 0; i < 1 + int(std::size(organ::schema::roomOptional)); ++i)
        in >> skipped;
    for (int i = 0; i < 3 + 12; ++i) {
        in >> skipped;
        layout += ' ' + skipped;
    }
    std::string old = bank.substr(0, bank.find("ACOUSTICS "));
    old[13] = '7';
    // Insert 448 ignored values after the 32 parameters of every room record: the
    // line that follows the paths and starts with the three reserved zeros.
    std::string filters;
    for (int i = 0; i < 448; ++i)
        filters += " 0";
    std::istringstream lines(old);
    std::string line, rebuilt;
    int found = 0;
    while (std::getline(lines, line)) {
        rebuilt += line;
        if (line.rfind("0 0 0 ", 0) == 0 && line.rfind("0 0 0 0 ", 0) != 0 && std::count(line.begin(), line.end(), ' ') >= 31) {
            rebuilt += filters;
            ++found;
        }
        rebuilt += '\n';
    }
    check(found == nz, "room records found in the bank");
    rebuilt += "ACOUSTICS 1 20 0 0 1 -1 -1 -1 -1 20 50" + layout + ' ' + std::to_string(nz);
    for (int i = 0; i < 3 * nz; ++i)
        rebuilt += " 1";
    rebuilt += "\nEND\n";
    try {
        auto loaded = load(rebuilt);
        const auto out = impulse(*loaded, 48000);
        check(energy(out) > 0, "a version 7 bank sounds");
    } catch (const std::exception &e) {
        check(false, std::string("a version 7 bank loads: ") + e.what());
    }
}

// Every zone has its own reflections, different for both ends of its windchest.
void testImageSources(const Fixture &f) {
    const auto bank = compileWith(f, f.room);
    auto engine = load(bank);
    engine->setWetDb(24);
    engine->setAcousticBalanceDb(-80, 0, -80);
    const auto response = [&](int zone, double side) {
        engine->reset();
        return impulse(*engine, 24000, zone, side);
    };
    const auto centre = response(0, 0), left = response(0, 1), right = response(0, -1);
    const auto other = response(1, 0);
    check(left != right, "both ends of a windchest have their own images");
    check(centre != other, "two zones have their own images");
    double difference = 0;
    for (std::size_t i = 0; i < centre.size(); ++i) // linear: centre = (left + right) / 2
        difference = std::max(difference, std::abs(centre[i] - .5 * (left[i] + right[i])));
    check(difference < 1e-6, "a centred pipe feeds both ends equally");
    // Without width, both ends are the same point.
    auto narrow = f.authored;
    auto zones = Json::parse(narrow.zones);
    for (auto &z : zones)
        z["source_width"] = 0;
    organ::StopRanks ranks;
    const auto point =
        load(organ::compileDocument(f.path, 48000, ranks, {f.room.dump(), zones.dump()}));
    point->setWetDb(24);
    point->setAcousticBalanceDb(-80, 0, -80);
    const auto a = impulse(*point, 24000, 0, 1);
    point->reset();
    check(a == impulse(*point, 24000, 0, -1), "a point source has one set of images");
}

// Switching while a chord sounds: no step larger than the signal's own steps. The signal's
// steps are those of the first half second and of the same span rendered without switching:
// slow bass pipes are still growing after half a second.
void testLiveSwitch(const Fixture &f) {
    auto engine = load(compileWith(f, f.room));
    auto steady = load(compileWith(f, f.room));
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
        engine->setLateNetwork(networks[round % 2]);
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
          "switching networks does not click (step " + std::to_string(atSwitch) + ", signal " +
              std::to_string(largest) + " then " + std::to_string(continued) + ")");
    std::cout << "live switch: largest step " << atSwitch << ", signal " << largest << " then "
              << continued << "\n";
    engine->allOff();
    engine->setLateNetwork(organ::LateNetwork::Single);
    engine->render(l.data(), r.data(), 48000);
    bool finite = true;
    for (int i = 0; i < 48000; ++i)
        finite &= std::isfinite(l[i]) && std::isfinite(r[i]);
    check(finite, "finite output after switching");
}

void testBalance(const Fixture &f) {
    for (const auto network : networks) {
        const auto &room = f.room;
        const auto bank = compileWith(f, room);
        const std::string name = label(network);
        auto part = [&](double direct, double early, double late, double wetDb) {
            auto engine = load(bank, network);
            engine->setWetDb(wetDb);
            engine->setAcousticBalanceDb(direct, early, late);
            return energy(impulse(*engine, 96000));
        };
        const double all = part(0, 0, 0, -6), none = part(-80, -80, -80, -6);
        const double direct = part(0, -80, -80, -6), early = part(-80, 0, -80, -6),
                     late = part(-80, -80, 0, -6);
        check(none == 0, name + ": all parts off is silent");
        check(direct > 0 && early > 0 && late > 0, name + ": each part sounds alone");
        check(std::abs(10 * std::log10(part(-6, -80, -80, -6) / direct) + 6) < .1,
              name + ": direct trim of -6 dB");
        check(all > 0, name + ": all parts together");
        check(part(0, -80, -80, 24) == 0, name + ": +24 dB is fully wet, no direct sound");
        check(part(0, 0, 0, 24) > 0, name + ": fully wet keeps early and late");
        auto authored = room;
        authored["direct_gain"] = .5;
        auto engine = load(compileWith(f, authored), network);
        engine->setWetDb(-6);
        engine->setAcousticBalanceDb(0, -80, -80);
        check(std::abs(10 * std::log10(energy(impulse(*engine, 96000)) / direct) + 6.0206) < .1,
              name + ": authored direct_gain of 0.5");
    }
}

// Both networks have the same late energy and the same T30.
void testLateLevel(const Fixture &f) {
    const auto bank = compileWith(f, f.room);
    double level[2];
    for (int i = 0; i < 2; ++i) {
        auto engine = load(bank, networks[i]);
        engine->setWetDb(0);
        engine->setAcousticBalanceDb(-80, -80, 0);
        level[i] = 10 * std::log10(energy(impulse(*engine, 48000 * 8)));
    }
    std::cout << "late energy: single " << level[0] << " dB, coupled " << level[1] << " dB\n";
    check(std::abs(level[0] - level[1]) < 1, "both networks have the same late energy");
}
} // namespace

// Scattered early reflections: the engine counts the bounces of each image in the
// order the compiler writes them, and no specular image is as loud as the direct sound.
void testEarlyScattering(const Fixture &f) {
    const auto images = organ::document::images();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const auto &im = images[i];
        const int walls =
            std::abs(2 * im.n[0] - (im.s[0] < 0)) + std::abs(2 * im.n[1] - (im.s[1] < 0));
        const int vertical = std::abs(2 * im.n[2] - (im.s[2] < 0));
        const int floor = vertical / 2 + (vertical % 2 && im.n[2] <= 0);
        const std::array<int, 3> expected{walls, floor, vertical - floor};
        check(organ::detail::imageBounces(int(i)) == expected,
              "bounces of image " + std::to_string(i) + " match the compiler");
    }
    auto engine = load(compileWith(f, f.room));
    const auto out = impulse(*engine, 48000);
    std::size_t onset = 0;
    double direct = 0;
    for (std::size_t i = 0; i < out.size(); i += 2)
        if (std::abs(out[i]) > direct) {
            direct = std::abs(out[i]);
            onset = i / 2;
        }
    double strongest = 0;
    for (std::size_t i = onset + 48; i < onset + 4800; ++i)
        strongest = std::max({strongest, std::abs(out[2 * i]), std::abs(out[2 * i + 1])});
    check(strongest < .4 * direct, "early reflections stay 8 dB below the direct sound");
}

// Each zone enters the late networks on its own vectors: the tails of the two
// sides of a division are no longer the same filter, at any lag.
void testZoneInputs(const Fixture &f) {
    auto engine = load(compileWith(f, f.room));
    const int frames = 96000, skip = 9600;
    const auto a = impulse(*engine, frames, 0), b = impulse(*engine, frames, 1);
    std::vector<double> x, y;
    for (int i = skip; i < frames; ++i) {
        x.push_back(a[2 * std::size_t(i)]);
        y.push_back(b[2 * std::size_t(i)]);
    }
    double xx = 0, yy = 0, best = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        xx += x[i] * x[i];
        yy += y[i] * y[i];
    }
    for (int lag = -480; lag <= 480; ++lag) {
        double xy = 0;
        for (std::size_t i = 480; i + 480 < x.size(); ++i)
            xy += x[i] * y[std::size_t(int(i) + lag)];
        best = std::max(best, std::abs(xy));
    }
    check(best < .3 * std::sqrt(xx * yy), "the late tails of two zones are uncorrelated");
}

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
        if (const auto problem = organ::reverb::upgradeLegacyRoom(f.room); !problem.empty())
            throw std::runtime_error(problem);
        testDocumentOptions(f);
        testNonfiniteMonitorInput(f);
        testOlderBank(f);
        testImageSources(f);
        testEarlyScattering(f);
        testZoneInputs(f);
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
