#include "OrganDocumentInternal.h"
#include "OrganSchema.h"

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

// Index of a "late_network" value.
int lateNetwork(const std::string &key) {
    for (int i = 0; i < 2; ++i)
        if (key == schema::lateNetworkKeys[i])
            return i;
    fail("late_network: expected \"single\" or \"coupled\"");
}

void validateRoomOptions(const J &r) {
    for (const auto &b : schema::roomOptional)
        optional(r, b);
    if (r.contains("late_network"))
        lateNetwork(text(r, "late_network"));
}

namespace {
// Delay in samples and signed gain of every image of a source towards one
// microphone, direct path first.
std::vector<double> imagePaths(const J &r, const Vec &source, const Microphones &mics, int ch,
                               int sr, const std::vector<Image> &imgs) {
    auto p = [&](const char *k) { return val(r, k); };
    const Vec dim{p("width"), p("depth"), p("height")};
    const double walls = std::sqrt(1 - p("wall_absorption")),
                 ground = std::sqrt(1 - p("floor_absorption")),
                 vault = std::sqrt(1 - p("ceiling_absorption"));
    const auto [a, b] = mics.pattern[ch];
    const double angle = mics.azimuth[ch] * pi / 180;
    std::vector<double> paths;
    for (auto &im : imgs) {
        Vec delta{};
        double d2 = 0;
        for (int k = 0; k < 3; ++k) {
            delta[k] = 2 * im.n[k] * dim[k] +
                       im.s[k] * std::clamp(source[k], .05, dim[k] - .05) - mics.position[ch][k];
            d2 += delta[k] * delta[k];
        }
        const double dist = std::sqrt(d2);
        const double cosang =
            dist < 1e-8 ? 1
                        : (delta[0] * std::cos(angle) + delta[1] * std::sin(angle)) / dist;
        const int wallHits =
            std::abs(2 * im.n[0] - (im.s[0] < 0)) + std::abs(2 * im.n[1] - (im.s[1] < 0));
        const int order = std::abs(2 * im.n[2] - (im.s[2] < 0)),
                  floorHits = order / 2 + (order % 2 && im.n[2] <= 0);
        const double refl = std::pow(walls, wallHits) * std::pow(ground, floorHits) *
                            std::pow(vault, order - floorHits);
        paths.push_back(std::max(1., dist * sr / 343));
        paths.push_back((a + b * cosang) * refl / std::max(.5, dist));
    }
    return paths;
}

Vec zonePosition(const J &r, const J &z) {
    const double w = val(r, "width"), d = val(r, "depth"), h = val(r, "height");
    return {val(z, "x", .05, w - .05), val(z, "y", .05, d - .05),
            val(z, "z", .1, std::min(34., h - .05))};
}
} // namespace

// Width in metres of the windchest of a zone, along the microphone axis: the
// authored "source_width", or the distance to the other side of the division,
// so that the C and C-sharp chests meet in the middle of the case.
double sourceWidth(const J &r, const A &zones, size_t index) {
    const auto &z = zones[index];
    if (z.contains("source_width"))
        return val(z, "source_width", 0, schema::maximumSourceWidth);
    const auto own = zonePosition(r, z);
    for (size_t i = 0; i < zones.size(); ++i)
        if (i != index && division(text(zones[i], "id")) == division(text(z, "id"))) {
            const auto other = zonePosition(r, zones[i]);
            return std::clamp(std::hypot(own[0] - other[0], own[1] - other[1]), .5, 6.);
        }
    return 2;
}

// Version 8 trailer: late network and its options, room, microphones, then the
// image sources of both ends of every windchest.
void acousticLayout(std::ostream &out, const J &r, const A &zones, int sr,
                    const std::vector<Image> &imgs) {
    const double w = val(r, "width"), d = val(r, "depth"), h = val(r, "height");
    out << "ACOUSTICS "
        << (r.contains("late_network") ? lateNetwork(text(r, "late_network"))
                                       : schema::defaultLateNetwork(w, d, h));
    for (const auto &b : schema::roomOptional)
        out << ' ' << optional(r, b);
    out << '\n' << w << ' ' << d << ' ' << h << '\n';
    const auto mics = microphones(r);
    for (int ch = 0; ch < 2; ++ch) {
        const auto &m = mics.position[ch];
        out << m[0] << ' ' << m[1] << ' ' << m[2] << ' ' << mics.azimuth[ch] << ' '
            << mics.pattern[ch].first << ' ' << mics.pattern[ch].second << '\n';
    }
    const double axis = val(r, "pair_angle") * pi / 180;
    // A negative spacing exchanges the microphones: keep the left end on the
    // side of the left microphone.
    const double sense = val(r, "spacing") < 0 ? -1 : 1;
    out << zones.size() << '\n';
    for (size_t i = 0; i < zones.size(); ++i) {
        const double half = .5 * sense * sourceWidth(r, zones, i);
        for (int end : {-1, 1}) {
            auto source = zonePosition(r, zones[i]);
            source[0] += end * half * std::cos(axis);
            source[1] += end * half * std::sin(axis);
            for (int ch = 0; ch < 2; ++ch) {
                auto paths = imagePaths(r, source, mics, ch, sr, imgs);
                paths.erase(paths.begin(), paths.begin() + 2); // the direct path is the centre's
                array(out, paths);
            }
        }
    }
}

// Room record of a zone: paths from the centre of its windchest to each
// microphone (delay in samples, signed gain), then the 32 acoustic parameters.
void room(std::ostream &out, const J &r, const J &z, int sr, const std::vector<Image> &imgs) {
    auto p = [&](const char *k) { return val(r, k); };
    const auto mics = microphones(r);
    std::vector<double> paths;
    double diffuse[2];
    for (int ch = 0; ch < 2; ++ch) {
        const auto [a, b] = mics.pattern[ch];
        diffuse[ch] = std::sqrt(a * a + b * b / 3);
        const auto list = imagePaths(r, zonePosition(r, z), mics, ch, sr, imgs);
        paths.insert(paths.end(), list.begin(), list.end());
    }
    const size_t right = 2 * imgs.size();
    const double flight = (paths[0] + paths[right]) / 2,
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
}
} // namespace organ::document
