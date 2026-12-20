#include "OrganEngine.h"
#include "OrganDocument.h"
#include "OutputRateConverter.h"
#include "dsp/PipeModel.h"
#include "dsp/WindSupply.h"
#include "RenderWorkers.h"
#include <nlohmann/json.hpp>
#include <array>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>
using organ::Engine;
void check(bool v, const char *why) { if (!v) throw std::runtime_error(why); }
int main(int argc, char **argv) {
    try {
        if (argc != 2) return 2;
        const auto bank = organ::compileDocument(std::filesystem::u8path(argv[1]),48000);
        auto load = [&] { std::istringstream input(bank); return Engine::load(input); };
        // Stress generation publication, including jobs shorter than wake-up time.
        {
            organ::RenderWorkers pool(4);
            for(int i=0;i<5000;++i) {
                std::array<std::atomic<int>,8> seen{};
                auto job=[&](int n) noexcept { ++seen[n]; };
                pool.run(8,job);
                for(auto &v:seen) check(v.load()==1,"worker job lost or duplicated");
            }
        }
        auto a=load(), b=load(); b->prepareWorkers(4);
        for (auto *e:{a.get(),b.get()}) {
            for(int s=0;s<int(e->stops().size());++s) e->setStop(s,true);
            for(int d=0;d<int(e->divisions().size());++d)
                for(int n:{48,55,60,64,67,72}) e->noteOnDivision(d,n);
            e->setWetDb(-6);
        }
        check(a->activePipes()>=48,"fixture not sufficiently polyphonic");
        std::array<float,128> al{},ar{},bl{},br{};
        double maxError=0.;
        for(int i=0;i<256;++i) {
            if(i==32) {a->allOff();b->allOff();}
            if(i==48) {a->noteOnDivision(0,60);b->noteOnDivision(0,60);}
            if(i==64) {a->allOff();b->allOff();}
            a->render(al.data(),ar.data(),128); b->render(bl.data(),br.data(),128);
            for(int j=0;j<128;++j) {
                check(std::isfinite(al[j])&&std::isfinite(ar[j])&&std::isfinite(bl[j])&&std::isfinite(br[j]),"nonfinite parallel output");
                maxError=std::max({maxError,double(std::abs(al[j]-bl[j])),double(std::abs(ar[j]-br[j]))});
            }
        }
        check(maxError<1e-5,"parallel signal mismatch");
        for(int i=0;i<1000&&b->activePipes();++i)b->render(bl.data(),br.data(),128);
        check(b->activePipes()==0,"release never completed");
        std::cout<<"Parallel max absolute error: "<<maxError<<'\n';
        // A440 fixed latency is exactly a 40-frame delay before the room.
        a=load();b=load(); b->enableFixedLatency(true);
        for(auto *e:{a.get(),b.get()}) {
            for(int s=0;s<int(e->stops().size());++s)e->setStop(s,s==0);
            e->setWetDb(-80);e->noteOnDivision(e->stops()[0].division,60);
        }
        constexpr int length=8192;
        std::vector<float> x(length),y(length),z(length),w(length);
        a->render(x.data(),y.data(),length); b->render(z.data(),w.data(),length);
        check(b->outputLatency()==40,"wrong declared fixed latency");
        double err=0., peak=0.;
        for(int i=40;i<length;++i){err=std::max(err,double(std::abs(x[i-40]-z[i])));peak=std::max(peak,double(std::abs(x[i-40])));}
        check(peak>1e-7&&err<.005,"fixed latency signal misalignment");
        std::cout<<"Fixed latency shift: 40; peak "<<peak<<", max error "<<err<<'\n';
        for(int rate:{44100,48000,88200,96000,176400,192000}) {
            check(b->setOutputRate(rate),"rate rejected");
            check(b->outputLatency()==Engine::fixedOutputLatency(rate),"latency mismatch");
            organ::OutputRateConverter converter; converter.configure(rate);
            int cursor=0; std::array<float,512> l{},r{};
            converter.render(l.data(),r.data(),512,[&](float *u,float *v,int count){for(int i=0;i<count;++i)u[i]=v[i]=cursor++==0?1.f:0.f;});
            const int impulse=int(std::max_element(l.begin(),l.end())-l.begin());
            check(std::abs(impulse-converter.latency())<=1,"converter latency impulse mismatch");
        }
        // Reservoir response, bounds and recovery. No empirical pressure claim.
        organ::detail::WindSupply reservoir; reservoir.prepare(48000); reservoir.load=100;
        for(int i=0;i<48000;++i)reservoir.tick();
        check(reservoir.pressure<.99&&reservoir.pressure>=.85,"wind load not applied");
        reservoir.load=0; for(int i=0;i<96000;++i)reservoir.tick();
        check(reservoir.pressure>.999,"wind recovery failed");
        // Physical bellows: dip on a chord, bounded overshoot on release, recovery.
        {
            organ::detail::WindSupply bellows; bellows.physical=true; bellows.prepare(48000);
            double low=2,high=0;
            bellows.load=.4*bellows.capacity;
            for(int i=0;i<96000;++i){bellows.tick();low=std::min(low,bellows.pressure);}
            check(low<.97&&low>.6,"bellows attack dip out of range");
            check(bellows.pressure<1.&&bellows.pressure>1.-bellows.droop-.03,"bellows steady droop out of range");
            bellows.load=0;
            for(int i=0;i<96000;++i){bellows.tick();high=std::max(high,bellows.pressure);}
            check(high>1.&&high<1.4,"bellows release overshoot out of range");
            check(std::abs(bellows.pressure-1.)<.005,"bellows recovery failed");
            bellows.reset(); check(bellows.pressure==1.&&bellows.bellows.chest==1.,"bellows reset");
        }
        // Bellows in a document: flag 2 bank, pressure follows the held pipes.
        {
            auto doc=nlohmann::json::parse(std::ifstream(std::filesystem::u8path(argv[1])));
            auto mapping=nlohmann::json::object();
            for(auto it=doc.at("compasses").begin();it!=doc.at("compasses").end();++it) mapping[it.key()]=0;
            auto reservoir=nlohmann::json{{"nominal_pa",750.},{"capacity_cm2",40.},{"droop",.04},{"recovery_seconds",.18}};
            doc["wind_supply"]={{"enabled",true},{"division_reservoirs",mapping},{"reservoirs",nlohmann::json::array({reservoir})}};
            const auto path=std::filesystem::temp_directory_path()/"vo_upgrade_bellows.organ.json";
            std::ofstream(path,std::ios::binary)<<doc.dump();
            check(organ::compileDocument(path,48000).rfind("ORGAN_NATIVE_8 1 ",0)==0,"regulator bank flag changed");
            doc["wind_supply"]["reservoirs"][0]["bellows"]={{"volume_l",3000.},{"plate_area_m2",2.5},{"damping",.2},
                {"trunk_length_m",1.5},{"trunk_diameter_cm",40.},{"chest_volume_l",1000.}};
            std::ofstream(path,std::ios::binary|std::ios::trunc)<<doc.dump();
            const auto text=organ::compileDocument(path,48000);
            std::filesystem::remove(path);
            check(text.rfind("ORGAN_NATIVE_8 2 ",0)==0,"bellows bank flag missing");
            std::istringstream input(text); auto e=Engine::load(input);
            for(int s=0;s<int(e->stops().size());++s) e->setStop(s,true);
            std::array<float,256> l{},r{};
            for(int n:{48,52,55,60,64,67,72}) e->noteOnDivision(0,n);
            double low=2;
            for(int i=0;i<200;++i){e->render(l.data(),r.data(),256);low=std::min(low,e->windPressure(0));}
            check(low<.995&&low>.3,"bellows did not respond to the chord");
            for(int n:{48,52,55,60,64,67,72}) e->noteOffDivision(0,n);
            for(int i=0;i<1200;++i) e->render(l.data(),r.data(),256);
            check(std::abs(e->windPressure(0)-1.)<.01,"bellows did not recover in the engine");
            for(float x:l) check(std::isfinite(x),"bellows render not finite");
            // Source clocks share the master reservoirs: same pressure at any tuning.
            std::vector<double> pressures[2];
            for(int t=0;t<2;++t){
                std::istringstream again(text); auto f=Engine::load(again);
                check(f->setTuning(t?415.:440.,t?3:0),"tuning rejected");
                for(int s=0;s<int(f->stops().size());++s) f->setStop(s,true);
                for(int n:{48,52,55,60,64,67,72}) f->noteOnDivision(0,n);
                for(int i=0;i<100;++i){f->render(l.data(),r.data(),256);pressures[t].push_back(f->windPressure(0));}
                for(float x:l) check(std::isfinite(x),"pitched bellows render not finite");
            }
            check(pressures[0]==pressures[1],"pitch clocks changed the reservoir pressure");
        }
        // Direct oversampling states are retained; adaptive release permits >150 ms.
        organ::detail::Pipe p; p.releaseMin=48000;p.releaseMax=62400;p.beginRelease();
        check(p.tail==62400,"release cap regression");
        std::cout<<"Upgrade regression PASS\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
