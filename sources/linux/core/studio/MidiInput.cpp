#include "MidiInput.h"

#include <alsa/asoundlib.h>
#include <poll.h>

#include <stdexcept>

namespace studio {
namespace {
constexpr const char* clientName = "VibeOrgan Studio";

struct Port { int client, port; std::string name; };

// Readable ports of every client except the system client and Studio itself.
std::vector<Port> enumerate() {
    std::vector<Port> result;
    snd_seq_t* seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, 0) < 0) return result;
    snd_seq_client_info_t* client = nullptr;
    snd_seq_port_info_t* port = nullptr;
    snd_seq_client_info_alloca(&client);
    snd_seq_port_info_alloca(&port);
    snd_seq_client_info_set_client(client, -1);
    constexpr unsigned wanted = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
    while (snd_seq_query_next_client(seq, client) >= 0) {
        const int id = snd_seq_client_info_get_client(client);
        const std::string clientLabel = snd_seq_client_info_get_name(client);
        if (id == SND_SEQ_CLIENT_SYSTEM || clientLabel == clientName) continue;
        snd_seq_port_info_set_client(port, id);
        snd_seq_port_info_set_port(port, -1);
        while (snd_seq_query_next_port(seq, port) >= 0) {
            const auto caps = snd_seq_port_info_get_capability(port);
            if ((caps & wanted) != wanted || (caps & SND_SEQ_PORT_CAP_NO_EXPORT)) continue;
            const std::string portLabel = snd_seq_port_info_get_name(port);
            result.push_back({id, snd_seq_port_info_get_port(port),
                              portLabel.rfind(clientLabel, 0) == 0 ? portLabel
                                                                   : clientLabel + ": " + portLabel});
        }
    }
    snd_seq_close(seq);
    return result;
}
}

MidiInput::~MidiInput() { close(); }

std::vector<MidiInput::Device> MidiInput::devices() {
    std::vector<Device> result{{-1, "Disabled"}};
    int index = 0;
    for (auto& port : enumerate()) result.emplace_back(index++, std::move(port.name));
    return result;
}

void MidiInput::select(int device) {
    if (device == selected_) return;
    if (device < -1) throw std::runtime_error("Invalid MIDI input");
    if (device == -1) {
        close();
        return;
    }
    const auto ports = enumerate();
    if (device >= static_cast<int>(ports.size()))
        throw std::runtime_error("Cannot open MIDI input. Check that the device is connected and available.");
    // Open before switching so a busy device cannot interrupt the current input.
    snd_seq_t* seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, 0) < 0)
        throw std::runtime_error("Cannot open the ALSA sequencer");
    snd_seq_set_client_name(seq, clientName);
    const int port = snd_seq_create_simple_port(seq, "input",
        SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    const auto& source = ports[static_cast<std::size_t>(device)];
    if (port < 0 || snd_seq_connect_from(seq, port, source.client, source.port) < 0) {
        snd_seq_close(seq);
        throw std::runtime_error("Cannot open MIDI input. Check that the device is connected and available.");
    }
    snd_seq_nonblock(seq, 1);
    close();
    seq_ = seq;
    port_ = port;
    stop_.store(false);
    thread_ = std::thread([this] { receive(); });
    selected_ = device;
}

std::vector<int> MidiInput::poll() {
    std::vector<int> result;
    auto tail = tail_.load(std::memory_order_relaxed);
    const auto head = head_.load(std::memory_order_acquire);
    if (lost_.exchange(false, std::memory_order_acq_rel)) {
        tail_.store(head, std::memory_order_release);
        return {-1};
    }
    while (tail != head) {
        result.push_back(events_[tail]);
        tail = (tail + 1) % events_.size();
    }
    tail_.store(tail, std::memory_order_release);
    return result;
}

void MidiInput::close() noexcept {
    stop_.store(true);
    if (thread_.joinable()) thread_.join();
    if (seq_) snd_seq_close(static_cast<snd_seq_t*>(seq_));
    seq_ = nullptr;
    port_ = -1;
    selected_ = -1;
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
    lost_.store(false, std::memory_order_relaxed);
}

void MidiInput::push(int event) noexcept {
    const int type = event & 0xf0;
    if (type != 0x80 && type != 0x90 && type != 0xb0) return;
    const auto head = head_.load(std::memory_order_relaxed);
    const auto next = (head + 1) % events_.size();
    if (next == tail_.load(std::memory_order_acquire)) {
        lost_.store(true, std::memory_order_release);
        return;
    }
    events_[head] = event;
    head_.store(next, std::memory_order_release);
}

void MidiInput::receive() noexcept {
    auto* seq = static_cast<snd_seq_t*>(seq_);
    pollfd descriptor{};
    snd_seq_poll_descriptors(seq, &descriptor, 1, POLLIN);
    while (!stop_.load()) {
        if (::poll(&descriptor, 1, 50) <= 0) continue;
        for (;;) {
            snd_seq_event_t* event = nullptr;
            const int result = snd_seq_event_input(seq, &event);
            if (result == -ENOSPC) { lost_.store(true, std::memory_order_release); continue; }
            if (result < 0 || !event) break;
            const auto& note = event->data.note;
            const auto& control = event->data.control;
            switch (event->type) {
            case SND_SEQ_EVENT_NOTEON:
                push((0x90 | note.channel) | (note.note << 8) | (note.velocity << 16));
                break;
            case SND_SEQ_EVENT_NOTEOFF:
                push((0x80 | note.channel) | (note.note << 8) | (note.velocity << 16));
                break;
            case SND_SEQ_EVENT_CONTROLLER:
                push((0xb0 | control.channel) | ((control.param & 0x7f) << 8) |
                     ((control.value & 0x7f) << 16));
                break;
            default:
                break;
            }
        }
    }
}

} // namespace studio
