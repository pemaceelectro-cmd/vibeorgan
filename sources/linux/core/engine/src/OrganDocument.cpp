// Validate the instrument graph, then serialize prepared pipes and rooms.
#include "OrganDocumentInternal.h"
#include "OrganEngine.h"
#include "OutputRateConverter.h"
#include <fstream>
#include <iomanip>
#include <iterator>
#include <locale>
#include <set>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;
namespace organ {
using namespace document;
namespace {
J readOrgan(const fs::path &path) {
    auto filename = path.filename().u8string();
    if (filename.size() < 11 || filename.substr(filename.size() - 11) != ".organ.json")
        fail("expected .organ.json");
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    auto size = in.tellg();
    if (size <= 0 || size > 64 * 1024 * 1024)
        fail("file size");
    std::string bytes(size_t(size), '\0');
    in.seekg(0);
    if (!in.read(bytes.data(), size))
        fail("cannot read file");
    J root = J::parse(bytes, [](int depth, J::parse_event_t event, J &) {
        if ((event == J::parse_event_t::object_start || event == J::parse_event_t::array_start) &&
            depth >= 64)
            fail("maximum JSON nesting depth exceeded");
        return true;
    });
    format(root, "organ-studio-organ", 6);
    return root;
}

std::string compileDocumentImpl(const fs::path &path, int outputRate, StopRanks *rankMetadata,
                                const AcousticOverrides &overrides = {}) {
    StopRanks ranks;
    if (!OutputRateConverter::supported(outputRate))
        throw std::runtime_error("Unsupported sample rate");
    constexpr int sr = OutputRateConverter::calibratedRate;
    auto root = readOrgan(path);
    auto acoustics = at(root, "acoustics");
    if (text(acoustics, "engine") != "VibeVerb 5.1")
        fail("unsupported acoustics");
    if (!overrides.room.empty())
        acoustics["room"] = J::parse(overrides.room);
    if (!overrides.zones.empty()) {
        auto edited = J::parse(overrides.zones);
        const auto &authored = at(acoustics, "zones");
        if (!edited.is_array() || edited.size() != authored.size())
            fail("acoustic zone count must match the instrument");
        for (std::size_t i = 0; i < edited.size(); ++i)
            if (text(edited[i], "id") != text(authored[i], "id"))
                fail("acoustic zone IDs and order must match the instrument");
        acoustics["zones"] = std::move(edited);
    }
    auto &r = at(acoustics, "room");
    for (auto &b : schema::room)
        val(r, b.name, b.lo, b.hi);
    if (val(r, "mz") >= val(r, "height"))
        fail("listener outside room");
    validateRoomOptions(r);
    auto &zones = arr(at(acoustics, "zones"), 2, maxZones);
    auto &stops = arr(at(root, "stops"), 0, 64);
    std::vector<std::string> zn, ds;
    std::vector<PipePlacement> placements;
    const double width = acoustics.contains("stereo_width")
                             ? val(acoustics, "stereo_width", 0, 100) : 0.;
    for (auto &z : zones) {
        placements.push_back(placement(z));
        auto id = text(z, "id");
        if (std::find(zn.begin(), zn.end(), id) != zn.end())
            fail("duplicate zone");
        zn.push_back(id);
        auto d = division(id);
        if (std::find(ds.begin(), ds.end(), d) == ds.end())
            ds.push_back(d);
    }
    std::sort(ds.begin(), ds.end(), [](auto &a, auto &b) {
        auto rank = [](auto &d) { return d == "great" ? 0 : d == "pedal" ? 2 : 1; };
        return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
    });
    if (zn.size() != ds.size() * 2)
        fail("incomplete zone pairs");
    for (auto &d : ds) {
        index(zn, d + "_c");
        index(zn, d + "_cs");
    }
    std::vector<std::pair<int, int>> compass;
    for (auto &d : ds) {
        auto &c = arr(at(at(root, "compasses"), d.c_str()), 2, 2);
        int lo = integer(c[0], 0, 127), hi = integer(c[1], lo, 127);
        compass.emplace_back(lo, hi);
    }
    std::set<std::pair<int, int>> couplers;
    for (auto &c : arr(at(root, "couplers"), 0, maxDivisions * (maxDivisions - 1))) {
        auto &a = arr(c, 2, 2);
        int d = index(ds, str(a[0])), s = index(ds, str(a[1]));
        if (d == s || !couplers.emplace(d, s).second)
            fail("invalid coupler");
    }
    const bool windModel = root.contains("wind_supply") && !root["wind_supply"].is_null();
    const J *wind = windModel ? &root["wind_supply"] : nullptr;
    // Flag 2: an enabled supply with at least one physical bellows writes a
    // bellows record after each reservoir. Other banks keep flag 1, byte for byte.
    bool bellows = false;
    if (windModel && wind->is_object() && wind->contains("reservoirs") && (*wind)["reservoirs"].is_array() &&
        wind->contains("enabled") && (*wind)["enabled"].is_boolean() && (*wind)["enabled"].get<bool>())
        for (const auto &w : (*wind)["reservoirs"])
            bellows = bellows || (w.is_object() && w.contains("bellows"));
    auto imgs = images();
    Sos filters;
    for (int b = 0; b < 8; ++b) {
        double center = 62.5 * std::pow(2., b), low = b ? center / std::sqrt(2.) : 0,
               high = b == 7 ? 0 : center * std::sqrt(2.);
        auto f = design::butter(8, low, high, sr);
        f.resize(8, Biquad{1, 0, 0, 1, 0, 0});
        filters.insert(filters.end(), f.begin(), f.end());
    }
    std::ostringstream out;
    out.imbue(std::locale::classic());
    // Version 5: version 3/4 layout (wind model flag first) plus per-pipe character.
    // Version 6: version 5 plus the acoustic layout trailer before END.
    // Version 7: version 6 plus the jet drive record after each pipe's character.
    out << std::setprecision(17) << "ORGAN_NATIVE_7 " << (bellows ? 2 : int(windModel)) << ' ' << sr << ' ' << outputRate << ' ' << ds.size()
        << ' ' << zn.size() << ' ' << stops.size() << ' ' << imgs.size() << '\n';
    name(out, text(root, "name"));
    out << val(root, "master_gain", 0, 16) << ' ' << width << '\n';
    for (size_t i = 0; i < ds.size(); ++i) {
        name(out, ds[i]);
        out << compass[i].first << ' ' << compass[i].second << '\n';
    }
    if (windModel) {
        const bool enabled = boolean(at(*wind, "enabled"));
        const auto &reservoirs = arr(at(*wind, "reservoirs"), 1, ds.size());
        const auto &mapping = at(*wind, "division_reservoirs");
        if (!mapping.is_object() || mapping.size() != ds.size()) fail("wind division mapping");
        out << (enabled ? reservoirs.size() : 0) << '\n';
        std::vector<int> assignment;
        for (const auto &d : ds) assignment.push_back(integer(at(mapping, d.c_str()), 0, int(reservoirs.size()) - 1));
        if (enabled) array(out, assignment);
        for (const auto &w : reservoirs) {
            const std::array<double, 4> values{val(w, "nominal_pa", 100, 5000), val(w, "capacity_cm2", .1, 10000),
                val(w, "droop", 0, .15), val(w, "recovery_seconds", .01, 5)};
            if (enabled) array(out, values);
            if (!bellows) continue;
            const bool physical = w.contains("bellows");
            out << physical << '\n';
            if (!physical) continue;
            const auto &b = at(w, "bellows");
            const std::array<double, 6> geometry{val(b, "volume_l", 50, 20000), val(b, "plate_area_m2", .1, 10),
                val(b, "damping", .02, 1), val(b, "trunk_length_m", .2, 30), val(b, "trunk_diameter_cm", 3, 100),
                val(b, "chest_volume_l", 10, 5000)};
            array(out, geometry);
        }
    }
    for (size_t i = 0; i < ds.size(); ++i) {
        for (size_t j = 0; j < ds.size(); ++j)
            out << (i == j || couplers.count({int(i), int(j)})) << ' ';
        out << '\n';
    }
    for (size_t i = 0; i < zn.size(); ++i) {
        name(out, zn[i]);
        out << index(ds, division(zn[i])) << '\n'
            << std::pow(10., val(zones[i], "gain_db", -60, 12) / 20) << '\n';
        room(out, r, zones[i], sr, imgs, filters);
        const auto &p = placements[i];
        out << p.width << ' ' << int(p.layout) << '\n';
        array(out, p.positions);
        array(out, p.rankOffsets);
    }
    size_t total = 0;
    for (auto &entry : stops) {
        auto &s = at(entry, "stop");
        format(s, "organ-studio-stop", 11);
        if (text(s, "gain_unit") != "linear")
            fail("gain unit");
        auto d = text(s, "division_id");
        int di = index(ds, d);
        double master = val(s, "master_gain", 0, 16);
        name(out, text(s, "name"));
        out << di << ' ' << boolean(at(entry, "enabled")) << '\n';
        std::map<std::string, Voice> voices;
        for (auto &v : arr(at(s, "voices"), 0, 256)) {
            if (!voices.emplace(text(v, "id"), Voice(at(v, "voice"))).second)
                fail("duplicate voice");
        }
        std::map<int, const J *> sections;
        for (auto &sec : arr(at(s, "sections"), 1, 22)) {
            int n = integer(at(sec, "start_midi"), 0, 127);
            if (!sections.emplace(n, &sec).second)
                fail("invalid section");
            val(sec, "gain", 0, 16);
            for (auto &p : arr(at(sec, "pipes"), 0, 32)) {
                if (!voices.count(text(p, "voice_id")))
                    fail("missing voice");
                val(p, "gain", 0, 16);
                val(p, "detune_cents", -50, 50);
                for (auto &g : arr(at(p, "note_gains"), 128, 128))
                    num(g, 0, 16);
            }
        }
        if (!sections.count(0))
            fail("missing initial section");
        if (rankMetadata) {
            auto &stopRanks = ranks.emplace_back();
            for (const auto &[firstNote, section] : sections) {
                StopSectionRanks sectionRanks{firstNote, {}};
                for (const auto &pipe : at(*section, "pipes"))
                    sectionRanks.frequencyMultipliers.push_back(voices.at(text(pipe, "voice_id")).ratio);
                stopRanks.push_back(std::move(sectionRanks));
            }
        }
        for (int n = 0; n < 128; ++n) {
            struct Resolved {
                const Voice *v;
                double f, g;
                int rank;
            };
            std::vector<Resolved> resolved;
            auto &sec = *std::prev(sections.upper_bound(n))->second;
            int rank = 0;
            if (n >= compass[di].first && n <= compass[di].second && master > 0)
                for (auto &p : at(sec, "pipes").get_ref<const A &>()) {
                    auto &v = voices.at(text(p, "voice_id"));
                    double nominal = 440 * std::pow(2., (n - 69) / 12.) * v.ratio,
                           f = nominal * std::pow(2., val(p, "detune_cents") / 1200),
                           g = val(p, "gain") * val(sec, "gain") *
                               num(at(p, "note_gains").get_ref<const A &>()[n]);
                    if (nominal >= 20 && nominal < .45 * sr && f >= 20 && f < .45 * sr &&
                        g * v.get(n, "outputLevel") > 0)
                        resolved.push_back({&v, f, g * master, rank});
                    ++rank;
                }
            out << resolved.size() << '\n';
            for (auto &p : resolved) {
                if (++total > 65536)
                    fail("too many pipes");
                const int zone = index(zn, d + (n % 2 ? "_cs" : "_c"));
                pipe(out, *p.v, n, p.f, p.g, zone, sr, p.rank, windModel, true);
                if (out.tellp() > 64 * 1024 * 1024)
                    fail("coefficient data too large");
            }
        }
    }
    acousticLayout(out, r, zones, sr);
    out << "END\n";
    auto bank = out.str();
    if (rankMetadata)
        *rankMetadata = std::move(ranks);
    return bank;
}
}

std::string compileDocument(const fs::path &path, int outputRate) {
    return compileDocumentImpl(path, outputRate, nullptr);
}

std::string compileDocument(const fs::path &path, int outputRate, StopRanks &ranks) {
    return compileDocumentImpl(path, outputRate, &ranks);
}

AcousticOverrides authoredAcoustics(const fs::path &path) {
    const auto root = readOrgan(path);
    const auto &acoustics = at(root, "acoustics");
    return {at(acoustics, "room").dump(), at(acoustics, "zones").dump()};
}

std::string compileDocument(const fs::path &path, int outputRate, StopRanks &ranks,
                            const AcousticOverrides &acoustics) {
    return compileDocumentImpl(path, outputRate, &ranks, acoustics);
}
}
