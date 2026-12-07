#include "MidiInput.h"

#include <utility>

namespace vpo {
std::size_t midiShortMessageSize(std::uint8_t status) {
    if (status >= 0x80 && status < 0xf0) {
        const auto kind = status >> 4;
        return kind == 12 || kind == 13 ? 2 : 3;
    }
    switch (status) {
    case 0xf1:
    case 0xf3:
        return 2;
    case 0xf2:
        return 3;
    case 0xf6:
    case 0xf8:
    case 0xfa:
    case 0xfb:
    case 0xfc:
    case 0xfe:
    case 0xff:
        return 1;
    default:
        return 0;
    }
}

bool MidiCommandQueue::push(const MidiPacket &packet) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (count_ == packets_.size() || packet.size > packet.bytes.size())
        lost_ = true;
    if (lost_)
        return false;
    packets_[(head_ + count_) % packets_.size()] = packet;
    ++count_;
    return true;
}

void MidiCommandQueue::lose() {
    std::lock_guard<std::mutex> lock(mutex_);
    lost_ = true;
}

void MidiCommandQueue::discard() {
    std::lock_guard<std::mutex> lock(mutex_);
    head_ = count_ = 0;
    lost_ = false;
}

MidiCommandQueue::Result MidiCommandQueue::pop(MidiPacket &packet) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (lost_) {
        head_ = count_ = 0;
        lost_ = false;
        return Result::Lost;
    }
    if (!count_)
        return Result::Empty;
    packet = packets_[head_];
    head_ = (head_ + 1) % packets_.size();
    --count_;
    return Result::Packet;
}

MidiDeviceManager::MidiDeviceManager(MidiBackend &backend, MidiRouter &router)
    : backend_(backend), router_(router) {}

MidiDeviceManager::~MidiDeviceManager() {
    for (const auto &connection : connections_)
        router_.recover(connection.first);
}

void MidiDeviceManager::panic() {
    for (auto &[id, connection] : connections_) {
        connection.port->queue.discard();
        connection.sysex.clear();
    }
    router_.recoverAll();
}

void MidiDeviceManager::poll() {
    const auto endpoints = backend_.endpoints();
    for (auto it = connections_.begin(); it != connections_.end();) {
        // Endpoint addresses can shift when another device is removed: match by ID only.
        // A removed and reinserted device is detected by its port's service().
        bool present = false;
        for (const auto &endpoint : endpoints)
            if (endpoint.id == it->first)
                present = true;
        if (present && it->second.port->service()) {
            ++it;
        } else {
            router_.recover(it->first);
            it = connections_.erase(it);
        }
    }
    for (const auto &endpoint : endpoints) {
        if (connections_.count(endpoint.id))
            continue;
        if (auto port = backend_.open(endpoint))
            connections_.emplace(endpoint.id, Connection{std::move(port), {}});
    }
    for (auto &[id, connection] : connections_) {
        // A busy device cannot monopolize one poll.
        for (unsigned i = 0; i < 256; ++i) {
            MidiPacket packet;
            switch (connection.port->queue.pop(packet)) {
            case MidiCommandQueue::Result::Empty:
                i = 256;
                break;
            case MidiCommandQueue::Result::Lost:
                ++inputLosses_;
                connection.sysex.clear();
                router_.recover(id);
                break;
            case MidiCommandQueue::Result::Packet:
                decode(id, connection, packet);
                break;
            }
        }
    }
}

void MidiDeviceManager::decode(const std::string &id, Connection &connection,
                               const MidiPacket &packet) {
    if (packet.longData) {
        auto &frame = connection.sysex;
        for (std::size_t i = 0; i < packet.size; ++i) {
            const auto byte = packet.bytes[i];
            if (byte >= 0xf8) {
                if (inputFilter_ && midiShortMessageSize(byte))
                    inputFilter_(id, MidiBytes{byte});
                continue;
            }
            if (byte == 0xf0) {
                frame.assign(1, byte);
            } else if (!frame.empty()) {
                if (frame.size() >= MidiMessage::maxSysExSize || (byte >= 0x80 && byte != 0xf7)) {
                    frame.clear();
                    continue;
                }
                frame.push_back(byte);
                if (byte == 0xf7) {
                    if (!inputFilter_ || inputFilter_(id, frame))
                        router_.route({id, -1, MidiType::SysEx, -1, 127, 127, std::move(frame)});
                    frame.clear();
                }
            }
        }
        return;
    }
    if (packet.size == 0)
        return;
    const auto status = packet.bytes[0];
    const auto length = midiShortMessageSize(status);
    if (packet.size != length || (length >= 2 && packet.bytes[1] >= 128) ||
        (length == 3 && packet.bytes[2] >= 128))
        return;
    if (inputFilter_ &&
        !inputFilter_(id, MidiBytes(packet.bytes.begin(), packet.bytes.begin() + length)))
        return;
    if (status >= 0xf0)
        return;
    const int kind = status >> 4;
    constexpr MidiType types[] = {MidiType::NoteOff,       MidiType::NoteOn,
                                  MidiType::PolyPressure,  MidiType::ControlChange,
                                  MidiType::ProgramChange, MidiType::ChannelPressure,
                                  MidiType::PitchBend};
    const int first = packet.bytes[1];
    const int second = packet.bytes[2];
    MidiMessage message{id, status & 15, types[kind - 8], first, second};
    if (kind == 12)
        message.value = first;
    else if (kind == 13 || kind == 14) {
        message.number = -1;
        message.value = first;
        if (kind == 14) {
            message.value += second * 128;
            message.maximum = 16383;
        }
    }
    router_.route(std::move(message));
}

struct SimulatedMidiBackend::Port : MidiPort {
    explicit Port(std::shared_ptr<MidiPort *> receiver) : receiver(std::move(receiver)) {
        *this->receiver = this;
    }
    ~Port() override {
        *receiver = nullptr;
    }
    // The device entry shares the receiver while it is connected.
    bool service() override {
        return receiver.use_count() > 1;
    }
    std::shared_ptr<MidiPort *> receiver;
};

void SimulatedMidiBackend::connect(std::string id, std::string name) {
    if (name.empty())
        name = id;
    devices_.try_emplace(
        id, Device{{id, std::move(name), nextAddress_++}, std::make_shared<MidiPort *>(nullptr)});
}

void SimulatedMidiBackend::disconnect(const std::string &id) {
    devices_.erase(id);
}

bool SimulatedMidiBackend::send(const std::string &id, const MidiPacket &packet) {
    const auto device = devices_.find(id);
    return device != devices_.end() && *device->second.receiver &&
           (*device->second.receiver)->queue.push(packet);
}

std::vector<MidiEndpoint> SimulatedMidiBackend::endpoints() {
    std::vector<MidiEndpoint> result;
    for (const auto &entry : devices_)
        result.push_back(entry.second.endpoint);
    return result;
}

std::unique_ptr<MidiPort> SimulatedMidiBackend::open(const MidiEndpoint &endpoint) {
    const auto found = devices_.find(endpoint.id);
    if (found == devices_.end() || found->second.endpoint.address != endpoint.address ||
        *found->second.receiver)
        return {};
    return std::make_unique<Port>(found->second.receiver);
}

struct SimulatedMidiBackend::Output {
    struct Port : MidiOutputPort {
        explicit Port(std::shared_ptr<Output> output) : output(std::move(output)) {}
        Result send(const MidiBytes &bytes) override {
            if (!output->connected)
                return Result::Disconnected;
            output->messages.push_back(bytes);
            return Result::Sent;
        }
        bool connected() const override {
            return output->connected;
        }
        std::shared_ptr<Output> output;
    };
    MidiEndpoint endpoint;
    bool connected = true;
    std::vector<MidiBytes> messages;
};

void SimulatedMidiBackend::connectOutput(std::string id, std::string name) {
    if (outputs_.count(id))
        return;
    if (name.empty())
        name = id;
    auto output = std::make_shared<Output>();
    output->endpoint = {id, std::move(name), nextAddress_++};
    outputs_.emplace(std::move(id), std::move(output));
}

void SimulatedMidiBackend::disconnectOutput(const std::string &id) {
    const auto found = outputs_.find(id);
    if (found != outputs_.end()) {
        found->second->connected = false;
        outputs_.erase(found);
    }
}

std::vector<MidiBytes> SimulatedMidiBackend::takeOutput(const std::string &id) {
    const auto found = outputs_.find(id);
    if (found == outputs_.end())
        return {};
    return std::exchange(found->second->messages, {});
}

std::vector<MidiEndpoint> SimulatedMidiBackend::outputEndpoints() {
    std::vector<MidiEndpoint> endpoints;
    for (const auto &[id, output] : outputs_)
        endpoints.push_back(output->endpoint);
    return endpoints;
}

std::unique_ptr<MidiOutputPort> SimulatedMidiBackend::openOutput(const MidiEndpoint &endpoint) {
    const auto found = outputs_.find(endpoint.id);
    if (found == outputs_.end() || found->second->endpoint.address != endpoint.address)
        return {};
    return std::make_unique<Output::Port>(found->second);
}
}
