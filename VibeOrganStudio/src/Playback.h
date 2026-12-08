#pragma once
#include "Documents.h"
#include "MidiStream.h"
#include "Scope.h"
#include "AudioPreferences.h"
#include <array>
#include <atomic>
namespace studio {
class Playback {
public:
    Playback()=default; ~Playback();
    std::vector<AudioDevice> devices();
    void configure(int device, unsigned long frames);
    std::string restorePreferences();
    void savePreferences();
    int device() const noexcept { return device_; }
    unsigned long blockSize() const noexcept { return blockSize_; }
    void start(std::unique_ptr<organ::Engine> engine,
               double gainDb = std::numeric_limits<double>::quiet_NaN());
    void samples(std::vector<float> stereo);
    void startMidi(std::shared_ptr<MidiStream> stream, double gainDb = 0);
    bool midiActive() const noexcept;
    bool midiPaused() const noexcept { return midiPaused_.load(std::memory_order_relaxed); }
    void midiPause(bool paused) noexcept { midiPaused_.store(paused, std::memory_order_relaxed); }
    void gain(double db) noexcept;
    void midiWet(double db) noexcept { if (midi_) midi_->wetDb.store(db, std::memory_order_relaxed); }
    void stop() noexcept;
    void note(int division,int note,bool on,double target=0,double settle=.65);
    void allOff() noexcept {panic_=true;}
    std::vector<std::string> divisions() const;
    int process(float* out,unsigned long frames) noexcept;
    bool monitor(ScopeFrame&);
    void wet(double db, bool bypass);
    void stopEnabled(int index, bool enabled);
private:
    enum class EventType { Note, Wet, Stop };
    struct Event { EventType type=EventType::Note; int index=0, note=0; bool on=false; double value=0, settle=.65; };
    std::array<Event,256> queue_{}; std::atomic<unsigned> head_{0},tail_{0};
    std::atomic<bool> panic_{false};
    std::unique_ptr<organ::Engine> engine_; std::vector<float> samples_; size_t position_=0;
    std::shared_ptr<MidiStream> midi_;
    std::atomic<bool> midiPaused_{false};
    std::atomic<double> gainDb_{std::numeric_limits<double>::quiet_NaN()};
    std::atomic<float> midiGain_{1.f};
    void* stream_=nullptr; bool initialized_=false;
    int device_=-1;
    unsigned long blockSize_=256;
    ScopeCapture scope_;
    std::array<double,128> scopeTargets_{}, scopeSettles_{};
    void updateScopeTarget() noexcept;
    void enqueue(Event event);
    void initialize();
    void open();
};
}
