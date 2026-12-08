#include "MidiStream.h"
#include "Midi.h"
#include "VoiceAnalysis.h"
#include <fstream>
#include <iostream>
#include <cmath>
namespace {
bool channelStopPreservesNewNote(studio::Json project) {
    auto& score = project["score"];
    score["other"] = studio::Json::array({
        {0, 60, {{"type", "control_change"}, {"channel", 0}, {"control", 123}, {"value", 0}}}
    });
    auto render = [&](int oldRelease) {
        score["notes"] = studio::Json::array({{0, 0, 69, 0, oldRelease, 100},
                                              {0, 0, 69, 120, 300, 100}});
        std::vector<float> audio;
        studio::renderMidi(project, [&](auto left, auto, int frames) {
            audio.insert(audio.end(), left, left + frames);
        });
        return audio;
    };
    const auto expected = render(60);
    return expected == render(180) && expected == render(360);
}
bool streamPreservesPlaybackOrder() {
    studio::MidiStream stream;
    std::atomic<bool> cancel{false};
    std::array<float, 7000> left{}, right{};
    for (size_t i = 0; i < left.size(); ++i) {
        left[i] = static_cast<float>(i + 1);
        right[i] = -left[i];
    }
    std::array<float, 14000> output{};
    if (!stream.write(left.data(), right.data(), 7000, cancel) ||
        stream.read(output.data(), 6800) != 6800 ||
        !stream.write(left.data(), right.data(), 7000, cancel) ||
        stream.read(output.data(), 7000) != 7000) return false;
    for (size_t i = 0; i < 7000; ++i) {
        const auto input = (i + 6800) % left.size();
        if (output[2*i] != left[input] || output[2*i+1] != right[input]) return false;
    }
    if (stream.read(output.data(), 7000) != 200) return false;
    cancel=true;
    return !stream.write(left.data(), right.data(), 1, cancel);
}

bool wetChangesDuringPlayback(const studio::Json& project) {
    auto render = [&](double updatedWet) {
        std::atomic<double> wet{std::numeric_limits<double>::quiet_NaN()};
        std::vector<float> audio;
        studio::renderMidi(project, [&](auto left, auto, int frames) {
            audio.insert(audio.end(), left, left + frames);
            wet.store(updatedWet, std::memory_order_relaxed);
        }, true, {}, {}, &wet);
        return audio;
    };
    const auto dry = render(-80.);
    const auto wet = render(24.);
    const auto room = render(std::numeric_limits<double>::infinity());
    return dry.size() == wet.size() && dry.size() == room.size() &&
           dry.size() > 1024 && std::equal(dry.begin(), dry.begin() + 1024, wet.begin()) &&
           dry != wet && wet != room && dry != room;
}

void validateStartupDocuments() {
    auto voice = studio::newVoice();
    studio::validateVoice(voice);
    auto stop = studio::newStop("New stop");
    studio::validateStop(stop);
    auto organ = studio::newOrgan();
    studio::engine(organ);
    const auto id = studio::importVoice(stop, voice, "");
    studio::addRank(stop, 0, id, 1., 0.);
    studio::engine(studio::previewDocument(organ, stop));
}

void checkWavStaging(const studio::fs::path& wav, const studio::Json& project) {
    studio::exportWav(wav, project);
    auto neighbor = wav;
    neighbor += ".partial";
    studio::write(neighbor, "keep");
    bool cancelled = false;
    bool complete = false;
    try {
        studio::exportWav(wav, project, [&] {return complete;},
                          [&](double progress) {complete = progress >= 1.;});
    } catch (const std::runtime_error& error) {
        cancelled = std::string(error.what()) == "Render cancelled";
    }
    const auto neighborContents = studio::fs::exists(neighbor) ? studio::read(neighbor) : studio::Json{};
    studio::fs::remove(neighbor);
    if (!cancelled || neighborContents != "keep" ||
        studio::fs::file_size(wav) != 44 + 28800 * 6)
        throw std::runtime_error("Cancelled WAV export did not preserve existing files");
}

} // namespace

int main(int argc,char** argv){try{using namespace studio;if(argc!=2)return 1;validateStartupDocuments();if(!streamPreservesPlaybackOrder())return 12;fs::path examples=argv[1];auto v=read(examples/"voices/01 Principal.voice.organ");validateVoice(v);auto original=v;auto analysis=analyzeVoice(v,69);if(std::abs(analysis.cents)>1||analysis.waveform.size()!=500)return 8;auto reed=read(examples/"voices/07 Trumpet.voice.organ");auto reedAnalysis=analyzeVoice(reed,69);if(std::abs(reedAnalysis.cents)>1)return 9;editVoice(v,69,"outputLevel",.5);if(v==original)return 2;auto s=newStop("Test");auto id=importVoice(s,v,"test");addRank(s,0,id,1.,0.);addSection(s,72);addRank(s,1,id,.5,2.);validateStop(s);auto o=read(examples/"organs/compositions/01 great.organ.json");auto p=previewDocument(o,s);auto e=engine(p);e->setReverbBypass(true);e->noteOnDivision(0,69);float l[1024],r[1024];double peak=0;for(int i=0;i<40;i++){e->render(l,r,1024);for(auto x:l){if(!std::isfinite(x))return 3;peak=std::max(peak,std::abs(double(x)));}}if(peak<=0)return 4;auto dir=fs::temp_directory_path()/"vibeorgan-studio-test.mid";const unsigned char midi[]={0x4d,0x54,0x68,0x64,0,0,0,6,0,0,0,1,1,0xe0,0x4d,0x54,0x72,0x6b,0,0,0,12,0,0x90,69,100,0x83,0x60,69,0,0,0xff,0x2f,0};{std::ofstream f(dir,std::ios::binary);f.write(reinterpret_cast<const char*>(midi),sizeof(midi));}auto score=readMidi(dir);fs::remove(dir);if(score["notes"].size()!=1||score["notes"][0][4]!=480)return 5;auto project=newProject(p,score);project["settings"]["tail"]="0.1";project["settings"]["normalize"]=false;project["settings"]["wet_db"]="-80";if(!channelStopPreservesNewNote(project))return 10;if(!wetChangesDuringPlayback(project))return 14;int frames=0;peak=0;renderMidi(project,[&](auto a,auto,int n){frames+=n;for(int i=0;i<n;i++)peak=std::max(peak,std::abs(double(a[i])));});if(frames!=28800||peak<=0)return 6;project["settings"]["start"]="0.25";frames=0;renderMidi(project,[&](auto,auto,int n){frames+=n;},true);if(frames!=16800)return 13;auto saved=fs::temp_directory_path()/"vibeorgan-studio-test-project.midi.json";write(saved,project);write(saved,project);if(read(saved)!=project)return 11;fs::remove(saved);auto wav=fs::temp_directory_path()/"vibeorgan-studio-test.wav";checkWavStaging(wav,project);if(fs::file_size(wav)!=44+28800*6)return 7;fs::remove(wav);std::cout<<"Voice, stop, organ, MIDI running status, render and PCM24 export passed\n";return 0;}catch(std::exception& e){std::cerr<<e.what()<<'\n';return 99;}}
