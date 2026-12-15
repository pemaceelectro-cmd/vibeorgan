#include "OrganDocument.h"
#include "OrganEngine.h"
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

int main(int argc, char **argv) {
    try {
        if (argc != 2 && argc != 3) {
            std::cerr << "Usage: organ_render_benchmark instrument.organ.json [output.raw]\n";
            return 2;
        }
        std::istringstream input(organ::compileDocument(std::filesystem::u8path(argv[1]), 48000));
        auto engine = organ::Engine::load(input);
        for (int i = 0; i < int(engine->stops().size()); ++i)
            engine->setStop(i, true);
        for (int d = 0; d < int(engine->divisions().size()); ++d) {
            engine->setTremulant(d, 5, .2);
            engine->noteOnDivision(d, 48);
            engine->noteOnDivision(d, 60);
        }
        engine->setWetDb(-6);
        std::cout << engine->activePipes() << " pipes\n";
        std::vector<float> left(48000), right(48000);
        std::ofstream out;
        if (argc == 3) {
            out.open(argv[2], std::ios::binary);
            if (!out)
                throw std::runtime_error("Cannot open output");
        }
        for (int i = 0; i < 3; ++i) {
            auto start = std::chrono::steady_clock::now();
            engine->render(left.data(), right.data(), 48000);
            auto wall =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            std::cout << wall << " s per 1 s audio\n";
            for (int j = 0; j < 48000; ++j)
                if (!std::isfinite(left[j]) || !std::isfinite(right[j]))
                    throw std::runtime_error("Nonfinite output");
            if (out.is_open()) {
                out.write(reinterpret_cast<const char *>(left.data()), left.size() * sizeof(float));
                out.write(reinterpret_cast<const char *>(right.data()),
                          right.size() * sizeof(float));
            }
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
