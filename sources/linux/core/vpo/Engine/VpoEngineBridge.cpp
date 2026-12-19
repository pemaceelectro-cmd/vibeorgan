#include "VpoEngineBridge.h"

#include "Application/VpoSession.h"
#include "Audio/WavRecorder.h"
#include "OutputRateConverter.h"
#include "RealtimeExchange.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <tuple>

namespace vpo {
namespace {
struct State {
    organ::Engine::KeyMasks keys{};
    organ::Engine::StopMask stops;
    std::array<double, organ::maxDivisions> closures{};
    std::array<double, organ::maxDivisions> rates{};
    std::array<double, organ::maxDivisions> depths{};
    double gain = 0;
    std::optional<double> wet;
    std::uint64_t panic = 0;

    auto values() const noexcept {
        return std::tie(keys, stops, closures, rates, depths, gain, wet, panic);
    }
};

struct Update {
    State state;
    std::uint64_t sequence = 0;
};

// Keys and stops that changed since a reference state. Two successive states can be merged
// when the second changes none of them again: a chord then starts on one sample, while a
// press and release of the same key stay separate so that a short tap is still heard.
struct Transitions {
    organ::Engine::KeyMasks keys{};
    organ::Engine::StopMask stops;

    void add(const State &from, const State &to) noexcept {
        for (std::size_t d = 0; d < keys.size(); ++d)
            for (std::size_t w = 0; w < keys[d].size(); ++w)
                keys[d][w] |= from.keys[d][w] ^ to.keys[d][w];
        stops |= from.stops ^ to.stops;
    }

    bool conflicts(const State &from, const State &to) const noexcept {
        for (std::size_t d = 0; d < keys.size(); ++d)
            for (std::size_t w = 0; w < keys[d].size(); ++w)
                if ((from.keys[d][w] ^ to.keys[d][w]) & keys[d][w])
                    return true;
        return ((from.stops ^ to.stops) & stops).any();
    }
};

// One control producer and one audio consumer. On overflow, an authoritative
// snapshot supersedes older updates, so a dropped release cannot leave a key held.
class StateQueue {
public:
    void publish(const State &state, bool urgent) {
        const auto write = write_.load(std::memory_order_relaxed);
        const auto read = read_.load(std::memory_order_acquire);
        Update update{state, ++sequence_};
        if (!urgent && write - read == capacity)
            ++overflows_;
        if (urgent || write - read == capacity) {
            recovery_.publish(std::make_unique<Update>(update));
            return;
        }
        queue_[write % capacity] = update;
        write_.store(write + 1, std::memory_order_release);
    }

    bool next(Update &update) noexcept {
        bool changed;
        const auto *recovery = recovery_.consume(changed);
        if (changed && recovery->sequence > consumed_) {
            update = *recovery;
            consumed_ = update.sequence;
            return true;
        }

        auto read = read_.load(std::memory_order_relaxed);
        const auto write = write_.load(std::memory_order_acquire);
        while (read != write) {
            const auto &entry = queue_[read++ % capacity];
            if (entry.sequence > consumed_) {
                update = entry;
                consumed_ = update.sequence;
                read_.store(read, std::memory_order_release);
                return true;
            }
        }
        read_.store(read, std::memory_order_release);
        return false;
    }

    std::uint64_t overflows() const noexcept { return overflows_; }

    void reclaim() noexcept {
        recovery_.reclaim();
    }

private:
    static constexpr unsigned capacity = 128;
    static_assert(std::atomic<unsigned>::is_always_lock_free, "Audio indices must be lock-free");
    std::array<Update, capacity> queue_{};
    std::atomic<unsigned> write_{0};
    std::atomic<unsigned> read_{0};
    organ::RealtimeExchange<Update> recovery_;
    std::uint64_t overflows_ = 0;
    std::uint64_t sequence_ = 0;
    std::uint64_t consumed_ = 0;
};

struct Instrument {
    explicit Instrument(std::unique_ptr<organ::Engine> engine)
        : engine(std::move(engine)), divisions(static_cast<int>(this->engine->divisions().size())) {
    }

    void apply(const State &state) noexcept {
        if (state.panic != current.panic) {
            engine->reset();
            current.keys = {};
        }
        if (state.keys != current.keys || state.stops != current.stops)
            engine->setDirectRegistration(state.keys, state.stops);
        for (int d = 0; d < divisions; ++d) {
            if (state.rates[d] != current.rates[d] || state.depths[d] != current.depths[d])
                engine->setTremulant(d, state.rates[d], state.depths[d]);
            if (state.closures[d] != current.closures[d])
                engine->setDivisionExpression(d, 1. - state.closures[d]);
        }
        if (state.gain != current.gain)
            engine->setGainDb(state.gain);
        if (state.wet != current.wet)
            engine->setWetDb(state.wet ? *state.wet : engine->defaultWetDb());
        current = state;
    }

    // Audio thread: the update held back by a conflicting transition comes first.
    bool takeUpdate(Update &update) noexcept {
        if (deferred) {
            update = *deferred;
            deferred.reset();
            return true;
        }
        return updates.next(update);
    }

    std::unique_ptr<organ::Engine> engine;
    int divisions;
    StateQueue updates;
    State current;
    std::optional<Update> deferred; // Audio thread.
    // Organ replacement: the control thread requests a fade and waits for silence.
    std::atomic<bool> fadeOut{false};
    std::atomic<bool> silent{false};
    float fadeGain = 1.f; // Audio thread.
};

// Ramp the outgoing organ to silence so that the swap does not click. If the stream is
// not running, the rendered-callback count stalls and the swap proceeds at once.
void fadeOut(Instrument &instrument, const std::atomic<std::uint64_t> &renderedCallbacks) {
    using namespace std::chrono;
    instrument.fadeOut.store(true, std::memory_order_release);
    const auto start = steady_clock::now();
    auto lastProgress = start;
    auto rendered = renderedCallbacks.load(std::memory_order_acquire);
    while (!instrument.silent.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(1ms);
        const auto now = steady_clock::now();
        const auto current = renderedCallbacks.load(std::memory_order_acquire);
        if (current != rendered) {
            rendered = current;
            lastProgress = now;
        }
        if (now - lastProgress > 25ms || now - start > 250ms)
            break;
    }
}

void checkLevel(double value) {
    if (!std::isfinite(value) || value < -80 || value > 24)
        throw std::invalid_argument("Level must be within -80 to +24 dB");
}
}

struct VpoEngineBridge::PreparedOrgan::Data {
    std::unique_ptr<organ::Engine> engine;
    organ::StopRanks ranks;
    int rate;
};

VpoEngineBridge::PreparedOrgan::PreparedOrgan(std::unique_ptr<Data> data)
    : data_(std::move(data)) {}
VpoEngineBridge::PreparedOrgan::PreparedOrgan(PreparedOrgan &&) noexcept = default;
VpoEngineBridge::PreparedOrgan::~PreparedOrgan() = default;

struct VpoEngineBridge::Playback {
    organ::RealtimeExchange<Instrument> instruments;
    static_assert(std::atomic<unsigned>::is_always_lock_free, "Statistics must be lock-free");
    std::atomic<unsigned> notes{0}, pipes{0}, releasing{0};
    std::atomic<std::uint64_t> rendered{0}; // Callbacks, read by the control thread.
    unsigned blocks = 0; // Audio thread.
    std::uint64_t retiredOverflows = 0; // Control thread.
};

struct VpoEngineBridge::ControlInstrument {
    ControlInstrument(const organ::Engine &engine, organ::StopRanks ranks, MidiBackend &backend,
                      ConsoleOptions options)
        : name(engine.name()), defaultWet(engine.defaultWetDb()),
          console(engine, std::move(ranks), std::move(options)),
          midi(backend, VpoSession::makeConsoleRouter(console), console) {
        const auto &definition = console.definition();
        for (std::size_t d = 0; d < definition.manuals.size(); ++d) {
            const auto found =
                std::find_if(definition.expressionPedals.begin(), definition.expressionPedals.end(),
                             [&](const auto &pedal) {
                                 return pedal.divisionId == definition.manuals[d].division.name;
                             });
            if (found != definition.expressionPedals.end())
                expressionPedals[d] = &*found;
        }
    }

    State capture(double gain, std::optional<double> wet, std::uint64_t panic) const {
        const auto &definition = console.definition();
        const auto &state = console.state();
        std::optional<Registration> layered;
        if (definition.crescendo.level(state.crescendo) != 0)
            layered = console.effectiveRegistration();
        const auto &effective = layered ? *layered : state.registration;
        State result;
        result.keys = console.keyActivations(effective).keys;
        for (std::size_t i = 0; i < definition.manuals.size(); ++i) {
            if (expressionPedals[i])
                result.closures[i] = 1. - state.expression.at(expressionPedals[i]->id);
            const auto trem = effective.tremulants.at(definition.tremulants[i].id);
            result.rates[i] = trem.rateHz;
            result.depths[i] = trem.depth;
        }
        for (std::size_t i = 0; i < definition.stops.size(); ++i)
            result.stops[i] = effective.stops.at(definition.stops[i].id);
        result.gain = gain;
        result.wet = wet;
        result.panic = panic;
        return result;
    }

    std::string name;
    double defaultWet; // The instrument's authored wet/dry balance.
    OrganConsole console;
    MidiControls midi;
    std::array<const ExpressionPedal *, organ::maxDivisions> expressionPedals{};
    Instrument *audio = nullptr; // The control thread only touches its publication queue.
    State last;
    std::optional<State> pending; // Merged states of the current MIDI poll.
};

VpoEngineBridge::VpoEngineBridge(MidiBackend &backend, VpoAudioFormat format)
    : backend_(backend), format_(format), playback_(std::make_unique<Playback>()) {
    if (!organ::OutputRateConverter::supported(format.sampleRate) || format.bufferFrames > 65536 ||
        format.left < 0 || format.right < 0 || format.left == format.right || format.left >= 64 ||
        format.right >= 64 || format.renderThreads < 0 || format.renderThreads > 8)
        throw std::invalid_argument(
            "Unsupported sample rate, buffer size, output routing or render thread count");
}

int resolvedRenderThreads(int requested) noexcept {
    if (requested > 0)
        return std::min(requested, 8);
    const auto logical = static_cast<int>(std::thread::hardware_concurrency());
    return std::clamp(logical / 2, 1, 4);
}

VpoEngineBridge::~VpoEngineBridge() {
    if (control_)
        console().setObserver({});
}

VpoEngineBridge::PreparedOrgan
VpoEngineBridge::prepare(const std::filesystem::path &path,
                         const std::optional<VpoTuning> &tuning,
                         const organ::AcousticOverrides &acoustics) const {
    auto prepared = VpoSession::load(path, acoustics);
    auto &engine = *prepared.engine;
    if (!engine.setOutputRate(format_.sampleRate))
        throw std::runtime_error("Engine rejected the selected audio rate");
    if (tuning && !engine.setTuning(tuning->a4, tuning->temperament))
        throw std::invalid_argument("Unsupported reference pitch or temperament");
    engine.prepareWorkers(resolvedRenderThreads(format_.renderThreads));
    return PreparedOrgan(std::make_unique<PreparedOrgan::Data>(PreparedOrgan::Data{
        std::move(prepared.engine), std::move(prepared.ranks), format_.sampleRate}));
}

void VpoEngineBridge::load(const std::filesystem::path &path,
                           const std::optional<std::string> &midiInput,
                           const std::optional<VpoTuning> &tuning) {
    install(prepare(path, tuning), midiInput);
}

void VpoEngineBridge::install(PreparedOrgan prepared, const std::optional<std::string> &midiInput,
                              ConsoleOptions options, bool defaultMidiRoutes) {
    if (!prepared.data_ || prepared.data_->rate != format_.sampleRate)
        throw std::invalid_argument("Prepared organ does not match the output rate");
    auto &engine = *prepared.data_->engine;
    auto next = std::make_unique<ControlInstrument>(engine, std::move(prepared.data_->ranks),
                                                    backend_, std::move(options));
    if (defaultMidiRoutes) {
        for (int channel = 0; channel < 16; ++channel) {
            const auto division = engine.route(channel);
            if (division >= 0)
                next->midi.router().addManual({engine.divisions()[division].name, midiInput, channel});
        }
    }
    auto instrument = std::make_unique<Instrument>(std::move(prepared.data_->engine));
    // The control model has captured the authored couplers. The engine gets
    // resolved keys and keeps only its native intra-division routes.
    for (int d = 0; d < instrument->divisions; ++d)
        for (int e = 0; e < instrument->divisions; ++e)
            if (d != e && engine.coupled(d, e))
                engine.setCoupler(d, e, false);
    for (std::size_t i = 0; i < engine.stops().size(); ++i)
        instrument->current.stops[i] = engine.stops()[i].enabled;
    next->last = next->capture(gainDb_, wetDb_, panicCount_);
    instrument->updates.publish(next->last, false);
    next->audio = instrument.get();
    next->console.setObserver([this] {
        ++revision_;
        publishState();
    });

    if (control_) {
        playback_->retiredOverflows += control_->audio->updates.overflows();
        console().setObserver({});
        fadeOut(*control_->audio, playback_->rendered);
    }
    playback_->instruments.publish(std::move(instrument));
    control_ = std::move(next);
    ++revision_;
}

OrganConsole &VpoEngineBridge::console() {
    if (!control_)
        throw std::logic_error("No organ loaded");
    return control_->console;
}

const std::string &VpoEngineBridge::organName() const {
    if (!control_)
        throw std::logic_error("No organ loaded");
    return control_->name;
}

MidiControls &VpoEngineBridge::midi() {
    if (!control_)
        throw std::logic_error("No organ loaded");
    return control_->midi;
}

void VpoEngineBridge::poll() {
    if (control_) {
        // States produced by one MIDI poll are merged where no key or stop changes twice.
        batching_ = true;
        try {
            control_->midi.poll();
        } catch (...) {
            batching_ = false;
            flushPending();
            throw;
        }
        batching_ = false;
        flushPending();
        control_->audio->updates.reclaim();
    }
    playback_->instruments.reclaim();
}

void VpoEngineBridge::flushPending() {
    if (!control_ || !control_->pending)
        return;
    auto &control = *control_;
    if (control.pending->values() != control.last.values()) {
        control.audio->updates.publish(*control.pending, false);
        control.last = *control.pending;
    }
    control.pending.reset();
}

void VpoEngineBridge::publishState(bool urgent) {
    if (!control_)
        return;
    auto &control = *control_;
    auto next = control.capture(gainDb_, wetDb_, panicCount_);
    if (urgent) {
        // Panic supersedes everything merged so far.
        control.pending.reset();
        control.audio->updates.publish(next, true);
        control.last = next;
        return;
    }
    if (batching_) {
        if (control.pending) {
            Transitions merged;
            merged.add(control.last, *control.pending);
            if (merged.conflicts(*control.pending, next))
                flushPending();
        }
        control.pending = next;
        return;
    }
    if (next.values() != control.last.values()) {
        control.audio->updates.publish(next, false);
        control.last = next;
    }
}

void VpoEngineBridge::setGainDb(double gain) {
    checkLevel(gain);
    gainDb_ = gain;
    publishState();
}

void VpoEngineBridge::setWetDb(double wet) {
    checkLevel(wet);
    wetDb_ = wet;
    publishState();
}

double VpoEngineBridge::defaultWetDb() const noexcept {
    return control_ ? control_->defaultWet : 0.;
}

void VpoEngineBridge::resetWetDb() {
    wetDb_.reset();
    publishState();
}

void VpoEngineBridge::panic() {
    if (!control_)
        return;
    control_->midi.panic();
    console().apply(ReleaseKeys{});
    ++panicCount_;
    ++revision_;
    publishState(true);
}

PlaybackStats VpoEngineBridge::playbackStats() const noexcept {
    return {playback_->notes.load(std::memory_order_relaxed),
            playback_->pipes.load(std::memory_order_relaxed),
            playback_->releasing.load(std::memory_order_relaxed),
            playback_->retiredOverflows + (control_ ? control_->audio->updates.overflows() : 0)};
}

void VpoEngineBridge::render(float *output, std::size_t frames) noexcept {
    const auto channels = format_.channels();
    bool changed;
    auto *instrument = playback_->instruments.consume(changed);
    if (!instrument) {
        std::fill_n(output, frames * channels, 0.f);
        return;
    }
    // Tick at a small fixed quantum so on/off events in the same control poll
    // are audible in order. Tile storage stays on the audio thread stack.
    constexpr int quantum = 64;
    constexpr int tile = 256;
    constexpr unsigned maxMerged = 128;
    const float fadeStep = 1.f / (fadeSeconds * static_cast<float>(format_.sampleRate));
    std::array<float, tile> left{}, right{};
    while (frames) {
        // Apply queued states together until one would change a key or stop again.
        Transitions changed;
        bool hasUpdate = false;
        Update update;
        for (unsigned merged = 0; merged < maxMerged && instrument->takeUpdate(update); ++merged) {
            if (hasUpdate && changed.conflicts(instrument->current, update.state)) {
                instrument->deferred = update;
                break;
            }
            changed.add(instrument->current, update.state);
            instrument->apply(update.state);
            hasUpdate = true;
        }
        const auto count =
            static_cast<int>(std::min<std::size_t>(frames, hasUpdate ? quantum : tile));
        instrument->engine->render(left.data(), right.data(), count);
        if (instrument->fadeOut.load(std::memory_order_acquire)) {
            for (int i = 0; i < count; ++i) {
                instrument->fadeGain = std::max(0.f, instrument->fadeGain - fadeStep);
                left[i] *= instrument->fadeGain;
                right[i] *= instrument->fadeGain;
            }
            if (instrument->fadeGain == 0.f)
                instrument->silent.store(true, std::memory_order_release);
        }
        if (recorder_) {
            const auto &engine = *instrument->engine;
            const bool sounding = recorder_->waitingForSound() &&
                                  engine.activePipes() > engine.releasingPipes();
            recorder_->process(left.data(), right.data(), count, sounding);
        }
        std::fill_n(output, count * channels, 0.f);
        for (int i = 0; i < count; ++i) {
            output[i * channels + format_.left] = left[i];
            output[i * channels + format_.right] = right[i];
        }
        output += count * channels;
        frames -= count;
    }
    playback_->rendered.fetch_add(1, std::memory_order_release);
    // Activity changes slowly relative to the render quantum.
    if (changed || ++playback_->blocks % 8 == 0) {
        unsigned notes = 0;
        for (const auto &division : instrument->current.keys)
            for (const auto word : division)
                notes += static_cast<unsigned>(std::bitset<64>(word).count());
        playback_->notes.store(notes, std::memory_order_relaxed);
        playback_->pipes.store(instrument->engine->activePipes(), std::memory_order_relaxed);
        playback_->releasing.store(instrument->engine->releasingPipes(), std::memory_order_relaxed);
    }
}
}
