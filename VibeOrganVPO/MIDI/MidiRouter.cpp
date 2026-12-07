#include "MidiInput.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace vpo {
namespace {
bool isNote(MidiType type) {
    return type == MidiType::NoteOn || type == MidiType::NoteOff;
}

bool sevenBit(int value) {
    return value >= 0 && value <= 127;
}

template <typename T> bool overlaps(const std::optional<T> &left, const std::optional<T> &right) {
    return !left || !right || left == right;
}

bool overlaps(const MidiRule &left, const MidiRule &right) {
    if (!overlaps(left.device, right.device) || !overlaps(left.channel, right.channel) ||
        !overlaps(left.type, right.type) || !overlaps(left.number, right.number) ||
        !overlaps(left.edge, right.edge))
        return false;
    const auto minimum = std::max(left.minimum, right.minimum);
    const auto maximum = std::min(left.maximum, right.maximum);
    const auto value = left.value ? left.value : right.value;
    if (minimum > maximum || !overlaps(left.value, right.value) ||
        (value && (*value < minimum || *value > maximum)))
        return false;
    if (left.sysex.empty() || right.sysex.empty())
        return true;
    if (left.sysex.size() != right.sysex.size())
        return false;
    for (std::size_t i = 0; i < left.sysex.size(); ++i)
        if (left.sysexValueByte != i && right.sysexValueByte != i &&
            left.sysex[i] != right.sysex[i])
            return false;
    return true;
}

bool overlaps(const MidiManual &manual, const MidiRule &mapping) {
    return mapping.sysex.empty() && (!mapping.type || isNote(*mapping.type)) &&
           overlaps(manual.device, mapping.device) && overlaps(manual.channel, mapping.channel) &&
           (!mapping.number || (*mapping.number >= manual.low && *mapping.number <= manual.high));
}
}

bool MidiInputState::active(const std::string &device, int channel, int note) const {
    const auto found = devices_.find(device);
    return found != devices_.end() && channel >= 0 && channel < 16 && sevenBit(note) &&
           found->second[channel].notes.test(note);
}

MidiRouter::MidiRouter(KeyAction keyAction) : keyAction_(std::move(keyAction)) {}

MidiRouter::BindingId MidiRouter::addManual(MidiManual manual) {
    if (manual.division.empty() || !sevenBit(manual.low) || !sevenBit(manual.high) ||
        manual.low > manual.high || manual.transpose < -127 || manual.transpose > 127 ||
        (manual.channel && (*manual.channel < 0 || *manual.channel > 15)))
        throw std::invalid_argument("Invalid MIDI manual");
    const auto id = nextId_++;
    manuals_.emplace(id, std::move(manual));
    refreshKeys();
    return id;
}

MidiRouter::BindingId MidiRouter::addMapping(MidiMapping mapping) {
    const auto &pattern = mapping.sysex;
    const bool validPattern =
        pattern.empty() || (pattern.size() >= 2 && pattern.size() <= MidiMessage::maxSysExSize &&
                            pattern.front() == 0xf0 && pattern.back() == 0xf7 &&
                            std::all_of(pattern.begin() + 1, pattern.end() - 1,
                                        [](auto byte) { return byte < 0x80; }));
    if (!mapping.write || mapping.minimum < -1 || mapping.maximum > 16383 ||
        mapping.minimum > mapping.maximum || !std::isfinite(mapping.step) || mapping.step < 0 ||
        !validPattern || (!pattern.empty() && mapping.type && *mapping.type != MidiType::SysEx) ||
        (mapping.channel && (*mapping.channel < 0 || *mapping.channel > 15)) ||
        (mapping.sysexValueByte &&
         (*mapping.sysexValueByte == 0 || *mapping.sysexValueByte >= mapping.sysex.size() ||
          *mapping.sysexValueByte == mapping.sysex.size() - 1)))
        throw std::invalid_argument("Invalid MIDI mapping");
    if ((mapping.mode == MidiMode::Toggle || mapping.mode == MidiMode::Increment ||
         mapping.mode == MidiMode::Decrement) &&
        !mapping.read)
        throw std::invalid_argument("MIDI mapping requires a readable target");
    const auto id = nextId_++;
    bindings_.emplace(id, Binding{std::move(mapping), {}, {}});
    return id;
}

bool MidiRouter::removeBinding(BindingId id) {
    if (manuals_.erase(id)) {
        refreshKeys();
        return true;
    }
    auto binding = bindings_.extract(id);
    if (binding.empty())
        return false;
    if (!binding.mapped().held.empty())
        binding.mapped().mapping.write(0);
    return true;
}

std::vector<MidiRouter::BindingId> MidiRouter::conflicts(const MidiManual &manual) const {
    std::vector<BindingId> ids;
    for (const auto &[id, other] : manuals_)
        if (overlaps(manual.device, other.device) && overlaps(manual.channel, other.channel) &&
            manual.low <= other.high && other.low <= manual.high)
            ids.push_back(id);
    for (const auto &[id, binding] : bindings_)
        if (overlaps(manual, binding.mapping))
            ids.push_back(id);
    return ids;
}

std::vector<MidiRouter::BindingId> MidiRouter::conflicts(const MidiRule &mapping) const {
    std::vector<BindingId> ids;
    for (const auto &[id, manual] : manuals_)
        if (overlaps(manual, mapping))
            ids.push_back(id);
    for (const auto &[id, binding] : bindings_)
        if (overlaps(mapping, binding.mapping))
            ids.push_back(id);
    return ids;
}

std::set<MidiRouter::Key> MidiRouter::keysFor(const std::string &device, int channel,
                                              int note) const {
    std::set<Key> keys;
    for (const auto &[id, manual] : manuals_) {
        const int pitch = note + manual.transpose;
        if ((!manual.device || *manual.device == device) &&
            (!manual.channel || *manual.channel == channel) && note >= manual.low &&
            note <= manual.high && sevenBit(pitch))
            keys.emplace(manual.division, pitch);
    }
    return keys;
}

void MidiRouter::refreshKeys() {
    std::map<Key, unsigned> owners;
    for (const auto &[device, channels] : state_.devices_)
        for (int channel = 0; channel < 16; ++channel)
            for (int pitch = 0; pitch < 128; ++pitch)
                if (channels[channel].notes.test(pitch))
                    for (const auto &key : keysFor(device, channel, pitch))
                        ++owners[key];

    if (keyAction_) {
        for (const auto &[key, count] : keyOwners_)
            if (!owners.count(key))
                keyAction_(key.first, key.second, false);
        for (const auto &[key, count] : owners)
            if (!keyOwners_.count(key))
                keyAction_(key.first, key.second, true);
    }
    keyOwners_ = std::move(owners);
}

void MidiRouter::note(const MidiMessage &message, MidiInputState::Channel &state) {
    const bool down = message.type == MidiType::NoteOn;
    if (state.notes.test(message.number) == down)
        return;
    state.notes.set(message.number, down);

    for (const auto &key : keysFor(message.device, message.channel, message.number)) {
        if (down) {
            if (++keyOwners_[key] == 1 && keyAction_)
                keyAction_(key.first, key.second, true);
        } else {
            const auto owner = keyOwners_.find(key);
            if (owner != keyOwners_.end() && --owner->second == 0) {
                keyOwners_.erase(owner);
                if (keyAction_)
                    keyAction_(key.first, key.second, false);
            }
        }
    }
}

void MidiRouter::dispatch(const MidiMessage &message) {
    const bool noteMessage = isNote(message.type);
    const bool release = message.type == MidiType::NoteOff;
    const int incomingValue = message.value;
    for (auto &[id, binding] : bindings_) {
        const auto &mapping = binding.mapping;
        if ((mapping.device && *mapping.device != message.device) ||
            (mapping.channel && *mapping.channel != message.channel) ||
            (mapping.number && *mapping.number != message.number))
            continue;

        int value = incomingValue;
        if (!mapping.sysex.empty()) {
            if (message.type != MidiType::SysEx || mapping.sysex.size() != message.sysex.size())
                continue;
            bool matches = true;
            for (std::size_t i = 0; i < mapping.sysex.size(); ++i)
                if ((!mapping.sysexValueByte || i != *mapping.sysexValueByte) &&
                    mapping.sysex[i] != message.sysex[i])
                    matches = false;
            if (!matches)
                continue;
            if (mapping.sysexValueByte)
                value = message.sysex[*mapping.sysexValueByte];
        }
        const Source source{message.device, message.channel,
                            noteMessage ? MidiType::NoteOn : message.type, message.number};
        const bool typeMatches = !mapping.type || *mapping.type == message.type;
        if (!typeMatches && !(noteMessage && mapping.type && isNote(*mapping.type)))
            continue;

        const bool pulse = message.type == MidiType::ProgramChange ||
                           (message.type == MidiType::SysEx && !mapping.sysexValueByte) ||
                           message.type == MidiType::AllSoundOff ||
                           message.type == MidiType::AllNotesOff ||
                           message.type == MidiType::ResetAllControllers || message.relative;
        const int level = release ? 0 : value;
        auto &previous = binding.previous[source];
        const bool rising = level > previous;
        const bool falling = level < previous;
        const bool positiveEdge = level > 0 && previous <= 0;
        const bool zeroEdge = level == 0 && previous > 0;
        if (!message.relative)
            previous = level;
        const bool press = !release && (pulse || positiveEdge);
        const bool off = release || zeroEdge;
        const bool matches =
            typeMatches && (!mapping.value || *mapping.value == value) &&
            value >= mapping.minimum && value <= mapping.maximum &&
            (!mapping.edge || (*mapping.edge == MidiEdge::Rising ? rising : falling));

        if (mapping.mode == MidiMode::Momentary) {
            const bool wasHeld = !binding.held.empty();
            if (off)
                binding.held.erase(source);
            else if (matches && level > 0 && !pulse)
                binding.held.insert(source);
            if (wasHeld != !binding.held.empty())
                mapping.write(wasHeld ? 0 : 1);
            if (matches && pulse) {
                mapping.write(1);
                mapping.write(wasHeld ? 1 : 0);
            }
            continue;
        }
        if (!matches)
            continue;
        const bool trigger = mapping.edge.has_value() || (mapping.value && (rising || falling)) ||
                             press || (release && mapping.type == MidiType::NoteOff);
        switch (mapping.mode) {
        case MidiMode::Toggle:
            if (trigger)
                mapping.write(mapping.read() >= 0.5 ? 0 : 1);
            break;
        case MidiMode::ExplicitOnOff:
            mapping.write(mapping.explicitState.value_or(level > 0) ? 1 : 0);
            break;
        case MidiMode::Continuous:
            if (!message.relative)
                mapping.write(static_cast<double>(level) / message.maximum);
            break;
        case MidiMode::Increment:
        case MidiMode::Decrement:
            if (trigger && (!message.relative ||
                            (message.value > 0) == (mapping.mode == MidiMode::Increment))) {
                const double step =
                    mapping.mode == MidiMode::Increment ? mapping.step : -mapping.step;
                mapping.write(std::clamp(mapping.read() + step, 0.0, 1.0));
            }
            break;
        case MidiMode::ValueRange:
            mapping.write(mapping.maximum == mapping.minimum
                              ? 1
                              : static_cast<double>(value - mapping.minimum) /
                                    (mapping.maximum - mapping.minimum));
            break;
        case MidiMode::PressOnly:
            if (press || (!noteMessage && mapping.value && (rising || falling)))
                mapping.write(1);
            break;
        case MidiMode::ReleaseOnly:
            if (off)
                mapping.write(1);
            break;
        case MidiMode::Momentary:
            break;
        }
    }
}

void MidiRouter::controllers(const MidiMessage &message, MidiInputState::Channel &state) {
    MidiMessage derived = message;
    derived.maximum = 16383;
    const int value = message.value;
    switch (message.number) {
    case 0:
    case 32:
        (message.number == 0 ? state.bankMsb : state.bankLsb) = value;
        derived.type = MidiType::BankSelect;
        derived.number = -1;
        derived.value = state.bankMsb * 128 + state.bankLsb;
        break;
    case 98:
    case 99:
    case 100:
    case 101: {
        const auto type = message.number >= 100 ? MidiType::Rpn : MidiType::Nrpn;
        if (state.parameter != type) {
            state.parameterMsb = 127;
            state.parameterLsb = 127;
            state.parameterMsbSet = state.parameterLsbSet = false;
        }
        state.parameter = type;
        auto &selector = message.number % 2 ? state.parameterMsb : state.parameterLsb;
        auto &selected = message.number % 2 ? state.parameterMsbSet : state.parameterLsbSet;
        if (!selected || selector != value)
            state.dataMsb = state.dataLsb = 0;
        selector = value;
        selected = true;
        return;
    }
    case 6:
    case 38:
    case 96:
    case 97:
        if (!state.parameterMsbSet || !state.parameterLsbSet ||
            (state.parameter == MidiType::Rpn && state.parameterMsb == 127 &&
             state.parameterLsb == 127))
            return;
        derived.type = state.parameter;
        derived.number = state.parameterMsb * 128 + state.parameterLsb;
        derived.relative = message.number >= 96;
        if (derived.relative) {
            derived.value = message.number == 96 ? 1 : -1;
        } else {
            (message.number == 6 ? state.dataMsb : state.dataLsb) = value;
            derived.value = state.dataMsb * 128 + state.dataLsb;
        }
        break;
    case 120:
    case 121:
    case 123:
        derived.type = message.number == 120   ? MidiType::AllSoundOff
                       : message.number == 121 ? MidiType::ResetAllControllers
                                               : MidiType::AllNotesOff;
        derived.maximum = 127;
        break;
    default:
        return;
    }
    route(std::move(derived));
}

void MidiRouter::route(MidiMessage message) {
    if (message.type == MidiType::SysEx) {
        if (observer_)
            observer_(message);
        dispatch(message);
        return;
    }
    if (message.channel < 0 || message.channel > 15 || message.maximum <= 0 ||
        (isNote(message.type) && !sevenBit(message.number)))
        return;

    auto &channel = state_.devices_[message.device][message.channel];
    if (message.type == MidiType::NoteOn && message.value == 0)
        message.type = MidiType::NoteOff;
    if (observer_)
        observer_(message);
    if (isNote(message.type))
        note(message, channel);
    if (message.type == MidiType::AllNotesOff || message.type == MidiType::AllSoundOff)
        reset(message.device, message.channel, true, false);
    if (message.type == MidiType::ResetAllControllers)
        reset(message.device, message.channel, false, true);
    dispatch(message);
    if (message.type == MidiType::ControlChange)
        controllers(message, channel);
}

void MidiRouter::reset(const std::string &device, int channel, bool notes, bool controls) {
    auto found = state_.devices_.find(device);
    for (int index = 0; notes && found != state_.devices_.end() && index < 16; ++index) {
        if (channel >= 0 && channel != index)
            continue;
        auto &state = found->second[index];
        for (int pitch = 0; pitch < 128; ++pitch)
            if (state.notes.test(pitch))
                note({device, index, MidiType::NoteOff, pitch}, state);
    }
    if (controls && found != state_.devices_.end() && channel >= 0) {
        auto &state = found->second[channel];
        const auto held = state.notes;
        state = {};
        state.notes = held;
    }
    for (auto &[id, binding] : bindings_) {
        const auto affected = [&](const Source &source) {
            return std::get<0>(source) == device &&
                   (channel < 0 || std::get<1>(source) == channel) &&
                   (isNote(std::get<2>(source)) ? notes : controls);
        };
        const bool held = !binding.held.empty();
        for (auto it = binding.held.begin(); it != binding.held.end();)
            it = affected(*it) ? binding.held.erase(it) : std::next(it);
        for (auto it = binding.previous.begin(); it != binding.previous.end();)
            it = affected(it->first) ? binding.previous.erase(it) : std::next(it);
        if (held && binding.held.empty())
            binding.mapping.write(0);
    }
}

void MidiRouter::recover(const std::string &device) {
    reset(device, -1, true, true);
    state_.devices_.erase(device);
}

void MidiRouter::recoverAll() {
    std::set<std::string> devices;
    for (const auto &entry : state_.devices_)
        devices.insert(entry.first);
    for (const auto &entry : bindings_)
        for (const auto &source : entry.second.previous)
            devices.insert(std::get<0>(source.first));
    for (const auto &device : devices)
        recover(device);
}
}
