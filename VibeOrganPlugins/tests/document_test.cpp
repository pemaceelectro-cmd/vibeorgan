#include "OrganDocument.h"
#include "OrganEngine.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
int main(int argc, char **argv) {
    try {
        if (argc < 3)
            return 2;
        const int rate = std::stoi(argv[1]);
        for (int i = 2; i < argc; ++i) {
            std::istringstream input(
                organ::compileDocument(std::filesystem::u8path(argv[i]), rate));
            auto engine = organ::Engine::load(input);
            if (engine->sampleRate() != rate || engine->stops().empty())
                throw std::runtime_error("Unexpected sample rate or empty instrument");
            std::cout << engine->name() << ": " << engine->stops().size() << " stops at " << rate
                      << " Hz\n";
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
