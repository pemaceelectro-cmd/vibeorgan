#include "reverb/LegacySpaces.h"
#include "Documents.h"
#include "OrganDocument.h"
#include "OrganSchema.h"
#include <fstream>
#include <sstream>
#include <chrono>
#include <atomic>
#include <cmath>
#include <set>
#include <algorithm>
namespace studio {
    namespace {
        void require(bool ok, const char* message) {
            if (!ok) throw std::runtime_error(message);
        }
        void number(const Json& j, double lo, double hi) {
            require(j.is_number(), "Expected number");
            double v=j.get<double>();
            require(std::isfinite(v)&&v>=lo&&v<=hi, "Number outside allowed range");
        }
        void integer(const Json& j, int lo, int hi) {
            require(j.is_number_integer(), "Expected integer");
            number(j, lo, hi);
        }
        void name(const Json& j) {
            require(j.is_string()&&!j.get<std::string>().empty(), "Missing name");
        }
        struct Temp {
            fs::path dir;
            explicit Temp(const fs::path& base = fs::temp_directory_path()) {
                static std::atomic<unsigned long> seq{0};
                for(int i=0; i<100; ++i) {
                    dir=base/("vibeorgan-studio-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(seq++));
                    if(fs::create_directory(dir)) return;
                }
                throw std::runtime_error("Cannot create temporary directory");
            }
            ~Temp() {
                std::error_code ec;
                fs::remove_all(dir, ec);
            }
        };
    }
    Json read(const fs::path& path) {
        std::ifstream in(path, std::ios::binary|std::ios::ate);
        if (!in) throw std::runtime_error("Cannot open document: " + path.u8string());
        auto n=in.tellg();
        if (n <= 0 || n > 64*1024*1024)
            throw std::runtime_error("Invalid document size: " + path.u8string());
        in.seekg(0);
        auto document=Json::parse(in, [](int depth, Json::parse_event_t event, Json&) {
            if(depth>64&&(event==Json::parse_event_t::array_start||event==Json::parse_event_t::object_start)) throw std::runtime_error("Document too deeply nested");
            return true;
        });
        // Rooms of versions 0.4 to 0.6 lose the settings of the retired late engine.
        for(const char* path:{"/acoustics/room","/organ/acoustics/room"}){
            const Json::json_pointer room(path);
            if(!document.contains(room))continue;
            const auto problem=organ::reverb::upgradeLegacyRoom(document[room]);
            if(!problem.empty())throw std::runtime_error(problem);
        }
        return document;
    }
    void writeAtomically(const fs::path& path,
                         const std::function<void(const fs::path&)>& writeStaged) {
        const auto target = fs::absolute(path);
        const Temp temp(target.parent_path());
        const auto staged = temp.dir / "output";
        writeStaged(staged);
        fs::rename(staged, target);
    }
    void write(const fs::path& path, const Json& value) {
        writeAtomically(path, [&](const fs::path& staged) {
            std::ofstream out(staged, std::ios::binary | std::ios::trunc);
            if (!out) throw std::runtime_error("Cannot open output file: " + path.u8string());
            out << value.dump(2) << '\n';
            out.close();
            if (!out) throw std::runtime_error("Cannot write output file: " + path.u8string());
        });
    }

    void validateVoice(const Json& v) {
        require(v.at("format")=="organ-studio-bank"&&v.at("version")==7&&v.at("offset_unit")=="ms", "Expected voice version 7");
        name(v.at("register"));
        number(v.at("frequency_multiplier"), .25, 64);
        bool flue=v.at("type")=="flue";
        require(flue||v.at("type")=="reed", "Unknown pipe type");
        require(v.at("model")== (flue?"jet_drive":"organ_reed"), "Pipe model mismatch");
        const auto* bounds=flue?organ::schema::flue:organ::schema::reed;
        size_t count=flue?std::size(organ::schema::flue):std::size(organ::schema::reed);
        const auto& names=v.at("parameters");
        const auto& rows=v.at("values");
        require(names.is_array()&&names.size()==count&&rows.is_array()&&rows.size()==128, "Invalid voice bank dimensions");
        for(size_t p=0; p<count; ++p) require(names[p]==bounds[p].name, "Parameter schema mismatch");
        for(const auto& row:rows) {
            require(row.is_array()&&row.size()==count, "Invalid voice row");
            for(size_t p=0; p<count; ++p) {
                number(row[p], bounds[p].lo, bounds[p].hi);
                if(std::string(bounds[p].name)=="closed")require(row[p]==0||row[p]==1, "Closed must be 0 or 1");
            }
        }
        std::set<int> refs;
        require(v.at("references").is_array(), "Invalid reference notes");
        for(const auto& n:v.at("references")) {
            integer(n, 0, 127);
            refs.insert(n.get<int>());
        }
        require(refs.size()>=2, "At least two reference notes required");
        if(v.contains("character")) {
            // Optional voice-wide character; bounds shared with the engine compiler.
            const auto& c=v.at("character");
            require(c.is_object(), "Invalid voice character");
            for(auto it=c.begin(); it!=c.end(); ++it) {
                auto bound=std::find_if(std::begin(organ::schema::character), std::end(organ::schema::character),
                                        [&](const auto& b){return it.key()==b.name;});
                require(bound!=std::end(organ::schema::character), "Unknown voice character field");
                number(it.value(), bound->lo, bound->hi);
            }
            const double formant=c.value("formant_hz", 0.);
            require(formant==0 || formant>=200, "Formant frequency must be 0 or at least 200 Hz");
        }
    }
    void validateStop(const Json& s) {
        require(s.at("format")=="organ-studio-stop"&&s.at("version")==11&&s.at("gain_unit")=="linear", "Expected stop version 11");
        name(s.at("name"));
        name(s.at("division_id"));
        number(s.at("master_gain"), 0, 16);
        std::set<std::string> ids;
        const auto& voices=s.at("voices");
        require(voices.is_array()&&voices.size()<=256, "Invalid voice library");
        for(const auto& v:voices) {
            name(v.at("id"));
            require(ids.insert(v.at("id").get<std::string>()).second, "Duplicate voice ID");
            require(v.at("source").is_string(), "Invalid source");
            validateVoice(v.at("voice"));
        }
        std::set<int> starts;
        const auto& secs=s.at("sections");
        require(secs.is_array()&&!secs.empty()&&secs.size()<=22, "Invalid sections");
        for(const auto& sec:secs) {
            integer(sec.at("start_midi"), 0, 127);
            require(starts.insert(sec.at("start_midi").get<int>()).second, "Duplicate section");
            number(sec.at("gain"), 0, 16);
            const auto& pipes=sec.at("pipes");
            require(pipes.is_array()&&pipes.size()<=32, "Invalid ranks");
            for(const auto& p:pipes) {
                require(ids.count(p.at("voice_id").get<std::string>())!=0, "Unknown voice ID");
                number(p.at("gain"), 0, 16);
                number(p.at("detune_cents"), -50, 50);
                const auto& g=p.at("note_gains");
                require(g.is_array()&&g.size()==128, "Invalid note gains");
                for(auto& x:g)number(x, 0, 16);
            }
        }
        require(starts.count(0)!=0, "Missing section zero");
    }
    Json newVoice() {
        Json parameters = Json::array();
        for (const auto& parameter : organ::schema::flue)
            parameters.push_back(parameter.name);
        const auto row = Json::array({
            .475, 0., .65, .42, 1.87, 1100., 2.5, 4.11, .23, 0., .2, .1,
            5000., .4, .035, 1., 1., 7800., .85, 1., 1., .1, 1., .33, .33,
            0, 20., 24., 1., 18., 2.3, 15.5, 11.2, 19.6, 20.9, 11.2
        });
        return {{"format", "organ-studio-bank"}, {"version", 7}, {"type", "flue"},
                {"model", "jet_drive"}, {"register", "New voice"}, {"offset_unit", "ms"},
                {"frequency_multiplier", 1.}, {"parameters", std::move(parameters)},
                {"values", std::vector<Json>(128, row)}, {"references", {36, 60, 69, 84}}};
    }
    Json newOrgan() {
        const Json room = {
            {"width", 12.}, {"depth", 18.}, {"height", 8.}, {"mx", .5}, {"my", .5}, {"mz", 1.6},
            {"spacing", .45}, {"pair_angle", 0.}, {"angle_l", -105.}, {"angle_r", -75.},
            {"mic_l", "Wide cardioid"}, {"mic_r", "Wide cardioid"},
            {"rt60_bands", {2.4, 2.4, 2.3, 2.2, 2., 1.8, 1.5, 1.2}},
            {"band_gain_db", {0., 0., 0., 0., 0., 0., 0., 0.}},
            {"size", 1.}, {"diffusion", .8}, {"wall_absorption", .12},
            {"floor_absorption", .1}, {"ceiling_absorption", .14}, {"predelay", 0.},
            {"early_gain", .8}, {"late_gain", 1.}, {"stereo", .95}, {"wet", .45},
            {"output_db", 0.}, {"dry_delay_scale", 1.}, {"dry_delay_ms", 0.},
            {"modulation", .02}, {"spin", .18}, {"wander", .18}
        };
        const auto zone = [](const char* id, const char* name, double x) -> Json {
            return {{"id", id}, {"name", name}, {"x", x}, {"y", 2.8}, {"z", 3.},
                    {"gain_db", 0.}};
        };
        return {{"format", "organ-studio-organ"}, {"version", 6}, {"name", "New organ"},
                {"master_gain", 1.}, {"compasses", {{"great", {36, 96}}}},
                {"couplers", Json::array()}, {"stops", Json::array()},
                {"acoustics", {{"engine", "VibeVerb 5.1"}, {"room", room},
                               {"zones", {zone("great_c", "Great / C", 5.),
                                          zone("great_cs", "Great / C-sharp", 7.)}}}}};
    }
    Json newStop(const std::string& n, const std::string& d) {
        return {{"format", "organ-studio-stop"}, {"version", 11}, {"gain_unit", "linear"}, {"name", n}, {"master_gain", 1.}, {"division_id", d}, {"voices", Json::array()}, {"sections", Json::array({{{"start_midi", 0}, {"gain", 1.}, {"pipes", Json::array()}}})}};
    }
    std::string importVoice(Json& s, const Json& v, const std::string& source) {
        validateVoice(v);
        auto& vs=s.at("voices");
        require(vs.size()<256, "Voice library full");
        std::set<std::string> ids;
        for(auto& entry:vs) {
            if(entry["voice"]==v&&entry["source"]==source)return entry["id"];
            ids.insert(entry["id"]);
        }
        int i=0;
        while(ids.count(std::to_string(i)))++i;
        auto id=std::to_string(i);
        vs.push_back({{"id", id}, {"source", source}, {"voice", v}});
        return id;
    }
    void addRank(Json& s, int section, const std::string& id, double gain, double cents) {
        auto copy=s;
        auto& pipes=copy.at("sections").at(section).at("pipes");
        pipes.push_back({{"voice_id", id}, {"gain", gain}, {"detune_cents", cents}, {"note_gains", std::vector<double>(128, 1.)}});
        validateStop(copy);
        s=std::move(copy);
    }
    void addSection(Json& s, int start) {
        auto copy=s;
        auto& secs=copy.at("sections");
        const Json* prior=nullptr;
        for(auto& sec:secs)if(sec["start_midi"].get<int>()<start&&(!prior||sec["start_midi"]>(*prior)["start_midi"]))prior=&sec;
        require(prior, "Section must follow initial section");
        Json sec=*prior;
        sec["start_midi"]=start;
        secs.push_back(sec);
        std::sort(secs.begin(), secs.end(), [](auto& a, auto& b) {
            return a["start_midi"]<b["start_midi"];
        });
        validateStop(copy);
        s=std::move(copy);
    }
    void addStop(Json& o, Json s, const std::string& d, bool enabled) {
        require(o.at("compasses").contains(d), "Unknown division");
        s["division_id"]=d;
        validateStop(s);
        require(o.at("stops").size()<64, "Too many stops");
        o["stops"].push_back({{"enabled", enabled}, {"stop", s}});
    }
    Json emptyOrgan(const Json& reference) {
        auto o=reference;
        o["stops"]=Json::array();
        o["name"]="New organ";
        return o;
    }
    Json previewDocument(const Json& o, const Json& s) {
        auto p=emptyOrgan(o);
        auto d=s.at("division_id").get<std::string>();
        if(!p.at("compasses").contains(d))d=p.at("compasses").begin().key();
        p["compasses"][d]=Json::array({0, 127});
        p["couplers"]=Json::array();
        p["master_gain"]=1.;
        addStop(p, s, d);
        return p;
    }
    std::unique_ptr<organ::Engine> engine(const Json& o, int workers) {
        require(workers>=1&&workers<=32, "Threads must be 1–32");
        Temp tmp;
        auto path=tmp.dir/"instrument.organ.json";
        write(path, o);
        std::istringstream input(organ::compileDocument(path, 48000));
        auto e=organ::Engine::load(input);
        e->prepareWorkers(workers);
        return e;
    }
    void editVoice(Json& v, int note, const std::string& parameter, double value) {
        require(note>=0&&note<128, "Invalid MIDI note");
        auto copy=v;
        auto& names=copy.at("parameters");
        auto it=std::find(names.begin(), names.end(), parameter);
        require(it!=names.end(), "Unknown parameter");
        copy["values"][note][std::distance(names.begin(), it)]=value;
        validateVoice(copy);
        v=std::move(copy);
    }
    double frequency(const Json& v, int n) {
        require(n>=0&&n<128, "Invalid MIDI note");
        return 440.*std::exp2((n-69)/12.)*v.at("frequency_multiplier").get<double>();
    }
}
