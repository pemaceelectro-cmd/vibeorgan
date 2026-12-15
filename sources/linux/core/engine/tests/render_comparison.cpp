#include "OrganEngine.h"
#include <fstream>
#include <vector>
#include <iostream>
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    std::ifstream in(argv[1]);
    auto e = organ::Engine::load(in);
    std::ofstream o(argv[2], std::ios::binary);
    for (int i = 0; i < int(e->stops().size()); ++i)
        e->setStop(i, true);
    for (int d = 0; d < int(e->divisions().size()); ++d) {
        e->noteOnDivision(d, 60);
        e->noteOnDivision(d, 61);
        e->setTremulant(d, 5, .15);
    }
    std::vector<float> l(257), r(257);
    for (int i = 0; i < 600; ++i) {
        if (i == 160)
            e->allOff();
        if (i == 180)
            e->noteOnDivision(0, 60);
        if (i == 340)
            e->allOff();
        if (i == 200)
            e->setWetDb(-12);
        e->render(l.data(), r.data(), 257);
        o.write((char *)l.data(), 257 * 4);
        o.write((char *)r.data(), 257 * 4);
    }
}
