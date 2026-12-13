#include <map>
#include "VoiceAnalysis.h"
#include "OrganDocument.h"
#include "OrganSchema.h"
#include "ScopedDenormals.h"
#include "dsp/PipeModel.h"
#include <complex>
#include <numeric>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <limits>
#include <iomanip>

namespace studio {
    namespace {
        constexpr double pi=3.14159265358979323846;
        constexpr double sr=48000.;
        using Complex=std::complex<double>;

        void fft(std::vector<Complex>& x, bool inverse=false) {
            const size_t n=x.size();
            for(size_t i=1, j=0; i<n; ++i) {
                size_t bit=n>>1;
                for(; j&bit; bit>>=1)j^=bit;
                j^=bit;
                if(i<j)std::swap(x[i], x[j]);
            }
            for(size_t len=2; len<=n; len*=2) {
                auto step=std::polar(1., (inverse?2:-2)*pi/len);
                for(size_t i=0; i<n; i+=len) {
                    Complex w=1.;
                    for(size_t j=0; j<len/2; ++j) {
                        auto a=x[i+j], b=x[i+j+len/2]*w;
                        x[i+j]=a+b;
                        x[i+j+len/2]=a-b;
                        w*=step;
                    }
                }
            }
            if(inverse)for(auto& v:x)v/=n;
        }
        size_t powerOfTwo(size_t n) {
            size_t p=1;
            while(p<n)p*=2;
            return p;
        }

        std::vector<double> signal(const Json& voice, int note, unsigned seed, int windows=1, const CancelCheck& cancel={}) {
            const double f=frequency(voice, note);
            if(f<20||f>=.45*sr)throw std::runtime_error("Note outside playable frequency range");
            const auto row=voice.at("values").at(note).get<std::vector<double>>();
            std::istringstream input(organ::compilePipe(voice.at("type"), row.data(), int(row.size()), f));
            organ::detail::Reader reader{input};
            organ::detail::Pipe pipe;
            pipe.read(reader, int(sr), 1, true);
            pipe.rng=seed;
            pipe.gate=true;
            organ::ScopedDenormals guard;
            for(int i=0; i<int(sr*std::max(1., 64/f)); ++i) {
                if(i%4096==0 && cancel && cancel())throw std::runtime_error("Calibration cancelled");
                pipe.tick(1., int(sr));
            }
            std::vector<double> out(size_t(sr*std::max(.4, 24/f))*windows);
            for(size_t i=0;i<out.size();++i) {
                if(i%4096==0 && cancel && cancel())throw std::runtime_error("Calibration cancelled");
                out[i]=pipe.tick(1., int(sr));
            }
            return out;
        }
// Autocorrelation selects an independent period; the nearby spectral peak
// refines it. No expected pitch is used to select the fundamental.
        VoiceAnalysis measureSamples(std::vector<double> x, double target, bool display) {
            VoiceAnalysis result;
            result.targetHz=target;
            if(!std::all_of(x.begin(),x.end(),[](double v){return std::isfinite(v);}))throw std::runtime_error("Nonfinite signal");
            double mean=std::accumulate(x.begin(), x.end(), 0.)/x.size(), peak=0;
            for(auto& v:x) {
                v-=mean;
                peak=std::max(peak, std::abs(v));
            }
            if(!std::isfinite(peak)||peak<1e-12)throw std::runtime_error("No stable measurable signal");
            for(auto& v:x)v/=peak;
            const size_t n=x.size(), sz=powerOfTwo(2*n);
            std::vector<Complex> ac(sz);
            std::copy(x.begin(), x.end(), ac.begin());
            fft(ac);
            for(auto& v:ac)v=std::norm(v);
            fft(ac, true);
            std::vector<double> energy(n+1);
            for(size_t i=0; i<n; ++i)energy[i+1]=energy[i]+x[i]*x[i];
            size_t maxLag=std::min(n/3, size_t(sr/15));
            std::vector<double> corr(maxLag+2);
            for(size_t i=0; i<corr.size(); ++i)corr[i]=ac[i].real()/std::sqrt(std::max(1e-30, energy[n-i]*(energy[n]-energy[i])));
            double best=0;
            std::vector<size_t> peaks;
            for(size_t i=2; i<=maxLag; ++i)if(corr[i]>corr[i-1]&&corr[i]>=corr[i+1]) {
                peaks.push_back(i);
                best=std::max(best, corr[i]);
            }
            if(best<.65)throw std::runtime_error("No periodic pitch detected");
            auto candidate=std::find_if(peaks.begin(), peaks.end(), [&](size_t k) {
                return corr[k]>=std::max(.65, .92*best);
            });
            auto k=*candidate;
            double den=corr[k-1]-2*corr[k]+corr[k+1];
            double period=k+(std::abs(den)>1e-12?std::clamp(.5*(corr[k-1]-corr[k+1])/den, -.5, .5):0.);
            double coarse=sr/period;
            const size_t specSize=powerOfTwo(4*n);
            std::vector<Complex> spec(specSize);
            for(size_t i=0; i<n; ++i)spec[i]=x[i]*(.5-.5*std::cos(2*pi*i/(n-1)));
            fft(spec);
            double bin=sr/specSize;
            auto localPeak=[&](double center, double width) {
                size_t lo=size_t(std::max(1., std::floor((center-width)/bin))), hi=size_t(std::min(double(specSize/2-2), std::ceil((center+width)/bin)));
                if(lo>hi)return size_t(0);
                size_t index=lo;
                for(size_t i=lo+1; i<=hi; ++i)if(std::abs(spec[i])>std::abs(spec[index]))index=i;
                return index;
            };
            size_t index=localPeak(coarse, std::max(2*bin, .045*coarse));
            // High notes can have periods shorter than three samples. Require
            // actual spectral support rather than an invented subharmonic.
            size_t strongest=1;
            for(size_t j=2;j<specSize/2-1;++j)if(std::norm(spec[j])>std::norm(spec[strongest]))strongest=j;
            if(!index || std::abs(spec[index])<.025*std::abs(spec[strongest])) {
                if(strongest*bin<=coarse*1.25)throw std::runtime_error("No supported fundamental");
                double total=0, narrow=0;
                size_t width=std::max<size_t>(4,3*specSize/n);
                for(size_t j=1;j<specSize/2;++j) {
                    double e=std::norm(spec[j]); total+=e;
                    if(j+width>=strongest&&j<=strongest+width)narrow+=e;
                }
                if(narrow<.45*total)throw std::runtime_error("No stable spectral line");
                index=strongest;
                for(int h=2;h<=8;++h) {
                    double f=strongest*bin/h;
                    size_t j=localPeak(f,std::max(2*bin,.001*f));
                    if(j && std::abs(spec[j])>=.06*std::abs(spec[strongest]))index=j;
                }
            }
            if(std::abs(spec[index])<std::abs(spec[index-1])||std::abs(spec[index])<std::abs(spec[index+1]))throw std::runtime_error("No local spectral maximum");
            double a=std::log(std::max(1e-30, std::abs(spec[index-1]))), b=std::log(std::max(1e-30, std::abs(spec[index]))), c=std::log(std::max(1e-30, std::abs(spec[index+1])));
            den=a-2*b+c;
            double delta=den<0?std::clamp(.5*(a-c)/den, -.5, .5):0.;
            result.measuredHz=(index+delta)*bin;
            result.cents=1200*std::log2(result.measuredHz/result.targetHz);
            if(display) {
                for(size_t i=0; i<500; ++i)result.waveform.push_back(x[n-1000+2*i]);
                const double fundamental=std::max(1e-30, std::abs(spec[index]));
                for(int h=1; h<=16; ++h) {
                    double f=result.measuredHz*h;
                    if(f>=sr/2)break;
                    auto j=localPeak(f, std::max(2*bin, .003*f));
                    result.harmonics.push_back(20*std::log10(std::max(1e-12, std::abs(spec[j])/fundamental)));
                }
            }
            return result;
        }
        VoiceAnalysis measure(const Json& voice,int note,unsigned seed,bool display,const CancelCheck& cancel={}) {
            return measureSamples(signal(voice,note,seed,1,cancel),frequency(voice,note),display);
        }
        double verify(const Json& voice,int note,const CancelCheck& cancel) {
            double worst=0;
            for(unsigned seed:{42u,7391u}) {
                auto samples=signal(voice,note,seed,3,cancel);
                size_t n=samples.size()/3;
                for(size_t i=0;i<3;++i) {
                    if(cancel&&cancel())throw std::runtime_error("Calibration cancelled");
                    double e=measureSamples(std::vector<double>(samples.begin()+i*n,samples.begin()+(i+1)*n),frequency(voice,note),false).cents;
                    if(!std::isfinite(e))throw std::runtime_error("Nonfinite pitch");
                    if(std::abs(e)>std::abs(worst))worst=e;
                }
            }
            return worst;
        }
        size_t parameter(const Json& voice, const std::string& name) {
            auto& p=voice.at("parameters");
            auto i=std::find(p.begin(), p.end(), name);
            if(i==p.end())throw std::runtime_error("Unknown parameter");
            return size_t(i-p.begin());
        }
    }
    std::string voiceDiagnostics(const Json& voice,int note) {
        const double f=frequency(voice,note);
        if(f<20||f>=.45*sr)return "Note outside playable frequency range";
        auto row=voice.at("values").at(note).get<std::vector<double>>();
        std::istringstream input(organ::compilePipe(voice.at("type"),row.data(),int(row.size()),f));
        organ::detail::Reader reader{input};organ::detail::Pipe pipe;pipe.read(reader,int(sr),1,true);
        auto delayMs=[&](const organ::detail::Delay& delay){double d=delay.k;for(size_t i=0;i<delay.c.size();++i)d+=i*delay.c[i];return 1000*d/pipe.fs;};
        auto param=[&](const char* key){const auto& names=voice.at("parameters");auto it=std::find(names.begin(),names.end(),key);return row.at(it-names.begin());};
        std::ostringstream out;out<<std::fixed<<std::setprecision(5);
        if(pipe.reed)out<<"Resonator: "<<delayMs(pipe.bore)<<" ms | Reed offset: "<<std::showpos<<param("reedOffset")<<std::noshowpos<<" cents";
        else out<<"Pipe: "<<delayMs(pipe.bore)<<" ms | Jet: "<<delayMs(pipe.jet)<<" ms | Offset: "<<std::setprecision(7)<<std::showpos<<param("lengthOffset")<<std::noshowpos<<" ms";
        out<<" | DSP x"<<pipe.factor;return out.str();
    }
    double estimateMonitorPitch(std::vector<double> signal, double target) {
        return measureSamples(std::move(signal), target, false).measuredHz;
    }
    VoiceAnalysis analyzeVoice(const Json& voice, int note, unsigned seed) {
        return measure(voice, note, seed, true);
    }
    bool calibrateNote(Json& voice, int note, double& error, const CancelCheck& cancel) {
        error=std::numeric_limits<double>::quiet_NaN();
        auto draft=voice;
        const bool reed=voice.at("type")=="reed";
        const auto offset=parameter(voice, reed?"reedOffset":"lengthOffset");
        auto& value=draft["values"].at(note).at(offset);
        const auto* bounds=reed?organ::schema::reed:organ::schema::flue;
        const double original=value.get<double>();
        draft["values"][note][parameter(voice,"outputLevel")]=.5;
        const double f=frequency(voice,note);
        if(f<20||f>=.45*sr)return false;
        auto checked=[&]() {
            try { return verify(draft,note,cancel); }
            catch(...) { if(cancel&&cancel())throw; return std::numeric_limits<double>::quiet_NaN(); }
        };
        error=checked();
        if(std::isfinite(error)&&std::abs(error)<=1)return true;
        double best=std::numeric_limits<double>::infinity(), bestX=original;
        double prevX=0,prevE=0; bool previous=false;
        double nominal=reed?1.:-1200*f*(draft["values"][note][parameter(voice,"closed")].get<double>()?2:1)/(1000*std::log(2.));
        for(int i=0;i<10;++i) {
            double x=value.get<double>(), e;
            try { e=measure(draft,note,1729,false,cancel).cents; }
            catch(...) { if(cancel&&cancel())throw; break; }
            if(!std::isfinite(e))break;
            if(std::abs(e)<best) { best=std::abs(e); bestX=x; }
            if(std::abs(e)<.15||std::abs(e)>100)break;
            double slope=nominal;
            if(previous&&std::abs(x-prevX)>1e-12) {
                double observed=(e-prevE)/(x-prevX);
                if(observed/nominal>.15&&observed/nominal<6)slope=observed;
            }
            prevX=x;prevE=e;previous=true;
            double next=std::clamp(x-e/slope,bounds[offset].lo,bounds[offset].hi);
            if(std::abs(next-x)<1e-12)break;
            value=next;
        }
        value=bestX;
        double verified=checked();
        if(!std::isfinite(verified)||std::abs(verified)>1)return false;
        error=verified;
        voice["values"][note][offset]=bestX;
        return true;
    }
    BankCalibration calibrateBank(const Json& voice,const CancelCheck& cancel,const std::function<void(int)>& progress,const std::string& mode) {
        validateVoice(voice);
        if(mode!="full"&&mode!="fast"&&mode!="extremes")throw std::runtime_error("Unknown calibration mode");
        BankCalibration result{voice,Json::array()};
        const bool reed=voice.at("type")=="reed";
        const auto offset=parameter(voice,reed?"reedOffset":"lengthOffset");
        const auto* bounds=reed?organ::schema::reed:organ::schema::flue;
        std::vector<int> allowed, wanted;
        std::map<int,double> anchors;
        std::map<int,Json> reports;
        for(int n=0;n<128;++n)if(frequency(voice,n)>=20&&frequency(voice,n)<.45*sr)allowed.push_back(n);
        if(mode=="full")wanted=allowed;
        else if(!allowed.empty()) {
            wanted={allowed.front(),allowed.back()};
            if(mode=="fast")for(auto& r:voice.at("references"))if(std::find(allowed.begin(),allowed.end(),r.get<int>())!=allowed.end())wanted.push_back(r);
            std::sort(wanted.begin(),wanted.end());wanted.erase(std::unique(wanted.begin(),wanted.end()),wanted.end());
        }
        auto run=[&](int n){
            if(cancel&&cancel())throw std::runtime_error("Calibration cancelled");
            double error;bool ok=calibrateNote(result.voice,n,error,cancel);
            if(!ok&&result.voice["values"][n]!=voice["values"][n]) {
                result.voice["values"][n]=voice["values"][n];
                ok=calibrateNote(result.voice,n,error,cancel);
            }
            if(ok)anchors[n]=result.voice["values"][n][offset].get<double>()-voice["values"][n][offset].get<double>();
            else result.voice["values"][n]=voice["values"][n];
            reports[n]={{"note",n},{"target_hz",frequency(voice,n)},{"error_cents",std::isfinite(error)?Json(error):Json(nullptr)},{"status",ok?"verified":"failed"}};
        };
        auto interpolate=[&](int n)->bool {
            std::vector<int> keys;
            for(auto& a:anchors)if(reed||voice["values"][a.first][parameter(voice,"closed")]==voice["values"][n][parameter(voice,"closed")])keys.push_back(a.first);
            auto hi=std::upper_bound(keys.begin(),keys.end(),n);
            if(hi==keys.begin()||hi==keys.end())return false;
            // Match Python's shape-preserving cubic interpolation of offset
            // corrections, without requiring SciPy or extrapolating.
            const size_t count=keys.size();
            std::vector<double> h(count-1), secant(count-1), slope(count);
            for(size_t i=0;i+1<count;++i) {
                h[i]=keys[i+1]-keys[i];
                secant[i]=(anchors.at(keys[i+1])-anchors.at(keys[i]))/h[i];
            }
            auto endpoint=[](double h0,double h1,double d0,double d1) {
                const double m=((2*h0+h1)*d0-h0*d1)/(h0+h1);
                if(m*d0<=0)return 0.;
                if(d0*d1<0&&std::abs(m)>3*std::abs(d0))return 3*d0;
                return m;
            };
            if(count==2)slope[0]=slope[1]=secant[0];
            else {
                slope.front()=endpoint(h[0],h[1],secant[0],secant[1]);
                slope.back()=endpoint(h[count-2],h[count-3],secant[count-2],secant[count-3]);
                for(size_t i=1;i+1<count;++i) {
                    if(secant[i-1]*secant[i]<=0)continue;
                    const double w1=2*h[i]+h[i-1],w2=h[i]+2*h[i-1];
                    slope[i]=(w1+w2)/(w1/secant[i-1]+w2/secant[i]);
                }
            }
            const size_t i=size_t(hi-keys.begin()-1);
            const double t=(n-keys[i])/h[i], t2=t*t,t3=t2*t;
            const double correction=(2*t3-3*t2+1)*anchors.at(keys[i])
                +(t3-2*t2+t)*h[i]*slope[i]
                +(-2*t3+3*t2)*anchors.at(keys[i+1])
                +(t3-t2)*h[i]*slope[i+1];
            result.voice["values"][n][offset]=std::clamp(
                voice["values"][n][offset].get<double>()+correction,
                bounds[offset].lo,bounds[offset].hi);
            return true;
        };
        const int total=std::max(1,int(wanted.size())+(mode=="fast"?8:0));int count=0;
        for(int n:wanted){run(n);if(progress)progress(++count*128/total);}
        if(mode=="fast"&&anchors.size()<2)throw std::runtime_error("Fewer than two stable tuning references; no changes applied");
        if(mode=="fast")for(int i=0;i<8;++i){
            int best=-1,dist=-1;for(int n:allowed)if(!reports.count(n)){int d=128;for(auto& r:reports)d=std::min(d,std::abs(n-r.first));if(d>dist){best=n;dist=d;}}
            if(best<0)break;interpolate(best);run(best);if(progress)progress(++count*128/total);
        }
        for(int n=0;n<128;++n){
            if(cancel&&cancel())throw std::runtime_error("Calibration cancelled");
            Json row={{"note",n},{"target_hz",frequency(voice,n)},{"error_cents",nullptr}};
            if(std::find(allowed.begin(),allowed.end(),n)==allowed.end()){row["status"]="excluded";++result.excluded;}
            else if(reports.count(n)){row=reports.at(n);if(row["status"]=="verified")++result.verified;else ++result.failed;}
            else if(mode=="fast"&&interpolate(n)){row["status"]="estimated";++result.estimated;}
            else {row["status"]="untested";++result.untested;}
            result.results.push_back(std::move(row));
        }
        if(progress)progress(128);
        validateVoice(result.voice);return result;
    }
    void propagateVoice(Json& voice, int note, double decay) {
        if(!std::isfinite(decay)||decay<0||decay>120)throw std::runtime_error("Decay must be between 0 and 120 dB/octave");
        auto draft=voice;
        auto row=voice.at("values").at(note);
        auto level=parameter(voice, "outputLevel"), diameter=parameter(voice, "boreDiameter");
        // Clamp to the schema bounds, as python/bank_io.propagated_bank does.
        const auto* bounds=voice.at("type")=="reed"?organ::schema::reed:organ::schema::flue;
        for(int n=0; n<128; ++n) {
            auto r=row;
            r[diameter]=std::clamp(row[diameter].get<double>()*std::exp2(-(n-note)/16.), bounds[diameter].lo, bounds[diameter].hi);
            r[level]=std::min(bounds[level].hi, row[level].get<double>()*std::pow(10., -decay*(n-note)/240.));
            draft["values"][n]=std::move(r);
        }
        validateVoice(draft);
        voice=std::move(draft);
    }
}
