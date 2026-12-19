#pragma once

#include <atomic>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace vpo {
struct RecordingStatus {
    enum class Phase { Idle, Waiting, Recording, Finishing };
    Phase phase = Phase::Idle;
    double seconds = 0;
    // The file being written, or the last one.
    std::filesystem::path path;
    // Samples beyond full scale, written clipped.
    std::uint64_t clipped = 0;
    // Frames lost because the disk could not keep up.
    std::uint64_t dropped = 0;
    std::string error;
};

// Records the final stereo mix to a 24-bit PCM WAV file. The audio thread hands its frames
// to a preallocated lock-free ring; a writer thread converts them and writes the file, and
// refreshes the header every second so that an interrupted recording stays readable.
//
// Stop does not cut the sound: the recording continues until the reverberation tail has
// decayed below -60 dBFS for half a second (at most 20 s). A second Stop ends it at once.
class WavRecorder {
public:
    WavRecorder();
    ~WavRecorder();
    WavRecorder(const WavRecorder &) = delete;
    WavRecorder &operator=(const WavRecorder &) = delete;

    // Control thread. Creates the file (and its folder) and arms the recording. With
    // waitForSound, recording begins with the first sounding pipe. Throws when a recording
    // is still in progress or the file cannot be created.
    void start(const std::filesystem::path &file, int sampleRate, bool waitForSound);
    // Control thread. The first call lets the tail ring out, the next one ends at once.
    void stop();
    // Control thread. Ends at once, keeping what was recorded.
    void finishNow();
    // Control thread, called periodically. Closes a finished recording; returns true once
    // when a recording has just ended (successfully or not).
    bool update();
    // Control thread.
    bool active() const noexcept;
    RecordingStatus status() const;

    // Audio thread. Never blocks or allocates. sounding: pipes with their key held; only
    // read while waiting for the first sound.
    void process(const float *left, const float *right, int frames, bool sounding) noexcept;
    // Audio thread: true when process needs to know whether pipes are sounding.
    bool waitingForSound() const noexcept;

    // Peak level below which the tail is considered silent, and how long it must stay there.
    static constexpr float silenceLevel = 0.001f; // -60 dBFS
    static constexpr double silenceSeconds = 0.5;
    static constexpr double maximumTailSeconds = 20;

    // Writes a complete WAV header for 24-bit stereo PCM.
    static void writeHeader(std::ostream &out, int sampleRate, std::uint32_t dataBytes);

private:
    enum Command : unsigned { Off, Wait, Record, Stop, Abort };
    enum Phase : unsigned { Idle, Waiting, Recording, Finishing, Done };
    static unsigned pack(unsigned generation, unsigned value) noexcept {
        return generation << 3 | value;
    }
    void writerLoop();
    std::size_t drain(bool flushAll);

    static constexpr std::size_t capacity = std::size_t{1} << 18; // Frames, about 5 s.
    std::vector<float> ring_;                                     // Interleaved stereo.
    std::atomic<std::size_t> writeIndex_{0};                      // Audio thread.
    std::atomic<std::size_t> readIndex_{0};                       // Writer thread.

    std::atomic<unsigned> command_{pack(0, Off)}; // Control thread -> audio thread.
    std::atomic<unsigned> phase_{pack(0, Idle)};  // Audio thread -> control and writer.
    std::atomic<bool> writerDone_{true};
    std::atomic<std::uint64_t> frames_{0}, clipped_{0}, dropped_{0};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,
                  "Recording counters must be lock-free");

    // Audio thread.
    unsigned seenGeneration_ = 0;
    unsigned audioPhase_ = Idle;
    std::uint64_t silentFrames_ = 0, tailFrames_ = 0;

    // Control thread.
    unsigned generation_ = 0;
    int sampleRate_ = 48000;
    std::thread writer_;

    // Writer thread, then the control thread after join.
    std::ofstream file_;
    std::uint64_t dataBytes_ = 0;
    std::vector<unsigned char> bytes_;

    mutable std::mutex statusMutex_;
    std::filesystem::path path_;
    std::string error_;
};

// "Organ name_2026-12-19_17-05-32.wav", with characters that file systems reject replaced.
std::string recordingFileName(const std::string &organName, std::time_t when);
// Documents/VibeOrgan/Recordings (Windows: the Documents known folder; Linux: XDG documents
// directory, then $HOME).
std::filesystem::path defaultRecordingFolder();
}
