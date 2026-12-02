#include "OrganEngine.h"
#ifndef TILE_TEST_BANK
#include "OrganDocument.h"
#include <sstream>
#endif
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
// Accept a prepared native bank so this test can run without the JSON SDK.
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    try {
#ifndef TILE_TEST_BANK
        const auto bank = organ::compileDocument(std::filesystem::u8path(argv[1]), 48000);
#endif
        for (bool tuned : {false, true})
            for (int rate : {44100, 48000, 88200, 96000, 176400, 192000}) {
#ifdef TILE_TEST_BANK
                std::ifstream fa(argv[1]), fb(argv[1]);
#else
                std::istringstream fa(bank), fb(bank);
#endif
                auto a = organ::Engine::load(fa), b = organ::Engine::load(fb);
                for (auto *e : {a.get(), b.get()}) {
                    if (tuned && !e->setTuning(415, 1))
                        throw std::runtime_error("tuning");
                    if (!e->setOutputRate(rate))
                        throw std::runtime_error("rate");
                    for (int s = 0; s < int(e->stops().size()); ++s)
                        e->setStop(s, s < 4);
                    e->noteOnDivision(0, 60);
                    e->setTremulant(0, 5, .1);
                }
                constexpr int n = 8192;
                std::vector<float> al(n), ar(n), bl(n), br(n);
                for (int stage = 0; stage < 4; ++stage) {
                    for (auto *e : {a.get(), b.get()}) {
                        if (stage == 1)
                            e->setStereoWidth(0);
                        if (stage == 2) {
                            e->setStereoWidth(100);
                            e->allOff();
                        }
                        if (stage == 3)
                            e->noteOnDivision(0, 60);
                    }
                    a->render(al.data(), ar.data(), n);
                    for (int i = 0; i < n;) {
                        int k = std::min(n - i, 1 + (i % 257));
                        b->render(bl.data() + i, br.data() + i, k);
                        i += k;
                    }
                    for (int i = 0; i < n; ++i)
                        if (!std::isfinite(al[i]) || !std::isfinite(ar[i]) || al[i] != bl[i] ||
                            ar[i] != br[i])
                            throw std::runtime_error("block invariance");
                }
                std::cout << rate << " Hz (" << (tuned ? "tuned" : "original") << "): PASS\n";
            }
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
