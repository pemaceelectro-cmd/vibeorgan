#include "MidiInput.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <mmddk.h>

#include <algorithm>
#endif

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <optional>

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
    explicit WinMidiPort(std::shared_ptr<std::atomic<bool>> topologyChanged)
        : topologyChanged_(std::move(topologyChanged)) {}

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
            port.topologyChanged_->store(true);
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
    std::shared_ptr<std::atomic<bool>> topologyChanged_;
    std::atomic<bool> closed_{false};
    std::array<Buffer, 32> buffers_;
};

class WinMidiOutput final : public MidiOutputPort {
public:
    explicit WinMidiOutput(std::shared_ptr<std::atomic<bool>> topologyChanged)
        : topologyChanged_(std::move(topologyChanged)) {}

    bool open(unsigned address) {
        return midiOutOpen(&handle_, address, reinterpret_cast<DWORD_PTR>(&receive),
                           reinterpret_cast<DWORD_PTR>(this),
                           CALLBACK_FUNCTION) == MMSYSERR_NOERROR;
    }

    ~WinMidiOutput() override {
        if (!handle_)
            return;
        closing_ = true;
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
        auto &port = *reinterpret_cast<WinMidiOutput *>(instance);
        if (message == MOM_DONE) {
            port.done_.store(true, std::memory_order_release);
        } else if (message == MOM_CLOSE && !port.closing_) {
            port.closed_.store(true);
            port.topologyChanged_->store(true);
        }
    }

    static Result outcome(MMRESULT result) {
        if (result == MMSYSERR_NOERROR)
            return Result::Sent;
        if (result == MIDIERR_STILLPLAYING || result == MIDIERR_NOTREADY)
            return Result::Busy;
        return Result::Disconnected;
    }

    bool connected() const override {
        return !closed_.load();
    }

    HMIDIOUT handle_ = nullptr;
    std::shared_ptr<std::atomic<bool>> topologyChanged_;
    std::atomic<bool> closed_{false};
    bool closing_ = false;
    MIDIHDR header_{};
    std::atomic<bool> done_{true};
    bool prepared_ = false;
    std::array<std::uint8_t, MidiMessage::maxSysExSize> buffer_{};
};
#endif

class SystemMidiBackend final : public MidiBackend {
public:
    std::vector<MidiEndpoint> endpoints() override {
        return inputs_.get(*changed_, [] { return enumerate(false); });
    }

    std::vector<MidiEndpoint> outputEndpoints() override {
        return outputs_.get(*changed_, [] { return enumerate(true); });
    }

    std::unique_ptr<MidiOutputPort> openOutput(const MidiEndpoint &endpoint) override {
#ifdef _WIN32
        const auto address = currentAddress(endpoint.id, true);
        if (!address)
            return {};
        auto port = std::make_unique<WinMidiOutput>(changed_);
        if (port->open(*address))
            return port;
        retryAt_[endpoint.id] = Clock::now() + retryDelay;
#else
        (void)endpoint;
#endif
        return {};
    }

    std::unique_ptr<MidiPort> open(const MidiEndpoint &endpoint) override {
#ifdef _WIN32
        const auto address = currentAddress(endpoint.id, false);
        if (!address)
            return {};
        auto port = std::make_unique<WinMidiPort>(changed_);
        if (port->start(*address))
            return port;
        retryAt_[endpoint.id] = Clock::now() + retryDelay;
#else
        (void)endpoint;
#endif
        return {};
    }

private:
    using Clock = std::chrono::steady_clock;
    // Enumeration queries every driver, so the control loop reuses it between rescans.
    // A port closing invalidates both lists at once.
    static constexpr auto rescanInterval = std::chrono::milliseconds(500);
    // A port that failed to open (for example, in use by another application) is not
    // retried on every control poll.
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

    static std::vector<MidiEndpoint> enumerate(bool outputs) {
        std::vector<MidiEndpoint> result;
#ifdef _WIN32
        std::map<std::string, unsigned> occurrences;
        const auto count = outputs ? midiOutGetNumDevs() : midiInGetNumDevs();
        for (UINT address = 0; address < count; ++address) {
            std::string name;
            WORD manufacturer = 0, product = 0;
            if (outputs) {
                MIDIOUTCAPSW caps{};
                if (midiOutGetDevCapsW(address, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
                    continue;
                name = utf8(caps.szPname);
                manufacturer = caps.wMid;
                product = caps.wPid;
            } else {
                MIDIINCAPSW caps{};
                if (midiInGetDevCapsW(address, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
                    continue;
                name = utf8(caps.szPname);
                manufacturer = caps.wMid;
                product = caps.wPid;
            }
            const auto path =
                outputs ? interfaceId(address, midiOutMessage) : interfaceId(address, midiInMessage);
            const std::string prefix = outputs ? "winmm:out:" : "winmm:";
            const auto base = path.empty() ? prefix + "product:" + std::to_string(manufacturer) +
                                                 "/" + std::to_string(product) + "/" + name
                                           : prefix + "interface:" + path;
            result.push_back(
                {base + "#" + std::to_string(++occurrences[base]), std::move(name), address});
        }
#else
        (void)outputs;
#endif
        return result;
    }

    // Addresses shift when devices come and go: resolve the ID against a fresh enumeration
    // so that a stale cached address never opens a different device.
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

    std::shared_ptr<std::atomic<bool>> changed_ = std::make_shared<std::atomic<bool>>(false);
    CachedEndpoints inputs_, outputs_;
    std::map<std::string, Clock::time_point> retryAt_;
};
}

std::unique_ptr<MidiBackend> makeSystemMidiBackend() {
    return std::make_unique<SystemMidiBackend>();
}
}
