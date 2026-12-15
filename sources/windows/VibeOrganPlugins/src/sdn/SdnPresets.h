#pragma once
// SDN preset library: eight families of spaces (Studio, Small Room, Chamber,
// Concert Hall, Large Hall, Chapel, Church, Cathedral), each in three
// characters (Clear, Neutral, Warm).
//
// A family fixes the architecture: volumes, openings, node positions on the
// surfaces, connections, the base material of every surface, the measurement
// positions and the diffusers. A character treats the surfaces marked
// treatable with fractions of a low-frequency absorber (thin panels), a
// broadband porous absorber and a treble absorber (light fabric), and the Warm
// character replaces half of the base finish with massive masonry. The three
// characters of a family share geometry and positions, so their measurements
// compare directly.
//
// The decay targets are not tuned by hand: sdnPresetTargetRt60 derives them
// from the volume, the surface areas the nodes stand for, the treated
// absorption coefficients (Eyring) and air absorption (ISO 9613-1, 4mV). The
// calibration tool (tools/sdn_calibration) measures the presets and fits the
// output level and the first-order weight to Barron's revised theory; its
// result is compiled in from SdnPresetCalibration.inc.
#include "SdnNetwork.h"
#include "SdnPresetId.h"
#include <array>
#include <string>
#include <vector>

namespace organ::sdn {

// Fractions of a treatable surface covered by each treatment (sum < 1); the
// rest keeps the base material. `mass` first replaces that fraction of the
// base material with stone.
struct SdnTreatment {
    double lowFrequency = 0, broadband = 0, treble = 0, mass = 0;
};

struct SdnMeasurementPair {
    Vec3 left, right;
};

// Result of the calibration tool, per preset.
struct SdnPresetCalibration {
    double outputGainDb = 0;   // SDN output level against the direct sound at 10 m
    double firstOrderGain = 1; // weight of the first-order paths (SdnSettings::firstOrderGain)
    // Decay fit input / target, per band: corrects the measured T30 (or T20)
    // of the rendered responses to the target. The targets themselves are
    // never changed.
    SdnBandArray rt60Scale = uniformBands(1);
};

struct SdnPresetDefinition {
    SdnPreset id = SdnPreset::ChamberNeutral;
    SdnFamily family = SdnFamily::Chamber;
    SdnCharacter character = SdnCharacter::Neutral;
    std::string key, name;
    int nodeCount = 0;
    std::vector<SdnEdge> edges;
    // Sources and listeners are the first measurement source and pair.
    SdnGeometry geometry;
    std::vector<SdnBandArray> baseMaterial; // per node, before treatment
    std::vector<char> treatable;            // per node
    std::vector<double> nodeArea;           // m2 of surface each node stands for
    SdnTreatment treatment;
    double volume = 0, surface = 0; // m3, m2
    std::vector<Vec3> measurementSources;
    std::vector<SdnMeasurementPair> measurementPairs;
    // Targets at 20 degrees C and 50 % humidity: Eyring per volume, openings
    // closed (coupled volumes), and rt60 = that of volume 0, where the
    // listener stands.
    std::vector<SdnBandArray> volumeRt60;
    SdnBandArray rt60 = uniformBands(2);
    SdnDiffusion diffusion;
    SdnOutputDiffusion outputDiffusion;
    SdnPresetCalibration calibration;
};

const SdnPresetDefinition &sdnPresetDefinition(SdnPreset preset);
const std::array<SdnPreset, sdnPresetCount> &allSdnPresets();

// Absorption of a node after the character's treatment.
SdnBandArray treatedAbsorption(const SdnBandArray &base, bool treatable,
                               const SdnTreatment &treatment) noexcept;
// Eyring reverberation time with air absorption, per band:
// T = 0.161 V / (-sum S_i ln(1 - alpha_i) + 4 m V), m from ISO 9613-1.
// Volume 0 (the main volume, where the engine places organ and microphones).
SdnBandArray sdnPresetTargetRt60(SdnPreset preset, const SdnAtmosphere &atmosphere);
// Every volume, openings closed.
std::vector<SdnBandArray> sdnPresetVolumeRt60(SdnPreset preset, const SdnAtmosphere &atmosphere);
// SdnDecayFit::volumeRatio from per-volume targets (empty for one volume).
std::vector<SdnBandArray> sdnVolumeRatios(const std::vector<SdnBandArray> &volumeRt60);

// Preset settings: its diffusion, output diffusers, its calibrated first-order
// weight and a decay fit to its rt60 (times the calibrated rt60Scale).
SdnSettings sdnPresetSettings(SdnPreset preset, double sampleRate);
// Build topology and network from a preset with the given settings.
bool prepareSdnPreset(SdnPreset preset, const SdnSettings &settings, SdnNetwork &network,
                      std::string &error);

// The engine's use of a preset: its layout scaled to the room box (see
// scaleGeometry), the organ's spatial buses as sources and the stereo
// microphones as listeners, all in room coordinates (metres, origin in a
// corner). The speed of sound follows the atmosphere temperature.
struct SdnRoomPlacement {
    Vec3 size{12, 16, 5};
    std::vector<Vec3> sources;
    std::vector<SdnDirectivity> sourceDirectivity; // empty: omnidirectional
    Vec3 listener[2];
    SdnDirectivity microphone[2];
    bool absoluteDelays = true;
};
// Scaled connections may be shorter than the preset's one metre minimum:
// 0.3 m, or the shortest scaled connection, but never below 5 cm.
inline constexpr double sdnRoomMinimumConnection = .3, sdnRoomMinimumConnectionFloor = .05;
SdnGeometry sdnRoomGeometry(SdnPreset preset, const SdnRoomPlacement &placement,
                            const SdnAtmosphere &atmosphere);
bool prepareSdnInRoom(SdnPreset preset, const SdnRoomPlacement &placement,
                      const SdnSettings &settings, SdnNetwork &network, std::string &error);

// The preset at its own size: the bounding box of its volumes, in coordinates
// shifted so that the box starts at the origin. The engine maps the organ and
// the microphones into the preset's main volume (volume 0) when the document
// asks for the space's own decay ("sdn_decay": "space").
Vec3 sdnPresetSize(SdnPreset preset);
// Normalised position (0..1 on each axis of the document room) to a point of
// the main volume, in the shifted coordinates of sdnPresetSize.
Vec3 sdnPresetMainVolumePoint(SdnPreset preset, const Vec3 &normalised);

} // namespace organ::sdn
