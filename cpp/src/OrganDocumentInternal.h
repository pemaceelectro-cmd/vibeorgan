#pragma once
// Private contract between the JSON validator and coefficient writers.
#include "OrganDocument.h"
#include "PipeStereo.h"
#include "OrganSchema.h"
#include "CoefficientDesign.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <ostream>
#include <stdexcept>
#include <vector>

namespace organ::document {
using J = nlohmann::json;
using A = J::array_t;
using design::pi;
using design::Sos;
using design::Biquad;
[[noreturn]] void fail(const std::string &msg);
const J &at(const J &j, const char *key);
const A &arr(const J &j, size_t min, size_t max);
std::string str(const J &j);
std::string text(const J &j, const char *k);
double num(const J &j, double lo = -1e7, double hi = 1e7);
double val(const J &j, const char *k, double lo = -1e7, double hi = 1e7);
int integer(const J &j, int lo, int hi);
bool boolean(const J &j);
void format(const J &j, const char *name, int version);
int index(const std::vector<std::string> &a, const std::string &s);
std::string division(const std::string &id);
PipePlacement placement(const J &zone);
void name(std::ostream &out, const std::string &s);
template <class R> void array(std::ostream &out, const R &a) {
    for (auto x : a)
        out << x << ' ';
    out << '\n';
}
// Validated bank view: 128 rows, parameter order defined by the schema.
struct Voice {
    bool reed;
    double ratio;
    const A *rows;
    std::map<std::string, size_t> indices;
    Voice(const J &v) {
        format(v, "organ-studio-bank", 7);
        auto kind = text(v, "type");
        if (kind != "reed" && kind != "flue")
            fail("unknown pipe type");
        reed = kind == "reed";
        if (text(v, "model") != (reed ? "organ_reed" : "jet_drive") ||
            text(v, "offset_unit") != "ms")
            fail("voice model or offset unit");
        ratio = val(v, "frequency_multiplier", .25, 64);
        const schema::Bound *bounds = reed ? schema::reed : schema::flue;
        size_t n = reed ? std::size(schema::reed) : std::size(schema::flue);
        const auto &names = arr(at(v, "parameters"), n, n);
        rows = &arr(at(v, "values"), 128, 128);
        for (size_t i = 0; i < n; ++i) {
            if (str(names[i]) != bounds[i].name)
                fail("voice parameter schema");
            indices.emplace(bounds[i].name, i);
        }
        for (auto &r : *rows) {
            auto &a = arr(r, n, n);
            for (size_t i = 0; i < n; ++i) {
                double x = num(a[i], bounds[i].lo, bounds[i].hi);
                if (std::string(bounds[i].name) == "closed" && x != 0 && x != 1)
                    fail("closed pipe flag");
            }
        }
    }
    double get(int note, const char *k) const {
        return num(rows->at(note).get_ref<const A &>().at(indices.at(k)));
    }
};
void pipe(std::ostream &out, const Voice &v, int note, double f, double gain,
          int zone, int sr, int rank, bool windModel = false);
struct Image {
    int order;
    std::array<int, 3> n, s;
};
std::vector<Image> images();
void room(std::ostream &out, const J &r, const J &z, int sr,
          const std::vector<Image> &imgs, const Sos &filters);
} // namespace organ::document
