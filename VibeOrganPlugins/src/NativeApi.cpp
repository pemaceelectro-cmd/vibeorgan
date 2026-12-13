#include "NativeApi.h"
#include "OrganEngine.h"
#include "OrganDocument.h"
#include "ScopedDenormals.h"
#include "dsp/PipeModel.h"
#include <sstream>
#include <string>
#include <stdexcept>
namespace {
thread_local std::string error;
using organ::Engine;
using organ::detail::Pipe;
Engine *engine(void *p) { return static_cast<Engine *>(p); }
Pipe *pipe(void *p) { return static_cast<Pipe *>(p); }
template<class F> void *open(F f) noexcept {
    try { error.clear(); return f(); }
    catch (const std::exception &e) { error = e.what(); }
    catch (...) { error = "Unknown native error"; }
    return nullptr;
}
}
extern "C" {
int vo_abi_version() { return 4; }
const char *vo_error() { return error.c_str(); }
void *vo_open(const char *path, int rate, int workers) {
    return open([&]() -> void * {
        if (!path) throw std::invalid_argument("Missing instrument path");
        std::istringstream input(organ::compileDocument(std::filesystem::u8path(path), rate));
        auto e = Engine::load(input); e->prepareWorkers(workers); return e.release();
    });
}
void vo_close(void *p) { delete engine(p); }
int vo_divisions(void *p) { return p ? int(engine(p)->divisions().size()) : 0; }
const char *vo_division_name(void *p, int d) { return p && d >= 0 && d < vo_divisions(p) ? engine(p)->divisions()[d].name.c_str() : nullptr; }
int vo_active(void *p) { return p ? engine(p)->activePipes() : 0; }
int vo_latency(void *p) { return p ? engine(p)->outputLatency() : 0; }
void vo_note(void *p, int d, int n, int on) { if (p) { if (on) engine(p)->noteOnDivision(d,n); else engine(p)->noteOffDivision(d,n); } }
void vo_all_off(void *p) { if(p) engine(p)->allOff(); }
void vo_reset(void *p) { if(p) engine(p)->reset(); }
void vo_stop(void *p, int i, int on) { if(p) engine(p)->setStop(i,on != 0); }
void vo_coupler(void *p, int a, int b, int on) { if(p) engine(p)->setCoupler(a,b,on != 0); }
void vo_trem(void *p, int d, double r, double depth) { if(p) engine(p)->setTremulant(d,r,depth); }
int vo_tuning(void *p, double a4, int t) { return p && engine(p)->setTuning(a4,t); }
void vo_wet(void *p, double x) { if(p) engine(p)->setWetDb(x); }
void vo_gain(void *p, double x) { if(p) engine(p)->setGainDb(x); }
void vo_width(void *p, double x) { if(p) engine(p)->setStereoWidth(x); }
void vo_bypass(void *p, int on) { if(p) engine(p)->setReverbBypass(on != 0); }
int vo_late_model(void *p, int model) {
    if (!p || model < 0 || model > 1) return 0;
    if (model == 1) {
        std::string message;
        if (!engine(p)->prepareLateReverb(&message)) { error = message; return 0; }
    }
    engine(p)->setLateReverbModel(organ::LateReverbModel(model));
    return 1;
}
int vo_late_default(void *p) { return p ? int(engine(p)->defaultLateReverbModel()) : 0; }
void vo_balance(void *p, double direct, double early, double late) {
    if (p) engine(p)->setAcousticBalanceDb(direct, early, late);
}
double vo_pressure(void *p, int d) { return p ? engine(p)->windPressure(d) : 1.; }
int vo_render(void *p, float *l, float *r, int n) { if(!p || !l || !r || n < 0) return 0; engine(p)->render(l,r,n); return 1; }
int vo_zones(void *p) { return p ? engine(p)->zoneCount() : 0; }
const char *vo_zone_name(void *p, int z) { return p && z >= 0 && z < vo_zones(p) ? engine(p)->zoneName(z).c_str() : nullptr; }
void vo_monitor_wet(void *p, double wet) { if (p) engine(p)->setMonitorWet(wet); }
int vo_monitor_render(void *p, const double *sources, double *out, int n, int channels) {
    if (!p || !sources || !out || n < 0 || channels != 2 * vo_zones(p) || engine(p)->sampleRate() != 48000) return 0;
    engine(p)->renderMonitor(sources, n, out); return 1;
}
void *vo_pipe_open(const char *kind, const double *values, int count, double frequency, unsigned seed) {
    return vo_pipe_open_character(kind, values, count, frequency, seed, nullptr, 0);
}
void *vo_pipe_open_character(const char *kind, const double *values, int count, double frequency,
                             unsigned seed, const double *character, int characterCount) {
    return open([&]() -> void * {
        if (!kind) throw std::invalid_argument("Missing pipe kind");
        std::istringstream input(
            organ::compilePipe(kind, values, count, frequency, character, characterCount));
        organ::detail::Reader reader{input};
        auto p = std::make_unique<Pipe>();
        p->read(reader, 48000, 1, true, false, characterCount != 0, characterCount != 0);
        p->rng = seed ? seed : 1;
        p->seedWander();
        return p.release();
    });
}
void vo_pipe_close(void *p) { delete pipe(p); }
void vo_pipe_reset(void *p, unsigned seed) { if(p) { auto &v=*pipe(p); v.reset(); v.gate=false; v.tail=0; v.rng=seed ? seed : 1; v.seedWander(); } }
int vo_pipe_render(void *p, double *out, const double *wind, int n, int gate) {
    if (!p || !out || n < 0) return 0;
    organ::ScopedDenormals denormals;
    auto &v=*pipe(p);
    if (gate && !v.gate) { if(!v.tail) v.reset(); v.gate=true; v.tail=0; }
    else if (!gate && v.gate) v.beginRelease();
    for(int i=0;i<n;++i) out[i]=v.tick(wind ? wind[i] : 1.,48000);
    return 1;
}
int vo_pipe_mix(const VoMixVoice *commands, int count, double *sources, int frames, int zones) {
    if (!sources || count < 0 || count > 256 || frames < 0 || zones < 1 || zones > 8 || (count && !commands)) return 0;
    organ::ScopedDenormals denormals;
    std::fill_n(sources, std::size_t(frames) * 2 * zones, 0.);
    const auto &panTable = organ::PipePanTable::get();
    for (int j = 0; j < count; ++j) {
        const auto &cmd = commands[j];
        if (!cmd.pipe || cmd.zone < 0 || cmd.zone >= zones || cmd.frames < 0 || cmd.frames > frames ||
            !std::isfinite(cmd.fromGain) || !std::isfinite(cmd.toGain) || !std::isfinite(cmd.angle)) return 0;
        auto &v = *pipe(cmd.pipe);
        const double angle = std::clamp(cmd.angle, -.7853981633974483, .7853981633974483);
        if (cmd.gate && !v.gate) {
            if (!v.tail) { v.reset(); v.setPan(angle, panTable, 0); }
            v.gate = true; v.tail = 0;
        } else if (!cmd.gate && v.gate) v.beginRelease();
        v.setPan(angle, panTable, 1200);
        const double step = (cmd.toGain - cmd.fromGain) / std::max(1, cmd.frames - 1);
        for (int i = 0; i < cmd.frames; ++i) {
            double gain = cmd.fromGain + step * i;
            if (!cmd.gate) gain *= std::clamp((cmd.releaseLeft-i) / 384., 0., 1.);
            const double x = v.tick(1., 48000) * gain;
            const std::size_t at = std::size_t(i) * 2 * zones + cmd.zone;
            sources[at] += x * v.midGain;
            sources[at + zones] += x * v.sideGain;
            if (v.panFrames) v.advancePan();
        }
    }
    return 1;
}
int vo_pipe_release_samples(void *p) { return p ? pipe(p)->releaseMax : 0; }
int vo_pipe_render_probe(void *p, double *out, double *probe, const double *wind, int n, int gate) {
    if (!p || !out || !probe || n < 0) return 0;
    organ::ScopedDenormals denormals;
    auto &v=*pipe(p);
    if (gate && !v.gate) { if(!v.tail) v.reset(); v.gate=true; v.tail=0; }
    else if (!gate && v.gate) v.beginRelease();
    const auto &j=v.jd;
    for(int i=0;i<n;++i) {
        out[i]=v.tick(wind ? wind[i] : 1.,48000);
        double *q=probe+5*std::size_t(i);
        q[0]=j.pressure; q[1]=j.speed; q[2]=1000*j.delay/v.fs;
        q[3]=j.deflection; q[4]=j.velocity;
    }
    return 1;
}
int vo_pipe_jet_coefficients(void *p, double *out, int count) {
    if (!p || !out || count < 22) return 0;
    const auto &v=*pipe(p);
    if (!v.jd.on) return 0;
    const auto &j=v.jd;
    const auto &l=v.filters[organ::detail::FlueFilter::BoreLoss].c;
    const double values[22]={v.fs, v.freq, v.parameters[organ::detail::FlueParam::Closed], j.crossing,
        j.amp, j.offset, j.source, j.z, j.mass, j.loss, j.band, j.foot, j.turbulence, j.output,
        j.attenuation, v.bore.baseDelay, l[0], l[1], l[2], l[4], l[5], j.chest};
    std::copy(values, values+22, out);
    return 22;
}
}
