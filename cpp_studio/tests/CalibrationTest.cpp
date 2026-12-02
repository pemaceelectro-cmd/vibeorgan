#include "VoiceAnalysis.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace studio;
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void correctionTest(Json voice,const std::string& offset,double delta) {
    const int n=69;
    auto& names=voice.at("parameters");
    const auto index=std::find(names.begin(),names.end(),offset)-names.begin();
    double old=voice["values"][n][index].get<double>();
    editVoice(voice,n,offset,old+delta);
    check(std::abs(analyzeVoice(voice,n).cents)>1,"Detuning fixture ineffective");
    auto detuned=voice;
    double error=0;
    check(calibrateNote(voice,n,error),"Calibration failed");
    check(std::abs(error)<=1,"Calibration exceeded tolerance");
    check(std::abs(analyzeVoice(voice,n,1234).cents)<=1,"Independent measurement failed");
    check(voice["values"][n][index]!=detuned["values"][n][index],"Offset was not corrected");
    detuned["values"][n][index]=voice["values"][n][index];
    check(voice==detuned,"Calibration altered non-tuning parameters");
}
}
int main(int argc,char** argv) {
    try {
        using namespace studio;
        if(argc!=2)return 1;
        auto base=fs::path(argv[1])/"voices";
        auto flue=read(base/"01 Principal.voice.organ");
        auto reed=read(base/"07 Trumpet.voice.organ");
        correctionTest(flue,"lengthOffset",.02);
        correctionTest(reed,"reedOffset",5.);
        auto original=flue;
        double error=0;
        check(!calibrateNote(flue,0,error)&&flue==original,"Excluded note modified");
        bool cancelled=false;
        int progress=0;
        try {calibrateBank(flue,[&]{return progress>=17;},[&](int n){progress=n;});}
        catch(const std::runtime_error& e){cancelled=std::string(e.what())=="Calibration cancelled";}
        check(cancelled&&progress==17&&flue==original,"Bank cancellation failed");
        std::cout<<"Verified real Flue/Reed corrections, preservation of voicing, excluded rows and cancellation\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
