#pragma once
#include "PipeStereo.h"
#include <array>
#include <bitset>
#include <vector>
#include <string>
#include <memory>
#include <istream>
#include <cstdint>

namespace organ {
// Late reverberation shared by all zones: one feedback delay network, or two
// coupled volumes with a double-slope decay (reverb/LateReverb.h).
enum class LateNetwork { Single = 0, Coupled = 1 };
constexpr int maxDivisions = 5, maxStops = 64, maxZones = 2 * maxDivisions;
struct Division {
    std::string name;
    int low = 0, high = 127;
};
struct StopInfo {
    std::string name;
    int division = 0;
    bool enabled = false;
};
// Native, allocation-free render path after load(). One engine belongs to one audio thread.
class Engine {
public:
    static std::unique_ptr<Engine> load(std::istream &);
    ~Engine();
    Engine(Engine &&) noexcept;
    int sampleRate() const noexcept;
    int outputLatency() const noexcept;
    static int fixedOutputLatency(int rate) noexcept;
    // Control thread only, before publishing the engine.
    void prepareWorkers(int total);
    void enableFixedLatency(bool enabled) noexcept;
    void setSafetyClip(bool enabled) noexcept;
    void setReverbBypass(bool enabled) noexcept;
    // Real-time safe. The new network receives the sound from the next block on
    // and the previous one decays freely, so nothing is cut. Both have the T30
    // and the late energy of the document.
    void setLateNetwork(LateNetwork network) noexcept;
    LateNetwork lateNetwork() const noexcept;
    // The document's choice.
    LateNetwork defaultLateNetwork() const noexcept;
    // Live trims (dB, -80 = off, at most +12) on top of the document's direct,
    // early and late gains. Real-time safe, smoothed per sample.
    void setAcousticBalanceDb(double directDb, double earlyDb, double lateDb) noexcept;
    double windPressure(int division) const noexcept;
    int workerCount() const noexcept;
    // Render threads suggested for a standalone application, the audio thread
    // included: half the logical processors (about one per physical core), 1 to 8.
    static int defaultWorkerCount() noexcept;
    bool setOutputRate(int rate) noexcept;
    const std::string &name() const noexcept;
    const std::vector<Division> &divisions() const noexcept;
    const std::vector<StopInfo> &stops() const noexcept;
    bool coupled(int played, int sounding) const noexcept;
    int route(int channel) const noexcept;
    double tremRate(int division) const noexcept;
    double tremDepth(int division) const noexcept;
    double defaultWetDb() const noexcept;
    double defaultStereoWidth() const noexcept;
    void setStereoWidth(double percent) noexcept;
    int zoneCount() const noexcept;
    const std::string &zoneName(int zone) const noexcept;
    double zoneStereoWidth(int zone) const noexcept;
    PipeLayout zonePipeLayout(int zone) const noexcept;
    void setZoneStereo(int zone, double percent, PipeLayout layout) noexcept;
    void noteOn(int channel, int note) noexcept;
    void noteOff(int channel, int note) noexcept;
    void noteOnDivision(int division, int note) noexcept;
    void noteOffDivision(int division, int note) noexcept;
    void allOff(int channel = -1) noexcept;
    void reset() noexcept;
    void setStop(int index, bool enabled) noexcept;
    void setCoupler(int played, int sounding, bool enabled) noexcept;
    void setRoute(int channel, int division) noexcept; // zero based, -1 muted
    void setTremulant(int division, double rate, double depth) noexcept;
    // Open at 1, closed at 0. Smoothed at the division's acoustic zone inputs.
    void setDivisionExpression(int division, double position) noexcept;
    // Tuning changes are deferred until all physical pipes have released.
    bool setTuning(double a4, int temperament) noexcept;
    void setWetDb(double db) noexcept;
    void setGainDb(double db) noexcept;
    void render(float *left, float *right, int frames) noexcept;
    // At 48 kHz only: capture the pre-acoustic mono mix alongside normal output.
    // Dry is zero at other output rates; regular render remains unchanged.
    void renderWithDry(float *left, float *right, float *dry, int frames) noexcept;
    // External source monitoring at the calibrated rate. Same room and FDN as
    // organ rendering; source rows are interleaved by zone, then by side.
    void renderMonitor(const double *sources, int frames, double *stereo) noexcept;
    void setMonitorWet(double wet) noexcept;
    int activePipes() const noexcept;
    int releasingPipes() const noexcept;
    // Physical keys held, before couplers; only read on the audio thread.
    using KeyMasks = std::array<std::array<std::uint64_t, 2>, maxDivisions>;
    using StopMask = std::bitset<maxStops>;
    KeyMasks heldKeys() const noexcept;
    // Replace the direct-key layer and stops together before updating pipe gates.
    void setDirectRegistration(const KeyMasks &keys, const StopMask &stops) noexcept;

private:
    void renderInternal(float *left, float *right, int frames, float *dry = nullptr) noexcept;
    struct Impl;
    explicit Engine(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> p;
};
}
