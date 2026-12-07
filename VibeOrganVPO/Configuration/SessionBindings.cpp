#include "SessionSerializer.h"

#include <algorithm>
#include <cmath>

namespace vpo {
void assignProfileKeyboards(VpoSettings &settings, const ConsoleDefinition &definition) {
    auto &mapping = settings.mapping;
    if (!mapping.keyboards.empty())
        return;
    unsigned index = 0;
    for (const auto &manual : definition.manuals) {
        const auto role = manual.pedalboard ? "pedal" : "manual" + std::to_string(++index);
        if (settings.profile.keyboards.count(role))
            mapping.keyboards.emplace(role, manual.division.name);
    }
    if (!mapping.keyboards.empty())
        mapping.defaultKeyboards = false;
}

ResolvedAudioSettings resolveAudioSettings(const AudioSettings &settings,
                                           const std::vector<VpoAudioDevice> &devices) {
    ResolvedAudioSettings result{settings.format, {}, false};
    for (const auto &device : devices) {
        if (settings.driver && device.driverName != *settings.driver)
            continue;
        if (settings.device) {
            if (device.name != *settings.device || device.channels < settings.format.channels())
                continue;
            if (result.selection.device != -1) {
                result.selection = {};
                break;
            }
            result.selection = {device.index, device.driver};
        } else if (settings.driver) {
            result.selection.driver = device.driver;
            break;
        }
    }
    result.fallback = (settings.device && result.selection.device < 0) ||
                      (settings.driver && result.selection.driver < 0);
    if (result.fallback) {
        result.format.left = 0;
        result.format.right = 1;
    }
    return result;
}

SessionBindings::SessionBindings(const VpoSettings &settings, OrganConsole &console,
                                 MidiControls &midi, MidiBackend &backend) {
    const auto &profile = settings.profile;
    const auto &mapping = settings.mapping;
    const auto inputs = backend.endpoints();
    const auto outputs = backend.outputEndpoints();
    const auto warn = [&](std::string message) {
        if (std::find(warnings_.begin(), warnings_.end(), message) == warnings_.end())
            warnings_.push_back(std::move(message));
    };
    const auto checkEndpoint = [&](const std::string &id, bool output) {
        const auto &available = output ? outputs : inputs;
        if (std::none_of(available.begin(), available.end(),
                         [&](const auto &endpoint) { return endpoint.id == id; }))
            warn(std::string(output ? "MIDI output unavailable: " : "MIDI input unavailable: ") +
                 id);
    };
    const auto port = [&](const std::string &alias, bool output) -> std::optional<std::string> {
        const auto found = profile.ports.find(alias);
        if (found != profile.ports.end()) {
            const auto &endpoint = output ? found->second.output : found->second.input;
            if (endpoint) {
                checkEndpoint(*endpoint, output);
                return endpoint;
            }
        }
        warn("Unassigned MIDI port: " + alias);
        return std::nullopt;
    };

    const auto &manuals = console.definition().manuals;
    if (mapping.defaultKeyboards) {
        if (settings.midiInput)
            checkEndpoint(*settings.midiInput, false);
        for (std::size_t channel = 0; channel < manuals.size(); ++channel) {
            const auto number = static_cast<int>(channel);
            if (!mapping.disabledDefaultChannels.count(number))
                defaults_.emplace(number, midi.router().addManual({manuals[channel].division.name,
                                                                   settings.midiInput, number}));
        }
    }

    for (const auto &[id, division] : mapping.keyboards) {
        const auto found = profile.keyboards.find(id);
        if (found == profile.keyboards.end() ||
            std::none_of(manuals.begin(), manuals.end(),
                         [&](const auto &manual) { return manual.division.name == division; })) {
            warn("Unresolved keyboard mapping: " + id + " -> " + division);
            continue;
        }
        const auto &keyboard = found->second;
        auto endpoint = keyboard.port ? port(*keyboard.port, false) : settings.midiInput;
        if (keyboard.port && !endpoint)
            continue;
        keyboards_.emplace(
            id, midi.router().addManual({division, std::move(endpoint), keyboard.channel,
                                         keyboard.low, keyboard.high, keyboard.transpose}));
    }

    for (const auto &[id, target] : mapping.controls) {
        const auto found = profile.controls.find(id);
        if (found == profile.controls.end() || !readMidiControl(console, target)) {
            warn("Unresolved MIDI control mapping: " + id + " -> " + target.id);
            continue;
        }
        auto rule = found->second;
        if (rule.device) {
            rule.device = port(*rule.device, false);
            if (!rule.device)
                continue;
        } else {
            rule.device = settings.midiInput;
        }
        controls_.emplace(id, midi.router().addMapping(bindMidiControl(console, target, rule)));
    }

    for (const auto &[id, target] : mapping.feedback) {
        const auto found = profile.feedback.find(id);
        if (found == profile.feedback.end() || !readMidiControl(console, target)) {
            warn("Unresolved MIDI feedback mapping: " + id + " -> " + target.id);
            continue;
        }
        auto frame = found->second;
        if (!validMidiFrame(frame.on) ||
            (frame.valueByte && (*frame.valueByte == 0 || *frame.valueByte >= frame.on.size())) ||
            (!frame.valueByte && !validMidiFrame(frame.off))) {
            warn("Invalid MIDI feedback frames: " + id);
            continue;
        }
        const auto output = port(frame.port, true);
        if (!output)
            continue;
        const auto echo = frame.echoPort ? port(*frame.echoPort, false) : std::nullopt;
        feedback_.emplace(id, midi.feedback().addMapping(
                                  {*output, echo, [&console, target, frame = std::move(frame)] {
                                       const auto value = readMidiControl(console, target);
                                       if (!value)
                                           return MidiBytes{};
                                       if (!frame.valueByte)
                                           return *value >= 0.5 ? frame.on : frame.off;
                                       auto result = frame.on;
                                       result[*frame.valueByte] = static_cast<std::uint8_t>(
                                           std::lround(127. * std::clamp(*value, 0., 1.)));
                                       return result;
                                   }}));
    }

    for (const auto &binding : mapping.learned) {
        std::visit(
            [&](const auto &input) {
                if (input.device)
                    checkEndpoint(*input.device, false);
            },
            binding.input);
        if (!midi.learn().restore(binding)) {
            warn("Unresolved learned MIDI mapping: " + binding.target.id);
            unappliedLearned_.push_back(binding);
        }
    }
}

void SessionBindings::detach(MidiControls &midi) const {
    midi.learn().cancel();
    for (const auto &entry : defaults_)
        midi.router().removeBinding(entry.second);
    for (const auto *group : {&keyboards_, &controls_})
        for (const auto &entry : *group)
            midi.router().removeBinding(entry.second);
    for (const auto &entry : feedback_)
        midi.feedback().removeMapping(entry.second);
    std::vector<MidiRouter::BindingId> learned;
    for (const auto &entry : midi.learn().assignments())
        learned.push_back(entry.first);
    for (const auto id : learned)
        midi.learn().remove(id);
}

void SessionBindings::capture(VpoSettings &settings, const OrganConsole &console,
                              MidiControls &midi) const {
    settings.registrations = console.registrationSnapshot();
    settings.console.crescendoSteps = console.definition().crescendo.steps;
    for (const auto &[channel, binding] : defaults_)
        if (!midi.router().hasBinding(binding))
            settings.mapping.disabledDefaultChannels.insert(channel);
    for (const auto &[id, binding] : keyboards_)
        if (!midi.router().hasBinding(binding))
            settings.mapping.keyboards.erase(id);
    for (const auto &[id, binding] : controls_)
        if (!midi.router().hasBinding(binding))
            settings.mapping.controls.erase(id);
    for (const auto &[id, binding] : feedback_)
        if (!midi.feedback().hasMapping(binding))
            settings.mapping.feedback.erase(id);
    settings.mapping.learned = unappliedLearned_;
    for (const auto &[id, binding] : midi.learn().assignments())
        if (midi.router().hasBinding(id))
            settings.mapping.learned.push_back(binding);
}
}
