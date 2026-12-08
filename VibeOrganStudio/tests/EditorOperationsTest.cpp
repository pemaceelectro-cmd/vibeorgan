#include "EditorOperations.h"
#include "Midi.h"
#include "VoiceAnalysis.h"
#include <iostream>
#include <cmath>
using namespace studio;
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){
    try {
        if(argc!=2)return 1;
        fs::path base=argv[1];
        auto voice=read(base/"voices/01 Principal.voice.organ");
        auto stop=newStop("Parity test");
        auto id=importVoice(stop,voice,"test");
        addRank(stop,0,id,1.,0.);addRank(stop,0,id,.8,0.);
        editRankGain(stop,0,0,69,-6.);
        check(std::abs(stop["sections"][0]["pipes"][0]["note_gains"][69].get<double>()-std::pow(10.,-.3))<1e-12,"Key gain");
        decayRank(stop,0,0,70,6,6);
        auto& curve=stop["sections"][0]["pipes"][0]["note_gains"];
        check(std::abs(curve[76].get<double>()-std::pow(10.,-.15))<1e-12&&curve[76]==curve[77],"Decay");
        spreadUnisons(stop,0,0,4.);
        check(stop["sections"][0]["pipes"][0]["detune_cents"]==-2&&stop["sections"][0]["pipes"][1]["detune_cents"]==2,"Spread");
        moveRank(stop,0,1,-1);check(stop["sections"][0]["pipes"][0]["gain"]==.8,"Rank ordering");
        bool rejected=false;try{removeLibraryVoice(stop,id);}catch(...){rejected=true;}check(rejected,"Used voice deletion");
        validateStop(stop);
        auto organ=read(base/"organs/compositions/01 great.organ.json");
        organ=previewDocument(organ,stop);
        addDivision(organ,"solo");setCouplers(organ,Json::array({Json::array({"great","solo"})}));
        setScalar(organ,"/acoustics/room/width","19.5");
        check(organ["acoustics"]["room"]["width"]==19.5,"Fractional room width");
        check(!scalarFields(organ,"/acoustics/room").empty(),"Scalar fields");
        engine(organ);removeDivision(organ,"solo");engine(organ);check(organ["couplers"].empty(),"Remove coupled division");
        Json score={{"ppq",480},{"tracks",Json::array({"Test"})},{"notes",Json::array({Json::array({0,0,69,0,480,100})})},{"other",Json::array()},{"automation",Json::object()},{"tempo_map",{{"0",500000}}},{"meter_map",{{"0","4/4"}}},{"end_tick",480}};
        auto project=newProject(organ,score);
        editScoreNote(project,-1,Json::array({0,0,72,480,960,90}));
        editScoreNote(project,0,Json::array({0,0,70,0,240,100}));
        setTempo(project,480,60.);
        auto state=automationAt(project,0);state["trem"]["great"]={5.,.04};setAutomation(project,480,state);
        check(automationAt(project,480)["trem"]["great"][1]==.04,"Trem automation");
        project["settings"]["tail"]="0.1";project["settings"]["wet_db"]="-80";
        int frames=0;double peak=0;renderMidi(project,[&](auto l,auto,int n){frames+=n;for(int i=0;i<n;++i)peak=std::max(peak,std::abs(double(l[i])));});
        check(frames==76800&&peak>0,"Edited MIDI render");
        eraseScoreNote(project,1);eraseScoreEvent(project,480);check(project["score"]["automation"].empty()&&project["score"]["tempo_map"].size()==1,"Event deletion");
        auto extremes=calibrateBank(voice,{}, {},"extremes");check(extremes.results.size()==128&&extremes.verified+extremes.failed==2&&extremes.estimated==0,"Extreme mode");
        auto fast=calibrateBank(voice,{}, {},"fast");check(fast.verified>=2&&fast.estimated>0&&fast.verified+fast.failed+fast.excluded+fast.estimated+fast.untested==128,"Fast mode reporting");
        for(int n=0;n<128;++n)for(size_t i=0;i<voice["parameters"].size();++i)if(voice["parameters"][i]!="lengthOffset")check(fast.voice["values"][n][i]==voice["values"][n][i],"Non-tuning parameter altered");
        std::cout<<"Stop, room, division, MIDI automation, extremes and fast calibration passed; "<<fast.verified<<" verified, "<<fast.estimated<<" estimated\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
