#include "EditorLabels.h"
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
namespace studio {
namespace {
// UTF-8 bytes, independent of the compiler's source character set.
const char* const times = "\xC3\x97";
const char* const dash = "\xE2\x80\x94";
const std::vector<ParameterLabel>& harmonics() {
    static const std::vector<ParameterLabel> rows = [] {
        std::vector<ParameterLabel> out;
        for (int h = 2; h <= 8; ++h) {
            out.push_back({"harmonic" + std::to_string(h) + "Gain",
                           "H" + std::to_string(h) + " radiation trim (dB)", .1});
        }
        return out;
    }();
    return rows;
}
}

const std::vector<ParameterGroup>& voiceParameterGroups(const std::string& kind) {
    const double delayStep = 1. / 480.;
    static const std::vector<ParameterGroup> flue = {
        {"1. Main voicing", {
            {"outputLevel", "Output level (dB)", .01},
            {"pressure", "Wind pressure", .01},
            {"boreDiameter", "Bore inlet diameter (mm)", .1},
            {"boreTaper", "Outlet / inlet diameter (1 = cylinder)", .01},
            {"jetRatio", "Jet delay ratio", .001},
            {"driveAmt", "Jet drive", .01},
            {"loopBoost", "Feedback gain", .05},
            {"lossRatio", "Loss filter ratio", .01},
            {"jetBias", "Jet bias", .01},
            {"radiationCutoff", "Radiation cutoff (Hz)", 10}}},
        {"2. Radiation harmonic voicing (dB)", harmonics()},
        {"3. Pitch and acoustic delays", {
            {"lengthRatio", "Pipe length ratio", .001},
            {"lengthOffset", "Pipe length offset (ms)", delayStep},
            {"jetOffset", "Jet delay offset (ms)", delayStep}}},
        {"4. Attack, release and breath", {
            {"windAttack", "Wind attack time multiplier", .01},
            {"windRelease", "Wind release time multiplier", .01},
            {"windSustain", "Wind sustain", .01},
            {"windDecay", "Wind decay multiplier", .01},
            {"noiseAttack", "Breath noise amplitude", .01},
            {"noiseSustain", "Steady-state noise", .01},
            {"chiffAttack", "Chiff attack multiplier", .01},
            {"chiffDecay", "Chiff decay (seconds)", .001},
            {"chiffRelease", "Chiff release multiplier", .01}}},
        {"5. Advanced filters and coupling", {
            {"lossMaxCutoff", "Maximum loss cutoff (Hz)", 10},
            {"excCutoff", "Noise cutoff (Hz)", 10},
            {"feedbackHighpassRatio", "Feedback high-pass ratio (0 = adaptive floor)", .001},
            {"feedbackScale", "Feedback scale", .01},
            {"excitationScale", "Excitation scale", .01},
            {"outputHighpass", "Output high-pass (Hz)", 1}}}};
    static const std::vector<ParameterGroup> reed = {
        {"1. Main voicing", {
            {"outputLevel", "Output level (dB)", .01},
            {"pressure", "Wind pressure", .01},
            {"boreDiameter", "Bore inlet diameter (mm)", .1},
            {"boreTaper", "Outlet / inlet diameter (1 = cylinder)", .01},
            {"reedGap", "Rest opening", .01},
            {"reedCurvature", "Reed curvature (relative)", .01},
            {"reedDamping", "Mechanical damping", .001},
            {"aeroGain", "Aerodynamic excitation", .01},
            {"coupling", "Acoustic feedback to reed", .001},
            {"radiationCutoff", "Radiation low-pass (Hz)", 10},
            {"directMix", "Direct reed / resonator mix", .01}}},
        {"2. Radiation harmonic voicing (dB)", harmonics()},
        {"3. Pitch and acoustic delays", {
            {"reedRatio", "Reed frequency ratio", .001},
            {"reedOffset", "Reed tuning offset (cents)", .1},
            {"lengthRatio", "Resonator length ratio", .001},
            {"lengthOffset", "Resonator delay offset (ms)", .001}}},
        {"4. Attack, release and breath", {
            {"windAttack", "Wind attack (seconds)", .001},
            {"windRelease", "Wind release (seconds)", .001},
            {"noiseLevel", "Turbulence level", .001},
            {"flowGain", "Airflow gain", .01}}},
        {"5. Advanced mechanics and losses", {
            {"reedStiffness", "Nonlinear stiffness", .01},
            {"contactStiffness", "Beating contact stiffness", .01},
            {"contactDamping", "Contact damping", .01},
            {"reflection", "Resonator reflection", .001},
            {"lossRatio", "Resonator loss cutoff ratio", .01}}}};
    if (kind == "flue") return flue;
    if (kind == "reed") return reed;
    throw std::runtime_error("Unknown pipe model");
}

std::string noteName(int midi) {
    static const char* const names[] = {"C", "C#", "D", "D#", "E", "F",
                                        "F#", "G", "G#", "A", "A#", "B"};
    if (midi < 0 || midi > 127) throw std::runtime_error("Invalid MIDI note");
    return names[midi % 12] + std::to_string(midi / 12 - 1);
}

const std::vector<std::pair<std::string, double>>& footages() {
    static const std::vector<std::pair<std::string, double>> rows = {
        {"32'", .25}, {"16'", .5}, {"10 2/3'", .75}, {"8'", 1.}, {"5 1/3'", 1.5}, {"4'", 2.},
        {"3 1/5'", 2.5}, {"2 2/3'", 3.}, {"2 2/7'", 3.5}, {"2'", 4.}, {"1 3/5'", 5.},
        {"1 1/3'", 6.}, {"1 1/7'", 7.}, {"1'", 8.}, {"8/9'", 9.}, {"4/5'", 10.}, {"2/3'", 12.},
        {"1/2'", 16.}, {"1/3'", 24.}};
    return rows;
}

std::string footageText(double ratio) {
    char number[32];
    std::snprintf(number, sizeof number, "%g", ratio);
    for (const auto& [name, value] : footages()) {
        if (value == ratio) return name + " / " + times + number;
    }
    return std::string(times) + number;
}

std::string dbText(double gain) {
    if (!std::isfinite(gain) || gain < 0) throw std::runtime_error("Invalid gain");
    if (gain == 0) return "-inf";
    char text[32];
    std::snprintf(text, sizeof text, "%.12g", 20 * std::log10(gain));
    return text;
}

double dbValue(const std::string& text) {
    std::string trimmed;
    for (char c : text) {
        if (c != ' ' && c != '\t') trimmed += c == ',' ? '.' : c;
    }
    if (trimmed == "-inf") return -160;
    size_t used = 0;
    double db = 0;
    try {
        db = std::stod(trimmed, &used);
    } catch (const std::exception&) {
        throw std::runtime_error("Enter a gain in dB");
    }
    if (used != trimmed.size() || !std::isfinite(db)) throw std::runtime_error("Enter a gain in dB");
    return std::max(-160., db);
}

std::string libraryVoiceName(const Json& entry) {
    std::string source = entry.value("source", std::string());
    const std::string extension = ".voice.organ";
    if (source.size() > extension.size() &&
        source.compare(source.size() - extension.size(), extension.size(), extension) == 0) {
        source.resize(source.size() - extension.size());
    }
    if (!source.empty()) return source;
    const auto& voice = entry.at("voice");
    return voice.at("register").is_string() ? voice.at("register").get<std::string>()
                                           : voice.at("register").dump();
}

int sectionEnd(const Json& stop, int start) {
    int end = 127;
    for (const auto& section : stop.at("sections")) {
        int next = section.at("start_midi");
        if (next > start) end = std::min(end, next - 1);
    }
    return end;
}

std::vector<std::string> sectionLabels(const Json& stop) {
    std::vector<std::string> out;
    for (const auto& section : stop.at("sections")) {
        int start = section.at("start_midi");
        out.push_back(std::to_string(start) + " " + dash + " " + noteName(start) + " to " +
                      noteName(sectionEnd(stop, start)) + " (" +
                      std::to_string(section.at("pipes").size()) + " pipes)");
    }
    return out;
}
}
