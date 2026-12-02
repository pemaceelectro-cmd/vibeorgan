#include "OrganDocumentInternal.h"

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
// Prepare two path lists (delay in samples, signed gain), then
// the 32 acoustic parameters and FDN filter coefficients.
void room(std::ostream &out, const J &r, const J &z, int sr, const std::vector<Image> &imgs,
          const Sos &filters) {
    auto p = [&](const char *k) { return val(r, k); };
    Vec dim{p("width"), p("depth"), p("height")};
    Vec src{val(z, "x", .05, dim[0] - .05), val(z, "y", .05, dim[1] - .05),
            val(z, "z", .1, std::min(34., dim[2] - .05))};
    Vec center{p("mx") * dim[0], p("my") * dim[1], p("mz")};
    double pa = p("pair_angle") * pi / 180;
    Vec offset{.5 * p("spacing") * std::cos(pa), .5 * p("spacing") * std::sin(pa), 0};
    std::map<std::string, std::pair<double, double>> patterns{{"Omni", {1, 0}},
                                                              {"Cardioid", {.5, .5}},
                                                              {"Wide cardioid", {.75, .25}},
                                                              {"Supercardioid", {.37, .63}},
                                                              {"Hypercardioid", {.25, .75}},
                                                              {"Figure 8", {0, 1}}};
    std::vector<double> paths;
    double diffuse[2];
    for (int ch = 0; ch < 2; ++ch) {
        auto pat = patterns.find(text(r, ch ? "mic_r" : "mic_l"));
        if (pat == patterns.end())
            fail("microphone pattern");
        auto [a, b] = pat->second;
        diffuse[ch] = std::sqrt(a * a + b * b / 3);
        double angle = p(ch ? "angle_r" : "angle_l") * pi / 180;
        Vec mic{};
        for (int k = 0; k < 3; ++k)
            mic[k] = std::clamp(center[k] + (ch ? 1 : -1) * offset[k], .05, dim[k] - .05);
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
