// Parameter bounds shared with the Python version (flue_tuning.py, organ_reed_numba.py,
// pipe_geometry.py, harmonic_voicing.py) and the kernel checks in dsp/PipeModel.h.
#pragma once
#include <array>
namespace organ::schema {
struct Bound {
    const char *name;
    double lo, hi;
};
// Optional voice-wide "character" fields (docs/PIPE_CHARACTER.md), in the value
// order of the single-pipe C API. fallback is the exact-bypass default; a
// non-zero formant_hz must also be at least 200 Hz. Mirrored in python/bank_io.py.
struct CharacterBound {
    const char *name;
    double lo, hi, fallback;
    bool flueOnly;
};
inline constexpr CharacterBound character[] = {
    {"formant_hz", 0, 8000, 0, false},       {"formant_slope", 0, 1, 0, false},
    {"formant_gain_db", -24, 24, 0, false},  {"formant_q", .5, 20, 4, false},
    {"wander_depth", 0, .05, 0, false},      {"wander_rate_hz", .05, 20, 1.5, false},
    {"wind_sensitivity", 0, 2, 1, false},    {"wind_pitch_cents", -5, 5, 0, true},
    {"chiff_db", -12, 12, 0, true},          {"chiff_periods", 0, 200, 0, true},
    {"chiff_spread_db", 0, 6, 0, true},      {"fundamental_lock", 0, 1, 1, true},
    // Jet drive (docs/jet_drive/02_JET_MODEL.md). jet_drive selects the physical jet
    // model (1) or the original loop (0); the other fields only act when it is 1, so
    // their fallbacks are the model's physical defaults rather than a bypass.
    {"jet_drive", 0, 1, 0, true},            {"jet_height", .05, 1, .35, true},
    {"cut_up", .2, 3, .7, true},             {"labium_offset", -1, 1, .1, true},
    {"jet_convection", .2, .7, .5, true},    {"jet_growth", .05, 1, .3, true},
    {"foot_pressure_rise", .2, 200, 4, true}, {"mouth_loss", 0, 10, 2.8, true},
    {"turbulence", 0, 1, .1, true},
    // mouth_width: mouth width / pipe circumference. speaking_mode: the resonance the
    // pipe is voiced to speak on (1 the fundamental, 2 the octave of a harmonic flute).
    // cut_up_slope: the cut-up falls in the treble, cut_up * (f / C4)^-slope above C4.
    {"mouth_width", .1, .4, .25, true},      {"speaking_mode", 1, 3, 1, true},
    {"cut_up_slope", -.5, .5, 0, true},
    // node_hole: a small hole bored at mid-length (harmonic flutes). It drains the modes
    // that have a pressure maximum there (the odd ones, the fundamental included) and
    // leaves the even ones, which have a node there: 0.5 suppresses the odd modes.
    {"node_hole", 0, .5, 0, true},
    // Mouth tone (docs/ATTACK_TRANSIENTS.md): the jet whistles on the upper lip while the pipe
    // starts to speak. mouth_tone_periods: its length in periods of the sounding pitch (0 =
    // off). mouth_tone_db: its strength at C4, relative to the held fundamental, and
    // mouth_tone_slope the change per octave above C4 (dB).
    {"mouth_tone_periods", 0, 100, 0, true}, {"mouth_tone_db", -80, 20, -20, true},
    {"mouth_tone_slope", -24, 24, 0, true},
    // jet_growth_slope: the jet grows faster in the bass, jet_growth * (C4 / f)^slope below C4
    // (at most 1), so that low pipes speak in fewer periods (docs/FLUE_ATTACK_SPEED.md).
    {"jet_growth_slope", 0, 1, 0, true},
    // Bass chiff (docs/ATTACK_TRANSIENTS.md). mouth_tone_bass: extra strength of the mouth tone,
    // in full from C3 down, a third of it at C4, none from C5 up (dB). chiff_bass: rise of the
    // attack noise per octave below C4 (dB).
    {"mouth_tone_bass", 0, 60, 0, true}, {"chiff_bass", 0, 12, 0, true},
};
inline constexpr Bound flue[] = {
    {"lengthRatio", 0.01, 10},
    {"lengthOffset", -125, 125},
    {"pressure", 0, 4},
    {"jetRatio", 0.01, 2.5},
    {"lossRatio", 0.3, 24},
    {"excCutoff", 20, 20000},
    {"driveAmt", 0.01, 20},
    {"loopBoost", 0, 50},
    {"outputLevel", 0, 4},
    {"jetOffset", -10, 10},
    {"jetBias", -3, 3},
    {"feedbackHighpassRatio", 0, 2},
    {"lossMaxCutoff", 100, 24000},
    {"noiseAttack", 0, 4},
    {"noiseSustain", 0, 1},
    {"windAttack", 0.02, 50},
    {"windRelease", 0.02, 50},
    {"radiationCutoff", 50, 24000},
    {"windSustain", 0, 1},
    {"windDecay", 0.02, 50},
    {"chiffAttack", 0.02, 50},
    {"chiffDecay", 0.001, 2},
    {"chiffRelease", 0.02, 50},
    {"feedbackScale", 0, 2},
    {"excitationScale", 0, 2},
    {"closed", 0, 1},
    {"outputHighpass", 1, 1000},
    {"boreDiameter", 0.1, 1200},
    {"boreTaper", 0.05, 20},
    {"harmonic2Gain", -48, 48},
    {"harmonic3Gain", -48, 48},
    {"harmonic4Gain", -48, 48},
    {"harmonic5Gain", -48, 48},
    {"harmonic6Gain", -48, 48},
    {"harmonic7Gain", -48, 48},
    {"harmonic8Gain", -48, 48},
};
inline constexpr Bound reed[] = {
    {"reedRatio", 0.25, 3},
    {"reedOffset", -2400, 2400},
    {"pressure", 0, 4},
    {"reedDamping", 0.002, 1},
    {"aeroGain", 0, 4},
    {"reedGap", 0.01, 4},
    {"reedStiffness", 0, 4},
    {"contactStiffness", 0, 20},
    {"contactDamping", 0, 5},
    {"lengthRatio", 0.01, 6},
    {"lengthOffset", -62.5, 62.5},
    {"reflection", 0, 0.99},
    {"lossRatio", 0.1, 24},
    {"coupling", 0, 1},
    {"flowGain", 0, 4},
    {"noiseLevel", 0, 0.6},
    {"windAttack", 0.0005, 2},
    {"windRelease", 0.001, 1},
    {"radiationCutoff", 50, 24000},
    {"directMix", 0, 1},
    {"outputLevel", 0, 4},
    {"boreDiameter", 0.1, 1200},
    {"boreTaper", 0.05, 20},
    {"reedCurvature", 0, 1},
    {"harmonic2Gain", -48, 48},
    {"harmonic3Gain", -48, 48},
    {"harmonic4Gain", -48, 48},
    {"harmonic5Gain", -48, 48},
    {"harmonic6Gain", -48, 48},
    {"harmonic7Gain", -48, 48},
    {"harmonic8Gain", -48, 48},
};
inline constexpr Bound room[] = {
    {"width", 2, 80},
    {"depth", 2, 80},
    {"height", 2, 35},
    {"mx", 0, 1},
    {"my", 0, 1},
    {"mz", 0.10000000000000001, 34},
    {"spacing", -5, 5},
    {"pair_angle", -180, 180},
    {"angle_l", -180, 180},
    {"angle_r", -180, 180},
    {"size", 0.29999999999999999, 2.5},
    {"diffusion", 0, 0.84999999999999998},
    {"wall_absorption", 0, 1},
    {"floor_absorption", 0, 1},
    {"ceiling_absorption", 0, 1},
    {"predelay", 0, 150},
    {"early_gain", 0, 4},
    {"late_gain", 0, 4},
    {"stereo", 0, 1},
    {"wet", 0, 1},
    {"output_db", -24, 12},
    {"dry_delay_scale", 1, 3},
    {"dry_delay_ms", 0, 150},
    {"modulation", 0, 1},
    {"spin", 0.050000000000000003, 3},
    {"wander", 0, 2},
};
// Optional acoustics.room fields (docs/REVERB_IMPLEMENTATION.md). A missing
// field takes the fallback. Mirrored in python/vibeverb_dsp.py (ROOM_OPTIONAL).
struct OptionalBound {
    const char *name;
    double lo, hi, fallback;
    bool integer;
};
// Decay of the second volume relative to the first, and level of its decay.
inline constexpr double defaultDecayRatio = 1.6, defaultCoupledLevelDb = -9;
inline constexpr OptionalBound roomOptional[] = {
    {"direct_gain", 0, 4, 1, false},
    {"coupled_decay_ratio", 1, 4, defaultDecayRatio, false},
    {"coupled_level_db", -40, 0, defaultCoupledLevelDb, false},
    {"air_temperature", -10, 40, 20, false},
    {"air_humidity", 10, 100, 50, false},
};
// "late_network": one feedback delay network, or two coupled volumes.
inline constexpr const char *lateNetworkKeys[2] = {"single", "coupled"};
inline constexpr const char *lateNetworkNames[2] = {"Single volume (one FDN)",
                                                    "Coupled volumes (two FDNs)"};
// Without the key: one volume below 2500 m3 (chapels), coupled volumes above.
// Mirrored in python/vibeverb_dsp.py default_late_network.
inline int defaultLateNetwork(double width, double depth, double height) {
    return width * depth * height < 2500 ? 0 : 1;
}
// Largest "source_width" of a zone, in metres.
inline constexpr double maximumSourceWidth = 20;
// Keys of acoustics.room that only the Python reference DSP uses. Editors hide them.
inline constexpr const char *referenceRoomKeys[] = {"size", "diffusion", "modulation", "spin",
                                                    "wander"};
}
