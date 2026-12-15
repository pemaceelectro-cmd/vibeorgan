#include "OrganEngine.h"
#include <fstream>
#include <iostream>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cassert>
#include <vector>
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    for (int notes : {1, 3, 6})
        for (auto setting : {std::pair<double, int>{440, 0}, {415, 0}, {440, 1}, {465, 1}}) {
            std::ifstream f(argv[1]);
            auto e = organ::Engine::load(f);
            assert(e->setTuning(setting.first, setting.second));
            assert(!e->setTuning(0, 0));
            for (int s = 0; s < int(e->stops().size()); ++s)
                e->setStop(s, true);
            for (int d = 0; d < int(e->divisions().size()); ++d)
                for (int n = 0; n < notes; ++n)
                    e->noteOnDivision(d, 48 + n);
            const int count = e->activePipes();
            assert(!e->setTuning(443, 2));
            float l[256], r[256];
            std::vector<double> times;
            for (int i = 0; i < 55; ++i) {
                auto start = std::chrono::steady_clock::now();
                e->render(l, r, 256);
                auto end = std::chrono::steady_clock::now();
                if (i >= 15)
                    times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
                for (int j = 0; j < 256; ++j)
                    assert(std::isfinite(l[j]) && std::isfinite(r[j]));
            }
            std::sort(times.begin(), times.end());
            std::cout << notes << "," << count << "," << setting.first << "," << setting.second
                      << "," << times[20] << "," << times[37] << std::endl;
            e->allOff();
            for (int i = 0; i < 300; ++i) {
                e->render(l, r, 256);
                if (e->setTuning(443, 2))
                    break;
            }
            assert(e->setTuning(443, 2));
            e->reset();
            assert(e->activePipes() == 0);
        }
}
