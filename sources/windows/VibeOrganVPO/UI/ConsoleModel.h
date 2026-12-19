#pragma once

#include "Console/OrganConsole.h"
#include "MIDI/MidiLearn.h"

#include <bitset>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vpo::ui {
// Immutable description of the loaded console, built once per organ on the control thread.
// The view reads it without locking because it never changes after publication.
struct ConsoleLayoutModel {
    struct Stop {
        std::string id;
        std::string name;
        int division;
    };
    struct Coupler {
        std::string id;
        std::string label;
        int played;
        int sounding;
        int semitones;
    };
    struct Division {
        std::string id;
        std::string label;
        int low;
        int high;
        bool pedalboard;
        std::string tremulantId;
        std::vector<int> stops;    // Indices into stops, in document order.
        std::vector<int> couplers; // Couplers played from this division.
        std::vector<int> pistons;  // Indices into divisionalPistons.
    };
    struct Expression {
        std::string id;
        std::string label;
        int division;
    };

    std::string organName;
    std::filesystem::path organPath;
    std::vector<Division> divisions; // Console division order.
    std::vector<int> jambs;          // Division indices from left to right.
    std::vector<int> manuals;        // Manual keyboards from top to bottom.
    std::vector<int> pedalboards;    // Pedalboards from top to bottom.
    std::vector<Stop> stops;
    std::vector<Coupler> couplers;
    std::vector<Expression> expressions;
    std::vector<std::string> generalPistons;
    std::vector<std::string> divisionalPistons;
    std::vector<int> divisionalPistonDivisions;
    std::string crescendoId;
    std::size_t crescendoLevels = 0;
    unsigned banks = 1;
};

// One coherent copy of the console state, published by the control thread.
// Vectors are aligned with the indices of the layout model.
struct ConsoleSnapshot {
    std::uint64_t revision = 0;
    std::shared_ptr<const ConsoleLayoutModel> layout;
    std::vector<bool> stops;
    std::vector<bool> effectiveStops;
    std::vector<bool> couplers;
    std::vector<bool> effectiveCouplers;
    std::vector<bool> tremulants; // Per division.
    std::vector<double> expression;
    std::vector<std::bitset<128>> held;     // Physical keys from the screen and MIDI.
    std::vector<std::bitset<128>> sounding; // Keys sounding through couplers.
    double crescendo = 0;
    std::size_t crescendoLevel = 0;
    unsigned bank = 0;
    std::vector<bool> generalActive;
    std::vector<bool> generalStored;
    std::vector<bool> divisionalActive;
    std::vector<bool> divisionalStored;
    bool setArmed = false;
    bool canNavigate = false;
    bool cancelled = false;

    // MIDI Learn from the console: targets with a learned assignment, and the armed target.
    std::vector<MidiControlTarget> learnedTargets;
    std::optional<MidiControlTarget> learnTarget;

    // Output levels in dB: master volume and the wet/dry balance in effect.
    double gainDb = 0;
    double wetDb = 0;

    // WAV recording of the final mix.
    enum class Recording { Off, Waiting, Recording, Finishing };
    Recording recording = Recording::Off;
    double recordingSeconds = 0;
    bool recordOnFirstNote = false;

    // Application status, independent of the organ.
    bool loading = false;
    bool audioRunning = false;
    std::string status;
    std::string error;
};

std::string divisionLabel(const std::string &id);
std::string couplerLabel(const std::string &played, const std::string &sounding, int semitones);

std::shared_ptr<const ConsoleLayoutModel>
buildLayoutModel(const ConsoleDefinition &definition, std::string organName,
                 std::filesystem::path organPath);

// Fills the console part of a snapshot. Call on the thread that owns the console.
void captureConsoleState(const OrganConsole &console, ConsoleSnapshot &snapshot);

// A progressive sequence for organs without a configured crescendo: foundations first,
// then upperwork, mixtures and reeds, ending with the unison couplers.
std::vector<CrescendoStep> defaultCrescendo(const ConsoleDefinition &definition,
                                            std::size_t levels = 12);
}
