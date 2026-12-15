#pragma once

#include <array>
#include <atomic>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace studio {

// Live MIDI input from one ALSA sequencer port. A receive thread fills a lock-free ring that
// the control thread drains with poll().
class MidiInput {
public:
    using Device = std::pair<int, std::string>;
    MidiInput() = default;
    MidiInput(const MidiInput&) = delete;
    MidiInput& operator=(const MidiInput&) = delete;
    ~MidiInput();

    // Index -1 is "Disabled". Other indexes are valid until the next call to devices().
    static std::vector<Device> devices();
    void select(int device);
    int selected() const noexcept { return selected_; }
    // Packed MIDI short messages. A negative value signals lost input.
    std::vector<int> poll();

private:
    void close() noexcept;
    void receive() noexcept;
    void push(int event) noexcept;

    int selected_ = -1;
    void* seq_ = nullptr;
    int port_ = -1;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::array<int, 512> events_{};
    std::atomic<unsigned> head_{0}, tail_{0};
    std::atomic<bool> lost_{false};
};

} // namespace studio
