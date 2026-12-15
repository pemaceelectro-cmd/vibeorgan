// ALSA sequencer MIDI backend (Linux replacement for the WinMM backend of the Windows build).
//
// Every opened endpoint owns its own sequencer client and receive thread, so one device that
// stops responding never blocks another. Endpoint IDs use the ALSA client and port names, which
// survive a reconnection, unlike the client and port numbers.
#include "MidiInput.h"

#include <alsa/asoundlib.h>
#include <poll.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <thread>

namespace vpo {
namespace {
constexpr const char *clientName = "VibeOrgan VPO";

struct SeqHandle {
    snd_seq_t *seq = nullptr;
    ~SeqHandle() {
        if (seq)
            snd_seq_close(seq);
    }
    bool open(int mode) {
        if (snd_seq_open(&seq, "default", mode, 0) < 0) {
            seq = nullptr;
            return false;
        }
        snd_seq_set_client_name(seq, clientName);
        return true;
    }
};

unsigned packAddress(int client, int port) {
    return (static_cast<unsigned>(client) << 8) | static_cast<unsigned>(port);
}

bool portExists(snd_seq_t *seq, unsigned address) {
    snd_seq_port_info_t *info = nullptr;
    snd_seq_port_info_alloca(&info);
    return snd_seq_get_any_port_info(seq, static_cast<int>(address >> 8),
                                     static_cast<int>(address & 0xff), info) == 0;
}

class AlsaMidiPort final : public MidiPort {
public:
    explicit AlsaMidiPort(std::shared_ptr<std::atomic<bool>> topologyChanged)
        : topologyChanged_(std::move(topologyChanged)) {}

    bool start(unsigned address) {
        source_ = address;
        if (!handle_.open(SND_SEQ_OPEN_INPUT))
            return false;
        port_ = snd_seq_create_simple_port(handle_.seq, "input",
                                           SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC |
                                               SND_SEQ_PORT_TYPE_APPLICATION);
        if (port_ < 0)
            return false;
        if (snd_seq_connect_from(handle_.seq, port_, static_cast<int>(address >> 8),
                                 static_cast<int>(address & 0xff)) < 0)
            return false;
        // Port and client removal arrive through the system announce port.
        snd_seq_connect_from(handle_.seq, port_, SND_SEQ_CLIENT_SYSTEM,
                             SND_SEQ_PORT_SYSTEM_ANNOUNCE);
        if (snd_midi_event_new(MidiPacket::capacity, &decoder_) < 0)
            return false;
        snd_midi_event_no_status(decoder_, 1);
        snd_seq_nonblock(handle_.seq, 1);
        thread_ = std::thread([this] { receive(); });
        return true;
    }

    ~AlsaMidiPort() override {
        stop_.store(true);
        if (thread_.joinable())
            thread_.join();
        if (decoder_)
            snd_midi_event_free(decoder_);
    }

    bool service() override {
        return !closed_.load();
    }

private:
    void receive() {
        const int count = snd_seq_poll_descriptors_count(handle_.seq, POLLIN);
        std::vector<pollfd> descriptors(static_cast<std::size_t>(std::max(count, 1)));
        snd_seq_poll_descriptors(handle_.seq, descriptors.data(),
                                 static_cast<unsigned>(descriptors.size()), POLLIN);
        while (!stop_.load()) {
            // A short timeout lets the destructor stop the thread promptly.
            if (::poll(descriptors.data(), descriptors.size(), 50) <= 0)
                continue;
            for (;;) {
                snd_seq_event_t *event = nullptr;
                const int result = snd_seq_event_input(handle_.seq, &event);
                if (result == -EAGAIN || result == -EINTR)
                    break;
                if (result == -ENOSPC) {
                    // The kernel queue overflowed: events were dropped.
                    queue.lose();
                    continue;
                }
                if (result < 0 || !event)
                    break;
                handle(*event);
            }
        }
    }

    void handle(const snd_seq_event_t &event) {
        switch (event.type) {
        case SND_SEQ_EVENT_CLIENT_EXIT:
            if (event.data.addr.client == static_cast<int>(source_ >> 8))
                disconnected();
            else
                topologyChanged_->store(true);
            return;
        case SND_SEQ_EVENT_PORT_EXIT:
            if (packAddress(event.data.addr.client, event.data.addr.port) == source_)
                disconnected();
            else
                topologyChanged_->store(true);
            return;
        case SND_SEQ_EVENT_CLIENT_START:
        case SND_SEQ_EVENT_PORT_START:
        case SND_SEQ_EVENT_CLIENT_CHANGE:
        case SND_SEQ_EVENT_PORT_CHANGE:
            topologyChanged_->store(true);
            return;
        case SND_SEQ_EVENT_PORT_SUBSCRIBED:
        case SND_SEQ_EVENT_PORT_UNSUBSCRIBED:
            return;
        case SND_SEQ_EVENT_SYSEX: {
            if (packAddress(event.source.client, event.source.port) != source_)
                return;
            // ALSA may deliver a long frame in several events; the device manager joins them.
            const auto *bytes = static_cast<const std::uint8_t *>(event.data.ext.ptr);
            std::size_t remaining = event.data.ext.len;
            while (remaining) {
                MidiPacket packet;
                packet.longData = true;
                packet.size = std::min(remaining, MidiPacket::capacity);
                std::copy_n(bytes, packet.size, packet.bytes.begin());
                if (!queue.push(packet))
                    return;
                bytes += packet.size;
                remaining -= packet.size;
            }
            return;
        }
        default:
            break;
        }
        if (packAddress(event.source.client, event.source.port) != source_)
            return;
        MidiPacket packet;
        auto copy = event;
        const long size = snd_midi_event_decode(decoder_, packet.bytes.data(),
                                                static_cast<long>(packet.bytes.size()), &copy);
        if (size <= 0)
            return;
        packet.size = static_cast<std::size_t>(size);
        if (midiShortMessageSize(packet.bytes[0]) == packet.size)
            queue.push(packet);
    }

    void disconnected() {
        closed_.store(true);
        topologyChanged_->store(true);
    }

    SeqHandle handle_;
    int port_ = -1;
    unsigned source_ = 0;
    snd_midi_event_t *decoder_ = nullptr;
    std::shared_ptr<std::atomic<bool>> topologyChanged_;
    std::atomic<bool> closed_{false};
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

class AlsaMidiOutput final : public MidiOutputPort {
public:
    bool open(unsigned address) {
        destination_ = address;
        if (!handle_.open(SND_SEQ_OPEN_OUTPUT))
            return false;
        port_ = snd_seq_create_simple_port(handle_.seq, "output",
                                           SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC |
                                               SND_SEQ_PORT_TYPE_APPLICATION);
        if (port_ < 0)
            return false;
        if (snd_seq_connect_to(handle_.seq, port_, static_cast<int>(address >> 8),
                               static_cast<int>(address & 0xff)) < 0)
            return false;
        if (snd_midi_event_new(MidiMessage::maxSysExSize, &encoder_) < 0)
            return false;
        snd_seq_nonblock(handle_.seq, 1);
        return true;
    }

    ~AlsaMidiOutput() override {
        if (encoder_)
            snd_midi_event_free(encoder_);
    }

    Result send(const MidiBytes &bytes) override {
        if (bytes.empty() || bytes.size() > MidiMessage::maxSysExSize ||
            (bytes.front() != 0xf0 && bytes.size() > 3))
            return Result::Disconnected;
        if (!connected())
            return Result::Disconnected;
        snd_midi_event_reset_encode(encoder_);
        snd_seq_event_t event;
        snd_seq_ev_clear(&event);
        const long used = snd_midi_event_encode(encoder_, bytes.data(),
                                                static_cast<long>(bytes.size()), &event);
        if (used <= 0 || event.type == SND_SEQ_EVENT_NONE)
            return Result::Disconnected;
        snd_seq_ev_set_source(&event, port_);
        snd_seq_ev_set_subs(&event);
        snd_seq_ev_set_direct(&event);
        const int result = snd_seq_event_output_direct(handle_.seq, &event);
        if (result >= 0)
            return Result::Sent;
        if (result == -EAGAIN || result == -ENOMEM)
            return Result::Busy;
        closed_ = true;
        return Result::Disconnected;
    }

    bool connected() const override {
        if (closed_)
            return false;
        if (!portExists(handle_.seq, destination_))
            closed_ = true;
        return !closed_;
    }

private:
    SeqHandle handle_;
    int port_ = -1;
    unsigned destination_ = 0;
    snd_midi_event_t *encoder_ = nullptr;
    mutable bool closed_ = false;
};

class SystemMidiBackend final : public MidiBackend {
public:
    SystemMidiBackend() {
        if (!enumerator_.open(SND_SEQ_OPEN_DUPLEX))
            enumerator_.seq = nullptr;
    }

    std::vector<MidiEndpoint> endpoints() override {
        return inputs_.get(*changed_, [this] { return enumerate(false); });
    }

    std::vector<MidiEndpoint> outputEndpoints() override {
        return outputs_.get(*changed_, [this] { return enumerate(true); });
    }

    std::unique_ptr<MidiOutputPort> openOutput(const MidiEndpoint &endpoint) override {
        const auto address = currentAddress(endpoint.id, true);
        if (!address)
            return {};
        auto port = std::make_unique<AlsaMidiOutput>();
        if (port->open(*address))
            return port;
        retryAt_[endpoint.id] = Clock::now() + retryDelay;
        return {};
    }

    std::unique_ptr<MidiPort> open(const MidiEndpoint &endpoint) override {
        const auto address = currentAddress(endpoint.id, false);
        if (!address)
            return {};
        auto port = std::make_unique<AlsaMidiPort>(changed_);
        if (port->start(*address))
            return port;
        retryAt_[endpoint.id] = Clock::now() + retryDelay;
        return {};
    }

private:
    using Clock = std::chrono::steady_clock;
    // Enumeration queries the sequencer, so the control loop reuses it between rescans.
    static constexpr auto rescanInterval = std::chrono::milliseconds(500);
    // A port that failed to open is not retried on every control poll.
    static constexpr auto retryDelay = std::chrono::seconds(1);

    struct CachedEndpoints {
        template <typename Enumerate>
        std::vector<MidiEndpoint> get(std::atomic<bool> &changed, Enumerate enumerate) {
            const auto now = Clock::now();
            if (changed.exchange(false) || now >= validUntil) {
                endpoints = enumerate();
                validUntil = now + rescanInterval;
            }
            return endpoints;
        }
        std::vector<MidiEndpoint> endpoints;
        Clock::time_point validUntil{};
    };

    std::vector<MidiEndpoint> enumerate(bool outputs) {
        std::vector<MidiEndpoint> result;
        if (!enumerator_.seq)
            return result;
        const unsigned wanted = outputs ? SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE
                                        : SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
        std::map<std::string, unsigned> occurrences;
        snd_seq_client_info_t *client = nullptr;
        snd_seq_port_info_t *port = nullptr;
        snd_seq_client_info_alloca(&client);
        snd_seq_port_info_alloca(&port);
        snd_seq_client_info_set_client(client, -1);
        while (snd_seq_query_next_client(enumerator_.seq, client) >= 0) {
            const int id = snd_seq_client_info_get_client(client);
            // The system client only announces topology; VibeOrgan's own clients are skipped.
            if (id == SND_SEQ_CLIENT_SYSTEM ||
                std::string(snd_seq_client_info_get_name(client)) == clientName)
                continue;
            snd_seq_port_info_set_client(port, id);
            snd_seq_port_info_set_port(port, -1);
            while (snd_seq_query_next_port(enumerator_.seq, port) >= 0) {
                if ((snd_seq_port_info_get_capability(port) & wanted) != wanted ||
                    (snd_seq_port_info_get_capability(port) & SND_SEQ_PORT_CAP_NO_EXPORT))
                    continue;
                const std::string clientLabel = snd_seq_client_info_get_name(client);
                const std::string portLabel = snd_seq_port_info_get_name(port);
                const std::string name =
                    portLabel.rfind(clientLabel, 0) == 0 ? portLabel
                                                         : clientLabel + ": " + portLabel;
                const std::string base =
                    std::string(outputs ? "alsa:out:" : "alsa:") + clientLabel + "/" + portLabel;
                result.push_back({base + "#" + std::to_string(++occurrences[base]), name,
                                  packAddress(id, snd_seq_port_info_get_port(port))});
            }
        }
        return result;
    }

    // Client numbers change when devices come and go: resolve the ID against a fresh
    // enumeration so that a stale cached address never opens a different device.
    std::optional<unsigned> currentAddress(const std::string &id, bool outputs) {
        const auto retry = retryAt_.find(id);
        if (retry != retryAt_.end()) {
            if (Clock::now() < retry->second)
                return std::nullopt;
            retryAt_.erase(retry);
        }
        for (const auto &endpoint : enumerate(outputs))
            if (endpoint.id == id)
                return endpoint.address;
        return std::nullopt;
    }

    SeqHandle enumerator_;
    std::shared_ptr<std::atomic<bool>> changed_ = std::make_shared<std::atomic<bool>>(false);
    CachedEndpoints inputs_, outputs_;
    std::map<std::string, Clock::time_point> retryAt_;
};
}

std::unique_ptr<MidiBackend> makeSystemMidiBackend() {
    return std::make_unique<SystemMidiBackend>();
}
}
