#include "MidiInput.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <mmddk.h>

#include <algorithm>
#include <atomic>
#endif

namespace vpo {
namespace {
#ifdef _WIN32
std::string utf8(const wchar_t *value) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1)
        return {};
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), size, nullptr, nullptr);
    result.pop_back();
    return result;
}

template <typename Handle>
std::string interfaceId(UINT id, MMRESULT (WINAPI *message)(Handle, UINT, DWORD_PTR, DWORD_PTR)) {
    const auto device = reinterpret_cast<Handle>(static_cast<UINT_PTR>(id));
    DWORD bytes = 0;
    if (message(device, DRV_QUERYDEVICEINTERFACESIZE, reinterpret_cast<DWORD_PTR>(&bytes), 0) !=
            MMSYSERR_NOERROR ||
        bytes < sizeof(wchar_t) || bytes % sizeof(wchar_t) != 0)
        return {};
    std::vector<wchar_t> path(bytes / sizeof(wchar_t) + 1);
    if (message(device, DRV_QUERYDEVICEINTERFACE, reinterpret_cast<DWORD_PTR>(path.data()),
                bytes) != MMSYSERR_NOERROR)
        return {};
    return utf8(path.data());
}

class WinMidiPort final : public MidiPort {
public:
    bool start(unsigned address) {
        if (midiInOpen(&handle_, address, reinterpret_cast<DWORD_PTR>(&receive),
                       reinterpret_cast<DWORD_PTR>(this),
                       CALLBACK_FUNCTION | MIDI_IO_STATUS) != MMSYSERR_NOERROR)
            return false;
        for (auto &buffer : buffers_) {
            buffer.header.lpData = reinterpret_cast<char *>(buffer.bytes.data());
            buffer.header.dwBufferLength = static_cast<DWORD>(buffer.bytes.size());
            buffer.header.dwUser = reinterpret_cast<DWORD_PTR>(&buffer);
            if (midiInPrepareHeader(handle_, &buffer.header, sizeof(MIDIHDR)) != MMSYSERR_NOERROR)
                return false;
            buffer.prepared = true;
            if (midiInAddBuffer(handle_, &buffer.header, sizeof(MIDIHDR)) != MMSYSERR_NOERROR)
                return false;
        }
        return midiInStart(handle_) == MMSYSERR_NOERROR;
    }

    ~WinMidiPort() override {
        if (!handle_)
            return;
        midiInReset(handle_);
        for (auto &buffer : buffers_)
            if (buffer.prepared)
                midiInUnprepareHeader(handle_, &buffer.header, sizeof(MIDIHDR));
        midiInClose(handle_);
    }

    bool service() override {
        if (closed_.load())
            return false;
        for (auto &buffer : buffers_)
            if (buffer.returned.exchange(false, std::memory_order_acq_rel) &&
                midiInAddBuffer(handle_, &buffer.header, sizeof(MIDIHDR)) != MMSYSERR_NOERROR)
                return false;
        return true;
    }

private:
    struct Buffer {
        MIDIHDR header{};
        std::array<std::uint8_t, MidiPacket::capacity> bytes{};
        std::atomic<bool> returned{false};
        bool prepared = false;
    };

    static void CALLBACK receive(HMIDIIN, UINT event, DWORD_PTR instance, DWORD_PTR data,
                                 DWORD_PTR) {
        auto &port = *reinterpret_cast<WinMidiPort *>(instance);
        if (event == MIM_CLOSE) {
            port.closed_.store(true);
        } else if (event == MIM_ERROR) {
            port.queue.lose();
        } else if (event == MIM_DATA || event == MIM_MOREDATA) {
            MidiPacket packet;
            for (unsigned i = 0; i < 3; ++i)
                packet.bytes[i] = static_cast<std::uint8_t>(data >> (8 * i));
            packet.size = midiShortMessageSize(packet.bytes[0]);
            if (packet.size)
                port.queue.push(packet);
        } else if (event == MIM_LONGDATA || event == MIM_LONGERROR) {
            const auto &header = *reinterpret_cast<const MIDIHDR *>(data);
            auto &buffer = *reinterpret_cast<Buffer *>(header.dwUser);
            if (event == MIM_LONGERROR || header.dwBytesRecorded > buffer.bytes.size()) {
                port.queue.lose();
            } else if (header.dwBytesRecorded) {
                MidiPacket packet;
                packet.longData = true;
                packet.size = header.dwBytesRecorded;
                std::copy_n(buffer.bytes.begin(), packet.size, packet.bytes.begin());
                port.queue.push(packet);
            }
            buffer.returned.store(true, std::memory_order_release);
        }
    }

    HMIDIIN handle_ = nullptr;
    std::atomic<bool> closed_{false};
    std::array<Buffer, 32> buffers_;
};

class WinMidiOutput final : public MidiOutputPort {
public:
    bool open(unsigned address) {
        return midiOutOpen(&handle_, address, reinterpret_cast<DWORD_PTR>(&receive),
                           reinterpret_cast<DWORD_PTR>(this),
                           CALLBACK_FUNCTION) == MMSYSERR_NOERROR;
    }

    ~WinMidiOutput() override {
        if (!handle_)
            return;
        midiOutReset(handle_);
        if (prepared_)
            midiOutUnprepareHeader(handle_, &header_, sizeof(header_));
        midiOutClose(handle_);
    }

    Result send(const MidiBytes &bytes) override {
        if (bytes.empty() || bytes.size() > buffer_.size() ||
            (bytes.front() != 0xf0 && bytes.size() > 3))
            return Result::Disconnected;
        if (prepared_) {
            if (!done_.load(std::memory_order_acquire))
                return Result::Busy;
            const auto result = midiOutUnprepareHeader(handle_, &header_, sizeof(header_));
            if (result != MMSYSERR_NOERROR)
                return outcome(result);
            prepared_ = false;
        }
        if (bytes.front() != 0xf0) {
            DWORD word = 0;
            for (std::size_t i = 0; i < bytes.size(); ++i)
                word |= static_cast<DWORD>(bytes[i]) << (8 * i);
            return outcome(midiOutShortMsg(handle_, word));
        }
        std::copy(bytes.begin(), bytes.end(), buffer_.begin());
        header_ = {};
        header_.lpData = reinterpret_cast<char *>(buffer_.data());
        header_.dwBufferLength = static_cast<DWORD>(bytes.size());
        const auto result = midiOutPrepareHeader(handle_, &header_, sizeof(header_));
        if (result != MMSYSERR_NOERROR)
            return outcome(result);
        prepared_ = true;
        done_.store(false, std::memory_order_relaxed);
        const auto submitted = midiOutLongMsg(handle_, &header_, sizeof(header_));
        if (submitted != MMSYSERR_NOERROR)
            done_.store(true, std::memory_order_release);
        return outcome(submitted);
    }

private:
    static void CALLBACK receive(HMIDIOUT, UINT message, DWORD_PTR instance, DWORD_PTR, DWORD_PTR) {
        if (message == MOM_DONE) {
            auto &port = *reinterpret_cast<WinMidiOutput *>(instance);
            port.done_.store(true, std::memory_order_release);
        }
    }

    static Result outcome(MMRESULT result) {
        if (result == MMSYSERR_NOERROR)
            return Result::Sent;
        if (result == MIDIERR_STILLPLAYING || result == MIDIERR_NOTREADY)
            return Result::Busy;
        return Result::Disconnected;
    }

    HMIDIOUT handle_ = nullptr;
    MIDIHDR header_{};
    std::atomic<bool> done_{true};
    bool prepared_ = false;
    std::array<std::uint8_t, MidiMessage::maxSysExSize> buffer_{};
};
#endif

class SystemMidiBackend final : public MidiBackend {
public:
    std::vector<MidiEndpoint> endpoints() override {
        std::vector<MidiEndpoint> result;
#ifdef _WIN32
        std::map<std::string, unsigned> occurrences;
        const auto count = midiInGetNumDevs();
        for (UINT address = 0; address < count; ++address) {
            MIDIINCAPSW caps{};
            if (midiInGetDevCapsW(address, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
                continue;
            auto name = utf8(caps.szPname);
            const auto path = interfaceId(address, midiInMessage);
            const auto base = path.empty() ? "winmm:product:" + std::to_string(caps.wMid) + "/" +
                                                 std::to_string(caps.wPid) + "/" + name
                                           : "winmm:interface:" + path;
            result.push_back(
                {base + "#" + std::to_string(++occurrences[base]), std::move(name), address});
        }
#endif
        return result;
    }

    std::vector<MidiEndpoint> outputEndpoints() override {
        std::vector<MidiEndpoint> result;
#ifdef _WIN32
        std::map<std::string, unsigned> occurrences;
        const auto count = midiOutGetNumDevs();
        for (UINT address = 0; address < count; ++address) {
            MIDIOUTCAPSW caps{};
            if (midiOutGetDevCapsW(address, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
                continue;
            auto name = utf8(caps.szPname);
            const auto path = interfaceId(address, midiOutMessage);
            const auto base = path.empty() ? "winmm:out:product:" + std::to_string(caps.wMid) +
                                                 "/" + std::to_string(caps.wPid) + "/" + name
                                           : "winmm:out:interface:" + path;
            result.push_back(
                {base + "#" + std::to_string(++occurrences[base]), std::move(name), address});
        }
#endif
        return result;
    }

    std::unique_ptr<MidiOutputPort> openOutput(const MidiEndpoint &endpoint) override {
#ifdef _WIN32
        auto port = std::make_unique<WinMidiOutput>();
        if (port->open(endpoint.address))
            return port;
#else
        (void)endpoint;
#endif
        return {};
    }

    std::unique_ptr<MidiPort> open(const MidiEndpoint &endpoint) override {
#ifdef _WIN32
        auto port = std::make_unique<WinMidiPort>();
        if (port->start(endpoint.address))
            return port;
#else
        (void)endpoint;
#endif
        return {};
    }
};
}

std::unique_ptr<MidiBackend> makeSystemMidiBackend() {
    return std::make_unique<SystemMidiBackend>();
}
}
