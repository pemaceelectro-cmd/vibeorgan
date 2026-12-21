#pragma once
// Late reverberation shared by every zone: two coupled volumes, or one.
//
// A church is rarely one diffuse volume. Nave, transepts, choir, galleries and
// vaults exchange energy through their arches, and the decay heard in the nave
// is then the sum of two exponentials (Cremer and Mueller; Anderson and
// Bratos-Anderson, St Paul's Cathedral, 2000). The coupled mode renders that
// solution with two feedback delay networks in parallel: a fast one for the
// volume of the listener and a slower, weaker one for the volume behind it.
// The single mode uses one network with a plain exponential decay.
//
// Both modes have the same T30 (the room's RT60 bands) and the same late energy
// in every octave band, so switching compares the shape of the decay only.
#include "Atmosphere.h"
#include "FeedbackDelayNetwork.h"
#include <atomic>

namespace organ::reverb {

struct LateReverbSettings {
    double sampleRate = 48000;
    BandArray rt60 = uniformBands(2);      // T30 per octave band, s
    BandArray bandGains = uniformBands(1); // linear amplitude per band
    double level = 1;        // late energy relative to .232 T per unit input (see .cpp)
    double meanFreePath = 10; // 4 V / S of the room, m
    // Coupled volumes: surface decay time of the second volume relative to the
    // first, and level of the slow decay relative to the fast one at its start.
    double decayRatio = 1.6, coupledLevelDb = -9;
    Atmosphere atmosphere;
    // Diffuse-field coherence of the microphones: at low frequencies, and the
    // frequency above which it is lost (spacing). The side signal is scaled by `width`.
    double coherence = 0, coherenceFrequency = 200, width = 1;
    double microphoneGain[2] = {1, 1};
    // Lateral position of each zone, -1 (right) to 1 (left); see FdnSettings.
    std::vector<double> zonePans;
};

// T30 (-5 to -35 dB) of e(t) = exp(-13.8 t / fast) + ratio exp(-13.8 t / slow).
double doubleSlopeT30(double fast, double slow, double energyRatio) noexcept;

struct CoupledDecay {
    BandArray fast{}, slow{};         // RT60 of the two networks, s
    BandArray fastShare{}, slowShare{}; // of the late energy, sum 1
};
// Decays of the two volumes whose sum has the T30 `rt60`. Air absorption is
// common to both volumes: the slow decay approaches the fast one at 8 kHz.
CoupledDecay coupledDecay(const BandArray &rt60, double decayRatio, double levelDb,
                          const Atmosphere &atmosphere) noexcept;

class LateReverb {
public:
    void prepare(const LateReverbSettings &settings);
    void reset() noexcept;
    // Any thread. The previous mode decays freely; the new one takes the input.
    void setCoupled(bool coupled) noexcept { coupled_.store(coupled, std::memory_order_relaxed); }
    bool coupled() const noexcept { return coupled_.load(std::memory_order_relaxed); }
    // Writes `frames` (at most maximumFrames) samples. `sounding` tells which
    // input samples may differ from zero: an idle network costs nothing, and the
    // result does not depend on the block sizes.
    static constexpr int maximumFrames = 64;
    void process(const float *left, const float *right, const bool *sounding, float *outLeft,
                 float *outRight, int frames) noexcept;
    // The late sends of every zone, each on its own input vectors (at most the
    // zone count given at prepare). `sounding[z]` tells which samples of zone z
    // may differ from zero.
    static constexpr int maximumZones = 10;
    void processZones(const float (*in)[2][maximumFrames], const bool (*sounding)[maximumFrames],
                      int zones, float *outLeft, float *outRight, int frames) noexcept;
    double tailSeconds() const noexcept { return double(tail_) / sampleRate_; }
    // Share of the network's missing early energy that the early diffuse field
    // fills. A full fill makes the late field a whole exponential from the direct
    // sound on; with the direct sound and the image sources added, C80 would then
    // be 1.5 to 2.8 dB above the trend of measured churches whatever late_gain.
    static constexpr double earlyFieldShare = .35;
    // Length of the early diffuse field of a network (Single or Fast), seconds.
    double earlyFieldSeconds(bool coupled) const noexcept {
        return double(early_[coupled ? 1 : 0].length) / sampleRate_;
    }
    const CoupledDecay &decay() const noexcept { return decay_; }
    const FeedbackDelayNetwork &network(int index) const noexcept { return networks_[index]; }

private:
    struct Diffuser {
        std::vector<float> memory;
        std::size_t cursor = 0;
    };
    float diffuse(int bus, float x) noexcept;
    void run(int index, const float *left, const float *right, const bool *sounding,
             float *outLeft, float *outRight, int frames) noexcept;
    template <class Process>
    void runSpans(int index, const bool *sounding, int frames, Process process) noexcept;
    void output(const float *l, const float *r, float *outLeft, float *outRight,
                int frames) noexcept;
    struct ZoneDiffusers {
        std::array<std::array<Diffuser, 3>, 2> bus;
        int remaining = 0;
    };
    std::vector<ZoneDiffusers> zoneDiffusers_;
    // Early diffuse field: a network's lines return the input only after the
    // shortest of them, and its echo density builds up over a few passes. Velvet
    // noise (pulses of random place and sign, 0.5 ms apart at first) fills, band
    // by band, the energy the network has not yet built, through the network's own
    // output filter, so the field is diffuse from the direct sound on. It takes
    // the inputs before the diffusers. [0] Single, [1] Fast; one tap set per
    // microphone, each pulse reading one of the two inputs.
    struct EarlyField {
        int length = 0;
        std::array<std::vector<int>, 2> position;
        std::array<std::vector<float>, 2> amplitude;
        std::array<std::vector<unsigned char>, 2> input; // 0 left input, 1 right
        std::array<BandFilter, 2> filter;
    };
    std::array<EarlyField, 2> early_;
    std::array<std::vector<float>, 2> earlyHistory_;
    std::size_t earlyMask_ = 0, earlyCursor_ = 0;
    int earlyRemaining_ = 0, earlyFilterTail_ = 0;
    // The Fast field also fills the deficit of the Slow network.
    void prepareEarlyField(int field, const FeedbackDelayNetwork &network, const BandArray &rt60,
                           const FeedbackDelayNetwork *second, const BandArray &secondRt60,
                           std::uint32_t seed);
    // Adds the early field of the inputs a and b to l and r; mix is the weight
    // of the coupled networks at each sample.
    void addEarlyField(const float *a, const float *b, const float *mix, const bool *sounding,
                       float *l, float *r, int frames) noexcept;
    float diffuse(std::array<Diffuser, 3> &chain, float x) noexcept;

    enum Network { Single, Fast, Slow, networkCount };
    std::array<FeedbackDelayNetwork, networkCount> networks_;
    std::array<int, networkCount> remaining_{};
    std::array<std::array<Diffuser, 3>, 2> diffusers_;
    int diffuserRemaining_ = 0, diffuserTail_ = 0, tail_ = 0;
    std::atomic<bool> coupled_{true};
    double mix_ = 1, smooth_ = 0, sampleRate_ = 48000;
    bool settled_ = false;
    CoupledDecay decay_;
    // Mid/side one-pole low-pass of the coherence stage.
    double pole_ = 0, midState_ = 0, sideState_ = 0, midBoost_ = 0, sideBoost_ = 0;
    double width_ = 1, gain_[2] = {1, 1};
};

} // namespace organ::reverb
