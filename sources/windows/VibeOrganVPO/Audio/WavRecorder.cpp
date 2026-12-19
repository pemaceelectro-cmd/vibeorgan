#include "Audio/WavRecorder.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace vpo {
namespace {
constexpr unsigned channels = 2;
constexpr unsigned bytesPerSample = 3;
constexpr unsigned blockAlign = channels * bytesPerSample;
// The RIFF size fields are 32-bit: stop before the file passes 4 GiB.
constexpr std::uint64_t maximumDataBytes = (0xFFFFFFFFull - 36) / blockAlign * blockAlign;

void put16(std::ostream &out, std::uint16_t value) {
    const char bytes[] = {static_cast<char>(value & 0xFF), static_cast<char>(value >> 8)};
    out.write(bytes, 2);
}

void put32(std::ostream &out, std::uint32_t value) {
    const char bytes[] = {static_cast<char>(value & 0xFF), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value >> 16 & 0xFF),
                          static_cast<char>(value >> 24 & 0xFF)};
    out.write(bytes, 4);
}
}

void WavRecorder::writeHeader(std::ostream &out, int sampleRate, std::uint32_t dataBytes) {
    const auto rate = static_cast<std::uint32_t>(sampleRate);
    out.write("RIFF", 4);
    put32(out, 36 + dataBytes);
    out.write("WAVEfmt ", 8);
    put32(out, 16);
    put16(out, 1); // Integer PCM.
    put16(out, channels);
    put32(out, rate);
    put32(out, rate * blockAlign);
    put16(out, blockAlign);
    put16(out, bytesPerSample * 8);
    out.write("data", 4);
    put32(out, dataBytes);
}

WavRecorder::WavRecorder() : ring_(capacity * channels) {}

WavRecorder::~WavRecorder() {
    if (writer_.joinable()) {
        finishNow();
        writer_.join();
    }
}

void WavRecorder::start(const std::filesystem::path &file, int sampleRate, bool waitForSound) {
    update();
    if (writer_.joinable())
        throw std::logic_error("A recording is already in progress");
    if (sampleRate <= 0)
        throw std::invalid_argument("Invalid sample rate");
    std::error_code ignored;
    if (file.has_parent_path())
        std::filesystem::create_directories(file.parent_path(), ignored);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out)
        throw std::runtime_error("Cannot create " + file.u8string());
    writeHeader(out, sampleRate, 0);
    if (!out)
        throw std::runtime_error("Cannot write " + file.u8string());
    file_ = std::move(out);
    dataBytes_ = 0;
    sampleRate_ = sampleRate;
    frames_.store(0, std::memory_order_relaxed);
    clipped_.store(0, std::memory_order_relaxed);
    dropped_.store(0, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(statusMutex_);
        path_ = file;
        error_.clear();
    }
    // Frames left by an aborted recording are not part of this one.
    readIndex_.store(writeIndex_.load(std::memory_order_acquire), std::memory_order_release);
    writerDone_.store(false, std::memory_order_release);
    generation_ = (generation_ + 1) & 0x0FFFFFFF;
    const auto generation = generation_;
    command_.store(pack(generation, waitForSound ? Wait : Record), std::memory_order_release);
    writer_ = std::thread([this] { writerLoop(); });
}

void WavRecorder::stop() {
    if (!writer_.joinable())
        return;
    const auto current = command_.load(std::memory_order_relaxed) & 7;
    command_.store(pack(generation_, current == Stop || current == Abort ? Abort : Stop),
                   std::memory_order_release);
}

void WavRecorder::finishNow() {
    if (writer_.joinable())
        command_.store(pack(generation_, Abort), std::memory_order_release);
}

bool WavRecorder::active() const noexcept {
    return writer_.joinable();
}

bool WavRecorder::update() {
    if (!writer_.joinable() || !writerDone_.load(std::memory_order_acquire))
        return false;
    writer_.join();
    if (frames_.load(std::memory_order_relaxed) == 0) {
        std::lock_guard<std::mutex> lock(statusMutex_);
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
        if (error_.empty())
            error_ = "Nothing was recorded";
    }
    return true;
}

RecordingStatus WavRecorder::status() const {
    RecordingStatus result;
    {
        std::lock_guard<std::mutex> lock(statusMutex_);
        result.path = path_;
        result.error = error_;
    }
    result.seconds = static_cast<double>(frames_.load(std::memory_order_relaxed)) / sampleRate_;
    result.clipped = clipped_.load(std::memory_order_relaxed);
    result.dropped = dropped_.load(std::memory_order_relaxed);
    if (!writer_.joinable())
        return result;
    const auto command = command_.load(std::memory_order_relaxed) & 7;
    const auto phase = phase_.load(std::memory_order_acquire);
    unsigned current = phase >> 3 == generation_ ? phase & 7 : Idle;
    if (current == Idle) // The audio thread has not taken the command yet.
        current = command == Wait ? Waiting : Recording;
    if (command == Stop && current == Recording)
        current = Finishing;
    result.phase = current == Waiting     ? RecordingStatus::Phase::Waiting
                   : current == Recording ? RecordingStatus::Phase::Recording
                                          : RecordingStatus::Phase::Finishing;
    return result;
}

bool WavRecorder::waitingForSound() const noexcept {
    const auto word = command_.load(std::memory_order_relaxed);
    if ((word & 7) != Wait)
        return false;
    return word >> 3 != seenGeneration_ || audioPhase_ == Idle || audioPhase_ == Waiting;
}

void WavRecorder::process(const float *left, const float *right, int frames,
                          bool sounding) noexcept {
    const auto word = command_.load(std::memory_order_acquire);
    const auto generation = word >> 3;
    const auto command = word & 7;
    if (generation != seenGeneration_) {
        seenGeneration_ = generation;
        audioPhase_ = Idle;
        silentFrames_ = tailFrames_ = 0;
    }
    if (audioPhase_ == Done || command == Off || frames <= 0)
        return;
    const auto finish = [&] {
        audioPhase_ = Done;
        phase_.store(pack(generation, Done), std::memory_order_release);
    };
    if (command == Abort)
        return finish();
    if (audioPhase_ == Idle)
        audioPhase_ = command == Wait ? Waiting : Recording;
    if (audioPhase_ == Waiting) {
        if (command == Stop)
            return finish();
        if (!sounding) {
            phase_.store(pack(generation, Waiting), std::memory_order_release);
            return;
        }
        audioPhase_ = Recording;
    }
    if (audioPhase_ == Recording && command == Stop)
        audioPhase_ = Finishing;

    const auto write = writeIndex_.load(std::memory_order_relaxed);
    const auto read = readIndex_.load(std::memory_order_acquire);
    const auto room = capacity - (write - read);
    const auto count = std::min<std::size_t>(static_cast<std::size_t>(frames), room);
    for (std::size_t i = 0; i < count; ++i) {
        const auto slot = (write + i) % capacity * channels;
        ring_[slot] = left[i];
        ring_[slot + 1] = right[i];
    }
    writeIndex_.store(write + count, std::memory_order_release);
    frames_.fetch_add(count, std::memory_order_relaxed);
    if (count < static_cast<std::size_t>(frames))
        dropped_.fetch_add(static_cast<std::size_t>(frames) - count, std::memory_order_relaxed);

    if (audioPhase_ == Finishing) {
        for (int i = 0; i < frames; ++i) {
            const auto peak = std::max(std::fabs(left[i]), std::fabs(right[i]));
            silentFrames_ = peak < silenceLevel ? silentFrames_ + 1 : 0;
        }
        tailFrames_ += static_cast<std::uint64_t>(frames);
        const auto rate = static_cast<double>(sampleRate_);
        if (silentFrames_ >= silenceSeconds * rate || tailFrames_ >= maximumTailSeconds * rate)
            return finish();
    }
    phase_.store(pack(generation, audioPhase_), std::memory_order_release);
}

std::size_t WavRecorder::drain(bool flushAll) {
    const auto write = writeIndex_.load(std::memory_order_acquire);
    auto read = readIndex_.load(std::memory_order_relaxed);
    std::size_t written = 0;
    while (read != write) {
        const auto count = std::min<std::size_t>(write - read, 8192);
        const auto room = (maximumDataBytes - dataBytes_) / blockAlign;
        const auto frames = std::min<std::size_t>(count, room);
        bytes_.resize(frames * blockAlign);
        std::uint64_t clipped = 0;
        auto *out = bytes_.data();
        for (std::size_t i = 0; i < frames; ++i) {
            const auto slot = (read + i) % capacity * channels;
            for (unsigned c = 0; c < channels; ++c) {
                float sample = ring_[slot + c];
                if (!(sample >= -1.f && sample <= 1.f)) { // Also catches NaN.
                    ++clipped;
                    sample = sample > 1.f ? 1.f : sample < -1.f ? -1.f : 0.f;
                }
                const auto value = static_cast<std::int32_t>(std::lround(sample * 8388607.f));
                *out++ = static_cast<unsigned char>(value & 0xFF);
                *out++ = static_cast<unsigned char>(value >> 8 & 0xFF);
                *out++ = static_cast<unsigned char>(value >> 16 & 0xFF);
            }
        }
        if (clipped)
            clipped_.fetch_add(clipped, std::memory_order_relaxed);
        file_.write(reinterpret_cast<const char *>(bytes_.data()),
                    static_cast<std::streamsize>(bytes_.size()));
        dataBytes_ += bytes_.size();
        read += count; // Frames past the size limit are discarded.
        readIndex_.store(read, std::memory_order_release);
        written += frames;
        if (!flushAll)
            break;
    }
    return written;
}

void WavRecorder::writerLoop() {
    using Clock = std::chrono::steady_clock;
    const auto generation = generation_;
    auto nextHeader = Clock::now() + std::chrono::seconds(1);
    const auto fail = [this](std::string message) {
        std::lock_guard<std::mutex> lock(statusMutex_);
        if (error_.empty())
            error_ = std::move(message);
    };
    const auto updateHeader = [&] {
        const auto position = file_.tellp();
        file_.seekp(0);
        writeHeader(file_, sampleRate_, static_cast<std::uint32_t>(dataBytes_));
        file_.seekp(position);
        file_.flush();
    };
    for (;;) {
        const bool ending =
            phase_.load(std::memory_order_acquire) == pack(generation, Done) ||
            (command_.load(std::memory_order_acquire) & 7) == Abort;
        drain(true);
        if (!file_) {
            fail("Cannot write the recording (disk full?)");
            break;
        }
        if (dataBytes_ >= maximumDataBytes) {
            fail("Recording stopped at the 4 GB WAV size limit");
            break;
        }
        if (ending)
            break;
        if (Clock::now() >= nextHeader) {
            updateHeader();
            nextHeader += std::chrono::seconds(1);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    // The audio thread stops at once, then the file gets its final sizes.
    command_.store(pack(generation, Abort), std::memory_order_release);
    if (file_) {
        updateHeader();
        file_.close();
        if (file_.fail())
            fail("Cannot finish writing the recording");
    } else {
        file_.close();
    }
    file_.clear();
    writerDone_.store(true, std::memory_order_release);
}

std::string recordingFileName(const std::string &organName, std::time_t when) {
    std::string name;
    for (const unsigned char c : organName)
        name += c < 32 || std::string_view("<>:\"/\\|?*").find(static_cast<char>(c)) !=
                                std::string_view::npos
                    ? '_'
                    : static_cast<char>(c);
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
        name.pop_back();
    while (!name.empty() && name.front() == ' ')
        name.erase(name.begin());
    if (name.empty())
        name = "VibeOrgan";
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &when);
#else
    localtime_r(&when, &local);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "_%Y-%m-%d_%H-%M-%S", &local);
    return name + stamp + ".wav";
}

std::filesystem::path defaultRecordingFolder() {
    std::filesystem::path documents;
#ifdef _WIN32
    PWSTR folder = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &folder)) && folder)
        documents = folder;
    CoTaskMemFree(folder);
    if (documents.empty()) {
        if (const auto *profile = _wgetenv(L"USERPROFILE"); profile && *profile)
            documents = std::filesystem::path(profile) / "Documents";
    }
#else
    const char *home = std::getenv("HOME");
    const std::filesystem::path homePath = home && *home ? home : ".";
    // The user's documents directory from xdg-user-dirs, then ~/Documents.
    std::filesystem::path config = homePath / ".config";
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        config = xdg;
    std::ifstream dirs(config / "user-dirs.dirs");
    std::string line;
    const std::string key = "XDG_DOCUMENTS_DIR=\"";
    while (std::getline(dirs, line)) {
        if (line.compare(0, key.size(), key) != 0 || line.back() != '"')
            continue;
        auto value = line.substr(key.size(), line.size() - key.size() - 1);
        if (value.compare(0, 5, "$HOME") == 0)
            documents = homePath / std::filesystem::u8path(value.substr(std::min<std::size_t>(6, value.size())));
        else if (!value.empty() && value.front() == '/')
            documents = std::filesystem::u8path(value);
    }
    if (documents.empty() || documents == homePath)
        documents = std::filesystem::is_directory(homePath / "Documents") ? homePath / "Documents"
                                                                          : homePath;
#endif
    if (documents.empty())
        documents = std::filesystem::current_path();
    return documents / "VibeOrgan" / "Recordings";
}
}
