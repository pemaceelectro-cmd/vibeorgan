#include "Playback.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>
#ifdef STUDIO_AUDIO
#include "PortAudioApi.h"
namespace {
    int callback(const void*, void* out, unsigned long n, const PaStreamCallbackTimeInfo*, unsigned long, void* self) {
        return static_cast<studio::Playback*>(self)->process(static_cast<float*>(out), n);
    }
    void paCheck(int code) {
        if(code<0)throw std::runtime_error(Pa_GetErrorText(code));
    }
}
#endif
namespace studio {
    Playback::~Playback() {
        stop();
#ifdef STUDIO_AUDIO
        if(initialized_)Pa_Terminate();
#endif
    }
    void Playback::initialize() {
#ifdef STUDIO_AUDIO
        if (!initialized_) { paCheck(Pa_Initialize()); initialized_=true; }
#else
        throw std::runtime_error("PortAudio was not available at build time; offline export is available.");
#endif
    }
#ifdef STUDIO_AUDIO
    namespace {
        PaStreamParameters outputParameters(int device) {
            if (device == -1) device=Pa_GetDefaultOutputDevice();
            const auto* info=Pa_GetDeviceInfo(device);
            if (!info || info->maxOutputChannels<2)
                throw std::runtime_error("No stereo output device available");
            return {device,2,paFloat32,info->defaultHighOutputLatency,nullptr};
        }
    }
#endif
    std::vector<AudioDevice> Playback::devices() {
        initialize();
        std::vector<AudioDevice> result;
#ifdef STUDIO_AUDIO
        bool defaultSupported=false;
        try { auto p=outputParameters(-1); defaultSupported=Pa_IsFormatSupported(nullptr,&p,48000)==0; } catch (...) {}
        result.push_back({-1,"System default","",defaultSupported});
        int count=Pa_GetDeviceCount(); paCheck(count);
        for (int i=0;i<count;++i) {
            const auto* info=Pa_GetDeviceInfo(i);
            if (!info || info->maxOutputChannels<2) continue;
            const auto* host=Pa_GetHostApiInfo(info->hostApi);
            auto p=outputParameters(i);
            result.push_back({i,info->name,host?host->name:"",Pa_IsFormatSupported(nullptr,&p,48000)==0});
        }
#endif
        return result;
    }
    void Playback::configure(int device, unsigned long frames) {
        if (device < -1 || !validAudioBuffer(frames))
            throw std::runtime_error("Invalid audio device or buffer size");
        initialize();
#ifdef STUDIO_AUDIO
        auto p=outputParameters(device);
        paCheck(Pa_IsFormatSupported(nullptr,&p,48000));
        stop();
        device_=device; blockSize_=frames;
#endif
    }
    std::string Playback::restorePreferences() {
        try {
            auto path=audioPreferencesPath();
            if(!fs::exists(path))return {};
            const auto prefs=loadAudioPreferences(path);
            blockSize_=prefs.frames;
            const int id=resolveAudioDevice(prefs,devices());
            configure(id,prefs.frames);
            if(!prefs.systemDefault&&id<0)return "Saved audio device unavailable or ambiguous; using system default";
            return "Saved audio settings restored";
        }catch(const std::exception& e){device_=-1;return std::string("Audio preferences: using system default | ")+e.what();}
    }
    void Playback::savePreferences() {
        AudioPreferences prefs; prefs.frames=blockSize_;prefs.systemDefault=device_==-1;
        if(!prefs.systemDefault){
            auto rows=devices();auto match=std::find_if(rows.begin(),rows.end(),[&](const auto& d){return d.id==device_;});
            if(match==rows.end())throw std::runtime_error("Selected device disappeared");
            prefs.name=match->name;prefs.host=match->host;
        }
        saveAudioPreferences(audioPreferencesPath(),prefs);
    }
    void Playback::open() {
        initialize();
#ifdef STUDIO_AUDIO
        auto p=outputParameters(device_);
        paCheck(Pa_IsFormatSupported(nullptr,&p,48000));
        PaStream* candidate=nullptr;
        paCheck(Pa_OpenStream(&candidate,nullptr,&p,48000,blockSize_,paNoFlag,callback,this));
        stream_=candidate;
        try { paCheck(Pa_StartStream(candidate)); }
        catch (...) { stop(); throw; }
#endif
    }
    void Playback::stop() noexcept {
#ifdef STUDIO_AUDIO
        if(stream_) {
            Pa_AbortStream(stream_);
            Pa_CloseStream(stream_);
            stream_=nullptr;
        }
#endif
        engine_.reset();
        midi_.reset();
        midiPause(false);
        samples_.clear();
        position_=0;
        head_=tail_=0;
        panic_=false;
        scope_.clear();scopeTargets_.fill(0);scopeSettles_.fill(0);
    }
    void Playback::start(std::unique_ptr<organ::Engine> e, double gainDb) {
        stop();
        engine_=std::move(e);
        gain(gainDb);
        scope_.reset(0,true);
        try {
            open();
        } catch(...) {
            stop();
            throw;
        }
    }
    void Playback::samples(std::vector<float> s) {
        stop();
        samples_=std::move(s);
        try {
            open();
        } catch(...) {
            stop();
            throw;
        }
    }
    void Playback::startMidi(std::shared_ptr<MidiStream> stream, double gainDb) {
        stop();
        midi_ = std::move(stream);
        gain(gainDb);
        try {
            open();
        } catch (...) {
            stop();
            throw;
        }
    }

    bool Playback::midiActive() const noexcept {
#ifdef STUDIO_AUDIO
        return midi_ && stream_ && Pa_IsStreamActive(stream_) == 1;
#else
        return false;
#endif
    }

    void Playback::gain(double db) noexcept {
        if (midi_) {
            const float amplitude = db <= -80 ? 0.f : static_cast<float>(std::pow(10., db / 20.));
            midiGain_.store(amplitude, std::memory_order_relaxed);
        } else {
            gainDb_.store(db, std::memory_order_relaxed);
        }
    }

    void Playback::enqueue(Event event) {
        if(!stream_||!engine_)throw std::runtime_error("Prepare audio first");
        auto h=head_.load(std::memory_order_relaxed), next=(h+1)%unsigned(queue_.size());
        if(next==tail_.load(std::memory_order_acquire)) {
            panic_=true;
            throw std::runtime_error("Audio event queue full");
        }
        queue_[h]=event;
        head_.store(next, std::memory_order_release);
    }
    void Playback::note(int d,int n,bool on,double target,double settle) { enqueue({EventType::Note,d,n,on,target,settle}); }
    void Playback::updateScopeTarget() noexcept {
        double target=0,settle=.65;int count=0;
        for(size_t i=0;i<scopeTargets_.size();++i)if(scopeTargets_[i]>0){target=scopeTargets_[i];settle=scopeSettles_[i];++count;}
        if(count!=1)target=0;
        scope_.reset(target,true,settle);
    }
    void Playback::wet(double db,bool bypass) {
        if(!std::isfinite(db)||db < -80||db>24)throw std::runtime_error("Wet gain must be -80 to 24 dB");
        enqueue({EventType::Wet,0,0,bypass,db});
    }
    void Playback::stopEnabled(int index,bool enabled) { enqueue({EventType::Stop,index,0,enabled,0}); }
    bool Playback::monitor(ScopeFrame& frame) {return scope_.read(frame);}
    std::vector<std::string> Playback::divisions()const{std::vector<std::string> r;
    if(engine_)for(auto& d:engine_->divisions())r.push_back(d.name);
    return r;
    }
    int Playback::process(float* out, unsigned long frames) noexcept {
        if (midi_) {
            const bool paused = midiPaused();
            // Observe completion before reading the final frames published by the producer.
            const bool finished = midi_->finished.load(std::memory_order_acquire);
            const auto count = paused ? 0 : midi_->read(out, frames);
            const float amplitude = midiGain_.load(std::memory_order_relaxed);
            std::fill(out + 2 * count, out + 2 * frames, 0.f);
            float peak = 0;
            for (unsigned long i = 0; i < frames * 2; ++i) {
                out[i] *= amplitude;
                peak = std::max(peak, std::abs(out[i]));
                out[i] = std::clamp(out[i], -1.f, 1.f);
            }
            scope_.push(nullptr, out, frames);
            scope_.publish(peak);
#ifdef STUDIO_AUDIO
            return !paused && finished && count < frames ? paComplete : paContinue;
#else
            return 0;
#endif
        }
        if(!engine_) {
            auto n=std::min<size_t>(frames*2, samples_.size()-position_);
            if(n)std::copy_n(samples_.data()+position_, n, out);
            std::fill(out+n, out+frames*2, 0.f);
            position_+=n;
            float peak=0;for(unsigned long i=0;i<frames*2;++i)peak=std::max(peak,std::abs(out[i]));
            scope_.push(nullptr,out,frames);scope_.publish(peak);
            return 0;
        }
        if(panic_.exchange(false)) {
            engine_->allOff();scopeTargets_.fill(0);updateScopeTarget();
            tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
        }
        engine_->setGainDb(gainDb_.load(std::memory_order_relaxed));
        auto t=tail_.load(std::memory_order_relaxed);
        while(t!=head_.load(std::memory_order_acquire)) {
            auto e=queue_[t];
            if(e.type==EventType::Wet){engine_->setReverbBypass(e.on);engine_->setWetDb(e.value);}
            else if(e.type==EventType::Stop)engine_->setStop(e.index,e.on);
            else {
                if(e.on)engine_->noteOnDivision(e.index,e.note);
                else engine_->noteOffDivision(e.index,e.note);
                if(e.note>=0&&e.note<128&&(e.value>0||scopeTargets_[e.note]>0)){
                    scopeTargets_[e.note]=e.on?e.value:0;scopeSettles_[e.note]=e.settle;updateScopeTarget();
                }
            }
            t=(t+1)%unsigned(queue_.size());
            tail_.store(t, std::memory_order_release);
        }
        std::array<float, 256> l{}, r{}, dry{};
        float peak=0;
        while(frames) {
            int n=int(std::min<unsigned long>(frames, 256));
            engine_->renderWithDry(l.data(), r.data(), dry.data(), n);
            auto* begin=out;
            for(int i=0; i<n; i++) {
                peak=std::max({peak,std::abs(l[i]),std::abs(r[i])});
                *out++=std::clamp(l[i], -1.f, 1.f);
                *out++=std::clamp(r[i], -1.f, 1.f);
            }
            scope_.push(dry.data(),begin,unsigned(n));
            frames-=n;
        }
        scope_.publish(peak);
        return 0;
    }
}
