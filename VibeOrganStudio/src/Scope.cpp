#include "Scope.h"
#include "VoiceAnalysis.h"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace studio {
ScopeCapture::ScopeCapture(){for(auto* group:{&history_,&snapshot_})for(auto& channel:*group)channel.resize(capacity);}
void ScopeCapture::reset(double target,bool hasDry,double settleSeconds) noexcept {
    generation_.fetch_add(1,std::memory_order_release);
    position_=filled_=0;elapsed_=0;target_=target;hasDry_=hasDry;
    desired_=16384;
    if(target>=15 && target<24000){const double periods=target<32.7?36.:12.;desired_=std::min(capacity,std::max(16384u,static_cast<unsigned>(std::ceil(periods*48000/target/256)*256)));}
    settleSamples_=static_cast<unsigned long long>(48000*std::clamp(std::max(settleSeconds,target>0&&target<32.7?64/target:0.),0.,60.));
}
void ScopeCapture::clear() noexcept {ready_.store(false,std::memory_order_relaxed);reset();}
void ScopeCapture::push(const float* dry,const float* stereo,unsigned n) noexcept {
    for(unsigned i=0;i<n;++i){history_[0][position_]=dry?dry[i]:0;history_[1][position_]=stereo[2*i];history_[2][position_]=stereo[2*i+1];position_=(position_+1)%capacity;}
    filled_=std::min(desired_,filled_+n);elapsed_+=n;
}
void ScopeCapture::publish(float peak) noexcept {
    if(ready_.load(std::memory_order_acquire)||!filled_)return;
    const unsigned start=(position_+capacity-filled_)%capacity,first=std::min(filled_,capacity-start);
    for(unsigned c=0;c<3;++c){std::copy_n(history_[c].data()+start,first,snapshot_[c].data());std::copy_n(history_[c].data(),filled_-first,snapshot_[c].data()+first);}
    snapshotCount_=filled_;snapshotPeak_=peak;snapshotTarget_=target_;snapshotDry_=hasDry_;snapshotSettled_=elapsed_>=settleSamples_&&filled_==desired_;
    snapshotGeneration_=generation_.load(std::memory_order_relaxed);
    ready_.store(true,std::memory_order_release);
}
bool ScopeCapture::read(ScopeFrame& f){
    if(!ready_.load(std::memory_order_acquire))return false;
    if(snapshotGeneration_!=generation_.load(std::memory_order_acquire)){ready_.store(false,std::memory_order_release);return false;}
    f.count=snapshotCount_;f.peak=snapshotPeak_;f.target=snapshotTarget_;f.hasDry=snapshotDry_;f.settled=snapshotSettled_;
    f.dry.assign(snapshot_[0].begin(),snapshot_[0].begin()+f.count);f.left.assign(snapshot_[1].begin(),snapshot_[1].begin()+f.count);f.right.assign(snapshot_[2].begin(),snapshot_[2].begin()+f.count);
    const bool current=snapshotGeneration_==generation_.load(std::memory_order_acquire);
    ready_.store(false,std::memory_order_release);return current;
}
double scopePitch(const ScopeFrame& f){
    if(!f.hasDry||!f.settled||f.target<=0||f.dry.size()<12)return 0;
    const auto mid=f.dry.begin()+f.dry.size()/2;
    try{double a=estimateMonitorPitch({f.dry.begin(),mid},f.target),b=estimateMonitorPitch({mid,f.dry.end()},f.target);
        if(a>0&&b>0&&std::abs(1200*std::log2(a/b))<=5)return estimateMonitorPitch({f.dry.begin(),f.dry.end()},f.target);
    }catch(...){}return 0;
}
ScopeWindow scopeWindow(const ScopeFrame& f,double measured){
    ScopeWindow w; if(f.count<4)return w;
    w.locked=std::isfinite(measured)&&measured>0&&f.hasDry;
    w.frequency=w.locked?measured:(f.target>0?f.target:440.);
    double period=48000/w.frequency;w.span=std::min(3*period,double(f.count-2));w.start=std::max(0.,f.count-1-w.span);
    if(!w.locked)return w;
    double mean=std::accumulate(f.dry.begin(),f.dry.end(),0.)/f.count;
    int latest=-1,best=-1;double slope=0;
    for(unsigned k=0;k+1<f.count&&k+w.span+2<f.count;++k)if(f.dry[k]<=mean&&f.dry[k+1]>mean)latest=int(k);
    if(latest>=0)for(int k=std::max(0,int(std::ceil(latest-period)));k<=latest;++k)if(f.dry[k]<=mean&&f.dry[k+1]>mean&&f.dry[k+1]-f.dry[k]>slope){slope=f.dry[k+1]-f.dry[k];best=k;}
    if(best>=0)w.start=best+(mean-f.dry[best])/slope;else w.locked=false;
    return w;
}
}
