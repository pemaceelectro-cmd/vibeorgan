#pragma once

#include "OrganDocument.h"
#include "OrganEngine.h"
#include "Registration/Registration.h"

#include <bitset>
#include <functional>
#include <utility>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace vpo {
struct Manual {
    organ::Division division;
    bool pedalboard;
};

struct StopControl {
    std::string id;
    std::string name;
    std::string divisionId;
    std::vector<organ::StopSectionRanks> sections;
};

struct CouplerControl {
    std::string id;
    std::string playedDivisionId;
    std::string soundingDivisionId;
    int semitones = 0;
};

struct TremulantControl {
    std::string id;
    std::string divisionId;
};

struct ExpressionPedal {
    std::string id;
    std::string divisionId;
};

enum class ReversibleControl { Stop, Coupler, Tremulant };

struct ReversiblePiston {
    std::string id;
    ReversibleControl control;
    std::string targetId;
    double tremulantDepth = 0.1;
};

struct ConsoleOptions {
    // When omitted, the conventional "pedal" division is the pedalboard.
    std::optional<std::vector<std::string>> pedalDivisions;
    // When omitted, the conventional "swell" division gets an expression pedal.
    std::optional<std::vector<std::string>> enclosedDivisions;
    std::vector<CrescendoStep> crescendoSteps;
    unsigned pistonCount = 4;         // General combinations per bank.
    unsigned divisionPistonCount = 4; // Per division and bank.
    unsigned bankCount = 4;
    int transpose = 0;
    std::vector<ReversiblePiston> reversiblePistons;
};

struct ConsoleDefinition {
    std::vector<Manual> manuals;
    std::vector<StopControl> stops;
    std::vector<CouplerControl> couplers;
    std::vector<TremulantControl> tremulants;
    std::vector<ExpressionPedal> expressionPedals;
    CrescendoSequence crescendo;
    std::vector<ConsolePiston> pistons;
    std::vector<std::string> combinationBanks;
    std::vector<ReversiblePiston> reversiblePistons;
};

struct ConsoleState {
    explicit ConsoleState(unsigned banks = 1) : combinations(banks) {}

    Registration registration;
    std::map<std::string, std::bitset<128>> heldKeys;
    std::map<std::string, double> expression;
    double crescendo = 0;
    CombinationMemory combinations;
    std::optional<std::string> activePiston; // Last recalled general in the active bank.
    std::map<std::string, std::string> activeDivisionPistons;
    bool setArmed = false;
};

enum class KeySource { Console, Midi };

struct SetKey {
    std::string divisionId;
    int note;
    bool down;
    KeySource source = KeySource::Console;
};
struct ReleaseKeys {};
struct SetStop {
    std::string id;
    bool enabled;
};
struct SetCoupler {
    std::string id;
    bool enabled;
};
struct SetTremulant {
    std::string id;
    TremulantSetting setting;
};
struct SetExpression {
    std::string id;
    double position;
};
struct SetCrescendo {
    std::string id;
    double position;
};
struct CapturePiston {
    std::string id;
};
struct RecallPiston {
    std::string id;
};
struct NavigateRegistration {
    bool forward;
};
struct PressPiston {
    std::string id;
};
struct SelectCombinationBank {
    unsigned bank; // Zero-based.
};
struct StoreCombination {
    unsigned bank;
    std::string id;
    Registration registration;
};
struct ArmCombinationSet {
    bool armed;
};
struct GeneralCancel {};
struct PressReversiblePiston {
    std::string id;
};
struct ConfigureCrescendo {
    std::vector<CrescendoStep> steps;
};
// Store the manual registration as crescendo level index + 1 (index == level count appends a
// level), or remove that level.
struct ProgramCrescendoLevel {
    std::size_t index;
    bool remove = false;
};

using ConsoleCommand =
    std::variant<SetKey, ReleaseKeys, SetStop, SetCoupler, SetTremulant, SetExpression,
                 SetCrescendo, CapturePiston, RecallPiston, NavigateRegistration, PressPiston,
                 SelectCombinationBank, StoreCombination, ArmCombinationSet, GeneralCancel,
                 PressReversiblePiston, ConfigureCrescendo, ProgramCrescendoLevel>;

struct KeyActivations {
    organ::Engine::KeyMasks keys{};
    // Each source is an original held key, identified by division and pitch.
    bool hasSource(std::size_t destination, int note, std::size_t origin, int originNote) const;
    std::size_t sourceCount(std::size_t destination, int note) const;

private:
    friend class OrganConsole;
    static constexpr int shifts = 3;
    std::array<std::array<std::bitset<organ::maxDivisions * shifts>, 128>, organ::maxDivisions>
        sources_{};
    void add(std::size_t destination, int note, std::size_t origin, int semitones);
};

// Owned by one serialized control thread. Commands can allocate.
class OrganConsole {
public:
    OrganConsole(const organ::Engine &engine, organ::StopRanks ranks, ConsoleOptions options = {});

    const ConsoleDefinition &definition() const noexcept {
        return definition_;
    }
    const ConsoleState &state() const noexcept {
        return state_;
    }
    // Crescendo changes are layered over the base registration.
    Registration effectiveRegistration() const;
    KeyActivations keyActivations(const Registration &registration) const;
    std::vector<std::string> cyclicCouplers() const;
    std::optional<bool> pistonActive(const std::string &id) const;
    std::optional<bool> reversibleActive(const std::string &id) const;
    bool canNavigate() const;
    bool generalCancelled() const;
    RegistrationSnapshot registrationSnapshot() const;
    void restoreRegistration(const RegistrationSnapshot &snapshot);
    bool apply(const ConsoleCommand &command);
    void setObserver(std::function<void()> observer) {
        observer_ = std::move(observer);
    }

private:
    bool applyCommand(const SetKey &command);
    bool applyCommand(const ReleaseKeys &command);
    bool applyCommand(const SetStop &command);
    bool applyCommand(const SetCoupler &command);
    bool applyCommand(const SetTremulant &command);
    bool applyCommand(const SetExpression &command);
    bool applyCommand(const SetCrescendo &command);
    bool applyCommand(const CapturePiston &command);
    bool applyCommand(const RecallPiston &command);
    bool applyCommand(const NavigateRegistration &command);
    bool applyCommand(const PressPiston &command);
    bool applyCommand(const SelectCombinationBank &command);
    bool applyCommand(const StoreCombination &command);
    bool applyCommand(const ArmCombinationSet &command);
    bool applyCommand(const GeneralCancel &command);
    bool applyCommand(const PressReversiblePiston &command);
    bool applyCommand(const ConfigureCrescendo &command);
    bool applyCommand(const ProgramCrescendoLevel &command);

    const ConsolePiston *piston(const std::string &id) const;
    const ReversiblePiston *reversible(const std::string &id) const;
    bool copyRegistration(Registration &target, const Registration &source,
                          const ConsolePiston &scope) const;
    std::vector<std::string> sequenceSlots() const;
    bool validCrescendo(const std::vector<CrescendoStep> &steps) const;

    struct CouplerRoute {
        std::size_t played;
        std::size_t sounding;
    };

    int transpose_ = 0;
    ConsoleDefinition definition_;
    std::vector<CouplerRoute> routes_;
    std::map<std::string, std::size_t> divisionIndices_;
    std::array<std::array<std::bitset<128>, 2>, organ::maxDivisions> heldBySource_{};
    ConsoleState state_;
    std::function<void()> observer_;
};
}
