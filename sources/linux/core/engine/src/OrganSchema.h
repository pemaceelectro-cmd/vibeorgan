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
// Optional acoustics.room fields (docs/SDN_IMPLEMENTATION.md). A missing field
// takes the fallback, which reproduces the previous output. For the four SDN
// diffusion fields, -1 means "default of the selected space". Mirrored in
// python/vibeverb_dsp.py (ROOM_OPTIONAL).
struct OptionalBound {
    const char *name;
    double lo, hi, fallback;
    bool integer;
};
inline constexpr OptionalBound roomOptional[] = {
    {"direct_gain", 0, 4, 1, false},
    {"sdn_line_allpass", -1, .9, -1, false},
    {"sdn_output_allpass_stages", -1, 6, -1, true},
    {"sdn_output_allpass_gain", -1, .9, -1, false},
    {"sdn_output_allpass_scale", -1, 3, -1, false},
    {"air_temperature", -10, 40, 20, false},
    {"air_humidity", 10, 100, 50, false},
};
// The late reverberation is always the Architectural SDN. "late_engine" is
// obsolete: documents no longer write it; "sdn" and the retired "fdn" are still
// read. "sdn_space": an organ::sdn::sdnPresetKeys entry (legacy keys of the
// first five spaces are accepted), by default the Neutral variant of a family
// chosen from the room volume (< 400, 2500, 25000 m3: Small Room, Chapel,
// Church, else Cathedral). "sdn_decay": "space" (the space's own calibrated
// decay, at its own size) or "room" (the room's RT60 bands, the space scaled
// to the room box). Without "sdn_decay", a document that names an
// "sdn_space" gets "space", any other gets "room": a document written for the
// retired FDN keeps its RT60 bands.
inline constexpr const char *lateEngineKeys[2] = {"fdn", "sdn"};
inline constexpr const char *sdnDecayKeys[2] = {"space", "room"};
inline int defaultSdnDecay(bool namesSpace, bool selectsSdn) {
    return namesSpace && selectsSdn ? 0 : 1;
}
// Index into organ::sdn::sdnPresetKeys when the document names no space.
// Mirrored in python/vibeverb_dsp.py default_sdn_space.
inline int defaultSdnSpace(double width, double depth, double height) {
    const double volume = width * depth * height;
    const int neutral = 1; // index of the Neutral character within a family
    const int family = volume < 400 ? 1 : volume < 2500 ? 5 : volume < 25000 ? 6 : 7;
    return family * 3 + neutral;
}
inline constexpr std::array<double, 64> roomRandom = {
    -0.88429838103515657,  0.67713539707383275,  0.11301634763577284,   0.12233151286908184,
    -0.77011774834831614,  0.77265757758382048,  -0.16877786699547515,  -0.62843813666087001,
    -0.40486373620314842,  0.79291920579106678,  0.61084246257531394,   -0.64589810101401435,
    0.068129561922508408,  0.98495097610705473,  -0.26258160874832814,  0.47158990017622293,
    -0.95790041641370238,  0.49595820751669728,  0.25459700929824725,   0.87576110269979757,
    0.74824051588842755,   0.22358358025786185,  0.017641354246072272,  -0.59715332115427056,
    0.030888964498331228,  -0.97226416383198,    0.1903105099768021,    -0.84635384078608089,
    0.86229859930297037,   -0.80310179564995199, 0.83319684909551328,   0.175994121754804,
    0.55251896444694037,   0.63179601330098367,  0.42615842249424229,   0.65098983306692104,
    0.41008166063598317,   -0.63548826463035524, -0.38042221369599538,  -0.94171913938418195,
    -0.53491728254412108,  0.57289119473379468,  0.54738012157296767,   -0.69711171468146516,
    0.64917793211062302,   -0.61416316352110512, 0.2589844441112803,    0.93368757964005855,
    -0.56288110143602932,  -0.23535680411461857, -0.021125772198753001, 0.43063902845494817,
    -0.24552123075494214,  -0.93031967905041135, 0.49875146179439067,   0.42731634058217027,
    0.95037370029893808,   0.33552273751429529,  -0.30192203491725489,  -0.36524128281628077,
    0.0036109105857073942, -0.12108536757327615, 0.68097415551437668,   -0.80212766921694945};
}
