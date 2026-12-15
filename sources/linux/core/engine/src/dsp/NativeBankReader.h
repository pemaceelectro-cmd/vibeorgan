#pragma once
// Bounded internal native format reader (outside the audio thread).
#include <istream>
#include <string>
#include <array>
#include <cmath>
#include <stdexcept>
#include <cstddef>

namespace organ::detail {

// Read the internal format produced by OrganDocument. Bounds
// protect loading against invalid values and excessive allocations.
struct Reader {
    std::istream &in;
    std::size_t memory = 0;
    void fail() {
        throw std::runtime_error("Invalid or oversized native organ bank");
    }
    std::string word() {
        std::string s;
        if (!(in >> s) || s.size() > 4096)
            fail();
        return s;
    }
    std::string name() {
        auto s = word();
        if (s.size() % 2 || s.size() > 960)
            fail();
        std::string r;
        auto hex = [&](char c) {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            fail();
            return 0;
        };
        for (std::size_t i = 0; i < s.size(); i += 2)
            r.push_back(static_cast<char>(16 * hex(s[i]) + hex(s[i + 1])));
        return r;
    }
    int integer(int a, int b) {
        int x;
        if (!(in >> x) || x < a || x > b)
            fail();
        return x;
    }
    double real(double a = -1e7, double b = 1e7) {
        double x;
        if (!(in >> x) || !std::isfinite(x) || x < a || x > b)
            fail();
        return x;
    }
    template <std::size_t N> void array(std::array<double, N> &x) {
        for (auto &v : x)
            v = real();
    }
    void allocate(std::size_t n) {
        memory += n;
        if (memory > 512u * 1024u * 1024u)
            fail();
    }
};

} // namespace organ::detail
