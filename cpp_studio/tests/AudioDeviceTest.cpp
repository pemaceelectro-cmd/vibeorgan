#include "Playback.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

int main(int argc,char** argv) {
    try {
        studio::Playback playback;
        auto devices=playback.devices();
        auto selected=std::find_if(devices.begin(),devices.end(),[](const auto& d){return d.id>=0&&d.supported;});
        if(selected==devices.end()) {
            std::cerr<<"No compatible stereo device; physical/virtual audio test skipped\n";
            return 77;
        }
        const int device=selected->id;
        for(unsigned long frames:{128ul,1024ul,0ul}) {
            playback.configure(device,frames);
            if(playback.device()!=device||playback.blockSize()!=frames)return 2;
            playback.samples(std::vector<float>(4800*2,.2f));
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            studio::ScopeFrame scope;
            if(!playback.monitor(scope)||scope.count==0||scope.peak<.19f||scope.peak>.21f)return 4;
            playback.stop();
        }
        bool rejected=false;
        try {playback.configure(device,333);}catch(const std::runtime_error&){rejected=true;}
        if(!rejected||playback.device()!=device||playback.blockSize()!=0)return 3;
        if(argc==2) {
            auto organ=studio::read(studio::fs::path(argv[1])/"organs/compositions/01 great.organ.json");
            playback.configure(device,512);
            playback.start(studio::engine(organ));
            playback.wet(-12.,false);
            playback.stopEnabled(0,true);
            playback.note(0,69,true);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            playback.note(0,69,false);
            playback.stop();
        }
        std::cout<<"Opened selected device "<<device<<" ("<<selected->name<<") with explicit and automatic buffers\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
