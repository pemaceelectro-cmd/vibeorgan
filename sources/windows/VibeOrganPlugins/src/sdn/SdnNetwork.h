#pragma once
// Real-time signal processing of the scattering delay network (SDN).
//
// Recursive part, once per sample:
//   sources -> per-node injection taps (whole-sample delays, unit-energy gains)
//   each directional line: delay (integer, or linear interpolation only where
//     a fractional delay is requested) -> Schroeder all-pass -> eight-band
//     absorption filter (surface of the target node x air over the line length)
//   each node: incoming waves + unit-energy injection -> Householder scattering
//     (S = 2 v v^T / |v|^2 - I; v = 1 inside a volume, smaller on the ports
//     that cross a narrow opening: see SdnCoupling.h) -> outgoing lines; node
//     pressure -> output history
// Outside the loop, per ear:
//   whole-sample taps on the node histories -> eight-band output gains
//   -> cascaded Schroeder all-pass diffusers (different delays left and right)
//
// Stability: Householder scattering is orthogonal, the all-passes are lossless
// and every line filter is passive (peak magnitude over the complete frequency
// range <= 0.99999, checked on a dense grid; the filter is scaled down if
// needed, never the reverse). Linear interpolation only loses energy; that
// loss is included in the decay fit and is never compensated by gain.
//
// prepare() allocates and designs everything. process(), processBlock() and
// reset() never allocate, lock or call transcendental functions. Every circular
// buffer has its own power-of-two size and is addressed with a bit mask from a
// single sample counter. No explicit SIMD. process() expects the caller to
// flush denormals (the engine's render does); processBlock() does it itself.
#include "SdnAtmosphere.h"
#include "SdnBands.h"
#include "SdnCoupling.h"
#include "SdnFilters.h"
#include "SdnGeometry.h"
#include "SdnTopology.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace organ::sdn {

// Optional target: scale every node's absorption per band so that the network
// decays with these RT60 values (seconds). Without it, absorption is physical.
//
// Coupled volumes: with volumeRatio (one entry per geometry volume), each
// volume has its own target, rt60 x volumeRatio[volume], and its absorption is
// fitted on its own network with its openings closed (the decoupled room of
// coupled-volume theory). The openings then exchange energy between volumes,
// which gives the multi-slope decays of churches. rt60 is the target of the
// volume holding the listener (volume 0 if none does), which the refinement
// measures; another volume decays with rt60 x its ratio / the listener's
// ratio. Without volumeRatio, one target is fitted on the whole coupled network.
struct SdnDecayFit {
    bool enabled = false;
    SdnBandArray rt60 = uniformBands(2);
    std::vector<SdnBandArray> volumeRatio; // empty, or one per volume (0.05..20)
    // Impulse-response simulations in prepare() that correct the fit for
    // coherent low-frequency modes (each renders about 0.75 x the longest RT60).
    int refinementIterations = 2;
};

// All-pass inside every line (part of the recursive network).
struct SdnDiffusion {
    bool enabled = true;
    double allpassGain = .5;      // base gain, |gain| < 0.95, varied by about 8 % per connection
    double allpassFraction = .12; // all-pass delay as a fraction of the line length
    int minimumAllpassDelay = 3;  // samples
};

// Cascaded all-pass diffusers on the late outputs, outside the recursive network.
struct SdnOutputDiffusion {
    bool enabled = true;
    int stages = 3;           // 0..maximumStages
    double gain = .6;         // |gain| < 0.95
    double delayScale = 1;    // multiplies the reference delays (about 5 to 17 ms)
    static constexpr int maximumStages = 6;
};

struct SdnSettings {
    double sampleRate = 48000;
    SdnAtmosphere atmosphere;
    SdnDecayFit decayFit;
    SdnDiffusion diffusion;
    SdnOutputDiffusion outputDiffusion;
    // Linear amplitude per band at the output, outside the loop (0..4, +12 dB).
    SdnBandArray outputBandGains = uniformBands(1);
    // Keep the fractional part of the line delays (linear interpolation).
    // Off by default: rounding moves a path by at most half a sample.
    bool fractionalLineDelays = false;
    // Leave out the first-order paths (source -> node -> listener, no line
    // traversed): the listener hears only waves that crossed at least one line.
    // Used when an image-source model already renders the first reflections.
    bool excludeFirstOrder = false;
    // Weight of the first-order paths in the output (0..4; ignored with
    // excludeFirstOrder). The calibration fits it, with the output level, to
    // the early and late energies of Barron's revised theory.
    double firstOrderGain = 1;
    // Weight the ports that cross openings by the opening area (SdnCoupling.h).
    // Off: the connection graph alone sets the coupling (uniform scattering).
    bool apertureWeights = true;
    // Tests only: unit line gains, no absorption, no air, to check energy conservation.
    bool lossless = false;
};

class SdnNetwork {
public:
    // Validate, plan the propagation, fit the absorption, design the filters and
    // allocate all buffers. Returns false with an English message on failure;
    // the network is then left unprepared.
    bool prepare(const SdnTopology &topology, const SdnGeometry &geometry,
                 const SdnSettings &settings, std::string &error);
    bool prepared() const noexcept { return prepared_; }
    void reset() noexcept;
    // Offline analysis only (calibration): change the first-order weight of a
    // prepared network that is not processing. Ignored with excludeFirstOrder.
    void setFirstOrderGain(double gain) noexcept {
        if (!excludeFirstOrder_)
            firstOrderGain_ = gain;
    }
    // `sources` holds sourceCount() samples. Adds the network output to left/right.
    void process(const double *sources, double &left, double &right) noexcept;
    // `sources` is frame-major (frames x sourceCount()). Adds to left/right.
    // Identical to `frames` calls of process(); flushes denormals in its scope.
    void processBlock(const double *sources, int frames, double *left, double *right) noexcept;

    const SdnTopology &topology() const noexcept { return topology_; }
    int sourceCount() const noexcept { return sourceCount_; }
    double sampleRate() const noexcept { return sampleRate_; }

    // Lines.
    std::size_t lineDelay(int line) const noexcept { return lines_[line].delay; }
    double lineFraction(int line) const noexcept { return lines_[line].fraction; }
    bool lineInterpolated(int line) const noexcept { return lines_[line].fraction != 0; }
    std::size_t lineAllpassDelay(int line) const noexcept { return lines_[line].allpassDelay; }
    double lineAllpassGain(int line) const noexcept { return lines_[line].allpassGain; }
    double linePhysicalLength(int line) const noexcept { return lines_[line].physicalLength; }
    std::size_t lineBufferSize(int line) const noexcept { return lines_[line].delayMask + 1; }
    // Total traversal in samples: delay + fraction + all-pass delay.
    double lineTraversal(int line) const noexcept;
    // Band targets used for the line's filter (surface x air), linear amplitude.
    const SdnBandArray &lineBandTargets(int line) const noexcept { return lineTargets_[line]; }
    const SdnBandFilterDesign &lineFilterDesign(int line) const noexcept {
        return lineDesigns_[line];
    }
    // Magnitude of the absorption filter alone, and including the interpolation.
    double lineMagnitude(int line, double frequency) const noexcept;
    double lineLoopMagnitude(int line, double frequency) const noexcept;
    double linePeakGain(int line) const noexcept { return linePeaks_[line]; }

    // Port weights and volume groups (see SdnCoupling.h).
    const SdnCoupling &coupling() const noexcept { return coupling_; }
    double portWeight(int node, int port) const noexcept {
        return coupling_.weight(topology_, node, port);
    }
    // Fit groups: one per volume with a per-volume fit, else one.
    int fitGroupCount() const noexcept { return int(groupScale_.size()); }
    // Group of the listener, whose target is SdnDecayFit::rt60.
    int referenceGroup() const noexcept { return referenceGroup_; }
    // Decay fit: per-band exponent k applied to (1 - alpha), so alpha' = 1 - (1 - alpha)^k,
    // and whether the band could not reach its target because air and
    // interpolation alone already decay faster. Without a group: the reference group.
    double bandAbsorptionScale(int band) const noexcept {
        return groupScale_[referenceGroup_][band];
    }
    double bandAbsorptionScale(int band, int group) const noexcept {
        return groupScale_[group][band];
    }
    bool bandFitLimited(int band) const noexcept {
        return groupLimited_[referenceGroup_][band] != 0;
    }
    bool bandFitLimited(int band, int group) const noexcept {
        return groupLimited_[group][band] != 0;
    }
    // RT60 predicted from the designed lines with the incoherent energy model
    // (Perron root of the line-to-line energy transfer): the slowest mode of
    // the whole coupled network. Not real-time.
    SdnBandArray predictedRt60() const;
    // The same for one group on its own, openings closed (per-volume fit).
    SdnBandArray predictedGroupRt60(int group) const;
    // Targets of a group, and the fit targets after the refinement.
    const SdnBandArray &groupTargets(int group) const noexcept { return groupTargets_[group]; }
    const SdnBandArray &refinedFitTargets() const noexcept {
        return groupRefined_[referenceGroup_];
    }
    const SdnBandArray &refinedFitTargets(int group) const noexcept {
        return groupRefined_[group];
    }

    // Output stage.
    const SdnBandFilterDesign &outputDesign() const noexcept { return outputDesign_; }
    bool outputEqualised() const noexcept { return outputEqualised_; }
    int outputDiffuserStages() const noexcept { return outputStages_; }
    std::size_t outputDiffuserDelay(int ear, int stage) const noexcept {
        return outputDiffusers_[ear][stage].delay;
    }

    // Energy held in the delay lines plus the line all-pass states, weighted so
    // that it is exactly invariant in lossless mode once the input has stopped.
    double storedEnergy() const noexcept;
    // Conservative time for the response to fall below -60 dB after the input stops.
    double tailSeconds() const noexcept { return tailSeconds_; }
    std::size_t allocatedBytes() const noexcept;

private:
    struct Line {
        std::size_t delayOffset = 0, delayMask = 0, delay = 1;
        double fraction = 0;
        std::size_t allpassOffset = 0, allpassMask = 0, allpassDelay = 0;
        double allpassGain = 0;
        double filterGain = 1; // broadband part of the absorption filter
        double physicalLength = 0;
    };
    // Whole-sample taps keep the unit-energy normalisation exact.
    struct Tap {
        std::size_t delay = 0;
        double gain = 0;
    };
    struct Diffuser {
        std::size_t offset = 0, mask = 0, delay = 1;
        double gain = 0;
    };

    // Shelving sections of the line filters as structure of arrays: section s of
    // every line is updated in one pass, so the per-line recursions are
    // independent and pipeline well. Lines with fewer sections hold identities.
    struct SectionBank {
        std::vector<double> b0, b1, b2, a1, a2, z1, z2;
    };
    void processSample(const double *sources, double &left, double &right) noexcept;
    void loadLineFilter(int line, const SdnBandFilterDesign &design) noexcept;

    bool prepared_ = false;
    std::array<SectionBank, sdnShelfCount> sections_;
    int activeSections_ = 0;
    double sampleRate_ = 48000;
    SdnTopology topology_;
    int sourceCount_ = 0;
    std::vector<Line> lines_;
    std::vector<SdnBandArray> lineTargets_;
    std::vector<SdnBandFilterDesign> lineDesigns_;
    std::vector<double> linePeaks_;
    SdnCoupling coupling_;
    // Fit groups: lines are fitted by the group of their target node.
    bool volumeFit_ = false;
    int referenceGroup_ = 0;
    std::vector<int> lineGroup_;
    std::vector<std::vector<char>> groupLines_; // lines inside each group (per-volume fit)
    std::vector<SdnBandArray> groupScale_ = {uniformBands(1)};
    std::vector<std::array<char, sdnBandCount>> groupLimited_ = {std::array<char, sdnBandCount>{}};
    std::vector<SdnBandArray> groupTargets_ = {uniformBands(0)};
    std::vector<SdnBandArray> groupRefined_ = {uniformBands(0)};
    std::vector<double> delayMemory_, allpassMemory_, diffuserMemory_;
    std::vector<double> arriving_, portWaves_, nodeInjection_, nodePortGain_;
    // Weighted scattering: per node 2 / |v|^2 and whether any weight differs
    // from 1 (those nodes take the weighted path); v itself is coupling_.portWeight.
    std::vector<double> nodeWeightScale_;
    std::vector<char> nodeWeighted_;
    // Histories: one power-of-two row per source / node.
    std::vector<double> sourceHistory_, nodeHistory_;
    std::array<std::size_t, maximumSdnSources> sourceRemaining_{};
    std::size_t sourceMask_ = 0, nodeMask_ = 0;
    std::vector<Tap> injectionTaps_; // [source * nodes + node]
    std::vector<Tap> outputTaps_[2]; // [ear][node]
    SdnBandFilterDesign outputDesign_;
    bool outputEqualised_ = false;
    SdnBandFilter outputFilters_[2];
    int outputStages_ = 0;
    Diffuser outputDiffusers_[2][SdnOutputDiffusion::maximumStages];
    bool excludeFirstOrder_ = false;
    double firstOrderGain_ = 1;
    std::uint64_t position_ = 0; // single sample counter for every buffer
    double tailSeconds_ = 0;
};

} // namespace organ::sdn
