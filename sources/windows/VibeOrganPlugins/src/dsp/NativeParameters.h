#pragma once
// Native format indices shared by the DSP kernels.
#include <cstddef>

namespace organ::detail {

// Native coefficient indices: the order is a contract with
// OrganDocument.cpp. Do not reorder without updating the producer.
namespace FlueParam {
enum Index {
    Pressure = 0,
    Drive = 1,
    LoopBoost = 2,
    OutputLevel = 3,
    NoiseAttack = 4,
    NoiseSustain = 5,
    WindAttack = 6,
    WindRelease = 7,
    JetBias = 8,
    WindSustain = 9,
    WindDecay = 10,
    ChiffAttack = 11,
    ChiffDecay = 12,
    ChiffRelease = 13,
    FeedbackScale = 14,
    ExcitationScale = 15,
    Closed = 16,
};
}

namespace ReedParam {
enum Index {
    FrequencyRatio = 0,
    TuningCents = 1,
    Pressure = 2,
    Damping = 3,
    AeroGain = 4,
    Gap = 5,
    Stiffness = 6,
    ContactStiffness = 7,
    ContactDamping = 8,
    LengthRatio = 9,
    LengthOffset = 10,
    Reflection = 11,
    LossRatio = 12,
    Coupling = 13,
    FlowGain = 14,
    NoiseLevel = 15,
    WindAttack = 16,
    WindRelease = 17,
    RadiationCutoff = 18,
    DirectMix = 19,
    OutputLevel = 20,
    Diameter = 21,
    Taper = 22,
    Curvature = 23,
};
}

namespace RoomParam {
enum Index {
    Reserved0 = 0,
    Reserved1 = 1,
    Reserved2 = 2,
    Size = 3,
    Diffusion = 4,
    Predelay = 5,
    EarlyGain = 6,
    LateGain = 7,
    Stereo = 8,
    Wet = 9,
    OutputGain = 10,
    MicLeft = 11,
    MicRight = 12,
    RT60Start = 13,
    RT60Band1 = 14,
    RT60Band2 = 15,
    RT60Band3 = 16,
    RT60Band4 = 17,
    RT60Band5 = 18,
    RT60Band6 = 19,
    RT60Band7 = 20,
    BandGainStart = 21,
    BandGain1 = 22,
    BandGain2 = 23,
    BandGain3 = 24,
    BandGain4 = 25,
    BandGain5 = 26,
    BandGain6 = 27,
    BandGain7 = 28,
    Modulation = 29,
    Spin = 30,
    Wander = 31,
};
}

namespace FlueFilter {
enum Index {
    Excitation = 0,
    BoreLoss = 1,
    JetHighpass = 2,
    OutputHighpass = 3,
    RadiationLowpass = 4,
    FundamentalMode = 5
};
}

} // namespace organ::detail
