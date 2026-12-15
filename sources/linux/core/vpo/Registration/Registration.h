#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vpo {
struct TremulantSetting {
    double rateHz;
    double depth;
};

// A registration can be partial. IDs identify controls independently of their order.
struct Registration {
    std::map<std::string, bool> stops;
    std::map<std::string, bool> couplers;
    std::map<std::string, TremulantSetting> tremulants;
};

struct ConsolePiston {
    std::string id;
    std::optional<std::string> divisionId;
};

class CombinationMemory {
public:
    using Slots = std::map<std::pair<unsigned, std::string>, Registration>;
    explicit CombinationMemory(unsigned banks = 1);
    unsigned bankCount() const {
        return banks_;
    }
    unsigned activeBank() const {
        return activeBank_;
    }
    const Slots &slots() const { return slots_; }
    bool select(unsigned bank);
    const Registration *find(unsigned bank, const std::string &id) const;
    bool store(unsigned bank, const std::string &id, Registration registration);

private:
    unsigned banks_;
    unsigned activeBank_ = 0;
    Slots slots_;
};

struct RegistrationSnapshot {
    Registration manual;
    CombinationMemory memory{4};
    std::map<std::string, double> expression;
    double crescendo = 0;
    std::optional<std::string> activeGeneral;
    std::map<std::string, std::string> activeDivisional;
};

class CombinationSequencer {
public:
    // The caller supplies eligible general slots in console order.
    static std::optional<std::string> step(const std::vector<std::string> &slots,
                                           const std::optional<std::string> &current, bool forward);
};

struct CrescendoStep {
    std::vector<std::string> stopIds;
    std::vector<std::string> couplerIds;
    std::vector<std::string> removeStopIds;
    std::vector<std::string> removeCouplerIds;
};

struct CrescendoSequence {
    std::string id = "crescendo";
    std::vector<CrescendoStep> steps;

    std::size_t level(double position) const;
    void apply(Registration &registration, double position) const;
    // Program level index + 1 (index at most steps.size(), which appends a level) so that,
    // starting with every stop and coupler off, levels 1 to index + 1 draw exactly the stops
    // and couplers drawn in target. Later levels keep their own changes.
    void program(std::size_t index, const Registration &target);
    // Apply the changes of the first count levels.
    void applyLevels(Registration &registration, std::size_t count) const;
};
}
