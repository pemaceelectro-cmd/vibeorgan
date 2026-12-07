#include "MidiLearn.h"

#include <algorithm>
#include <stdexcept>

namespace vpo {
namespace {
bool keyboard(MidiControlKind kind) {
    return kind == MidiControlKind::Manual || kind == MidiControlKind::Pedalboard;
}

bool continuous(MidiType type) {
    switch (type) {
    case MidiType::ControlChange:
    case MidiType::PitchBend:
    case MidiType::ChannelPressure:
    case MidiType::PolyPressure:
    case MidiType::BankSelect:
    case MidiType::Rpn:
    case MidiType::Nrpn:
    case MidiType::SysEx:
        return true;
    default:
        return false;
    }
}

bool oneShot(MidiControlKind kind) {
    switch (kind) {
    case MidiControlKind::Piston:
    case MidiControlKind::NextRegistration:
    case MidiControlKind::PreviousRegistration:
    case MidiControlKind::CombinationSet:
    case MidiControlKind::CombinationBank:
    case MidiControlKind::GeneralCancel:
    case MidiControlKind::ReversiblePiston:
        return true;
    default:
        return false;
    }
}

template <typename Map> std::optional<double> read(const Map &values, const std::string &id) {
    const auto value = values.find(id);
    return value == values.end() ? std::nullopt : std::optional<double>(value->second);
}

std::optional<unsigned> bankIndex(const OrganConsole &console, const std::string &id) {
    const auto &banks = console.definition().combinationBanks;
    const auto found = std::find(banks.begin(), banks.end(), id);
    if (found == banks.end())
        return std::nullopt;
    return static_cast<unsigned>(found - banks.begin());
}

void writeControl(OrganConsole &console, const MidiControlTarget &target, double value) {
    const auto &id = target.id;
    const bool enabled = value >= 0.5;
    switch (target.kind) {
    case MidiControlKind::Stop:
        console.apply(SetStop{id, enabled});
        break;
    case MidiControlKind::Coupler:
        console.apply(SetCoupler{id, enabled});
        break;
    case MidiControlKind::Tremulant: {
        auto setting = console.state().registration.tremulants.at(id);
        setting.depth = enabled ? (setting.depth > 0 ? setting.depth : 0.1) : 0;
        console.apply(SetTremulant{id, setting});
        break;
    }
    case MidiControlKind::Piston:
        if (enabled)
            console.apply(PressPiston{id});
        break;
    case MidiControlKind::Expression:
        console.apply(SetExpression{id, value});
        break;
    case MidiControlKind::Crescendo:
        console.apply(SetCrescendo{id, value});
        break;
    case MidiControlKind::NextRegistration:
    case MidiControlKind::PreviousRegistration:
        if (enabled)
            console.apply(NavigateRegistration{target.kind == MidiControlKind::NextRegistration});
        break;
    case MidiControlKind::CombinationSet:
        if (enabled)
            console.apply(ArmCombinationSet{!console.state().setArmed});
        break;
    case MidiControlKind::CombinationBank:
        if (enabled)
            if (const auto bank = bankIndex(console, id))
                console.apply(SelectCombinationBank{*bank});
        break;
    case MidiControlKind::GeneralCancel:
        if (enabled)
            console.apply(GeneralCancel{});
        break;
    case MidiControlKind::ReversiblePiston:
        if (enabled)
            console.apply(PressReversiblePiston{id});
        break;
    case MidiControlKind::Manual:
    case MidiControlKind::Pedalboard:
        break;
    }
}
}

std::optional<double> readMidiControl(const OrganConsole &console,
                                      const MidiControlTarget &target) {
    const auto &state = console.state();
    const auto &id = target.id;
    switch (target.kind) {
    case MidiControlKind::Stop:
        return read(state.registration.stops, id);
    case MidiControlKind::Coupler:
        return read(state.registration.couplers, id);
    case MidiControlKind::Tremulant: {
        const auto setting = state.registration.tremulants.find(id);
        if (setting != state.registration.tremulants.end())
            return setting->second.depth > 0;
        break;
    }
    case MidiControlKind::Piston:
        return console.pistonActive(id);
    case MidiControlKind::CombinationSet:
        return state.setArmed;
    case MidiControlKind::CombinationBank:
        if (const auto bank = bankIndex(console, id))
            return state.combinations.activeBank() == *bank;
        break;
    case MidiControlKind::GeneralCancel:
        return console.generalCancelled();
    case MidiControlKind::ReversiblePiston:
        return console.reversibleActive(id);
    case MidiControlKind::NextRegistration:
    case MidiControlKind::PreviousRegistration:
        return console.canNavigate();
    case MidiControlKind::Expression:
        return read(state.expression, id);
    case MidiControlKind::Crescendo:
        if (id == console.definition().crescendo.id)
            return state.crescendo;
        break;
    default:
        break;
    }
    return std::nullopt;
}

MidiMapping bindMidiControl(OrganConsole &console, MidiControlTarget target, MidiRule rule) {
    MidiMapping result;
    static_cast<MidiRule &>(result) = std::move(rule);
    result.read = [&console, target] { return readMidiControl(console, target).value_or(0); };
    result.write = [&console, target](double value) { writeControl(console, target, value); };
    return result;
}

MidiLearn::MidiLearn(MidiRouter &router, OrganConsole &console)
    : router_(router), console_(console) {
    router_.setObserver([this](const MidiMessage &message) { observe(message); });
}

MidiLearn::~MidiLearn() {
    router_.setObserver({});
}

bool MidiLearn::arm(MidiLearnRequest request) {
    const auto kind = request.target.kind;
    if (request.value && (*request.value < -1 || *request.value > 16383))
        return false;
    if (request.mode == MidiLearnMode::Keyboard) {
        const auto &manuals = console_.definition().manuals;
        const bool validDivision = std::any_of(manuals.begin(), manuals.end(), [&](const auto &m) {
            return m.division.name == request.target.id &&
                   m.pedalboard == (kind == MidiControlKind::Pedalboard);
        });
        if (!keyboard(kind) || !validDivision || request.low < 0 || request.high > 127 ||
            request.low > request.high || request.transpose < -127 || request.transpose > 127 ||
            request.type || request.value || request.sysexValueByte)
            return false;
    } else {
        const bool pedal =
            kind == MidiControlKind::Expression || kind == MidiControlKind::Crescendo;
        if (!readMidiControl(console_, request.target) ||
            pedal != (request.mode == MidiLearnMode::Continuous) ||
            (oneShot(kind) && request.mode != MidiLearnMode::Activation) ||
            (request.sysexValueByte && request.mode != MidiLearnMode::Continuous) ||
            (request.mode == MidiLearnMode::Continuous && request.value))
            return false;
    }
    cancel();
    request_ = std::move(request);
    return true;
}

void MidiLearn::remove(MidiRouter::BindingId id) {
    router_.removeBinding(id);
    assignments_.erase(id);
}

void MidiLearn::cancel() {
    request_.reset();
    proposal_.reset();
}

void MidiLearn::observe(const MidiMessage &message) {
    if (!armed())
        return;
    const auto &request = *request_;
    if (request.type && *request.type != message.type)
        return;

    const bool release = message.type == MidiType::NoteOff ||
                         (continuous(message.type) && !message.relative && message.value == 0);
    if (request.mode == MidiLearnMode::Keyboard) {
        if (message.type != MidiType::NoteOn || message.number < request.low ||
            message.number > request.high)
            return;
    } else if (request.mode == MidiLearnMode::Continuous) {
        if (!continuous(message.type) || message.relative)
            return;
        if (message.type == MidiType::SysEx &&
            (!request.sysexValueByte || *request.sysexValueByte == 0 || message.sysex.size() < 3 ||
             *request.sysexValueByte >= message.sysex.size() - 1))
            return;
        if (message.type != MidiType::SysEx && request.sysexValueByte)
            return;
    } else if (request.value) {
        if (*request.value != message.value)
            return;
    } else if (message.type != MidiType::ProgramChange && message.type != MidiType::SysEx &&
               release != (request.mode == MidiLearnMode::Deactivation)) {
        return;
    }

    MidiLearnProposal candidate{request, message, {}};
    candidate.conflicts = request.mode == MidiLearnMode::Keyboard
                              ? router_.conflicts(manual(candidate))
                              : router_.conflicts(mapping(candidate));
    for (const auto &[id, assignment] : assignments_) {
        if (assignment.target == request.target && assignment.mode == request.mode &&
            router_.hasBinding(id) &&
            std::find(candidate.conflicts.begin(), candidate.conflicts.end(), id) ==
                candidate.conflicts.end())
            candidate.conflicts.push_back(id);
    }
    proposal_ = std::move(candidate);
}

MidiManual MidiLearn::manual(const MidiLearnProposal &proposal) const {
    const auto &request = proposal.request;
    return {request.target.id, proposal.source.device, proposal.source.channel,
            request.low,       request.high,           request.transpose};
}

MidiRule MidiLearn::mapping(const MidiLearnProposal &proposal) const {
    const auto &source = proposal.source;
    const auto &request = proposal.request;
    MidiRule result;
    result.device = source.device;
    if (source.channel >= 0)
        result.channel = source.channel;
    result.type = source.type;
    result.number = source.number;
    result.value = request.value;
    result.sysex = source.sysex;
    result.sysexValueByte = request.sysexValueByte;

    switch (request.mode) {
    case MidiLearnMode::Activation:
    case MidiLearnMode::Deactivation:
        result.mode = MidiMode::ExplicitOnOff;
        result.explicitState = request.mode == MidiLearnMode::Activation;
        if (oneShot(request.target.kind))
            result.mode =
                source.type == MidiType::NoteOff ? MidiMode::ReleaseOnly : MidiMode::PressOnly;
        if (!request.value && continuous(source.type) && source.type != MidiType::SysEx) {
            if (*result.explicitState)
                result.minimum = 1;
            else
                result.value = 0;
        }
        break;
    case MidiLearnMode::Toggle:
        result.mode = MidiMode::Toggle;
        if (!request.value && continuous(source.type) && source.type != MidiType::SysEx)
            result.minimum = 1;
        break;
    case MidiLearnMode::Continuous:
        result.mode = MidiMode::Continuous;
        break;
    case MidiLearnMode::Keyboard:
        throw std::logic_error("Keyboard learning uses a manual assignment");
    }

    return result;
}

std::optional<MidiRouter::BindingId> MidiLearn::restore(LearnedMidiBinding binding) {
    const auto &target = binding.target;
    MidiRouter::BindingId id;
    if (const auto *manual = std::get_if<MidiManual>(&binding.input)) {
        const auto &manuals = console_.definition().manuals;
        if (binding.mode != MidiLearnMode::Keyboard || !keyboard(target.kind) ||
            manual->division != target.id ||
            std::none_of(manuals.begin(), manuals.end(), [&](const auto &item) {
                return item.division.name == target.id &&
                       item.pedalboard == (target.kind == MidiControlKind::Pedalboard);
            }))
            return std::nullopt;
        id = router_.addManual(*manual);
    } else {
        if (binding.mode == MidiLearnMode::Keyboard || !readMidiControl(console_, target))
            return std::nullopt;
        id = router_.addMapping(bindMidiControl(console_, target, std::get<MidiRule>(binding.input)));
    }
    assignments_.emplace(id, std::move(binding));
    return id;
}

std::optional<MidiRouter::BindingId> MidiLearn::resolve(MidiLearnDecision decision) {
    if (decision == MidiLearnDecision::Cancel) {
        cancel();
        return std::nullopt;
    }
    if (!proposal_)
        return std::nullopt;
    const auto &proposal = *proposal_;
    LearnedMidiBinding binding{proposal.request.target, proposal.request.mode, {}};
    if (proposal.request.mode == MidiLearnMode::Keyboard)
        binding.input = manual(proposal);
    else
        binding.input = mapping(proposal);
    const auto id = restore(std::move(binding));
    if (id && decision == MidiLearnDecision::Replace) {
        for (const auto conflict : proposal.conflicts) {
            router_.removeBinding(conflict);
            assignments_.erase(conflict);
        }
    }
    cancel();
    return id;
}
}
