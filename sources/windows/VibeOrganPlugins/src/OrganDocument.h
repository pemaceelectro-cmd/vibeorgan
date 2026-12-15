#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace organ {
// Stop sections in compass order, with rank ratios in document order.
struct StopSectionRanks {
    int firstNote;
    std::vector<double> frequencyMultipliers;
};
using StopRanks = std::vector<std::vector<StopSectionRanks>>;

// Optional per-session replacements for the authored VibeVerb settings, as JSON.
struct AcousticOverrides {
    std::string room;
    std::string zones;
};

AcousticOverrides authoredAcoustics(const std::filesystem::path &path);

// Prepare coefficients off the audio thread from the canonical JSON document.
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency);
// The same with a voice character: values in the order formant_hz, formant_slope,
// formant_gain_db, formant_q, wander_depth, wander_rate_hz, wind_sensitivity,
// wind_pitch_cents (characterCount 8), then chiff_db, chiff_periods, chiff_spread_db
// and fundamental_lock (counts 9, 11 and 12), then the jet drive: jet_drive,
// jet_height, cut_up, labium_offset, jet_convection, jet_growth, foot_pressure_rise,
// mouth_loss and turbulence (count 21), then mouth_width, speaking_mode and
// cut_up_slope (count 24), then node_hole (count 25), or none (characterCount 0).
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency,
                        const double *character, int characterCount);
std::string compileDocument(const std::filesystem::path &path, int rate);
// On success, ranks are returned in the same stop order as the compiled bank.
std::string compileDocument(const std::filesystem::path &path, int rate, StopRanks &ranks);
std::string compileDocument(const std::filesystem::path &path, int rate, StopRanks &ranks,
                            const AcousticOverrides &acoustics);
}
