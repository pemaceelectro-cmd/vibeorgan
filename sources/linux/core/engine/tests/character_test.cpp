// Voice character regression: exact bypass, determinism, formant, wind
// wander, wind sensitivity, tremulant vibrato, chiff length and spread, jet drive,
// and validation.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {
fs::path scratch;

void forEachVoice(Json &node, const std::function<void(Json &)> &visit) {
    if (node.is_object()) {
        if (node.value("format", "") == "organ-studio-bank")
            visit(node);
        for (auto &item : node.items())
            forEachVoice(item.value(), visit);
    } else if (node.is_array()) {
        for (auto &item : node)
            forEachVoice(item, visit);
    }
}

std::string compile(const Json &document) {
    static int counter = 0;
    const auto path = scratch / ("character_" + std::to_string(counter++) + ".organ.json");
    std::ofstream(path, std::ios::binary) << document.dump();
    return organ::compileDocument(path, 48000);
}

// First enabled-by-index stop only, one held note, optional tremulant.
std::vector<float> render(const Json &document, int stop, int note, double depth = 0) {
    std::istringstream input(compile(document));
    auto engine = organ::Engine::load(input);
    engine->setWetDb(-80);
    for (int s = 0; s < int(engine->stops().size()); ++s)
        engine->setStop(s, s == stop);
    const int division = engine->stops()[stop].division;
    engine->setTremulant(division, 5, depth);
    engine->noteOnDivision(division, note);
    std::vector<float> left(48000), right(48000);
    engine->render(left.data(), right.data(), int(left.size()));
    left.insert(left.end(), right.begin(), right.end());
    return left;
}

void expectFailure(const Json &document, const char *what) {
    try {
        compile(document);
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error(std::string("accepted invalid character: ") + what);
}

double difference(const std::vector<float> &a, const std::vector<float> &b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        sum += std::abs(double(a[i]) - b[i]);
    return sum;
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 2)
            return 2;
        scratch = fs::temp_directory_path() / "vibeorgan_character_test";
        fs::create_directories(scratch);
        std::ifstream file(fs::u8path(argv[1]), std::ios::binary);
        const Json original = Json::parse(file);

        // The reference: every character removed.
        Json plain = original;
        forEachVoice(plain, [](Json &voice) { voice.erase("character"); });
        // Steady wind: the reservoirs would move the pressure without a tremulant.
        plain.erase("wind_supply");
        int flue = -1;
        for (int s = 0; s < int(plain["stops"].size()) && flue < 0; ++s)
            if (plain["stops"][s]["stop"]["voices"][0]["voice"]["type"] == "flue")
                flue = s;
        assert(flue >= 0);
        const auto reference = render(plain, flue, 60);

        // Explicit defaults are an exact bypass, coefficient for coefficient.
        Json defaults = plain;
        forEachVoice(defaults, [](Json &voice) {
            voice["character"] = {{"formant_hz", 0},     {"formant_gain_db", 0},
                                  {"wander_depth", 0},   {"wind_sensitivity", 1},
                                  {"wind_pitch_cents", 0}, {"chiff_db", 0},
                                  {"chiff_periods", 0},   {"chiff_spread_db", 0},
                                  {"fundamental_lock", 1}};
        });
        assert(render(defaults, flue, 60) == reference);
        Json empty = plain;
        forEachVoice(empty, [](Json &voice) { voice["character"] = Json::object(); });
        assert(compile(empty) == compile(defaults));

        // Wander moves the sound; it is deterministic for a given document.
        Json wander = plain;
        forEachVoice(wander, [](Json &voice) {
            voice["character"] = {{"wander_depth", .01}, {"wander_rate_hz", 2}};
        });
        const auto moving = render(wander, flue, 60);
        assert(moving == render(wander, flue, 60));
        assert(difference(moving, reference) > 1e-3);

        // Without tremulant, wind pitch coupling and sensitivity are inert.
        Json vibrato = plain;
        forEachVoice(vibrato, [](Json &voice) {
            voice["character"] = {{"wind_pitch_cents", .65}, {"wind_sensitivity", .6}};
        });
        assert(render(vibrato, flue, 60) == reference);
        // With a tremulant both change the result, and sensitivity 0 removes it.
        const auto plainTrem = render(plain, flue, 60, .1);
        assert(difference(render(vibrato, flue, 60, .1), plainTrem) > 1e-3);
        Json deaf = plain;
        forEachVoice(deaf, [](Json &voice) { voice["character"] = {{"wind_sensitivity", 0}}; });
        assert(render(deaf, flue, 60, .1) == reference);

        // The formant only changes the coefficients of the voices that carry it.
        Json formant = plain;
        forEachVoice(formant, [](Json &voice) {
            voice["character"] = {{"formant_hz", 1800}, {"formant_slope", .44},
                                  {"formant_gain_db", 15}, {"formant_q", 5}};
        });
        assert(compile(formant) != compile(plain));
        assert(difference(render(formant, flue, 48), render(plain, flue, 48)) > 1e-3);

        // Chiff raises the attack noise only: the noise peak (noiseAttack) is
        // scaled and noiseAttack * noiseSustain, the steady breath, is kept.
        Json chiff = plain;
        forEachVoice(chiff, [](Json &voice) { voice["character"] = {{"chiff_db", 6}}; });
        assert(compile(chiff) != compile(plain));
        const auto chiffed = render(chiff, flue, 60);
        // First 40 ms of the left channel from the onset: the room delays the direct sound by
        // the listener's distance (about 90 ms in a cathedral).
        int onset = 0;
        while (onset < 48000 - 1920 && reference[onset] == 0.f)
            ++onset;
        auto attackEnergy = [onset](const std::vector<float> &x) {
            double e = 0;
            for (int i = onset; i < onset + 1920; ++i)
                e += double(x[i]) * x[i];
            return e;
        };
        assert(difference(chiffed, reference) > 1e-4);
        assert(attackEnergy(chiffed) != attackEnergy(reference));

        // A chiff length in periods shortens the chiff of a treble note and raises
        // its peak; the per-pipe spread is fixed for a document.
        Json periods = plain;
        forEachVoice(periods, [](Json &voice) { voice["character"] = {{"chiff_periods", 20}}; });
        assert(compile(periods) != compile(plain));
        assert(render(periods, flue, 84) != render(plain, flue, 84));
        Json spread = plain;
        forEachVoice(spread, [](Json &voice) { voice["character"] = {{"chiff_spread_db", 2}}; });
        const auto spreadBank = compile(spread);
        assert(spreadBank != compile(plain) && spreadBank == compile(spread));
        assert(render(spread, flue, 60) != reference);

        // A lower fundamental lock blends the open-flue loop peak towards a flat
        // response: the coefficients and the sound change, and lock 0 still renders.
        // Stopped flues have no such peak, so pick an open one.
        int open = -1;
        for (int s = 0; s < int(plain["stops"].size()) && open < 0; ++s) {
            const auto &voice = plain["stops"][s]["stop"]["voices"][0]["voice"];
            if (voice["type"] != "flue")
                continue;
            const auto &names = voice["parameters"];
            const auto closed = std::find(names.begin(), names.end(), "closed") - names.begin();
            if (voice["values"][60][closed] == 0)
                open = s;
        }
        assert(open >= 0);
        Json free = plain;
        forEachVoice(free, [](Json &voice) { voice["character"] = {{"fundamental_lock", 0}}; });
        assert(compile(free) != compile(plain));
        const auto unlocked = render(free, open, 60);
        assert(difference(unlocked, render(plain, open, 60)) > 1e-4);
        for (float x : unlocked)
            assert(std::isfinite(x));

        // The jet drive (bank version 7) replaces the flue loop: the coefficients and
        // the sound change, and the engine output stays finite.
        Json jet = plain;
        forEachVoice(jet, [](Json &voice) {
            if (voice["type"] == "flue")
                voice["character"] = {{"jet_drive", 1}};
        });
        assert(compile(jet) != compile(plain));
        const auto jetted = render(jet, flue, 60);
        assert(difference(jetted, reference) > 1e-3);
        for (float x : jetted)
            assert(std::isfinite(x));
        // Step 4 fields (docs/jet_drive/04_VOICING.md): explicit defaults compile exactly
        // as absent fields (older voices), and each field changes the pipe.
        Json explicitDefaults = plain;
        forEachVoice(explicitDefaults, [](Json &voice) {
            if (voice["type"] == "flue")
                voice["character"] = {{"jet_drive", 1},      {"mouth_width", .25},
                                      {"speaking_mode", 1}, {"cut_up_slope", 0},
                                      {"jet_growth_slope", 0},   {"mouth_tone_bass", 0},
                                      {"chiff_bass", 0},
                                      {"jet_height", .35},  {"cut_up", .7}};
        });
        assert(compile(explicitDefaults) == compile(jet));
        for (const auto &[name, value] : std::initializer_list<std::pair<const char *, double>>{
                 {"mouth_width", .2}, {"cut_up_slope", .1}, {"speaking_mode", 2},
                 {"jet_growth_slope", .4}, {"chiff_bass", 6}}) {
            Json changed = plain;
            forEachVoice(changed, [&](Json &voice) {
                if (voice["type"] == "flue")
                    voice["character"] = {{"jet_drive", 1}, {name, value}};
            });
            assert(compile(changed) != compile(jet));
        }

        // Validation mirrors bank_io.CHARACTER_BOUNDS.
        auto withCharacter = [&](const Json &character) {
            Json bad = plain;
            bad["stops"][flue]["stop"]["voices"][0]["voice"]["character"] = character;
            return bad;
        };
        expectFailure(withCharacter({{"unknown", 1}}), "unknown field");
        expectFailure(withCharacter({{"formant_hz", 150}}), "formant below 200 Hz");
        expectFailure(withCharacter({{"wander_depth", .2}}), "wander depth");
        expectFailure(withCharacter({{"wind_pitch_cents", 9}}), "wind pitch");
        expectFailure(withCharacter({{"chiff_db", 13}}), "chiff");
        expectFailure(withCharacter({{"chiff_periods", 201}}), "chiff periods");
        expectFailure(withCharacter({{"chiff_spread_db", 7}}), "chiff spread");
        expectFailure(withCharacter({{"fundamental_lock", 1.5}}), "fundamental lock");
        expectFailure(withCharacter({{"jet_drive", .5}}), "jet drive flag");
        expectFailure(withCharacter({{"cut_up", 4}}), "cut-up");
        expectFailure(withCharacter({{"mouth_width", .5}}), "mouth width");
        expectFailure(withCharacter({{"speaking_mode", 1.5}}), "speaking mode");
        expectFailure(withCharacter({{"speaking_mode", 4}}), "speaking mode range");
        expectFailure(withCharacter({{"mouth_tone_periods", 101}}), "mouth tone length");
        expectFailure(withCharacter({{"mouth_tone_db", 21}}), "mouth tone strength");
        expectFailure(withCharacter({{"cut_up_slope", .6}}), "cut-up slope");
        expectFailure(withCharacter({{"jet_growth_slope", 1.1}}), "jet growth slope");
        expectFailure(withCharacter({{"mouth_tone_bass", 61}}), "mouth tone bass");
        expectFailure(withCharacter({{"chiff_bass", -1}}), "chiff bass");
        expectFailure(withCharacter(Json::array()), "non-object character");

        fs::remove_all(scratch);
        std::cout << "voice character regression passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
