#pragma once
#include "ResonatorImpedance.h"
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
// cut_up_slope (count 24), then node_hole (count 25), then mouth_tone_periods,
// mouth_tone_db and mouth_tone_slope (count 28), then jet_growth_slope (count 29), then
// mouth_tone_bass and chiff_bass (count 31), or none (characterCount 0).
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency,
                        const double *character, int characterCount);
// Mouth coupling of the jet-drive flues (docs/jet_drive/06_IMPEDANCE_COUPLING.md and
// 07_GEOMETRY.md). Impedance, the model: the radiation impedance of the mouth opening acts on
// the mouth flow, in series with the window inertance, and the bore loss keeps only the
// radiation of the open end; the bore delay is tuned with it. Legacy: the earlier mouth
// junction, with the mouth radiation folded into the bore loss. ImpedanceFixedPitch: the
// impedance coupling with the legacy bore delay (no pitch recalibration). Legacy and
// ImpedanceFixedPitch are kept for A/B comparisons only: no document or user interface
// selects them. Read by the compiler when a pipe is compiled, never on the audio thread. The
// initial value comes from the VIBEORGAN_JET_COUPLING environment variable (legacy,
// impedance or impedance-fixed-pitch), impedance otherwise.
enum class JetCoupling { Legacy, Impedance, ImpedanceFixedPitch };
void setJetCoupling(JetCoupling coupling) noexcept;
JetCoupling jetCoupling() noexcept;
// Resonator of one pipe as the compiler prepares it, for the arguments of compilePipe
// (docs/jet_drive/05_RESONATOR_IMPEDANCE.md and 06_IMPEDANCE_COUPLING.md).
struct PipeResonator {
    // Characteristic impedance of the bore; invalid for a reed.
    ResonatorImpedance impedance;
    // Jet drive only (a character with jet_drive = 1 and a positive pressure): the mouth area
    // W Lm (m^2) and Zc W Lm U0 / P0, the impedance of the resonator in the kernel's normalised
    // units (pressure / P0, mouth velocity / U0). The compiled jet-drive coefficient z is that
    // value.
    bool jetDrive = false;
    double mouthArea = 0, jetImpedance = 0;
    // Jet drive only: the equivalent radius sqrt(W Lm / pi) of the mouth opening (m), its
    // radiation end correction (m), and S_mouth / S = W Lm / (pi r^2), the ratio of the mean
    // acoustic velocity in the body (U / S) to the velocity through the mouth (U / (W Lm)).
    double mouthRadius = 0, mouthEndCorrection = 0, bodyVelocityRatio = 0;
    // Jet drive with the impedance coupling (jetCoupling() other than Legacy): the mouth
    // radiation impedance as compiled, in normalised units at the pipe's internal rate
    // p_rad[n] = radiation (v[n] - v[n - 1]) + radiationPole p_rad[n - 1]. Zero otherwise.
    double radiation = 0, radiationPole = 0;
};
PipeResonator compileResonator(const std::string &kind, const double *values, int count,
                               double frequency, const double *character, int characterCount);
std::string compileDocument(const std::filesystem::path &path, int rate);
// On success, ranks are returned in the same stop order as the compiled bank.
std::string compileDocument(const std::filesystem::path &path, int rate, StopRanks &ranks);
std::string compileDocument(const std::filesystem::path &path, int rate, StopRanks &ranks,
                            const AcousticOverrides &acoustics);
}
