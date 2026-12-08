#include "PitchResampler.h"
#include <cassert>
#include <iostream>
#include <vector>
using organ::PitchResampler;
int main() {
    const auto &table = PitchResampler::coefficients();
    double worst = 0;
    for (double a4 : {392., 415., 440., 465., 470.})
        for (int t = 0; t < 4; ++t)
            for (int pc = 0; pc < 12; ++pc) {
                double ratio = organ::pitchRatio(a4, t, pc), first = 0, last = 0, previous = 0;
                int crossings = 0, sourceIndex = 0;
                PitchResampler bus;
                bus.reset(ratio);
                for (int p = 0; p < 48000;) {
                    int n = std::min(1 + p % 64, 48000 - p), m = bus.required(n);
                    PitchResampler::Frame in[128]{}, out[64]{};
                    for (int j = 0; j < m; ++j)
                        in[j][0] = std::sin(6.283185307179586 * 440 * sourceIndex++ / 48000.);
                    bus.mix(in, n, out, table);
                    for (int j = 0; j < n; ++j) {
                        assert(std::isfinite(out[j][0]) && out[j][1] == 0);
                        if (p + j > 2000 && previous < 0 && out[j][0] >= 0) {
                            double x = p + j - 1 - previous / (out[j][0] - previous);
                            if (!crossings)
                                first = x;
                            last = x;
                            ++crossings;
                        }
                        previous = out[j][0];
                    }
                    p += n;
                }
                double err =
                    1200 * std::log2((crossings - 1) * 48000. / (last - first) / (440 * ratio));
                worst = std::max(worst, std::abs(err));
                assert(std::abs(err) < .05);
            }
    std::cout << "240 cases; max resampler error " << worst << " cents\n";
}
