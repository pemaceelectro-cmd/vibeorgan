// Parameter bounds shared with the Python version of VibeOrgan 0.0.1.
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
};
inline constexpr Bound flue[] = {
    {"lengthRatio", 0.01, 5.0199999999999996},
    {"lengthOffset", -62.5, 62.5},
    {"pressure", 0, 2},
    {"jetRatio", 0.050000000000000003, 1.1499999999999999},
    {"lossRatio", 0.65000000000000002, 6},
    {"excCutoff", 20, 9620},
    {"driveAmt", 0.01, 7.0099999999999998},
    {"loopBoost", 0, 22},
    {"outputLevel", 0, 2},
    {"jetOffset", -2.0833333333333335, 2.0833333333333335},
    {"jetBias", -1.5, 1.5},
    {"feedbackHighpassRatio", 0, 0.80000000000000004},
    {"lossMaxCutoff", 500, 16000},
    {"noiseAttack", 0, 2},
    {"noiseSustain", 0, 1},
    {"windAttack", 0.10000000000000001, 10},
    {"windRelease", 0.10000000000000001, 10},
    {"radiationCutoff", 200, 18000},
    {"windSustain", 0, 1},
    {"windDecay", 0.10000000000000001, 10},
    {"chiffAttack", 0.10000000000000001, 10},
    {"chiffDecay", 0.0050000000000000001, 0.5},
    {"chiffRelease", 0.10000000000000001, 10},
    {"feedbackScale", 0, 1},
    {"excitationScale", 0, 1},
    {"closed", 0, 1},
    {"outputHighpass", 5, 200},
    {"boreDiameter", 0.29999999999999999, 600},
    {"boreTaper", 0.20000000000000001, 8},
    {"harmonic2Gain", -36, 36},
    {"harmonic3Gain", -36, 36},
    {"harmonic4Gain", -36, 36},
    {"harmonic5Gain", -36, 36},
    {"harmonic6Gain", -36, 36},
    {"harmonic7Gain", -36, 36},
    {"harmonic8Gain", -36, 36},
};
inline constexpr Bound reed[] = {
    {"reedRatio", 0.5, 1.5},
    {"reedOffset", -1200, 1200},
    {"pressure", 0, 2},
    {"reedDamping", 0.01, 0.5},
    {"aeroGain", 0, 2},
    {"reedGap", 0.050000000000000003, 2},
    {"reedStiffness", 0, 2},
    {"contactStiffness", 0, 8},
    {"contactDamping", 0, 2},
    {"lengthRatio", 0.01, 3},
    {"lengthOffset", -31.25, 31.25},
    {"reflection", 0, 0.96999999999999997},
    {"lossRatio", 0.20000000000000001, 12},
    {"coupling", 0, 0.5},
    {"flowGain", 0, 2},
    {"noiseLevel", 0, 0.29999999999999999},
    {"windAttack", 0.001, 0.5},
    {"windRelease", 0.0050000000000000001, 0.14999999999999999},
    {"radiationCutoff", 200, 18000},
    {"directMix", 0, 1},
    {"outputLevel", 0, 2},
    {"boreDiameter", 0.29999999999999999, 600},
    {"boreTaper", 0.20000000000000001, 8},
    {"reedCurvature", 0, 1},
    {"harmonic2Gain", -36, 36},
    {"harmonic3Gain", -36, 36},
    {"harmonic4Gain", -36, 36},
    {"harmonic5Gain", -36, 36},
    {"harmonic6Gain", -36, 36},
    {"harmonic7Gain", -36, 36},
    {"harmonic8Gain", -36, 36},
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
