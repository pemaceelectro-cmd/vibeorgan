#include "OrganDocument.h"
#include "dsp/PipeModel.h"
#include "ScopedDenormals.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <stdexcept>
using Clock=std::chrono::steady_clock;
int main(int argc,char **argv){
    try {
        if(argc<2)return 2;
        organ::ScopedDenormals denormals;
        std::cout<<"voice,kind,midi,frequency,factor,substeps,stage,ns_per_native_frame,checksum\n"<<std::setprecision(10);
        for(int a=1;a<argc;++a){
            nlohmann::json j; std::ifstream in(argv[a]); in>>j;
            auto kind=j.at("type").get<std::string>();auto label=j.at("register").get<std::string>();
            for(int midi:{36,60,84,108,120}){
                auto row=j.at("values").at(midi).get<std::vector<double>>();
                double f=440*std::exp2((midi-69)/12.)*j.at("frequency_multiplier").get<double>();
                if(f<20||f>21600)continue;
                auto bytes=organ::compilePipe(kind,row.data(),int(row.size()),f);
                auto prepare=[&](){std::istringstream stream(bytes);organ::detail::Reader r{stream};organ::detail::Pipe p;p.read(r,48000,1,true);p.gate=true;p.rng=12345;return p;};
                constexpr int n=24000;
                for(int stage=0;stage<5;++stage){
                    auto p=prepare();for(int i=0;i<2048;++i)p.tick(1.,48000);
                    double sum=0;const auto start=Clock::now();
                    for(int i=0;i<n;++i){
                        double y=0;
                        if(stage==0)y=p.tick(1.,48000);
                        else if(stage==1)for(int k=0;k<p.factor;++k){const auto noise=p.noise();y=p.reed?p.reedTick(noise,1.):p.parameters[organ::detail::FlueParam::Closed]>.5?p.flue<true>(noise,1.):p.flue<false>(noise,1.);}
                        else if(stage==2)for(int k=0;k<p.factor;++k)y=organ::detail::cascade(p.decimator,p.noise());
                        else if(stage==3){double x=p.noise(),v=x;for(std::size_t k=0;k<p.radiation.size();++k)v+=p.weights[k]*p.radiation[k].tick(x);y=organ::detail::cascade(p.voicing,v*p.inverseNorm);}
                        else for(int k=0;k<p.factor;++k)y=p.bore.tick(p.noise());
                        sum+=y;
                    }
                    double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/n;
                    const char *stages[]={"full","physical_core","decimator_with_noise","radiation_voicing_with_noise","bore_delay_with_noise"};
                    std::cout<<label<<','<<kind<<','<<midi<<','<<f<<','<<p.factor<<','<<p.substeps<<','<<stages[stage]<<','<<ns<<','<<sum<<'\n';
                }
            }
        }
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
