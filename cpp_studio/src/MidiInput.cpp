#include "MidiInput.h"

#include <stdexcept>

namespace studio {

MidiInput::~MidiInput() {
#ifdef _WIN32
    close();
#endif
}

std::vector<MidiInput::Device> MidiInput::devices() {
    std::vector<Device> result{{-1, "Disabled"}};
#ifdef _WIN32
    const auto count = midiInGetNumDevs();
    for (UINT id = 0; id < count; ++id) {
        MIDIINCAPSW caps{};
        if (midiInGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) continue;
        char name[sizeof(caps.szPname) * 2]{};
        if (WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, name, sizeof(name), nullptr, nullptr))
            result.emplace_back(static_cast<int>(id), name);
    }
#endif
    return result;
}

void MidiInput::select(int device) {
    if (device == selected_) return;
#ifdef _WIN32
    if (device < -1) throw std::runtime_error("Invalid MIDI input");
    if (device == -1) {
        close();
        return;
    }
    // Open before switching so a busy device cannot interrupt the current input.
    HMIDIIN next = nullptr;
    if (midiInOpen(&next, device, reinterpret_cast<DWORD_PTR>(&receive),
                   reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION) != MMSYSERR_NOERROR)
        throw std::runtime_error("Cannot open MIDI input. Check that the device is connected and available.");
    close();
    input_ = next;
    if (midiInStart(input_) != MMSYSERR_NOERROR) {
        close();
        throw std::runtime_error("Cannot start MIDI input");
    }
    selected_ = device;
#else
    throw std::runtime_error("Live MIDI input is available on Windows");
#endif
}

std::vector<int> MidiInput::poll() {
    std::vector<int> result;
#ifdef _WIN32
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
#endif
    return result;
}

#ifdef _WIN32
void MidiInput::close() noexcept {
    if (input_) {
        midiInStop(input_);
        midiInReset(input_);
        midiInClose(input_);
        input_ = nullptr;
    }
    selected_ = -1;
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
    lost_.store(false, std::memory_order_relaxed);
}

void CALLBACK MidiInput::receive(HMIDIIN, UINT message, DWORD_PTR instance,
                                 DWORD_PTR data, DWORD_PTR) noexcept {
    if (message != MIM_DATA && message != MIM_ERROR) return;
    auto& self = *reinterpret_cast<MidiInput*>(instance);
    if (message == MIM_ERROR) {
        self.lost_.store(true, std::memory_order_release);
        return;
    }
    const int type = data & 0xf0;
    if (type != 0x80 && type != 0x90 && type != 0xb0) return;
    const auto head = self.head_.load(std::memory_order_relaxed);
    const auto next = (head + 1) % self.events_.size();
    if (next == self.tail_.load(std::memory_order_acquire)) {
        self.lost_.store(true, std::memory_order_release);
        return;
    }
    self.events_[head] = static_cast<int>(data & 0xffffff);
    self.head_.store(next, std::memory_order_release);
}
#endif

} // namespace studio
