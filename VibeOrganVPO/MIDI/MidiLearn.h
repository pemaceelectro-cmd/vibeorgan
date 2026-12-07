#pragma once

#include "Console/OrganConsole.h"
#include "MidiInput.h"

namespace vpo {
enum class MidiControlKind {
    Manual,
    Pedalboard,
    Stop,
    Coupler,
    Tremulant,
    Piston,
    Expression,
    Crescendo,
    NextRegistration,
    PreviousRegistration,
    CombinationSet,
    CombinationBank,
    GeneralCancel,
    ReversiblePiston
};

struct MidiControlTarget {
    MidiControlKind kind;
    std::string id;
    bool operator==(const MidiControlTarget &other) const {
        return kind == other.kind && id == other.id;
    }
};

// Supplies normalized console state for output mappings and application views.
std::optional<double> readMidiControl(const OrganConsole &console, const MidiControlTarget &target);
MidiMapping bindMidiControl(OrganConsole &console, MidiControlTarget target, MidiRule rule);

enum class MidiLearnMode { Keyboard, Activation, Deactivation, Toggle, Continuous };
enum class MidiLearnDecision { Replace, Keep, Cancel };

struct MidiLearnRequest {
    MidiControlTarget target;
    MidiLearnMode mode;
    int low = 0;
    int high = 127;
    int transpose = 0;
    std::optional<MidiType> type; // Select a derived message such as RPN explicitly.
    std::optional<int> value;     // Select a nonstandard activation or deactivation value.
    std::optional<std::size_t> sysexValueByte;
};

struct MidiLearnProposal {
    MidiLearnRequest request;
    MidiMessage source;
    std::vector<MidiRouter::BindingId> conflicts;
};

struct LearnedMidiBinding {
    MidiControlTarget target;
    MidiLearnMode mode;
    std::variant<MidiManual, MidiRule> input;
};

using MidiInputSource = std::variant<MidiManual, MidiRule>;
// Short English description of a learned source, for lists and conflict reports.
std::string describeMidiInput(const MidiInputSource &input);
// True when one incoming message could match both sources.
bool midiInputsOverlap(const MidiInputSource &first, const MidiInputSource &second);

// Runs on the console owner thread. The router and console must outlive the learner.
// One active learner owns the router's message observer.
class MidiLearn {
public:
    MidiLearn(MidiRouter &router, OrganConsole &console);
    ~MidiLearn();
    MidiLearn(const MidiLearn &) = delete;
    MidiLearn &operator=(const MidiLearn &) = delete;

    bool arm(MidiLearnRequest request);
    bool armed() const {
        return request_.has_value() && !proposal_;
    }
    // The armed request, kept until it is resolved or cancelled.
    const std::optional<MidiLearnRequest> &request() const {
        return request_;
    }
    const std::optional<MidiLearnProposal> &proposal() const {
        return proposal_;
    }
    std::optional<MidiRouter::BindingId> resolve(MidiLearnDecision decision);
    void cancel();
    void remove(MidiRouter::BindingId id);
    std::optional<MidiRouter::BindingId> restore(LearnedMidiBinding binding);
    const std::map<MidiRouter::BindingId, LearnedMidiBinding> &assignments() const {
        return assignments_;
    }

private:

    void observe(const MidiMessage &message);
    MidiManual manual(const MidiLearnProposal &proposal) const;
    MidiRule mapping(const MidiLearnProposal &proposal) const;

    MidiRouter &router_;
    OrganConsole &console_;
    std::optional<MidiLearnRequest> request_;
    std::optional<MidiLearnProposal> proposal_;
    std::map<MidiRouter::BindingId, LearnedMidiBinding> assignments_;
};
}
