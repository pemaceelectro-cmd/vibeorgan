#include "UI/ConsoleController.h"

#include "Application/ProcessMemory.h"
#include "Application/SleepInhibitor.h"
#include "Application/TimerResolution.h"
#include "Audio/WavRecorder.h"

#include "Configuration/JsonCodec.h"
#include "OutputRateConverter.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <future>
#include <map>
#include <stdexcept>
#include <utility>

namespace vpo::ui {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

std::string describe(const std::exception &error) {
    const std::string text = error.what();
    return text.empty() ? "Unknown error" : text;
}

bool sameFile(const std::filesystem::path &a, const std::filesystem::path &b) {
    std::error_code error;
    return a == b || (!a.empty() && !b.empty() && std::filesystem::equivalent(a, b, error));
}
}

// Everything here belongs to the control thread.
struct ConsoleController::Runtime {
    Runtime(ConsoleController &owner) : owner(owner), backend(*owner.backend_) {}

    ConsoleController &owner;
    MidiBackend &backend;
    VpoSettings settings;
    std::unique_ptr<SessionAutosave> autosave;
    // Outlives the bridges and the audio host, which hold a pointer to it.
    WavRecorder recorder;
    std::string recordingNotice;
    int shownRecordingSecond = -1;
    RecordingStatus::Phase shownRecordingPhase = RecordingStatus::Phase::Idle;
    // Declared before the audio host so that the stream closes first.
    std::unique_ptr<VpoEngineBridge> bridge;
    std::unique_ptr<VpoAudioHost> audio;
    SleepInhibitor sleepInhibitor;
    // Set when the last Apply audio asked for keep-awake without administrator rights.
    bool keepAwakeRefused = false;
    std::unique_ptr<SessionBindings> bindings;
    std::shared_ptr<const ConsoleLayoutModel> layout;
    std::map<std::string, double> tremulantDepths;

    struct Loading {
        std::filesystem::path path;
        bool sameOrgan;
        std::future<VpoEngineBridge::PreparedOrgan> prepared;
    };
    std::optional<Loading> loading;
    std::optional<std::filesystem::path> queuedLoad;

    // The replacement bridge must outlive the loader task that reads it.
    struct AudioChange {
        std::unique_ptr<VpoEngineBridge> replacement;
        VpoSettings settings;
        VpoAudioSelection selection;
        std::future<VpoEngineBridge::PreparedOrgan> prepared;
    };
    std::optional<AudioChange> audioChange;

    std::string audioStatus;
    VpoAudioSelection audioSelection;
    organ::AcousticOverrides authored;
    std::string error;
    std::string notice;
    bool audioRunning = false;
    bool changed = true;
    std::uint64_t publishedBridgeRevision = ~std::uint64_t{0};
    Clock::time_point lastPublish{};
    bool saveFailed = false;
    SettingsPage page = SettingsPage::Console;
    std::string settingsStatus;
    // MIDI Learn started from the console resolves itself; its result shows in the status.
    bool consoleLearn = false;
    std::string midiNotice;
    std::string settingsDocument;
    std::uint64_t documentRevision = 0;
    Clock::time_point nextSettingsRefresh{};

    void captureSettings() {
        if (bindings)
            bindings->capture(settings, bridge->console(), bridge->midi());
    }

    void refreshDocument() {
        using namespace session_json;
        if (page == SettingsPage::Midi) {
            captureSettings();
            settingsDocument = Json{{"profile", encodeProfile(settings.profile)},
                                    {"mapping", encodeOrganMapping(settings.mapping)}}.dump(2);
        } else if (page == SettingsPage::Registrations && bridge->loaded()) {
            captureSettings();
            settingsDocument = Json{{"console", encodeConsoleOptions(settings.console)},
                                    {"registrations", encodeRegistrations(settings.registrations)}}
                                    .dump(2);
        } else if (page == SettingsPage::Audio) {
            settingsDocument = bridge->loaded()
                ? Json::parse(settings.acoustics.room.empty() ? authored.room : settings.acoustics.room).dump(2)
                : std::string{};
        } else if (page == SettingsPage::Organ && bridge->loaded()) {
            settingsDocument = Json::parse(settings.acoustics.zones.empty() ? authored.zones
                                                                           : settings.acoustics.zones).dump(2);
        } else {
            settingsDocument.clear();
        }
        ++documentRevision;
        nextSettingsRefresh = {};
    }

    void configureMidi(VpoSettings next) {
        if (bindings) {
            auto &midi = bridge->midi();
            bindings->detach(midi);
            bindings = std::make_unique<SessionBindings>(next, bridge->console(), midi, backend);
        }
        settings = std::move(next);
        settingsStatus = bindings && !bindings->warnings().empty()
                             ? bindings->warnings().front() : "MIDI configuration applied";
        save();
        refreshDocument();
    }

    bool midiCommand(const UiCommand &command) {
        using namespace session_json;
        if (const auto *edit = std::get_if<ApplyMidiSettings>(&command)) {
            const auto json = Json::parse(edit->document);
            auto next = settings;
            next.profile = decodeProfile(json.at("profile"));
            next.mapping = decodeOrganMapping(json.at("mapping"));
            configureMidi(std::move(next));
        } else if (const auto *ports = std::get_if<SelectMidiPorts>(&command)) {
            captureSettings();
            auto next = settings;
            next.midiInput = ports->input;
            auto &port = next.profile.ports["default"];
            port.input = ports->input;
            port.output = ports->output;
            configureMidi(std::move(next));
        } else if (const auto *file = std::get_if<MidiFile>(&command)) {
            if (file->save) {
                SessionSerializer::saveProfile(file->path, settings.profile);
                settingsStatus = "Profile exported";
            } else {
                captureSettings();
                auto next = settings;
                next.profile = SessionSerializer::loadProfile(file->path);
                next.mapping.keyboards.clear();
                if (bridge->loaded())
                    assignProfileKeyboards(next, bridge->console().definition());
                configureMidi(std::move(next));
            }
        } else if (const auto *request = std::get_if<MidiLearnRequest>(&command)) {
            if (!bridge->loaded() || !bridge->midi().learn().arm(*request))
                throw std::invalid_argument("Select a compatible MIDI Learn target and mode");
            consoleLearn = false;
            midiNotice.clear();
            settingsStatus = "Move the hardware control or press a key";
        } else if (const auto *learn = std::get_if<ConsoleMidiLearn>(&command)) {
            if (!bridge->loaded() || !bridge->midi().learn().arm(learn->request))
                throw std::invalid_argument("MIDI Learn is not available for " + learn->label);
            consoleLearn = true;
            midiNotice = "MIDI Learn: " + learn->label + ": move a hardware control or press a key";
            settingsStatus = midiNotice;
        } else if (const auto *unlearn = std::get_if<ConsoleMidiUnlearn>(&command)) {
            if (!bridge->loaded())
                return true;
            auto &learn = bridge->midi().learn();
            std::vector<MidiRouter::BindingId> removed;
            for (const auto &[id, binding] : learn.assignments())
                if (binding.target == unlearn->target)
                    removed.push_back(id);
            for (const auto id : removed)
                learn.remove(id);
            midiNotice = removed.empty() ? unlearn->label + " has no learned MIDI assignment"
                                         : "MIDI assignment removed from " + unlearn->label;
            settingsStatus = midiNotice;
            save();
            refreshDocument();
        } else if (const auto *decision = std::get_if<MidiLearnDecision>(&command)) {
            if (!bridge->loaded())
                return true;
            auto &learn = bridge->midi().learn();
            if (*decision == MidiLearnDecision::Cancel) {
                learn.cancel();
                if (consoleLearn)
                    midiNotice = "MIDI Learn cancelled";
                consoleLearn = false;
                settingsStatus = "MIDI Learn cancelled";
            } else if (learn.resolve(*decision)) {
                settingsStatus = "MIDI binding saved";
                save();
                refreshDocument();
            }
        } else if (const auto *removal = std::get_if<RemoveLearnedBinding>(&command)) {
            captureSettings();
            auto next = settings;
            auto &learned = next.mapping.learned;
            if (removal->index >= learned.size())
                throw std::invalid_argument("Select a learned MIDI assignment");
            learned.erase(learned.begin() + static_cast<std::ptrdiff_t>(removal->index));
            configureMidi(std::move(next));
            settingsStatus = "MIDI assignment removed";
        } else if (const auto *monitor = std::get_if<MonitorCommand>(&command)) {
            if (bridge->loaded()) {
                if (monitor->synchronize)
                    bridge->midi().feedback().synchronize();
                else
                    bridge->midi().monitor().clear();
            }
        } else {
            return false;
        }
        nextSettingsRefresh = {};
        return true;
    }

    // Assigns the input captured by a console MIDI Learn, replacing conflicting assignments.
    void finishConsoleLearn() {
        if (!consoleLearn)
            return;
        if (!bridge->loaded() || !bridge->midi().learn().request()) {
            consoleLearn = false; // Cancelled by a reload or by the MIDI page.
            changed = true;
            return;
        }
        auto &learn = bridge->midi().learn();
        if (!learn.proposal())
            return;
        const auto replaced = learn.proposal()->conflicts.size();
        consoleLearn = false;
        changed = true;
        nextSettingsRefresh = {};
        const auto id = learn.resolve(MidiLearnDecision::Replace);
        if (!id) {
            midiNotice = "MIDI Learn failed: the captured input cannot drive this control";
            return;
        }
        midiNotice = "MIDI assigned: " + describeMidiInput(learn.assignments().at(*id).input);
        if (replaced)
            midiNotice += " (replaced " + std::to_string(replaced) + " assignment" +
                          (replaced > 1 ? "s)" : ")");
        settingsStatus = midiNotice;
        save();
        refreshDocument();
    }

    void configureOrgan(VpoSettings next) {
        if (!bridge->loaded() || loading)
            throw std::runtime_error("Wait until an organ is loaded");
        auto prepared = bridge->prepare(settings.organ, next.tuning, next.acoustics);
        bridge->install(std::move(prepared), {}, next.console, false);
        bindings.reset();
        settings = std::move(next);
        auto &console = bridge->console();
        console.restoreRegistration(settings.registrations);
        bindings = std::make_unique<SessionBindings>(settings, console, bridge->midi(), backend);
        layout = buildLayoutModel(console.definition(), bridge->organName(), settings.organ);
        changed = true;
        save();
        refreshDocument();
    }

    bool organCommand(const UiCommand &command) {
        using namespace session_json;
        const auto *edit = std::get_if<ApplyOrganSettings>(&command);
        if (!edit)
            return false;
        captureSettings();
        const auto json = Json::parse(edit->document);
        auto next = settings;
        next.tuning = VpoTuning{require(json, "a4_hz", [](const Json &value) {
                                    return real(value, 392., 470.);
                                }), edit->temperament};
        next.console.transpose = require(json, "transpose", [](const Json &value) {
            return integer(value, -24, 24);
        });
        if (json.contains("zones")) {
            array(json.at("zones"));
            const auto zones = json.at("zones").dump();
            next.acoustics.zones = zones == authored.zones ? std::string{} : zones;
        }
        configureOrgan(std::move(next));
        settingsStatus = "Organ settings applied";
        return true;
    }

    bool registrationCommand(const UiCommand &command) {
        using namespace session_json;
        if (const auto *edit = std::get_if<ApplyRegistrations>(&command)) {
            const auto json = Json::parse(edit->document);
            auto options = decodeConsoleOptions(json.at("console"));
            auto registration = decodeRegistrations(json.at("registrations"));
            captureSettings();
            auto next = settings;
            next.registrations = std::move(registration);
            next.console = std::move(options);
            configureOrgan(std::move(next));
            settingsStatus = "Registration and piston configuration applied";
        } else if (const auto *file = std::get_if<RegistrationFile>(&command)) {
            if (!bridge->loaded())
                throw std::runtime_error("Load an organ before using registration files");
            captureSettings();
            if (file->save) {
                SessionSerializer::saveRegistrations(file->path, settings.registrations);
                settingsStatus = "Registrations exported";
            } else {
                auto registration = SessionSerializer::loadRegistrations(file->path);
                auto options = settings.console;
                options.bankCount = registration.memory.bankCount();
                auto next = settings;
                next.registrations = std::move(registration);
                next.console = std::move(options);
                configureOrgan(std::move(next));
                settingsStatus = "Registrations imported";
            }
        } else {
            return false;
        }
        nextSettingsRefresh = {};
        return true;
    }

    // Phase one runs on the control thread and starts compiling the organ for the new
    // stream format on a loader thread. The current stream and MIDI keep running.
    void configureAudio(VpoSettings next) {
        if (loading || audioChange)
            throw std::runtime_error("Wait until the organ has finished loading");
        if (owner.options_.liveAudio && !audio)
            audio = std::make_unique<VpoAudioHost>();
        const auto resolved = resolveAudioSettings(next.audio, audio ? audio->devices()
                                                                     : std::vector<VpoAudioDevice>{});
        if (resolved.fallback)
            throw std::runtime_error("Selected audio output is unavailable or has too few channels");
        auto replacement = std::make_unique<VpoEngineBridge>(backend, resolved.format);
        replacement->setRecorder(&recorder);
        replacement->setGainDb(next.gainDb);
        if (next.wetDb)
            replacement->setWetDb(*next.wetDb);
        AudioChange change{std::move(replacement), std::move(next), resolved.selection, {}};
        if (bridge->loaded()) {
            const VpoEngineBridge &source = *change.replacement;
            change.prepared = std::async(
                std::launch::async, [&source, path = settings.organ, tuning = change.settings.tuning,
                                     acoustics = change.settings.acoustics] {
                    return source.prepare(path, tuning, acoustics);
                });
        }
        audioChange = std::move(change);
        settingsStatus = "Applying audio settings...";
        changed = true;
        finishAudioChange();
    }

    // Phase two: install the prepared organ, restart the stream and swap the bridges.
    void finishAudioChange() {
        if (!audioChange || (audioChange->prepared.valid() &&
                             audioChange->prepared.wait_for(0s) != std::future_status::ready))
            return;
        auto change = std::move(*audioChange);
        audioChange.reset();
        changed = true;
        nextSettingsRefresh = {};
        try {
            applyAudioChange(change);
            settingsStatus = appliedStatus();
        } catch (const std::exception &failure) {
            error = describe(failure);
            settingsStatus = error;
        }
        if (queuedLoad) {
            const auto path = *queuedLoad;
            queuedLoad.reset();
            beginLoad(path);
        }
    }

    void applyAudioChange(AudioChange &change) {
        auto &next = change.settings;
        auto &replacement = change.replacement;
        // Registrations and mappings may have changed while the organ was compiling.
        captureSettings();
        next.registrations = settings.registrations;
        next.mapping = settings.mapping;
        next.console = settings.console;
        std::unique_ptr<SessionBindings> nextBindings;
        if (change.prepared.valid()) {
            replacement->install(change.prepared.get(), {}, next.console, false);
            auto &console = replacement->console();
            console.restoreRegistration(next.registrations);
            nextBindings = std::make_unique<SessionBindings>(next, console, replacement->midi(),
                                                             backend);
        }
        if (audio) {
            // A recording keeps one sample rate: end it with the stream it belongs to.
            recorder.finishNow();
            audio->stop();
            try {
                audio->start(*replacement, change.selection);
            } catch (...) {
                try {
                    audio->start(*bridge, audioSelection);
                } catch (const std::exception &failure) {
                    audioStatus = "Cannot restart previous stream: " + describe(failure);
                    audioRunning = false;
                    changed = true;
                }
                throw;
            }
        }
        bindings = std::move(nextBindings);
        bridge = std::move(replacement);
        settings = std::move(next);
        audioSelection = change.selection;
        audioRunning = audio && audio->active();
        audioStatus = audioRunning ? "Audio " + std::to_string(bridge->format().sampleRate) + " Hz"
                                   : "Audio off";
        if (bridge->loaded())
            layout = buildLayoutModel(bridge->console().definition(), bridge->organName(),
                                      settings.organ);
        changed = true;
        save();
        refreshDocument();
    }

    // The window may be modal: MIDI polling pauses until the driver returns, and the stream
    // is closed meanwhile. Reopening PortAudio picks up channels enabled in the window.
    void showAudioControlPanel(const ShowAudioControlPanel &request) {
        if (loading || audioChange)
            throw std::runtime_error("Wait until the organ has finished loading");
        if (!audio)
            throw std::runtime_error("Live audio is not available");
        recorder.finishNow();
        audio->stop();
        audioRunning = false;
        changed = true;
        std::string failure;
        try {
            audio->showControlPanel(request.device, request.window);
        } catch (const std::exception &error) {
            failure = describe(error);
        }
        try {
            audio.reset();
            audio = std::make_unique<VpoAudioHost>();
            const auto resolved = resolveAudioSettings(settings.audio, audio->devices());
            if (resolved.fallback)
                throw std::runtime_error("Saved audio output is no longer available");
            audio->start(*bridge, resolved.selection);
            audioSelection = resolved.selection;
            audioRunning = audio->active();
            audioStatus = audioRunning ? "Audio " + std::to_string(bridge->format().sampleRate) +
                                             " Hz"
                                       : "Audio off";
        } catch (const std::exception &error) {
            audioStatus = "Audio unavailable: " + describe(error);
            if (failure.empty())
                failure = "Cannot restart the audio stream: " + describe(error);
        }
        nextSettingsRefresh = {};
        settingsStatus = failure.empty() ? "Driver settings closed" : failure;
    }

    std::string appliedStatus() {
        const bool refused = std::exchange(keepAwakeRefused, false);
        return refused ? SleepInhibitor::deniedMessage : "Audio settings applied";
    }

    bool audioCommand(const UiCommand &command) {
        using namespace session_json;
        if (const auto *panel = std::get_if<ShowAudioControlPanel>(&command)) {
            showAudioControlPanel(*panel);
            return true;
        }
        const auto *edit = std::get_if<ApplyAudioSettings>(&command);
        if (!edit)
            return false;
        const auto json = Json::parse(edit->document);
        auto next = settings;
        next.audio = decodeAudio(json.at("stream"));
        if (!json.at("stream").contains("render_threads")) // Session-file option only.
            next.audio.format.renderThreads = settings.audio.format.renderThreads;
        next.audio.driver = edit->driver;
        next.audio.device = edit->device;
        const auto level = [](const Json &value) { return real(value, -80., 24.); };
        next.gainDb = require(json, "gain_db", level);
        next.wetDb = optional(json, "wet_db", level);
        if (json.contains("keep_awake"))
            next.keepAwake = boolean(json.at("keep_awake"));
        keepAwakeRefused = next.keepAwake && !SleepInhibitor::permitted();
        if (keepAwakeRefused)
            next.keepAwake = false;
        if (bridge->loaded() && json.contains("room")) {
            object(json.at("room"));
            const auto room = json.at("room").dump();
            next.acoustics.room = room == authored.room ? std::string{} : room;
        }
        const auto &current = settings.audio;
        const auto &format = next.audio.format;
        const auto &live = bridge->format();
        const bool sameStream = current.device == next.audio.device &&
                                current.driver == next.audio.driver &&
                                live.sampleRate == format.sampleRate &&
                                live.bufferFrames == format.bufferFrames &&
                                live.left == format.left && live.right == format.right &&
                                live.renderThreads == format.renderThreads;
        if (sameStream && (audioRunning || !owner.options_.liveAudio) &&
            next.acoustics.room == settings.acoustics.room && (next.wetDb || !settings.wetDb)) {
            bridge->setGainDb(next.gainDb);
            if (next.wetDb)
                bridge->setWetDb(*next.wetDb);
            settings.audio = std::move(next.audio);
            settings.gainDb = next.gainDb;
            settings.wetDb = next.wetDb;
            settings.keepAwake = next.keepAwake;
            save();
            refreshDocument(); // Also returns a refused list to "Allow sleep".
            settingsStatus = appliedStatus();
        } else {
            configureAudio(std::move(next));
        }
        return true;
    }

    void publishSettings(Clock::time_point now) {
        if (page == SettingsPage::Console || now < nextSettingsRefresh)
            return;
        nextSettingsRefresh = now + 250ms;
        auto snapshot = std::make_shared<SettingsSnapshot>();
        snapshot->page = page;
        snapshot->document = settingsDocument;
        snapshot->documentRevision = documentRevision;
        snapshot->status = saveFailed || settingsStatus.empty() ? notice : settingsStatus;
        snapshot->loaded = bridge->loaded();
        if (page == SettingsPage::Midi) {
            snapshot->inputs = backend.endpoints();
            snapshot->outputs = backend.outputEndpoints();
            snapshot->midiInput = settings.midiInput;
            const auto port = settings.profile.ports.find("default");
            if (port != settings.profile.ports.end())
                snapshot->midiOutput = port->second.output;
            if (bridge->loaded()) {
                const auto &definition = bridge->console().definition();
                const auto add = [&](std::string label, MidiControlKind kind, std::string id) {
                    snapshot->targets.push_back({std::move(label), {kind, std::move(id)}});
                };
                for (const auto &manual : definition.manuals)
                    add("Keyboard: " + divisionLabel(manual.division.name),
                        manual.pedalboard ? MidiControlKind::Pedalboard : MidiControlKind::Manual,
                        manual.division.name);
                for (const auto &stop : definition.stops)
                    add("Stop: " + stop.name + " (" + divisionLabel(stop.divisionId) + ")",
                        MidiControlKind::Stop, stop.id);
                for (const auto &coupler : definition.couplers)
                    add(couplerLabel(coupler.playedDivisionId, coupler.soundingDivisionId,
                                     coupler.semitones), MidiControlKind::Coupler, coupler.id);
                for (const auto &tremulant : definition.tremulants)
                    add("Tremulant: " + divisionLabel(tremulant.divisionId),
                        MidiControlKind::Tremulant, tremulant.id);
                for (const auto &expression : definition.expressionPedals)
                    add("Expression: " + divisionLabel(expression.divisionId),
                        MidiControlKind::Expression, expression.id);
                for (const auto &piston : definition.pistons)
                    add(piston.id, MidiControlKind::Piston, piston.id);
                for (const auto &piston : definition.reversiblePistons)
                    add(piston.id, MidiControlKind::ReversiblePiston, piston.id);
                add("Crescendo", MidiControlKind::Crescendo, definition.crescendo.id);
                add("Next registration", MidiControlKind::NextRegistration, "");
                add("Previous registration", MidiControlKind::PreviousRegistration, "");
                add("Set combination", MidiControlKind::CombinationSet, "");
                add("Combination bank", MidiControlKind::CombinationBank, "");
                add("General cancel", MidiControlKind::GeneralCancel, "");
                auto &midi = bridge->midi();
                if (bindings) {
                    VpoSettings current = settings;
                    bindings->capture(current, bridge->console(), midi);
                    const auto &learned = current.mapping.learned;
                    for (std::size_t i = 0; i < learned.size(); ++i) {
                        const auto target = std::find_if(
                            snapshot->targets.begin(), snapshot->targets.end(),
                            [&](const auto &entry) { return entry.second == learned[i].target; });
                        auto line = (target != snapshot->targets.end() ? target->first
                                                                       : learned[i].target.id) +
                                    ": " + describeMidiInput(learned[i].input);
                        for (std::size_t j = 0; j < learned.size(); ++j)
                            if (j != i && midiInputsOverlap(learned[i].input, learned[j].input)) {
                                line += "  [conflict]";
                                break;
                            }
                        snapshot->learned.push_back(std::move(line));
                    }
                }
                for (const auto &entry : midi.monitor().history())
                    snapshot->monitor.push_back(formatMidiMonitorEntry(entry));
                snapshot->learnArmed = midi.learn().armed();
                if (const auto &proposal = midi.learn().proposal()) {
                    snapshot->learnReady = true;
                    snapshot->conflicts = proposal->conflicts;
                    snapshot->status = "Captured MIDI input. Conflicting bindings: " +
                                       std::to_string(proposal->conflicts.size());
                }
            }
        }
        if (page == SettingsPage::Registrations && bridge->loaded()) {
            const auto &console = bridge->console();
            snapshot->bank = console.state().combinations.activeBank();
            snapshot->banks = console.state().combinations.bankCount();
            snapshot->canNavigate = console.canNavigate();
            snapshot->crescendoLevels = console.definition().crescendo.steps.size();
            for (const auto &piston : console.definition().pistons)
                snapshot->pistons.push_back(piston.id);
            for (const auto &piston : console.definition().reversiblePistons)
                snapshot->reversibles.push_back(piston.id);
        }
        if (page == SettingsPage::Performance) {
            snapshot->audioRunning = audioRunning;
            snapshot->playback = bridge->playbackStats();
            if (bridge->loaded())
                snapshot->midiInputLosses = bridge->midi().inputLosses();
            if (audio)
                snapshot->performance = audio->performance();
            snapshot->memoryMb = processMemoryMb();
        }
        if (page == SettingsPage::Organ && bridge->loaded()) {
            if (loading)
                snapshot->status = status();
            snapshot->organPath = settings.organ;
            snapshot->organInfo = bridge->organName() + " | " +
                                 std::to_string(layout->divisions.size()) + " divisions | " +
                                 std::to_string(layout->stops.size()) + " stops";
            snapshot->temperament = settings.tuning ? settings.tuning->temperament : 0;
            snapshot->a4 = settings.tuning ? settings.tuning->a4 : 440.;
            snapshot->transpose = settings.console.transpose;
        }
        if (page == SettingsPage::Audio) {
            snapshot->audioFormat = settings.audio.format;
            snapshot->gainDb = settings.gainDb;
            snapshot->wetDb = settings.wetDb;
            snapshot->keepAwake = settings.keepAwake;
            snapshot->driver = settings.audio.driver;
            snapshot->device = settings.audio.device;
            if (audio) {
                try {
                    snapshot->devices = audio->devices();
                } catch (const std::exception &failure) {
                    snapshot->status = "Cannot enumerate audio devices: " + describe(failure);
                }
            }
        }
        std::lock_guard<std::mutex> lock(owner.snapshotMutex_);
        owner.settingsSnapshot_ = std::move(snapshot);
    }

    void start() {
        const auto &session = owner.options_.sessionPath;
        if (!session.empty()) {
            autosave = std::make_unique<SessionAutosave>(session);
            try {
                if (std::filesystem::exists(session))
                    settings = SessionSerializer::loadSession(session);
            } catch (const std::exception &failure) {
                error = "Cannot restore the last session: " + describe(failure);
            }
        }
        if (settings.keepAwake && !SleepInhibitor::permitted()) {
            settings.keepAwake = false;
            notice = SleepInhibitor::deniedMessage;
        }
        startAudio();
        auto organ = owner.options_.organ;
        if (!organ && !settings.organ.empty()) {
            if (std::filesystem::is_regular_file(settings.organ))
                organ = settings.organ;
            else
                error = "Saved organ unavailable: " + settings.organ.u8string();
        }
        if (organ)
            beginLoad(*organ);
    }

    void startAudio() {
        VpoAudioSelection selection;
        VpoAudioFormat format = settings.audio.format;
        if (owner.options_.liveAudio) {
            try {
                audio = std::make_unique<VpoAudioHost>();
                auto resolved = resolveAudioSettings(settings.audio, audio->devices());
                if (resolved.fallback) {
                    notice = "Saved audio output unavailable: using the system output";
                    if (const auto rate = audio->defaultRate();
                        organ::OutputRateConverter::supported(rate))
                        resolved.format.sampleRate = rate;
                }
                format = resolved.format;
                selection = resolved.selection;
            } catch (const std::exception &failure) {
                audioStatus = "Audio unavailable: " + describe(failure);
            }
        }
        try {
            bridge = std::make_unique<VpoEngineBridge>(backend, format);
        } catch (const std::exception &) {
            bridge = std::make_unique<VpoEngineBridge>(backend, VpoAudioFormat{});
            selection = {};
        }
        bridge->setRecorder(&recorder);
        try {
            bridge->setGainDb(settings.gainDb);
            if (settings.wetDb)
                bridge->setWetDb(*settings.wetDb);
        } catch (const std::exception &failure) {
            notice = "Saved levels ignored: " + describe(failure);
        }
        if (audio) {
            try {
                audio->start(*bridge, selection);
                audioStatus = "Audio " + std::to_string(bridge->format().sampleRate / 1000) + "." +
                              std::to_string(bridge->format().sampleRate % 1000 / 100) + " kHz";
            } catch (const std::exception &failure) {
                audioStatus = "Audio unavailable: " + describe(failure);
            }
        } else if (audioStatus.empty()) {
            audioStatus = "Audio off";
        }
        audioSelection = selection;
        audioRunning = audio && audio->active();
    }

    void beginLoad(const std::filesystem::path &requested) {
        const auto path = std::filesystem::absolute(requested).lexically_normal();
        if (loading || audioChange) {
            queuedLoad = path;
            return;
        }
        const bool sameOrgan = sameFile(path, settings.organ);
        const auto tuning = sameOrgan ? settings.tuning : std::nullopt;
        const auto acoustics = sameOrgan ? settings.acoustics : organ::AcousticOverrides{};
        const VpoEngineBridge &source = *bridge;
        loading = Loading{path, sameOrgan,
                          std::async(std::launch::async, [&source, path, tuning, acoustics] {
                              return source.prepare(path, tuning, acoustics);
                          })};
        error.clear();
        changed = true;
    }

    void finishLoad() {
        if (!loading || loading->prepared.wait_for(0s) != std::future_status::ready)
            return;
        auto current = std::move(*loading);
        loading.reset();
        changed = true;
        if (queuedLoad) {
            // A newer request supersedes this organ.
            try {
                (void)current.prepared.get();
            } catch (const std::exception &) {
            }
            const auto next = *queuedLoad;
            queuedLoad.reset();
            beginLoad(next);
            return;
        }
        try {
            install(current.prepared.get(), current.path, current.sameOrgan);
        } catch (const std::exception &failure) {
            // The current organ, if any, keeps playing.
            error = "Cannot load " + current.path.filename().u8string() + ": " + describe(failure);
            settingsStatus = error;
            nextSettingsRefresh = {};
        }
    }

    void install(VpoEngineBridge::PreparedOrgan prepared, const std::filesystem::path &path,
                 bool sameOrgan) {
        auto next = settings;
        if (!sameOrgan) {
            next.mapping = {};
            next.console = {};
            next.registrations = {};
            next.tuning.reset();
            next.acoustics = {};
        }
        next.organ = path;
        const auto documentAcoustics = organ::authoredAcoustics(path);
        try {
            bridge->install(std::move(prepared), {}, next.console, false);
        } catch (const std::invalid_argument &failure) {
            notice = "Console settings could not be applied: " + describe(failure);
            ConsoleOptions defaults;
            defaults.bankCount = next.console.bankCount;
            defaults.pistonCount = next.console.pistonCount;
            defaults.divisionPistonCount = next.console.divisionPistonCount;
            defaults.transpose = next.console.transpose;
            next.console = std::move(defaults);
            bridge->install(bridge->prepare(path, next.tuning, next.acoustics), {}, next.console, false);
        }
        // The bindings only record IDs: replace them once the new console is installed.
        bindings.reset();
        settings = std::move(next);
        authored = documentAcoustics;
        auto &console = bridge->console();
        console.restoreRegistration(settings.registrations);
        if (!sameOrgan && !settings.profile.keyboards.empty())
            assignProfileKeyboards(settings, console.definition());
        if (console.definition().crescendo.steps.empty())
            console.apply(ConfigureCrescendo{defaultCrescendo(console.definition())});
        bindings = std::make_unique<SessionBindings>(settings, console, bridge->midi(), backend);
        if (!bindings->warnings().empty())
            notice = bindings->warnings().front();

        tremulantDepths.clear();
        for (const auto &[id, setting] : console.state().registration.tremulants)
            tremulantDepths[id] = setting.depth > 0 ? setting.depth : 0.1;
        layout = buildLayoutModel(console.definition(), bridge->organName(), path);
        midiNotice.clear();
        save();
        refreshDocument();
    }

    void execute(const UiCommand &command) {
        if (const auto *load = std::get_if<LoadOrgan>(&command)) {
            beginLoad(load->path);
            return;
        }
        if (const auto *view = std::get_if<ViewSettings>(&command)) {
            if (page == SettingsPage::Midi && view->page != page && bridge->loaded())
                bridge->midi().learn().cancel();
            page = view->page;
            settingsStatus.clear();
            refreshDocument();
            return;
        }
        if (midiCommand(command) || registrationCommand(command) || audioCommand(command) ||
            organCommand(command)) {
            error.clear();
            changed = true;
            return;
        }
        if (std::holds_alternative<ToggleRecording>(command)) {
            toggleRecording();
            return;
        }
        if (const auto *option = std::get_if<SetRecordOnFirstNote>(&command)) {
            settings.recordOnFirstNote = option->enabled;
            changed = true;
            save();
            return;
        }
        if (!bridge->loaded())
            return;
        if (std::holds_alternative<Panic>(command)) {
            bridge->panic();
            return;
        }
        if (const auto *level = std::get_if<SetLevel>(&command)) {
            // The periodic session save records the new level.
            const double db = std::clamp(level->db, -80., 24.);
            if (level->kind == SetLevel::Kind::Gain) {
                bridge->setGainDb(db);
                settings.gainDb = db;
            } else {
                bridge->setWetDb(db);
                settings.wetDb = db;
            }
            changed = true;
            return;
        }
        auto &console = bridge->console();
        if (const auto *tremulant = std::get_if<SetTremulantEnabled>(&command)) {
            const auto &values = console.state().registration.tremulants;
            const auto found = values.find(tremulant->id);
            if (found == values.end())
                return;
            auto setting = found->second;
            if (setting.depth > 0)
                tremulantDepths[tremulant->id] = setting.depth;
            setting.depth = tremulant->enabled ? tremulantDepths[tremulant->id] : 0.;
            console.apply(SetTremulant{tremulant->id, setting});
            return;
        }
        const auto &consoleCommand = std::get<ConsoleCommand>(command);
        const bool applied = console.apply(consoleCommand);
        if (std::holds_alternative<ProgramCrescendoLevel>(consoleCommand)) {
            // The registration editor shows the crescendo: keep it in step.
            settingsStatus = applied ? "Crescendo updated" : "Select a crescendo level";
            refreshDocument();
        }
    }

    void toggleRecording() {
        changed = true;
        if (recorder.active()) {
            recorder.stop();
            return;
        }
        if (!bridge->loaded())
            throw std::runtime_error("Load an organ before recording");
        if (!audioRunning)
            throw std::runtime_error("Cannot record: the audio stream is not running");
        const auto folder = settings.recordingFolder.empty() ? defaultRecordingFolder()
                                                             : settings.recordingFolder;
        const auto file = folder / std::filesystem::u8path(
                                       recordingFileName(bridge->organName(), std::time(nullptr)));
        recorder.start(file, bridge->format().sampleRate, settings.recordOnFirstNote);
        recordingNotice.clear();
        error.clear();
    }

    // Closes a finished recording and refreshes the console once per recorded second.
    void updateRecording() {
        if (recorder.update()) {
            const auto status = recorder.status();
            recordingNotice = status.error.empty()
                                  ? "Saved " + status.path.u8string()
                                  : status.error;
            if (status.error.empty() && status.clipped)
                recordingNotice += " (clipped: lower the volume)";
            if (status.dropped)
                recordingNotice += " (" + std::to_string(status.dropped) + " frames lost)";
            shownRecordingSecond = -1;
            shownRecordingPhase = RecordingStatus::Phase::Idle;
            changed = true;
            return;
        }
        if (!recorder.active())
            return;
        const auto status = recorder.status();
        const auto second = static_cast<int>(status.seconds);
        if (second != shownRecordingSecond || status.phase != shownRecordingPhase) {
            shownRecordingSecond = second;
            shownRecordingPhase = status.phase;
            changed = true;
        }
    }

    std::string recordingText() const {
        if (!recorder.active())
            return recordingNotice;
        const auto status = recorder.status();
        const auto seconds = static_cast<long>(status.seconds);
        char clock[32];
        std::snprintf(clock, sizeof(clock), "%ld:%02ld", seconds / 60, seconds % 60);
        switch (status.phase) {
        case RecordingStatus::Phase::Waiting:
            return "Recording armed: waiting for the first note";
        case RecordingStatus::Phase::Finishing:
            return std::string("Recording ") + clock + ", ending after the reverberation";
        default:
            return std::string("Recording ") + clock +
                   (status.clipped ? " (clipping: lower the volume)" : "");
        }
    }

    void save() {
        if (!autosave)
            return;
        try {
            captureSettings();
            autosave->saveIfChanged(settings);
            saveFailed = false;
        } catch (const std::exception &failure) {
            if (!saveFailed)
                notice = "Cannot save the session: " + describe(failure);
            saveFailed = true;
            changed = true;
        }
    }

    std::string status() const {
        std::string text;
        if (loading)
            text = "Loading " + loading->path.filename().u8string() + "...";
        else if (layout)
            text = std::to_string(layout->stops.size()) + " stops, " +
                   std::to_string(layout->divisions.size()) + " divisions";
        else
            text = "No organ loaded";
        if (!audioStatus.empty())
            text += "  |  " + audioStatus;
        if (!notice.empty())
            text += "  |  " + notice;
        if (!midiNotice.empty())
            text += "  |  " + midiNotice;
        if (const auto recording = recordingText(); !recording.empty())
            text = recording + "  |  " + text;
        return text;
    }

    void publish(Clock::time_point now) {
        const auto revision = bridge->revision();
        if (!changed && revision == publishedBridgeRevision)
            return;
        // The view refreshes at the display rate: coalesce bursts of MIDI changes.
        if (!changed && now - lastPublish < 8ms)
            return;
        auto snapshot = std::make_shared<ConsoleSnapshot>();
        snapshot->revision = owner.revision_.load(std::memory_order_relaxed) + 1;
        if (bridge->loaded() && layout) {
            snapshot->layout = layout;
            captureConsoleState(bridge->console(), *snapshot);
            auto &midi = bridge->midi();
            for (const auto &[id, binding] : midi.learn().assignments())
                if (midi.router().hasBinding(id))
                    snapshot->learnedTargets.push_back(binding.target);
            if (consoleLearn && midi.learn().request())
                snapshot->learnTarget = midi.learn().request()->target;
        }
        snapshot->gainDb = settings.gainDb;
        snapshot->wetDb = settings.wetDb ? *settings.wetDb : bridge->defaultWetDb();
        snapshot->recordOnFirstNote = settings.recordOnFirstNote;
        if (recorder.active()) {
            const auto status = recorder.status();
            snapshot->recordingSeconds = status.seconds;
            snapshot->recording = status.phase == RecordingStatus::Phase::Waiting
                                      ? ConsoleSnapshot::Recording::Waiting
                                  : status.phase == RecordingStatus::Phase::Finishing
                                      ? ConsoleSnapshot::Recording::Finishing
                                      : ConsoleSnapshot::Recording::Recording;
        }
        snapshot->loading = loading.has_value();
        snapshot->audioRunning = audioRunning;
        snapshot->status = status();
        snapshot->error = error;
        {
            std::lock_guard<std::mutex> lock(owner.snapshotMutex_);
            owner.snapshot_ = std::move(snapshot);
        }
        owner.revision_.fetch_add(1, std::memory_order_release);
        publishedBridgeRevision = revision;
        lastPublish = now;
        changed = false;
    }

    void stop() {
        recorder.finishNow();
        if (audio)
            audio->stop();
        save();
        // The loader thread reads the bridge: finish it before the bridge is destroyed.
        if (loading)
            loading->prepared.wait();
        if (audioChange && audioChange->prepared.valid())
            audioChange->prepared.wait();
    }
};

ConsoleController::ConsoleController(std::unique_ptr<MidiBackend> backend,
                                     ControllerOptions options)
    : backend_(std::move(backend)), options_(std::move(options)),
      snapshot_(std::make_shared<ConsoleSnapshot>()) {
    if (!backend_)
        throw std::invalid_argument("A MIDI backend is required");
    thread_ = std::thread([this] { run(); });
}

ConsoleController::~ConsoleController() {
    {
        std::lock_guard<std::mutex> lock(commandMutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void ConsoleController::post(UiCommand command) {
    {
        std::lock_guard<std::mutex> lock(commandMutex_);
        commands_.push_back(std::move(command));
    }
    wake_.notify_one();
}

std::shared_ptr<const ConsoleSnapshot> ConsoleController::snapshot() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return snapshot_;
}

std::shared_ptr<const SettingsSnapshot> ConsoleController::settingsSnapshot() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return settingsSnapshot_;
}

void ConsoleController::run() {
    const ScopedTimerResolution timerResolution;
    Runtime runtime(*this);
    try {
        runtime.start();
    } catch (const std::exception &failure) {
        runtime.error = describe(failure);
    }
    if (!runtime.bridge) {
        runtime.publishedBridgeRevision = 0;
        auto snapshot = std::make_shared<ConsoleSnapshot>();
        snapshot->revision = 1;
        snapshot->status = runtime.audioStatus;
        snapshot->error = runtime.error.empty() ? "The engine could not start" : runtime.error;
        {
            std::lock_guard<std::mutex> lock(snapshotMutex_);
            snapshot_ = std::move(snapshot);
        }
        revision_.store(1, std::memory_order_release);
        std::unique_lock<std::mutex> lock(commandMutex_);
        wake_.wait(lock, [this] { return stopping_; });
        return;
    }

    auto nextSave = Clock::now() + 1s;
    auto nextAudioCheck = Clock::now();
    std::deque<UiCommand> pending;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(commandMutex_);
            // MIDI input is polled every millisecond, like the command-line player.
            wake_.wait_for(lock, 1ms, [this] { return stopping_ || !commands_.empty(); });
            if (stopping_ && commands_.empty())
                break;
            pending.swap(commands_);
        }
        for (const auto &command : pending) {
            try {
                runtime.execute(command);
            } catch (const std::exception &failure) {
                runtime.error = describe(failure);
                runtime.settingsStatus = runtime.error;
                runtime.nextSettingsRefresh = {};
                runtime.changed = true;
            }
        }
        pending.clear();
        try {
            runtime.finishLoad();
            runtime.finishAudioChange();
            runtime.bridge->poll();
            runtime.finishConsoleLearn();
            runtime.updateRecording();
        } catch (const std::exception &failure) {
            runtime.error = describe(failure);
            runtime.changed = true;
        }
        const auto now = Clock::now();
        if (now >= nextAudioCheck) {
            bool running = false;
            try {
                running = runtime.audio && runtime.audio->active();
            } catch (const std::exception &failure) {
                runtime.audioStatus = "Audio stream error: " + describe(failure);
                runtime.audio->stop();
                runtime.changed = true;
            }
            if (running != runtime.audioRunning) {
                runtime.audioRunning = running;
                if (!running && runtime.audio)
                    runtime.audioStatus = "Audio stream stopped";
                runtime.changed = true;
            }
            nextAudioCheck = now + 100ms;
        }
        // A power request needs no administrator rights; it ends when the stream stops.
        if (runtime.settings.keepAwake && runtime.audioRunning)
            runtime.sleepInhibitor.acquire();
        else
            runtime.sleepInhibitor.release();
        if (now >= nextSave) {
            runtime.save();
            nextSave = now + 1s;
        }
        runtime.publish(now);
        runtime.publishSettings(now);
    }
    runtime.stop();
}
}
