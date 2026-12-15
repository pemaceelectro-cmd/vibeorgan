#include "OrganDocument.h"
#include <iostream>
#include <stdexcept>
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            return 2;
        std::cout << organ::compileDocument(std::filesystem::u8path(argv[2]), std::stoi(argv[1]));
        return std::cout ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
