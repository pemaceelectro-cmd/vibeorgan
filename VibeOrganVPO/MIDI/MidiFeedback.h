#pragma once

#include "MidiInput.h"

#include <chrono>
#include <deque>

namespace vpo {
using MidiClock = std::chrono::steady_clock;
bool validMidiFrame(const MidiBytes &bytes);

struct MidiMonitorEntry {
    enum class Direction { Input, Output };
    MidiClock::time_point time;
    Direction direction;
    std::string endpoint;
    MidiBytes bytes;
    bool echo = false;
};

// Render a readable direction, endpoint, and hexadecimal wire message.
std::string formatMidiMonitorEntry(const MidiMonitorEntry &entry);

// Bounded history, oldest first, owned by the MIDI control thread.
class MidiMonitor {
public:
    explicit MidiMonitor(std::size_t capacity = 256) : capacity_(capacity) {}
    void record(MidiMonitorEntry entry);
    const std::deque<MidiMonitorEntry> &history() const {
        return entries_;
    }
    void clear() {
        entries_.clear();
    }

private:
    std::size_t capacity_;
    std::deque<MidiMonitorEntry> entries_;
};

struct MidiFeedbackMapping {
    std::string output;
    std::optional<std::string> echoInput;
    // Return the complete MIDI frame for the current state, or an empty frame to skip.
    // The encoder can implement a device-specific SysEx protocol.
    std::function<MidiBytes()> encode;
    // Optional expected reply when an endpoint echoes a different frame.
    std::function<MidiBytes(const MidiBytes &)> echoFrame;
};

struct MidiFeedbackOptions {
    std::chrono::milliseconds spacing{2};
    std::chrono::milliseconds echoWindow{100};
};

// Create and poll on the MIDI/console control thread. Backend and monitor outlive feedback.
class MidiFeedback {
public:
    using MappingId = std::uint64_t;
    using Clock = std::function<MidiClock::time_point()>;
    MidiFeedback(MidiBackend &backend, MidiMonitor &monitor, MidiFeedbackOptions options = {},
                 Clock clock = MidiClock::now);

    MappingId addMapping(MidiFeedbackMapping mapping);
    bool removeMapping(MappingId id);
    bool hasMapping(MappingId id) const { return bindings_.count(id); }
    void synchronize();
    void poll();
    // Connect this to MidiDeviceManager::setInputFilter. Echoes remain visible in the monitor.
    bool acceptInput(const std::string &endpoint, const MidiBytes &bytes);

private:
    struct Binding {
        MidiFeedbackMapping mapping;
        MidiBytes sent;
    };
    struct Connection {
        unsigned address;
        std::unique_ptr<MidiOutputPort> port;
    };
    struct Echo {
        std::string endpoint;
        MidiBytes bytes;
        MidiClock::time_point expires;
    };

    void updateConnections();
    void invalidate(const std::string &endpoint);
    void expireEchoes(MidiClock::time_point now);

    MidiBackend &backend_;
    MidiMonitor &monitor_;
    MidiFeedbackOptions options_;
    Clock clock_;
    std::map<MappingId, Binding> bindings_;
    std::map<std::string, Connection> connections_;
    std::deque<Echo> echoes_;
    MappingId nextId_ = 1;
    MappingId lastServed_ = 0;
    std::optional<MidiClock::time_point> nextSend_;
};
}
