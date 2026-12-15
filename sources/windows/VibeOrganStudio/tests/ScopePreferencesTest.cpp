#include "Scope.h"
#include "AudioPreferences.h"
#include "Documents.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <fstream>
#include <stdexcept>
namespace {
void require(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
void waveform(double f){
    studio::ScopeCapture scope;scope.reset(f,true,.65);
    float dry[256],stereo[512];unsigned t=0;constexpr double pi=3.14159265358979323846;
    for(int b=0;b<800;++b){for(int i=0;i<256;++i,++t){dry[i]=float(.012*std::sin(2*pi*f*t/48000));stereo[2*i]=dry[i]*.25f;stereo[2*i+1]=dry[i]*.75f;}scope.push(dry,stereo,256);}
    scope.publish(.02f);studio::ScopeFrame frame;require(scope.read(frame),"No snapshot");require(frame.settled&&frame.hasDry,"Not settled");
    double measured=studio::scopePitch(frame);require(measured>0 && std::abs(1200*std::log2(measured/f))<1.,"Pitch error");
    auto w=studio::scopeWindow(frame,measured);require(w.locked&&std::abs(w.span*measured/48000-3)<1e-8,"Three periods not locked");
    const auto k=unsigned(w.start);require(frame.dry[k+1]>frame.dry[k],"Not rising trigger");
    for(unsigned i=0;i<frame.count;++i){require(frame.left[i]==frame.dry[i]*.25f&&frame.right[i]==frame.dry[i]*.75f,"Channel timing or amplitude changed");}
    scope.reset(f,true);scope.push(dry,stereo,256);scope.publish(.02f);require(scope.read(frame)&&!frame.settled&&studio::scopePitch(frame)==0,"Stale pitch after note change");
    std::cout<<f<<" Hz measured "<<measured<<'\n';
}
}
int main(int argc,char** argv){try{
    auto dir=std::filesystem::temp_directory_path()/("vibeorgan-scope-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}}cleanup{dir};
    auto file=dir/"audio.json";
    studio::AudioPreferences prefs{false,"Stereo USB","WASAPI",512};studio::saveAudioPreferences(file,prefs);auto got=studio::loadAudioPreferences(file);
    require(got.name==prefs.name&&got.host==prefs.host&&got.frames==512&&!got.systemDefault,"Preference roundtrip");
    std::vector<studio::AudioDevice> devices{{-1,"System default","",true},{5,"Stereo USB","ALSA",true},{7,"Stereo USB","WASAPI",true}};
    require(studio::resolveAudioDevice(got,devices)==7,"Device stable identity");devices.push_back({9,"Stereo USB","WASAPI",true});require(studio::resolveAudioDevice(got,devices)==-1,"Ambiguous device");devices.pop_back();devices.pop_back();require(studio::resolveAudioDevice(got,devices)==-1,"Missing device");
    prefs.systemDefault=true;prefs.frames=0;studio::saveAudioPreferences(file,prefs);got=studio::loadAudioPreferences(file);require(got.systemDefault&&got.frames==0,"Automatic mode not persisted");
    {std::ofstream out(file);out<<"{bad";}bool rejected=false;try{studio::loadAudioPreferences(file);}catch(...){rejected=true;}require(rejected,"Corrupt file not rejected");
    waveform(20.3);waveform(440.);waveform(4123.);waveform(15000.);
    // Reject a signal with different pitch in each half.
    studio::ScopeFrame unstable;unstable.target=440;unstable.hasDry=unstable.settled=true;unstable.count=16384;unstable.dry.resize(unstable.count);
    for(unsigned i=0;i<unstable.count;++i)unstable.dry[i]=float(.2*std::sin(6.283185307179586*(i<8192?440:490)*i/48000));require(studio::scopePitch(unstable)==0,"Unstable pitch accepted");
    if(argc==2){auto root=studio::fs::path(argv[1]);auto doc=studio::read(root/"organs/compositions/01 great.organ.json");auto a=studio::engine(doc),b=studio::engine(doc);a->setStop(0,true);b->setStop(0,true);a->noteOnDivision(0,69);b->noteOnDivision(0,69);float l[256],r[256],l2[256],r2[256],dry[256];bool heard=false,different=false;
        for(int i=0;i<200;++i){a->render(l,r,256);b->renderWithDry(l2,r2,dry,256);for(int j=0;j<256;++j){require(l[j]==l2[j]&&r[j]==r2[j],"Dry tap changed audio output");heard|=std::abs(dry[j])>1e-8;different|=dry[j]!=l2[j];}}require(heard&&different,"Missing pre-acoustic dry signal");}
    std::cout<<"Audio preferences, stable dry trigger, shared stereo timeline and unchanged DSP output passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
