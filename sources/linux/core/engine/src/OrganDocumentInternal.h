#pragma once
// Private contract between the JSON validator and coefficient writers.
#include "OrganDocument.h"
#include "PipeStereo.h"
#include "reverb/LegacySpaces.h"
#include "OrganSchema.h"
#include "CoefficientDesign.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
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
// Optional voice-wide pipe character. Every default is an exact bypass, so a
// voice without a "character" object compiles to the same coefficients.
struct PipeCharacter {
    // Fixed-frequency formant in Hz at a sounding pitch of 139 Hz, following
    // F = formantHz * (f / 139)^formantSlope; 0 disables it.
    double formantHz = 0, formantSlope = 0, formantGainDb = 0, formantQ = 4;
    // Slow per-pipe wind fluctuation: peak fraction of the pressure, rate in Hz.
    double wanderDepth = 0, wanderRate = 1.5;
    // Scales how strongly the pipe follows tremulant and reservoir pressure.
    double windSensitivity = 1;
    // Flue pitch rise in cents per 1 % of wind pressure (tremulant vibrato).
    double windPitchCents = 0;
    // Flue attack noise (chiff) change in dB; the steady breath noise is kept.
    double chiffDb = 0;
    // Chiff length in periods of the sounding pitch (0 keeps chiffDecay), and the
    // range of a fixed per-pipe chiff increase in dB (see chiffShape).
    double chiffPeriods = 0, chiffSpreadDb = 0;
    // Flue loop filter: 1 keeps the fundamental-mode peak, 0 removes it (overblowing).
    double fundamentalLock = 1;
    // Jet drive (docs/jet_drive/02_JET_MODEL.md): 1 selects the physical jet model.
    // jetHeight = h / W, cutUp scales the authored jet length (mouth height W),
    // labiumOffset = y0 / h, jetConvection = c_p / U_j, jetGrowth = alpha_i * h,
    // footPressureRise in ms, mouthLoss = 1 / alpha_vc^2, turbulence in [0, 1].
    double jetDrive = 0, jetHeight = .35, cutUp = .7, labiumOffset = .1, jetConvection = .5,
           jetGrowth = .3, footPressureRise = 4, mouthLoss = 2.8, turbulence = .1;
    // mouthWidth = mouth width / circumference; speakingMode: resonance the pipe speaks on
    // (1 fundamental; 2 the octave of a harmonic flute, the pipe sounding at 2 f).
    // cutUpSlope: above C4 the cut-up follows cutUp * (f / 261.63 Hz)^-cutUpSlope.
    double mouthWidth = .25, speakingMode = 1, cutUpSlope = 0;
    // nodeHole: share of the round trip drained by a hole at mid-length (0 to 0.5).
    double nodeHole = 0;
    // Mouth tone of the attack (docs/ATTACK_TRANSIENTS.md): length in periods of the pitch
    // (0 = off), strength at C4 in dB, change in dB per octave.
    double mouthTonePeriods = 0, mouthToneDb = -20, mouthToneSlope = 0;
    // jetGrowthSlope: below C4 the growth follows jetGrowth * (261.63 Hz / f)^jetGrowthSlope.
    double jetGrowthSlope = 0;
    // Bass chiff: extra mouth tone from C3 down (dB) and attack noise per octave below C4 (dB).
    double mouthToneBass = 0, chiffBass = 0;
};
inline PipeCharacter pipeCharacter(const J &v) {
    PipeCharacter c;
    if (!v.contains("character"))
        return c;
    const auto &j = v["character"];
    if (!j.is_object())
        fail("voice character");
    for (auto it = j.begin(); it != j.end(); ++it)
        if (std::find_if(std::begin(schema::character), std::end(schema::character),
                         [&](const auto &b) { return it.key() == b.name; }) ==
            std::end(schema::character))
            fail("unknown voice character field");
    static_assert(std::size(schema::character) == 31, "PipeCharacter mirrors schema::character");
    double x[std::size(schema::character)];
    for (std::size_t i = 0; i < std::size(schema::character); ++i) {
        const auto &b = schema::character[i];
        x[i] = j.contains(b.name) ? val(j, b.name, b.lo, b.hi) : b.fallback;
    }
    c = {x[0],  x[1],  x[2],  x[3],  x[4],  x[5],  x[6],  x[7],  x[8],  x[9],  x[10],
         x[11], x[12], x[13], x[14], x[15], x[16], x[17], x[18], x[19], x[20],
         x[21], x[22], x[23], x[24], x[25], x[26], x[27], x[28], x[29], x[30]};
    if (c.formantHz != 0 && c.formantHz < 200)
        fail("voice formant frequency");
    if (c.jetDrive != 0 && c.jetDrive != 1)
        fail("voice jet drive flag");
    if (c.speakingMode != std::floor(c.speakingMode))
        fail("voice speaking mode");
    return c;
}
// Validated bank view: 128 rows, parameter order defined by the schema.
struct Voice {
    bool reed;
    double ratio;
    const A *rows;
    std::map<std::string, size_t> indices;
    PipeCharacter character;
    // Seed of the per-pipe chiff spread: FNV-1a of the register name. Single-pipe
    // previews have no register and no spread.
    bool hasRegister = false;
    std::uint32_t registerHash = 2166136261u;
    Voice(const J &v) : character(pipeCharacter(v)) {
        if (v.contains("register")) {
            hasRegister = true;
            for (unsigned char ch : text(v, "register"))
                registerHash = (registerHash ^ ch) * 16777619u;
        }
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
          int zone, int sr, int rank, bool windModel = false, bool character = false);
struct Image {
    int order;
    std::array<int, 3> n, s;
};
std::vector<Image> images();
void room(std::ostream &out, const J &r, const J &z, int sr, const std::vector<Image> &imgs);
// Optional late-engine fields of acoustics.room, and the version 6 trailer.
void validateRoomOptions(const J &r);
int lateNetwork(const std::string &key);
void acousticLayout(std::ostream &out, const J &r, const A &zones, int sr,
                    const std::vector<Image> &imgs);
} // namespace organ::document
