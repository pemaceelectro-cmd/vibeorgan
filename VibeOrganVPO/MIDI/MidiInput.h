#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace vpo {
enum class MidiType {
    NoteOff,
    NoteOn,
    PolyPressure,
    ControlChange,
    ProgramChange,
    ChannelPressure,
    PitchBend,
    BankSelect,
    Rpn,
    Nrpn,
    SysEx,
    AllSoundOff,
    ResetAllControllers,
    AllNotesOff
};

struct MidiMessage {
    static constexpr std::size_t maxSysExSize = 4096;
    std::string device;
    int channel = -1; // Zero-based. System exclusive messages have no channel.
    MidiType type = MidiType::NoteOff;
    int number = -1;
    int value = 0;
    int maximum = 127;
    std::vector<std::uint8_t> sysex; // Includes F0 and F7.
    bool relative = false;           // RPN/NRPN Data Increment or Decrement.
};

enum class MidiMode {
    Momentary,
    Toggle,
    ExplicitOnOff,
    Continuous,
    Increment,
    Decrement,
    ValueRange,
    PressOnly,
    ReleaseOnly
};

enum class MidiEdge { Rising, Falling };

struct MidiRule {
    std::optional<std::string> device;
    std::optional<int> channel;
    std::optional<MidiType> type; // Omit to match any message type.
    std::optional<int> number;
    std::optional<int> value;
    int minimum = -1;
    int maximum = 16383;
    std::optional<MidiEdge> edge;
    // Exact framed SysEx pattern. One optional byte is a 7-bit value wildcard.
    std::vector<std::uint8_t> sysex;
    std::optional<std::size_t> sysexValueByte;
    MidiMode mode = MidiMode::Momentary;
    std::optional<bool> explicitState; // Fixed output for ExplicitOnOff, when configured.
    double step = 1.0 / 127;
};

struct MidiMapping : MidiRule {
    std::function<double()> read;
    std::function<void(double)> write;
};

struct MidiManual {
    std::string division;
    std::optional<std::string> device;
    std::optional<int> channel;
    int low = 0;
    int high = 127;
    int transpose = 0;
};

class MidiInputState {
public:
    bool active(const std::string &device, int channel, int note) const;

private:
    friend class MidiRouter;
    struct Channel {
        std::bitset<128> notes;
        int bankMsb = 0;
        int bankLsb = 0;
        int parameterMsb = 127;
        int parameterLsb = 127;
        bool parameterMsbSet = false;
        bool parameterLsbSet = false;
        int dataMsb = 0;
        int dataLsb = 0;
        MidiType parameter = MidiType::Rpn;
    };
    std::map<std::string, std::array<Channel, 16>> devices_;
};

// Configuration, routing and actions run on the serialized control thread.
class MidiRouter {
public:
    using KeyAction = std::function<void(const std::string &, int, bool)>;
    using Observer = std::function<void(const MidiMessage &)>;
    using BindingId = std::uint64_t;
    explicit MidiRouter(KeyAction keyAction);
    BindingId addManual(MidiManual manual);
    BindingId addMapping(MidiMapping mapping);
    bool removeBinding(BindingId id);
    bool hasBinding(BindingId id) const { return manuals_.count(id) || bindings_.count(id); }
    std::vector<BindingId> conflicts(const MidiManual &manual) const;
    std::vector<BindingId> conflicts(const MidiRule &mapping) const;
    void setObserver(Observer observer) { observer_ = std::move(observer); }
    void route(MidiMessage message);
    void recover(const std::string &device);
    void recoverAll();
    const MidiInputState &state() const noexcept {
        return state_;
    }

private:
    using Source = std::tuple<std::string, int, MidiType, int>;
    struct Binding {
        MidiMapping mapping;
        std::map<Source, int> previous;
        std::set<Source> held;
    };
    void dispatch(const MidiMessage &message);
    void controllers(const MidiMessage &message, MidiInputState::Channel &state);
    void note(const MidiMessage &message, MidiInputState::Channel &state);
    void reset(const std::string &device, int channel, bool notes, bool controls);
    using Key = std::pair<std::string, int>;
    std::set<Key> keysFor(const std::string &device, int channel, int note) const;
    void refreshKeys();

    KeyAction keyAction_;
    MidiInputState state_;
    Observer observer_;
    BindingId nextId_ = 1;
    std::map<BindingId, MidiManual> manuals_;
    std::map<BindingId, Binding> bindings_;
    std::map<Key, unsigned> keyOwners_;
};

struct MidiPacket {
    static constexpr std::size_t capacity = 256;
    std::array<std::uint8_t, capacity> bytes{};
    std::size_t size = 0;
    bool longData = false;
};

// Multiple producer callbacks and one polling consumer per port, all outside audio.
class MidiCommandQueue {
public:
    enum class Result { Empty, Packet, Lost };
    bool push(const MidiPacket &packet);
    void lose();
    void discard();
    Result pop(MidiPacket &packet);

private:
    std::mutex mutex_;
    std::array<MidiPacket, 256> packets_;
    std::size_t head_ = 0;
    std::size_t count_ = 0;
    bool lost_ = false;
};

struct MidiEndpoint {
    std::string id;
    std::string name;
    unsigned address = 0;
};

class MidiPort {
public:
    virtual ~MidiPort() = default;
    // Return false once the device has gone, so the manager releases its keys.
    virtual bool service() {
        return true;
    }
    MidiCommandQueue queue;
};

using MidiBytes = std::vector<std::uint8_t>;
std::size_t midiShortMessageSize(std::uint8_t status);

class MidiOutputPort {
public:
    enum class Result { Sent, Busy, Disconnected };
    virtual ~MidiOutputPort() = default;
    // bytes contains one complete MIDI message.
    virtual Result send(const MidiBytes &bytes) = 0;
    // False once the device has gone; the connection is then reopened by endpoint ID.
    virtual bool connected() const {
        return true;
    }
};

class MidiBackend {
public:
    virtual ~MidiBackend() = default;
    virtual std::vector<MidiEndpoint> endpoints() = 0;
    virtual std::unique_ptr<MidiPort> open(const MidiEndpoint &endpoint) = 0;
    virtual std::vector<MidiEndpoint> outputEndpoints() { return {}; }
    virtual std::unique_ptr<MidiOutputPort> openOutput(const MidiEndpoint &) { return {}; }
};

std::unique_ptr<MidiBackend> makeSystemMidiBackend();

class MidiDeviceManager {
public:
    // The backend and router outlive the manager. Poll periodically on their owner thread.
    MidiDeviceManager(MidiBackend &backend, MidiRouter &router);
    ~MidiDeviceManager();
    void poll();
    void panic();
    // Input batches dropped by a full port queue or a driver error since construction.
    // Each loss released the keys held by that endpoint.
    std::uint64_t inputLosses() const noexcept {
        return inputLosses_;
    }
    // Return false to suppress routing, for example when receiving a feedback echo.
    using InputFilter = std::function<bool(const std::string &, const MidiBytes &)>;
    void setInputFilter(InputFilter filter) { inputFilter_ = std::move(filter); }

private:
    struct Connection {
        std::unique_ptr<MidiPort> port;
        std::vector<std::uint8_t> sysex;
    };
    void decode(const std::string &id, Connection &connection, const MidiPacket &packet);

    MidiBackend &backend_;
    MidiRouter &router_;
    InputFilter inputFilter_;
    std::map<std::string, Connection> connections_;
    std::uint64_t inputLosses_ = 0;
};

// Topology and injection are controlled by the test thread.
class SimulatedMidiBackend : public MidiBackend {
public:
    void connect(std::string id, std::string name = {});
    void disconnect(const std::string &id);
    bool send(const std::string &id, const MidiPacket &packet);
    std::vector<MidiEndpoint> endpoints() override;
    std::unique_ptr<MidiPort> open(const MidiEndpoint &endpoint) override;

    void connectOutput(std::string id, std::string name = {});
    void disconnectOutput(const std::string &id);
    std::vector<MidiBytes> takeOutput(const std::string &id);
    std::vector<MidiEndpoint> outputEndpoints() override;
    std::unique_ptr<MidiOutputPort> openOutput(const MidiEndpoint &endpoint) override;

private:
    struct Port;
    struct Output;
    std::map<std::string, std::shared_ptr<Output>> outputs_;
    struct Device {
        MidiEndpoint endpoint;
        std::shared_ptr<MidiPort *> receiver;
    };
    unsigned nextAddress_ = 0;
    std::map<std::string, Device> devices_;
};
}
