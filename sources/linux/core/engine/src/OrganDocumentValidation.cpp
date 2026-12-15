#include "OrganDocumentInternal.h"

namespace organ::document {
[[noreturn]] void fail(const std::string &msg) {
    throw std::runtime_error("Invalid organ JSON: " + msg);
}
const J &at(const J &j, const char *key) {
    if (!j.is_object())
        fail("expected object");
    auto p = j.find(key);
    if (p == j.end())
        fail(std::string("missing ") + key);
    return *p;
}
const A &arr(const J &j, size_t min, size_t max) {
    if (!j.is_array() || j.get_ref<const A &>().size() < min || j.get_ref<const A &>().size() > max)
        fail("array length");
    return j.get_ref<const A &>();
}
std::string str(const J &j) {
    if (!j.is_string())
        fail("expected string");
    return j.get<std::string>();
}
std::string text(const J &j, const char *k) {
    return str(at(j, k));
}
double num(const J &j, double lo, double hi) {
    if (!j.is_number())
        fail("expected number");
    double x = j.get<double>();
    if (!std::isfinite(x) || x < lo || x > hi)
        fail("number out of range");
    return x;
}
double val(const J &j, const char *k, double lo, double hi) {
    return num(at(j, k), lo, hi);
}
PipePlacement placement(const J &zone) {
    PipePlacement result;
    result.width = zone.contains("stereo_width") ? val(zone, "stereo_width", 0, 100) : 100.;
    if (zone.contains("pipe_layout")) {
        const auto mode = text(zone, "pipe_layout");
        const auto found = std::find(pipeLayoutNames.begin(), pipeLayoutNames.end(), mode);
        if (found == pipeLayoutNames.end())
            fail("pipe layout");
        result.layout = static_cast<PipeLayout>(found - pipeLayoutNames.begin());
    }
    if (zone.contains("pipe_positions")) {
        const auto &positions = arr(at(zone, "pipe_positions"), 0, 128);
        if (!positions.empty() && positions.size() != 128)
            fail("pipe position count");
        for (size_t i = 0; i < positions.size(); ++i)
            result.positions[i] = num(positions[i], -1, 1);
    }
    if (zone.contains("rank_offsets")) {
        const auto &offsets = arr(at(zone, "rank_offsets"), 0, 32);
        for (size_t i = 0; i < offsets.size(); ++i)
            result.rankOffsets[i] = num(offsets[i], -1, 1);
    }
    return result;
}
int integer(const J &j, int lo, int hi) {
    if (!j.is_number_integer())
        fail("expected integer");
    return int(num(j, lo, hi));
}
bool boolean(const J &j) {
    if (!j.is_boolean())
        fail("expected boolean");
    return j.get<bool>();
}
void format(const J &j, const char *name, int version) {
    if (text(j, "format") != name || integer(at(j, "version"), version, version) != version)
        fail("unsupported format");
}
int index(const std::vector<std::string> &a, const std::string &s) {
    auto p = std::find(a.begin(), a.end(), s);
    if (p == a.end())
        fail("unknown identifier " + s);
    return int(p - a.begin());
}
std::string division(const std::string &id) {
    auto n = id.rfind('_');
    if (n == std::string::npos || n == 0 || (id.substr(n) != "_c" && id.substr(n) != "_cs"))
        fail("zone identifier");
    return id.substr(0, n);
}
void name(std::ostream &out, const std::string &s) {
    if (s.empty() || s.size() > 480)
        fail("name length");
    static constexpr char hex[] = "0123456789abcdef";
    for (unsigned char c : s)
        out << hex[c >> 4] << hex[c & 15];
    out << '\n';
}
} // namespace organ::document
