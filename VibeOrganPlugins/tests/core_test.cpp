#include "OrganEngine.h"
#include "OrganDocument.h"
#include <fstream>
#include <iostream>
#include <vector>
#include <cmath>
#include <chrono>
#include <stdexcept>
#include <sstream>
#include <algorithm>
void check(bool x, const char *msg) {
    if (!x)
        throw std::runtime_error(msg);
}
int main(int argc, char **argv) {
    try {
        if (argc != 2) {
            std::cerr << "Usage: core_test instrument.organ.json\n";
            return 2;
        }
        std::istringstream file(organ::compileDocument(std::filesystem::u8path(argv[1]), 48000));
        auto e = organ::Engine::load(file);
        std::cout << e->name() << "; " << e->sampleRate() << " Hz; " << e->stops().size()
                  << " stops\n";
        int d = -1, s = -1, n = 60;
        for (int i = 0; i < int(e->stops().size()); ++i)
            if (e->stops()[i].division == 0) {
                s = i;
                break;
            }
        check(s >= 0, "test needs stop in first division");
        d = e->stops()[s].division;
        for (int i = 0; i < int(e->stops().size()); ++i)
            e->setStop(i, i == s);
        e->setRoute(0, d);
        e->setRoute(1, d);
        e->setWetDb(-6);
        e->noteOn(0, n);
        int pipes = e->activePipes();
        check(pipes > 0, "no pipes");
        e->noteOn(1, n);
        check(e->activePipes() == pipes, "duplicate coupled pipe");
        const int size = e->sampleRate();
        std::vector<float> l(size), r(size);
        auto render = [&]() {
            auto a = std::chrono::steady_clock::now();
            e->render(l.data(), r.data(), size);
            double peak = 0;
            for (int i = 0; i < size; ++i) {
                check(std::isfinite(l[i]) && std::isfinite(r[i]), "nonfinite");
                peak = std::max({peak, double(std::abs(l[i])), double(std::abs(r[i]))});
            }
            auto elapsed =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
            std::cout << "1 s: peak=" << peak << ", wall=" << elapsed << " s\n";
            return peak;
        };
        check(render() > 1e-8, "silent first stop");
        e->noteOff(0, n);
        check(render() > 1e-8, "other channel should sustain");
        e->setTremulant(d, 5, .2);
        check(render() > 1e-8, "silent tremulant");
        e->noteOff(1, n);
        render();
        check(e->activePipes() == 0, "stuck voice");
        e->reset();
        check(render() == 0, "reset not silent");
        int tested = 0;
        for (int st = 0; st < int(e->stops().size()); ++st) {
            for (int i = 0; i < int(e->stops().size()); ++i)
                e->setStop(i, i == st);
            int div = e->stops()[st].division;
            e->setRoute(0, div);
            int note = std::min(e->divisions()[div].high, std::max(e->divisions()[div].low, 60));
            e->noteOn(0, note);
            if (e->activePipes() > 0) {
                check(render() > 1e-9, "silent stop");
                ++tested;
            }
            e->reset();
        }
        check(tested > 0, "no stop rendered");
        std::cout << "Individual stops rendered: " << tested << "\n";
        if (e->divisions().size() > 1) {
            int second = -1;
            for (int i = 0; i < int(e->stops().size()); ++i)
                if (e->stops()[i].division == 1) {
                    second = i;
                    break;
                }
            if (second >= 0) {
                for (int i = 0; i < int(e->stops().size()); ++i)
                    e->setStop(i, i == second);
                for (int a = 0; a < int(e->divisions().size()); ++a)
                    for (int b = 0; b < int(e->divisions().size()); ++b)
                        e->setCoupler(a, b, false);
                e->setRoute(0, 0);
                e->noteOn(0, 60);
                check(e->activePipes() == 0, "unexpected division");
                e->setCoupler(0, 1, true);
                check(e->activePipes() > 0, "coupler failed");
                check(render() > 1e-9, "coupled audio silent");
                e->setCoupler(0, 1, false);
                render();
                check(e->activePipes() == 0, "coupler release failed");
            }
        }
        std::istringstream malformed("ORGAN_NATIVE_1 48000 4 8 64 25 bad");
        bool rejected = false;
        try {
            organ::Engine::load(malformed);
        } catch (...) {
            rejected = true;
        }
        check(rejected, "invalid bank accepted");
        std::cout << "PASS\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
