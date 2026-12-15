#include "OrganEngine.h"
#include <fstream>
#include <iostream>
#include <chrono>
#include <vector>
#include <cmath>
#include <algorithm>
int main(int argc, char **argv) {
    for (int mode = 0; mode < 3; ++mode) {
        std::vector<double> times;
        int pipes = 0;
        for (int rep = 0; rep < 3; ++rep) {
            std::ifstream in(argv[1]);
            auto e = organ::Engine::load(in);
            for (int i = 0; i < int(e->stops().size()); ++i)
                e->setStop(i, true);
            for (int d = 0; d < (mode == 0 ? 1 : int(e->divisions().size())); ++d) {
                e->noteOnDivision(d, 60);
                if (mode)
                    e->noteOnDivision(d, 61);
            }
            pipes = e->activePipes();
            e->setWetDb(-6);
            std::vector<float> l(48000), r(48000);
            e->render(l.data(), r.data(), 48000);
            if (mode == 2) {
                e->allOff();
                e->render(l.data(), r.data(), 48000);
            }
            auto t = std::chrono::steady_clock::now();
            e->render(l.data(), r.data(), 48000);
            times.push_back(
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
            for (int j = 0; j < 48000; ++j)
                if (!std::isfinite(l[j]) || !std::isfinite(r[j]))
                    return 2;
        }
        std::sort(times.begin(), times.end());
        std::cout << mode << " " << pipes << " " << times[1] << "\n";
    }
}
