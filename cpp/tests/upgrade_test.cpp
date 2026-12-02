#include "OrganEngine.h"
#include "OrganDocument.h"
#include "OutputRateConverter.h"
#include "dsp/PipeModel.h"
#include "dsp/WindSupply.h"
#include "RenderWorkers.h"
#include <array>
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
        // Direct oversampling states are retained; adaptive release permits >150 ms.
        organ::detail::Pipe p; p.releaseMin=48000;p.releaseMax=62400;p.beginRelease();
        check(p.tail==62400,"release cap regression");
        std::cout<<"Upgrade regression PASS\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
