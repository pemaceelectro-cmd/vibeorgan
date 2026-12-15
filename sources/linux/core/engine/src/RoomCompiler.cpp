#include "OrganDocumentInternal.h"
#include "OrganSchema.h"
#include "sdn/SdnPresetId.h"

namespace organ::document {
// Enumerate image sources up to second order, direct path first.
std::vector<Image> images() {
    std::vector<Image> a;
    for (int x = -1; x <= 1; ++x)
        for (int sx : {-1, 1})
            for (int y = -1; y <= 1; ++y)
                for (int sy : {-1, 1})
                    for (int z = -1; z <= 1; ++z)
                        for (int sz : {-1, 1}) {
                            int o = std::abs(2 * x - (sx < 0)) + std::abs(2 * y - (sy < 0)) +
                                    std::abs(2 * z - (sz < 0));
                            if (o <= 2)
                                a.push_back({o, {x, y, z}, {sx, sy, sz}});
                        }
    std::stable_sort(a.begin(), a.end(), [](auto &x, auto &y) { return x.order < y.order; });
    return a;
}
using Vec = std::array<double, 3>;

namespace {
// Stereo pair: positions (clamped inside the room), axis azimuth in degrees,
// first-order pattern {omni, dipole}.
struct Microphones {
    Vec position[2];
    double azimuth[2];
    std::pair<double, double> pattern[2];
};

Microphones microphones(const J &r) {
    auto p = [&](const char *k) { return val(r, k); };
    Vec dim{p("width"), p("depth"), p("height")};
    Vec center{p("mx") * dim[0], p("my") * dim[1], p("mz")};
    double pa = p("pair_angle") * pi / 180;
    Vec offset{.5 * p("spacing") * std::cos(pa), .5 * p("spacing") * std::sin(pa), 0};
    static const std::map<std::string, std::pair<double, double>> patterns{
        {"Omni", {1, 0}},           {"Cardioid", {.5, .5}},       {"Wide cardioid", {.75, .25}},
        {"Supercardioid", {.37, .63}}, {"Hypercardioid", {.25, .75}}, {"Figure 8", {0, 1}}};
    Microphones mics;
    for (int ch = 0; ch < 2; ++ch) {
        auto pat = patterns.find(text(r, ch ? "mic_r" : "mic_l"));
        if (pat == patterns.end())
            fail("microphone pattern");
        mics.pattern[ch] = pat->second;
        mics.azimuth[ch] = p(ch ? "angle_r" : "angle_l");
        for (int k = 0; k < 3; ++k)
            mics.position[ch][k] =
                std::clamp(center[k] + (ch ? 1 : -1) * offset[k], .05, dim[k] - .05);
    }
    return mics;
}

double optional(const J &r, const schema::OptionalBound &b) {
    if (!r.contains(b.name))
        return b.fallback;
    const double x = val(r, b.name, b.lo, b.hi);
    if (b.integer && x != std::floor(x))
        fail(std::string(b.name) + ": expected an integer");
    return x;
}
} // namespace

void validateRoomOptions(const J &r) {
    for (const auto &b : schema::roomOptional)
        optional(r, b);
    if (r.contains("late_engine")) {
        const auto engine = text(r, "late_engine");
        if (engine != schema::lateEngineKeys[0] && engine != schema::lateEngineKeys[1])
            fail("late_engine: expected \"sdn\" (obsolete key)");
    }
    if (r.contains("sdn_space")) {
        const auto space = text(r, "sdn_space");
        if (sdn::sdnPresetIndex(space) < 0)
            fail("sdn_space: unknown space");
    }
    if (r.contains("sdn_decay")) {
        const auto decay = text(r, "sdn_decay");
        if (decay != schema::sdnDecayKeys[0] && decay != schema::sdnDecayKeys[1])
            fail("sdn_decay: expected \"space\" or \"room\"");
    }
}

// Version 6 trailer: everything the engine needs to place the shared SDN in the
// room (dimensions, microphones, zone positions) and the late-engine options.
void acousticLayout(std::ostream &out, const J &r, const A &zones, int sr) {
    validateRoomOptions(r);
    const auto key = [&](const char *name, const char *fallback) {
        return r.contains(name) ? text(r, name) : std::string(fallback);
    };
    // The SDN is the only late engine: the field stays in the trailer (1).
    const int engine = 1;
    const bool namesSpace = r.contains("sdn_space");
    const int space = namesSpace ? sdn::sdnPresetIndex(text(r, "sdn_space"))
                                 : schema::defaultSdnSpace(val(r, "width"), val(r, "depth"),
                                                           val(r, "height"));
    // Without "late_engine": "sdn" the document predates the SDN or was made
    // for the retired FDN (where "sdn_space" was only a stored preference).
    const bool selectsSdn = key("late_engine", "") == schema::lateEngineKeys[1] ||
                            r.contains("sdn_decay");
    const int decay = r.contains("sdn_decay")
                          ? (text(r, "sdn_decay") == "room" ? 1 : 0)
                          : schema::defaultSdnDecay(namesSpace, selectsSdn);
    out << "ACOUSTICS " << engine << ' ' << space << ' ' << decay << ' '
        << sr * val(r, "predelay") * .001;
    for (const auto &b : schema::roomOptional)
        out << ' ' << optional(r, b);
    out << '\n' << val(r, "width") << ' ' << val(r, "depth") << ' ' << val(r, "height") << '\n';
    const auto mics = microphones(r);
    for (int ch = 0; ch < 2; ++ch) {
        const auto &m = mics.position[ch];
        out << m[0] << ' ' << m[1] << ' ' << m[2] << ' ' << mics.azimuth[ch] << ' '
            << mics.pattern[ch].first << ' ' << mics.pattern[ch].second << '\n';
    }
    out << zones.size() << '\n';
    for (const auto &z : zones)
        out << val(z, "x") << ' ' << val(z, "y") << ' ' << val(z, "z") << '\n';
}

// Prepare two path lists (delay in samples, signed gain), then
// the 32 acoustic parameters and FDN filter coefficients.
void room(std::ostream &out, const J &r, const J &z, int sr, const std::vector<Image> &imgs,
          const Sos &filters) {
    auto p = [&](const char *k) { return val(r, k); };
    Vec dim{p("width"), p("depth"), p("height")};
    Vec src{val(z, "x", .05, dim[0] - .05), val(z, "y", .05, dim[1] - .05),
            val(z, "z", .1, std::min(34., dim[2] - .05))};
    const auto mics = microphones(r);
    std::vector<double> paths;
    double diffuse[2];
    for (int ch = 0; ch < 2; ++ch) {
        auto [a, b] = mics.pattern[ch];
        diffuse[ch] = std::sqrt(a * a + b * b / 3);
        double angle = mics.azimuth[ch] * pi / 180;
        const Vec &mic = mics.position[ch];
        for (auto &im : imgs) {
            Vec delta{};
            double d2 = 0;
            for (int k = 0; k < 3; ++k) {
                delta[k] =
                    2 * im.n[k] * dim[k] + im.s[k] * std::clamp(src[k], .05, dim[k] - .05) - mic[k];
                d2 += delta[k] * delta[k];
            }
            double dist = std::sqrt(d2),
                   cosang = dist < 1e-8
                                ? 1
                                : (delta[0] * std::cos(angle) + delta[1] * std::sin(angle)) / dist;
            int walls =
                std::abs(2 * im.n[0] - (im.s[0] < 0)) + std::abs(2 * im.n[1] - (im.s[1] < 0));
            int order = std::abs(2 * im.n[2] - (im.s[2] < 0)),
                floor = order / 2 + (order % 2 && im.n[2] <= 0);
            double refl = std::pow(std::sqrt(1 - p("wall_absorption")), walls) *
                          std::pow(std::sqrt(1 - p("floor_absorption")), floor) *
                          std::pow(std::sqrt(1 - p("ceiling_absorption")), order - floor);
            paths.push_back(std::max(1., dist * sr / 343));
            paths.push_back((a + b * cosang) * refl / std::max(.5, dist));
        }
    }
    size_t right = 2 * imgs.size();
    double flight = (paths[0] + paths[right]) / 2,
           adjust = (p("dry_delay_scale") - 1) * flight + sr * p("dry_delay_ms") * .001;
    paths[0] += adjust;
    paths[right] += adjust;
    array(out, paths);
    std::vector<double> knobs{0,
                              0,
                              0,
                              p("size"),
                              p("diffusion"),
                              flight + sr * p("predelay") * .001,
                              p("early_gain"),
                              p("late_gain"),
                              p("stereo"),
                              p("wet"),
                              std::pow(10., p("output_db") / 20),
                              diffuse[0],
                              diffuse[1]};
    for (auto &x : arr(at(r, "rt60_bands"), 8, 8))
        knobs.push_back(num(x, .15, 12));
    for (auto &x : arr(at(r, "band_gain_db"), 8, 8))
        knobs.push_back(std::pow(10., num(x, -24, 12) / 20));
    for (auto k : {"modulation", "spin", "wander"})
        knobs.push_back(p(k));
    array(out, knobs);
    for (auto &f : filters)
        array(out, f);
    array(out, schema::roomRandom);
}
} // namespace organ::document
