#include "VpoEngineBridge.h"

#include "Application/VpoSession.h"
#include "OutputRateConverter.h"
#include "RealtimeExchange.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>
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
        if (state.wet && state.wet != current.wet)
            engine->setWetDb(*state.wet);
        current = state;
    }

    std::unique_ptr<organ::Engine> engine;
    int divisions;
    StateQueue updates;
    State current;
};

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
    unsigned blocks = 0; // Audio thread.
    std::uint64_t retiredOverflows = 0; // Control thread.
};

struct VpoEngineBridge::ControlInstrument {
    ControlInstrument(const organ::Engine &engine, organ::StopRanks ranks, MidiBackend &backend,
                      ConsoleOptions options)
        : name(engine.name()), console(engine, std::move(ranks), std::move(options)),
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
    OrganConsole console;
    MidiControls midi;
    std::array<const ExpressionPedal *, organ::maxDivisions> expressionPedals{};
    Instrument *audio = nullptr; // The control thread only touches its publication queue.
    State last;
};

VpoEngineBridge::VpoEngineBridge(MidiBackend &backend, VpoAudioFormat format)
    : backend_(backend), format_(format), playback_(std::make_unique<Playback>()) {
    if (!organ::OutputRateConverter::supported(format.sampleRate) || format.bufferFrames > 65536 ||
        format.left < 0 || format.right < 0 || format.left == format.right || format.left >= 64 ||
        format.right >= 64)
        throw std::invalid_argument("Unsupported sample rate, buffer size or output routing");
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
    engine.prepareWorkers(1);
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
        control_->midi.poll();
        control_->audio->updates.reclaim();
    }
    playback_->instruments.reclaim();
}

void VpoEngineBridge::publishState(bool urgent) {
    if (!control_)
        return;
    auto &control = *control_;
    auto next = control.capture(gainDb_, wetDb_, panicCount_);
    if (urgent || next.values() != control.last.values()) {
        control.audio->updates.publish(next, urgent);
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
    std::array<float, tile> left{}, right{};
    while (frames) {
        Update update;
        const bool hasUpdate = instrument->updates.next(update);
        if (hasUpdate)
            instrument->apply(update.state);
        const auto count =
            static_cast<int>(std::min<std::size_t>(frames, hasUpdate ? quantum : tile));
        instrument->engine->render(left.data(), right.data(), count);
        std::fill_n(output, count * channels, 0.f);
        for (int i = 0; i < count; ++i) {
            output[i * channels + format_.left] = left[i];
            output[i * channels + format_.right] = right[i];
        }
        output += count * channels;
        frames -= count;
    }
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
