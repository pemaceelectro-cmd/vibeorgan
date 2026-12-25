#include "Midi.h"
#include "OrganEngine.h"
#include <string>
#include <fstream>
#include <map>
#include <set>
#include <deque>
#include <tuple>
#include <algorithm>
#include <cmath>
#include <array>
namespace studio {
    namespace {
        using Tick=std::int64_t;
        void check(bool b, const char* s) {
            if(!b)throw std::runtime_error(s);
        }
        struct Bytes {
            std::vector<unsigned char> data;
            size_t p=0, limit=0;
            unsigned byte() {
                check(p<limit, "Truncated MIDI");
                return data[p++];
            }
            unsigned be(int n) {
                unsigned v=0;
                while(n--)v=(v<<8)|byte();
                return v;
            }
            unsigned vlq() {
                unsigned v=0;
                for(int i=0; i<4; i++) {
                    auto b=byte();
                    v=(v<<7)|(b&127);
                    if(!(b&128))return v;
                }
                throw std::runtime_error("Invalid MIDI VLQ");
            }
            void skip(size_t n) {
                check(n<=limit-p, "Truncated MIDI payload");
                p+=n;
            }
        };
        struct Tempo {
            std::map<Tick, double> tempos;
            int ppq;
            double seconds(Tick target)const {
                double s=0, tempo=500000;
                Tick last=0;
                for(auto [t, v]:tempos) {
                    if(t>target)break;
                    s+=(t-last)*tempo/(ppq*1e6);
                    tempo=v;
                    last=t;
                }
                return s+(target-last)*tempo/(ppq*1e6);
            }
        };
        int division(const organ::Engine& e, const std::string& n) {
            for(size_t i=0; i<e.divisions().size(); i++)if(e.divisions()[i].name==n)return int(i);
            throw std::runtime_error("Unknown MIDI division: "+n);
        }
        struct Event {
            Tick tick;
            int order, track, channel, n, value;
            Json automation;
            size_t noteId = 0;
        };
        void le(std::ostream& f, uint32_t v, int n) {
            while(n--) {
                f.put(char(v&255));
                v>>=8;
            }
        }
        void header(std::ostream& f, uint32_t bytes) {
            f.write("RIFF", 4);
            le(f, 36+bytes, 4);
            f.write("WAVEfmt ", 8);
            le(f, 16, 4);
            le(f, 1, 2);
            le(f, 2, 2);
            le(f, 48000, 4);
            le(f, 288000, 4);
            le(f, 6, 2);
            le(f, 24, 2);
            f.write("data", 4);
            le(f, bytes, 4);
        }
    }
    Json readMidi(const fs::path& path) {
        std::ifstream in(path, std::ios::binary|std::ios::ate);
        auto size=in.tellg();
        check(size>=14&&size<=64*1024*1024, "Invalid MIDI size");
        in.seekg(0);
        Bytes b;
        b.data.resize(size_t(size));
        check(bool(in.read(reinterpret_cast<char*>(b.data.data()), size)), "Cannot read MIDI");
        b.limit=b.data.size();
        check(b.be(4)==0x4d546864, "Expected MThd");
        auto hs=b.be(4);
        check(hs>=6, "Invalid MIDI header");
        auto type=b.be(2), tracks=b.be(2), ppq=b.be(2);
        check(type<=1&&tracks>0&&tracks<=1024&&ppq>0&&ppq<32768, "Unsupported MIDI format or time division");
        b.skip(hs-6);
        Json s={{"ppq", ppq}, {"tracks", Json::array()}, {"notes", Json::array()}, {"other", Json::array()}, {"automation", Json::object()}, {"tempo_map", {{"0", 500000}}}, {"meter_map", {{"0", "4/4"}}}, {"end_tick", 0}};
        for(unsigned tr=0; tr<tracks; tr++) {
            check(b.be(4)==0x4d54726b, "Expected MTrk");
            auto len=b.be(4);
            check(len<=b.limit-b.p, "Truncated track");
            auto end=b.p+len;
            b.limit=end;
            Tick tick=0;
            unsigned running=0;
            std::string title="Track "+std::to_string(tr+1);
            std::map<std::pair<int, int>, std::deque<std::pair<Tick, int>>> pending;
            while(b.p<end) {
                tick+=b.vlq();
                auto status=b.byte();
                if(status<128) {
                    check(running!=0, "Missing running status");
                    --b.p;
                    status=running;
                }
                if(status==0xff) {
                    running=0;
                    auto m=b.byte(), n=b.vlq();
                    check(n<=end-b.p, "Truncated meta event");
                    auto at=b.p;
                    if(m==0x51&&n==3) {
                        auto t=b.be(3);
                        check(t>0, "Invalid tempo");
                        s["tempo_map"][std::to_string(tick)]=t;
                    } else if(m==0x58&&n>=2) {
                        auto a=b.byte(), d=b.byte();
                        if(d<8)s["meter_map"][std::to_string(tick)]=std::to_string(a)+"/"+std::to_string(1u<<d);
                    } else if(m==3&&n) {
                        title=std::string(reinterpret_cast<const char*>(b.data.data()+b.p), n);
                        try {
                            Json(title).dump();
                        } catch(...) {
                            title="Track "+std::to_string(tr+1);
                        }
                    }
                    b.p=at+n;
                    if(m==0x2f)break;
                    continue;
                }
                if(status==0xf0||status==0xf7) {
                    running=0;
                    b.skip(b.vlq());
                    continue;
                }
                check(status>=0x80&&status<=0xef, "Unsupported MIDI status");
                running=status;
                int ch=status&15, k=status&240, n=b.byte(), v=(k==0xc0||k==0xd0)?0:b.byte();
                check(n<128&&v<128, "Invalid MIDI data byte");
                auto key=std::make_pair(ch, n);
                if(k==0x90&&v)pending[key].push_back({tick, v});
                else if(k==0x80||k==0x90) {
                    auto& q=pending[key];
                    if(!q.empty()) {
                        auto [start, velocity]=q.front();
                        q.pop_front();
                        s["notes"].push_back({tr, ch, n, start, std::max(start+1, tick), velocity});
                    }
                } else if(k==0xb0)s["other"].push_back({tr, tick, {{"type", "control_change"}, {"channel", ch}, {"control", n}, {"value", v}, {"time", 0}}});
            }
            for(auto& [key, q]:pending)for(auto [start, v]:q)s["notes"].push_back({tr, key.first, key.second, start, std::max(start+1, tick), v});
            s["tracks"].push_back(title);
            s["end_tick"]=std::max(s["end_tick"].get<Tick>(), tick);
            b.p=end;
            b.limit=b.data.size();
        }
        return s;
    }
    Json newProject(const Json& o, const Json& score) {
        Json p={{"format", "organ-midi"}, {"version", 2}, {"organ", o}, {"score", score}, {"routes", Json::array()}, {"settings", {{"speed", "1"}, {"transpose", "0"}, {"wet_db", "auto"}, {"start", "0"}, {"tail", "auto"}, {"gain_db", "0"}, {"workers", std::to_string(organ::Engine::defaultWorkerCount())}, {"a4", "440"}, {"temperament", "Equal"}, {"normalize", true}}}};
        std::set<std::pair<int, int>> routes;
        for(auto& n:score.at("notes"))routes.emplace(n[0], n[1]);
        auto& c=o.at("compasses");
        for(auto [t, ch]:routes) {
            std::string d=c.contains("great")?"great":c.begin().key();
            if(ch==1&&c.contains("swell"))d="swell";
            if(ch==2&&c.contains("pedal"))d="pedal";
            p["routes"].push_back({t, ch, d});
        }
        return p;
    }
    void validateProject(const Json& project) {
        check(project.at("format")=="organ-midi"&&project.at("version")==2, "Expected MIDI project version 2");
        const auto& score=project.at("score");
        const auto& tracks=score.at("tracks");
        const auto& notes=score.at("notes");
        check(tracks.is_array()&&notes.is_array()&&score.at("other").is_array(), "Invalid MIDI score arrays");
        check(score.at("tempo_map").is_object()&&score.at("meter_map").is_object()&&score.at("automation").is_object(), "Invalid MIDI maps");
        check(project.at("routes").is_array()&&project.at("settings").is_object(), "Invalid project settings or routes");
        int ppq=score.at("ppq");
        check(ppq>0&&ppq<=32767&&score.at("end_tick").get<Tick>()>=0, "Invalid score timing");
        for(auto& track:tracks)check(track.is_string(), "Invalid track name");
        for(auto& n:notes) {
            check(n.is_array()&&n.size()==6, "Invalid note row");
            for(auto& x:n)check(x.is_number_integer(), "Invalid note value");
            int t=n[0], ch=n[1], key=n[2], v=n[5];
            Tick a=n[3], b=n[4];
            check(t>=0&&t<int(tracks.size())&&ch>=0&&ch<16&&key>=0&&key<128&&a>=0&&b>a&&v>=1&&v<=127, "Invalid MIDI note");
        }
        auto& compasses=project.at("organ").at("compasses");
        std::set<std::pair<int, int>> seen;
        for(auto& route:project.at("routes")) {
            check(route.is_array()&&route.size()==3, "Invalid route");
            int tr=route[0], ch=route[1];
            check(tr>=0&&tr<int(tracks.size())&&ch>=0&&ch<16&&seen.emplace(tr, ch).second, "Invalid or duplicate route");
            check(route[2].is_null()||(route[2].is_string()&&compasses.contains(route[2].get<std::string>())), "Unknown route division");
        }
    }
    void renderMidi(const Json& p, const Sink& sink, bool useStartSetting, const std::function<bool()>& cancel, const RenderProgress& progress,
                    const std::atomic<double>* liveWet) {
        validateProject(p);
        auto s=p.value("settings", Json::object());
        auto num=[&](const char* k, double def) {
            if(!s.contains(k))return def;
            auto& v=s[k];
            if(v.is_number())return v.get<double>();
            auto t=v.get<std::string>();
            if(t=="auto")return def;
            size_t pos=0;
            auto x=std::stod(t, &pos);
            check(pos==t.size()&&std::isfinite(x), "Invalid numeric setting");
            return x;
        };
        double speed=num("speed", 1), start=useStartSetting?num("start", 0):0, gainDb=num("gain_db", 0), a4=num("a4", 440), workers=num("workers", 1), transpose=num("transpose", 0), tail=num("tail", -1);
        check(speed>=.1&&speed<=4&&start>=0&&start<86400&&gainDb>=-80&&gainDb<=24&&workers>=1&&workers<=32&&floor(workers)==workers&&transpose>=-48&&transpose<=48&&floor(transpose)==transpose, "Invalid render settings");
        auto e=engine(p.at("organ"), int(workers));
        std::array<std::string, 11> names{"Equal", "Quarter-comma meantone", "Werckmeister III", "Vallotti", "Pythagorean", "Fifth-comma meantone", "Sixth-comma meantone", "Kirnberger III", "Kellner", "Young II", "Lehman Bach"};
        auto name=s.value("temperament", std::string("Equal"));
        auto it=std::find(names.begin(), names.end(), name);
        check(it!=names.end()&&e->setTuning(a4, int(it-names.begin())), "Invalid tuning");
        if(s.contains("wet_db")&&s["wet_db"]!="auto") {
            double w=num("wet_db", 0);
            check(w>=-80&&w<=24, "Invalid wet level");
            e->setWetDb(w);
        }
        auto& score=p.at("score");
        Tempo tempo;
        tempo.ppq=score.at("ppq");
        check(tempo.ppq>0&&tempo.ppq<=32767, "Invalid PPQ");
        for(auto i=score.at("tempo_map").begin(); i!=score.at("tempo_map").end(); ++i) {
            auto t=std::stoll(i.key());
            auto v=i.value().get<double>();
            check(t>=0&&v>=1&&v<=16777215, "Invalid tempo");
            tempo.tempos[t]=v;
        }
        using Route=std::pair<int, int>;
        std::map<Route, int> route;
        for(auto& r:p.at("routes")) {
            int tr=r.at(0), ch=r.at(1);
            check(tr>=0&&tr<int(score.at("tracks").size())&&ch>=0&&ch<16, "Invalid route");
            if(!r.at(2).is_null())route[{tr, ch}]=division(*e, r.at(2));
        }
        std::vector<Event> ev;
        Tick last=score.at("end_tick");
        check(last>=0, "Invalid end tick");
        for(auto& n:score.at("notes")) {
            int t=n.at(0), c=n.at(1), key=n.at(2);
            Tick a=n.at(3), b=n.at(4);
            check(t>=0&&t<int(score.at("tracks").size())&&c>=0&&c<16&&key>=0&&key<128&&a>=0&&b>a, "Invalid MIDI note");
            last=std::max(last, b);
            key+=int(transpose);
            if(route.count({t, c})&&key>=0&&key<=127) {
                const size_t noteId = ev.size();
                ev.push_back({a, 2, t, c, key, 1, {}, noteId});
                ev.push_back({b, 1, t, c, key, 0, {}, noteId});
            }
        }
        for(auto& m:score.at("other")) {
            auto& j=m.at(2);
            if(j.value("type", std::string())=="control_change") {
                int t=m[0], c=j.at("channel"), n=j.at("control"), v=j.at("value");
                Tick tick=m[1];
                check(tick>=0&&c>=0&&c<16&&n>=0&&n<128&&v>=0&&v<128, "Invalid controller");
                last=std::max(last, tick);
                if(route.count({t, c}))ev.push_back({tick, 1, t, c, 128+n, v, {}});
            }
        }
        for(auto i=score.at("automation").begin(); i!=score.at("automation").end(); ++i) {
            auto t=std::stoll(i.key());
            check(t>=0&&i.value().is_object(), "Invalid automation");
            ev.push_back({t, 0, -1, 0, 0, 0, i.value()});
            last=std::max(last, Tick(t));
        }
        for(auto [t, v]:tempo.tempos)last=std::max(last, t);
        std::stable_sort(ev.begin(), ev.end(), [](auto& a, auto& b) {
            return std::tie(a.tick, a.order, a.track)<std::tie(b.tick, b.order, b.track);
        });
        auto frame=[&](Tick t) {
            double x=tempo.seconds(t)/speed*48000;
            check(std::isfinite(x)&&x>=0&&x<48000.*86400, "MIDI duration out of range");
            return Tick(std::llround(x));
        };
        auto music=frame(last);
        ev.push_back({last, 3, -1, 0, 0, 0, {}});
        if(tail<0) {
            double rt=0;
            for(auto& v:p.at("organ").at("acoustics").at("room").at("rt60_bands"))rt=std::max(rt, v.get<double>());
            tail=1.4*rt+4.5;
        }
        check(tail>=0&&tail<=120, "Invalid tail");
        Tick first=std::llround(start*48000), end=music+std::llround(tail*48000);
        check(first>=0&&end>first&&end<48000LL*86400, "Invalid render interval");
        std::map<Route, bool> sustain;
        std::map<Route, std::map<size_t, int>> held;
        std::map<Route, std::set<size_t>> deferred;
        auto release = [&](Route r, size_t noteId) {
            auto& notes = held[r];
            auto note = notes.find(noteId);
            if (note == notes.end()) return;
            e->noteOffDivision(route.at(r), note->second);
            notes.erase(note);
        };
        auto automation=[&](const Json& j) {
            if(j.contains("stops")) {
                std::set<int> on;
                for(auto& x:j["stops"]) {
                    int k=x;
                    check(k>=0&&k<int(e->stops().size()), "Invalid automated stop");
                    on.insert(k);
                }
                for(int i=0; i<int(e->stops().size()); i++)e->setStop(i, on.count(i));
            }
            if(j.contains("couplers")) {
                for(int a=0; a<int(e->divisions().size()); a++)for(int b=0; b<int(e->divisions().size()); b++)if(a!=b)e->setCoupler(a, b, false);
                for(auto& c:j["couplers"])e->setCoupler(division(*e, c.at(0)), division(*e, c.at(1)), true);
            }
            if(j.contains("trem")) {
                for(int i=0; i<int(e->divisions().size()); i++)e->setTremulant(i, 5, 0);
                for(auto i=j["trem"].begin(); i!=j["trem"].end(); ++i)e->setTremulant(division(*e, i.key()), i.value().at(0), i.value().at(1));
            }
        };
        std::array<float, 1024> l{}, r{};
        size_t i=0;
        double gain=std::pow(10., gainDb/20);
        for(Tick pos=0; pos<end; ) {
            if(cancel&&cancel())throw std::runtime_error("Render cancelled");
            while(i<ev.size()&&frame(ev[i].tick)<=pos) {
                auto& v=ev[i++];
                Route rt{v.track, v.channel};
                if(v.order==0)automation(v.automation);
                else if(v.order==3) {
                    e->allOff();
                    held.clear();
                    deferred.clear();
                } else if(v.n>=128) {
                    int cc=v.n-128;
                    if(cc==64||cc==121) {
                        sustain[rt]=cc==64&&v.value>=64;
                        if (!sustain[rt]) {
                            for (auto noteId : deferred[rt]) release(rt, noteId);
                            deferred[rt].clear();
                        }
                    } else if (cc == 120 || cc == 123) {
                        auto& notes = held[rt];
                        while (!notes.empty()) release(rt, notes.begin()->first);
                        deferred[rt].clear();
                    }
                } else if (v.order == 2) {
                    e->noteOnDivision(route.at(rt), v.n);
                    held[rt].emplace(v.noteId, v.n);
                } else if (held[rt].count(v.noteId)) {
                    if (sustain[rt]) deferred[rt].insert(v.noteId);
                    else release(rt, v.noteId);
                }
            }
            Tick boundary=i<ev.size()?frame(ev[i].tick):end;
            int n=int(std::min<Tick>({1024, end-pos, boundary-pos, pos<first?first-pos:1024}));
            if(n<=0)continue;
            if (liveWet) {
                const double db = liveWet->load(std::memory_order_relaxed);
                if (!std::isnan(db)) e->setWetDb(std::isinf(db) ? e->defaultWetDb() : db);
            }
            e->render(l.data(), r.data(), n);
            if(pos>=first) {
                for(int k=0; k<n; k++) {
                    l[k]=float(l[k]*gain);
                    r[k]=float(r[k]*gain);
                }
                sink(l.data(), r.data(), n);
            }
            pos+=n;
            if(progress)progress(double(std::max<Tick>(0,pos-first))/(end-first));
        }
    }
    void exportWav(const fs::path& path, const Json& p, const std::function<bool()>& cancel, const RenderProgress& progress) {
        double peak=0;
        bool norm=p.at("settings").value("normalize", true);
        if(norm)renderMidi(p, [&](auto l, auto r, int n) {
            for(int i=0; i<n; i++)peak=std::max({peak, std::abs(double(l[i])), std::abs(double(r[i]))});
        }, false, cancel, [&](double x){if(progress)progress(x*.5);});
        double scale=norm&&peak>0?std::pow(10., -1./20)/peak:1;
        writeAtomically(path, [&](const fs::path& staged) {
            std::ofstream f(staged, std::ios::binary|std::ios::trunc);
            check(bool(f), "Cannot create WAV");
            header(f, 0);
            uint64_t bytes=0;
            renderMidi(p, [&](auto l, auto r, int n) {
                check(bytes+uint64_t(n)*6<=0xffffffffu-36, "WAV exceeds RIFF limit");
                for(int i=0; i<n; i++)for(auto v:{l[i], r[i]}) {
                    double x=std::isfinite(v)?std::clamp(double(v)*scale, -1., 1.):0.;
                    le(f, uint32_t(std::llround(x*(x<0?8388608:8388607))), 3);
                }
                bytes+=n*6;
                check(bool(f), "WAV write error");
            }, false, cancel, [&](double x){if(progress)progress(norm?.5+.5*x:x);});
            f.seekp(0);
            header(f, uint32_t(bytes));
            f.close();
            check(bool(f), "WAV finalization failed");
            if (cancel && cancel()) throw std::runtime_error("Render cancelled");
        });
    }
}
