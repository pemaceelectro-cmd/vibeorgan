#pragma once

#include <array>
#include <atomic>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace studio {

class MidiInput {
public:
    using Device = std::pair<int, std::string>;
    MidiInput() = default;
    MidiInput(const MidiInput&) = delete;
    MidiInput& operator=(const MidiInput&) = delete;
    ~MidiInput();

    static std::vector<Device> devices();
    void select(int device);
    int selected() const noexcept { return selected_; }
    // Packed MIDI short messages. A negative value signals lost input.
    std::vector<int> poll();

private:
    int selected_ = -1;
#ifdef _WIN32
    void close() noexcept;
    static void CALLBACK receive(HMIDIIN, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR) noexcept;
    HMIDIIN input_ = nullptr;
    std::array<int, 512> events_{};
    std::atomic<unsigned> head_{0}, tail_{0};
    std::atomic<bool> lost_{false};
#endif
};

} // namespace studio
