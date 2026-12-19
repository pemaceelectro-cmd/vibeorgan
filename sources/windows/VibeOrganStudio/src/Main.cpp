#include "TkBridge.h"
#include "Playback.h"
#include "Midi.h"
#include "MidiInput.h"
#include "VoiceAnalysis.h"
#include "EditorOperations.h"
#include "EditorLabels.h"
#include "OrganSchema.h"
#include "sdn/SdnPresets.h"
#include "PitchResampler.h"
#include <set>
#include <map>
#include <iostream>
#include <thread>
#include <mutex>
#include <sstream>
#include <cmath>
#include <limits>
#include <iomanip>
#include <cstdio>
#include <algorithm>
namespace studio {
    namespace {
        std::string list(const std::vector<std::string>& items) {
            std::vector<const char*> args;
            for(auto& x:items)args.push_back(x.c_str());
            char* p=Tcl_Merge(int(args.size()), args.data());
            std::string r=p;
            Tcl_Free(p);
            return r;
        }
        std::string sampleText(double x) {char buf[48];std::snprintf(buf,sizeof(buf),"%.9g",x);return buf;}
        std::string str(const Json& j) {
            return j.is_string()?j.get<std::string>():j.dump();
        }
        int integer(const std::string& s) {
            size_t pos;
            int x=std::stoi(s, &pos);
            if(pos!=s.size())throw std::runtime_error("Expected integer");
            return x;
        }
        double number(const std::string& s) {
            size_t pos;
            double x=std::stod(s, &pos);
            if(pos!=s.size()||!std::isfinite(x))throw std::runtime_error("Expected finite number");
            return x;
        }
        struct Studio {
            Json voice, stop, organ, project;
            Playback playback;
            MidiInput midiInput;
            std::string startupAudioStatus;
            ScopeFrame monitorFrame;
            double previewA4=440;
            int previewTemperament=0;
            std::thread job;
            std::atomic<bool> cancel{false}, done{true};
            std::string jobResult;
            bool midiJob=false, midiPlaying=false, calibrationJob=false, calibrationPending=false;
            std::atomic<int> calibrationProgress{0}, renderProgress{0};
            std::string playbackWorkspace;
            BankCalibration calibration;
            Json calibrationSource;
            Json voiceBaseline, removedSection;
            std::map<std::string,Json> saved;
            std::vector<std::pair<Json,Json>> scoreHistory;
            void checkpoint(){ scoreHistory.emplace_back(project.at("score"),project.at("routes")); if(scoreHistory.size()>30)scoreHistory.erase(scoreHistory.begin()); }
            explicit Studio(const fs::path& smokeFixtures)
                : voice(newVoice()), stop(newStop("New stop")), organ(newOrgan()) {
                if (!smokeFixtures.empty()) {
                    organ = read(smokeFixtures / "organs/compositions/01 great.organ.json");
                    voice = read(smokeFixtures / "voices/01 Principal.voice.organ");
                    stop = read(smokeFixtures / "stops/01 Principal.stop.json");
                }
                voiceBaseline=voice;
                saved={{"voice",voice},{"stop",stop},{"organ",organ},{"midi",project}};
                startupAudioStatus=playback.restorePreferences();
            }

            ~Studio() {
                cancel=true;
                if(job.joinable())job.join();
            }
            Json& doc(const std::string& k) {
                if(k=="voice")return voice;
                if(k=="stop")return stop;
                if(k=="organ")return organ;
                if(k=="midi")return project;
                throw std::runtime_error("Unknown workspace");
            }
            void validate(const std::string& k, const Json& j) {
                if(k=="voice")validateVoice(j);
                else if(k=="stop")validateStop(j);
                else if(k=="organ")engine(j);
                else validateProject(j);
            }
            const Json& midiKeyboardOrgan() const {
                return project.is_null() ? organ : project.at("organ");
            }
            Json audition(const std::string& k) {
                if(k=="organ")return organ;
                if(k=="midi")return midiKeyboardOrgan();
                if(k=="stop")return previewDocument(organ, stop);
                auto s=newStop("Voice preview");
                auto id=importVoice(s, voice, "");
                addRank(s, 0, id, 1., 0.);
                return previewDocument(organ, s);
            }
            void setMidiWet(const std::string& value) {
                double db=std::numeric_limits<double>::infinity();
                if (value!="auto") {
                    db=number(value);
                    if (db < -80 || db > 24)throw std::runtime_error("Wet gain must be -80 to 24 dB");
                }
                project.at("settings")["wet_db"]=value;
                if (midiPlaying) playback.midiWet(db);
                if (playbackWorkspace == "midi") {
                    if (value == "auto") {
                        playback.stop();
                        playbackWorkspace.clear();
                    } else {
                        playback.wet(db, false);
                    }
                }
            }

            void stopMidi() noexcept {
                if (!midiPlaying) return;
                midiPlaying=false;
                cancel=true;
                playback.stop();
            }

            void renderJob(bool listen, const fs::path& path, double gainDb = 0) {
                if(job.joinable()||calibrationPending)throw std::runtime_error("Finish the current job first");
                if(project.is_null())throw std::runtime_error("Load MIDI first");
                auto snapshot=project;
                std::shared_ptr<MidiStream> stream;
                if (listen) {
                    stream=std::make_shared<MidiStream>();
                    playback.startMidi(stream, gainDb);
                } else {
                    playback.stop();
                }
                playbackWorkspace.clear();
                calibrationJob=false;
                midiJob=midiPlaying=listen;
                cancel=false;
                done=false;
                renderProgress=0;
                jobResult.clear();
                try {
                    job=std::thread([this, snapshot=std::move(snapshot), path, stream] {
                        const auto cancelled=[this] {return cancel.load();};
                        const auto progress=[this](double fraction) {renderProgress=int(fraction*100);};
                        try {
                            if (stream) {
                                renderMidi(snapshot, [&](const float* left, const float* right, int frames) {
                                    stream->write(left, right, frames, cancel);
                                }, true, cancelled, progress, &stream->wetDb);
                                jobResult="Playback finished";
                            } else {
                                exportWav(path, snapshot, cancelled, progress);
                                jobResult="Export completed";
                            }
                        } catch(const std::exception& e) {
                            jobResult=e.what();
                        }
                        done=true;
                        if (stream) stream->finished.store(true, std::memory_order_release);
                    });
                } catch (...) {
                    stopMidi();
                    midiJob=false;
                    done=true;
                    throw;
                }
            }

            void tuneBank(const std::string& mode) {
                if(job.joinable()||calibrationPending)throw std::runtime_error("Finish the current job first");
                playback.stop();playbackWorkspace.clear();
                calibrationSource=voice;
                calibration=BankCalibration{};
                calibrationProgress=0;
                cancel=false; done=false; calibrationJob=true;
                jobResult.clear();
                try {
                    job=std::thread([this, source=voice, mode] {
                        try {
                            calibration=calibrateBank(source,[this]{return cancel.load();},[this](int n){calibrationProgress=n;},mode);
                            jobResult="Calibration completed";
                        } catch(const std::exception& e) { jobResult=e.what(); }
                        done=true;
                    });
                } catch(...) { done=true; calibrationJob=false; throw; }
            }
            std::string command(const std::vector<std::string>& a) {
                auto c=a.at(0);
                auto k=[&](size_t i)->const std::string&{return a.at(i);
                };
                // Do not allow document edits or another render while a calibration
                // snapshot is in flight or awaiting explicit approval.
                if(calibrationJob && (job.joinable()||calibrationPending) &&
                    c!="poll" && c!="cancel" && c!="calibration_state" && c!="calibration_report" &&
                    c!="calibration_apply" && c!="calibration_discard" && c!="stop_audio" &&
                    c!="voice_rows" && c!="voice_layout" && c!="voice_range" && c!="voice_target_text" && c!="voice_footages" && c!="voice_character" && c!="voice_diagnostics" && c!="voice_name" && c!="json" && c!="render_progress" && c!="audio_monitor" && c!="dirty" && c!="midi_input_poll" &&
                    c!="audio_gain" && c!="midi_paused" &&
                    c!="midi_inputs" && c!="midi_playing" && c!="midi_notes" && c!="organ_compass" && c!="midi_keyboard_divisions" && !(c=="midi_wet" && a.size()==1))
                    throw std::runtime_error("Finish or cancel the bank calibration first");
                if(c=="voice_tune_bank") { tuneBank(a.size()>1?k(1):"full"); return "Calibrating bank"; }
                if(c=="calibration_state") {
                    return list({std::to_string(calibrationProgress.load()),calibrationPending?"ready":calibrationJob&&job.joinable()?"running":"idle"});
                }
                if(c=="calibration_report") {
                    if(!calibrationPending)throw std::runtime_error("No completed calibration");
                    std::vector<std::string> rows;
                    for(const auto& row:calibration.results)rows.push_back(list({str(row.at("note")),std::to_string(row.at("target_hz").get<double>()),str(row.at("status")),row.at("error_cents").is_null()?"—":std::to_string(row.at("error_cents").get<double>())}));
                    return list({std::to_string(calibration.verified),std::to_string(calibration.failed),std::to_string(calibration.excluded),list(rows),std::to_string(calibration.estimated),std::to_string(calibration.untested)});
                }
                if(c=="calibration_apply"||c=="calibration_discard") {
                    if(!calibrationPending)throw std::runtime_error("No completed calibration");
                    if(c=="calibration_apply") {
                        if(voice!=calibrationSource)throw std::runtime_error("Voice changed during calibration");
                        voice=std::move(calibration.voice);
                    }
                    calibration=BankCalibration{}; calibrationSource=Json(); calibrationPending=false; calibrationJob=false;
                    return c=="calibration_apply"?"Verified corrections applied":"Calibration discarded";
                }
                if(c=="audio_devices") {
                    std::vector<std::string> rows;
                    for(const auto& d:playback.devices()) rows.push_back(list({std::to_string(d.id),d.name,d.host,d.supported?"1":"0"}));
                    return list(rows);
                }
                if(c=="audio_startup_status")return startupAudioStatus;
                if(c=="midi_keyboard_divisions") {
                    const auto& compasses = midiKeyboardOrgan().at("compasses");
                    std::vector<std::string> names;
                    for (auto it = compasses.begin(); it != compasses.end(); ++it)
                        names.push_back(it.key());
                    return list(names);
                }
                if(c=="organ_compass") {
                    const auto& instrument = a.size() > 2 && k(2) == "midi"
                        ? midiKeyboardOrgan() : organ;
                    const auto& compasses = instrument.at("compasses");
                    auto found=compasses.find(k(1));
                    if(found==compasses.end())return "";
                    return list({str(found->at(0)), str(found->at(1))});
                }
                if(c=="audio_settings")return list({std::to_string(playback.device()),std::to_string(playback.blockSize())});
                if(c=="midi_inputs") {
                    std::vector<std::string> rows;
                    for(const auto& [id, name]:MidiInput::devices())
                        rows.push_back(list({std::to_string(id), name}));
                    return list(rows);
                }
                if(c=="midi_input") {
                    if(a.size()>1)midiInput.select(integer(k(1)));
                    return std::to_string(midiInput.selected());
                }
                if(c=="midi_input_poll") {
                    std::vector<std::string> events;
                    for(int event:midiInput.poll())events.push_back(std::to_string(event));
                    return list(events);
                }
                if(c=="audio_configure") {
                    playback.configure(integer(k(1)),integer(k(2)));
                    try { playback.savePreferences(); }
                    catch(const std::exception& e){return std::string("Audio settings applied but not saved: ")+e.what();}
                    return "Audio settings saved";
                }
                // Shared structured editor: values are parsed and validated on a draft before commit.
                if(c=="fields") {
                    // The room hides the parameters of the retired FDN (kept in documents
                    // for the Python reference path) and the obsolete late_engine key.
                    static const char* retired[]={"/size","/diffusion","/modulation","/spin","/wander","/late_engine"};
                    const bool room=k(1)=="organ"&&k(2)=="/acoustics/room";
                    std::vector<std::string> rows;
                    for(auto& r:scalarFields(doc(k(1)),k(2))){
                        const auto path=str(r[0]);
                        if(room&&std::any_of(std::begin(retired),std::end(retired),[&](const char* s){
                            return path==k(2)+s;}))continue;
                        rows.push_back(list({path,str(r[1]),str(r[2])}));
                    }
                    return list(rows);
                }
                if(c=="fields_apply") {
                    if(a.size()<4||a.size()%2!=0)throw std::runtime_error("Expected path/value pairs");
                    auto draft=doc(k(1));for(size_t i=2;i<a.size();i+=2)setScalar(draft,k(i),k(i+1));validate(k(1),draft);playback.stop();playbackWorkspace.clear();doc(k(1))=std::move(draft);return "Fields updated";
                }
                if(c=="voice_character") {
                    // name, value, low, high for each field that applies to this pipe type.
                    const bool flue=voice.at("type")=="flue";
                    const Json none=Json::object();
                    const auto& current=voice.contains("character")?voice.at("character"):none;
                    std::vector<std::string> rows;
                    for(const auto& b:organ::schema::character)
                        if(flue||!b.flueOnly)
                            rows.push_back(list({b.name, Json(current.value(b.name, b.fallback)).dump(),
                                                 Json(b.lo).dump(), Json(b.hi).dump()}));
                    return list(rows);
                }
                if(c=="voice_character_set") {
                    // Default values are removed so that a plain voice carries no character.
                    auto draft=voice;
                    const auto name=k(1);
                    auto bound=std::find_if(std::begin(organ::schema::character), std::end(organ::schema::character),
                                            [&](const auto& b){return name==b.name;});
                    if(bound==std::end(organ::schema::character))throw std::runtime_error("Unknown character field");
                    const double value=number(k(2));
                    if(!std::isfinite(value)||value<bound->lo||value>bound->hi)throw std::runtime_error("Character value out of range");
                    if(value==bound->fallback){if(draft.contains("character"))draft["character"].erase(name);}
                    else draft["character"][name]=value;
                    if(draft.contains("character")&&draft["character"].empty())draft.erase("character");
                    validateVoice(draft);voice=std::move(draft);playback.stop();playbackWorkspace.clear();
                    return "Character updated";
                }
                if(c=="room_options") {
                    // name, value, low, high, integer for each optional late-engine field of
                    // acoustics.room, then sdn_space and sdn_decay (absent fields: the
                    // compiler's defaults; a legacy space key is shown as its current key).
                    const auto& room=organ.at("acoustics").at("room");
                    std::vector<std::string> rows;
                    for(const auto& b:organ::schema::roomOptional)
                        rows.push_back(list({b.name, Json(room.value(b.name, b.fallback)).dump(),
                                             Json(b.lo).dump(), Json(b.hi).dump(), b.integer?"1":"0"}));
                    const int space=organ::schema::defaultSdnSpace(room.value("width",12.),room.value("depth",16.),room.value("height",5.));
                    const int named=organ::sdn::sdnPresetIndex(room.value("sdn_space", std::string()));
                    rows.push_back(list({"sdn_space", organ::sdn::sdnPresetKeys[named>=0?named:space], "", "", "0"}));
                    const bool selectsSdn=room.value("late_engine", std::string())=="sdn";
                    const int decay=organ::schema::defaultSdnDecay(room.contains("sdn_space"), selectsSdn);
                    rows.push_back(list({"sdn_decay", room.value("sdn_decay", std::string(organ::schema::sdnDecayKeys[decay])), "", "", "0"}));
                    return list(rows);
                }
                if(c=="sdn_spaces") {
                    // key, name and the all-pass defaults (line gain, output stages, output
                    // gain, delay scale) of every SDN space, from the C++ preset library.
                    std::vector<std::string> rows;
                    for(auto id:organ::sdn::allSdnPresets()){
                        const auto& p=organ::sdn::sdnPresetDefinition(id);
                        rows.push_back(list({p.key, p.name, Json(p.diffusion.allpassGain).dump(),
                                             std::to_string(p.outputDiffusion.stages),
                                             Json(p.outputDiffusion.gain).dump(),
                                             Json(p.outputDiffusion.delayScale).dump()}));
                    }
                    return list(rows);
                }
                if(c=="room_options_set") {
                    // name/value pairs; the whole organ is recompiled before the change is kept.
                    if(a.size()<3||a.size()%2==0)throw std::runtime_error("Expected name/value pairs");
                    auto draft=organ;
                    auto& room=draft.at("acoustics").at("room");
                    for(size_t i=1;i<a.size();i+=2){
                        const auto name=k(i), value=k(i+1);
                        if(name=="sdn_space"||name=="sdn_decay"){room[name]=value;continue;}
                        auto bound=std::find_if(std::begin(organ::schema::roomOptional), std::end(organ::schema::roomOptional),
                                                [&](const auto& b){return name==b.name;});
                        if(bound==std::end(organ::schema::roomOptional))throw std::runtime_error("Unknown room option");
                        const double v=number(value);
                        if(bound->integer)room[name]=static_cast<std::int64_t>(std::lround(v));
                        else room[name]=v;
                    }
                    room.erase("late_engine"); // obsolete: the SDN is the only late engine
                    engine(draft);organ=std::move(draft);playback.stop();playbackWorkspace.clear();
                    return "Room options updated";
                }
                if(c=="voice_character_reset") {
                    // "factory" restores the loaded voice's character, "none" removes it.
                    auto draft=voice;
                    if(k(1)=="factory"&&voiceBaseline.contains("character"))draft["character"]=voiceBaseline.at("character");
                    else draft.erase("character");
                    validateVoice(draft);voice=std::move(draft);playback.stop();playbackWorkspace.clear();
                    return "Character restored";
                }
                if(c=="voice_reset") {int n=integer(k(1));auto draft=voice;draft["values"].at(n)=voiceBaseline.at("values").at(n);validateVoice(draft);voice=std::move(draft);playback.stop();playbackWorkspace.clear();return "Note restored";}
                if(c=="voice_refs") {std::vector<std::string> out;for(auto& n:voice.at("references"))out.push_back(str(n));return list(out);}
                if(c=="voice_refs_set") {auto draft=voice;draft["references"]=Json::array();std::set<int> refs;for(size_t i=1;i<a.size();++i)refs.insert(integer(k(i)));for(int n:refs)draft["references"].push_back(n);validateVoice(draft);voice=std::move(draft);return "References updated";}
                if(c=="voice_bounds") {
                    // UI sliders use the same schema limits as document validation.
                    const bool flue = voice.at("type") == "flue";
                    const auto& names = voice.at("parameters");
                    const auto name = k(1);
                    for (size_t i = 0; i < names.size(); ++i) {
                        if (names[i] == name) {
                            const auto bound = flue ? organ::schema::flue[i] : organ::schema::reed[i];
                            return list({Json(bound.lo).dump(), Json(bound.hi).dump()});
                        }
                    }
                    throw std::runtime_error("Unknown parameter");
                }
                if(c=="stop_operation") {
                    auto draft=stop;auto op=k(1);int sec=a.size()>2&&op!="remove_voice"?integer(k(2)):0;
                    if(op=="remove_voice")removeLibraryVoice(draft,k(2));
                    else if(op=="key_gain")editRankGain(draft,sec,integer(k(3)),integer(k(4)),number(k(5)));
                    else if(op=="decay")decayRank(draft,sec,integer(k(3)),integer(k(4)),number(k(5)),integer(k(6)));
                    else if(op=="spread")spreadUnisons(draft,sec,integer(k(3)),number(k(4)));
                    else if(op=="move")moveRank(draft,sec,integer(k(3)),integer(k(4)));
                    else if(op=="clear")draft["sections"].at(sec)["pipes"]=Json::array();
                    else if(op=="empty_break") {addSection(draft,sec);for(auto& section:draft["sections"])if(section["start_midi"]==sec){section["pipes"]=Json::array();section["gain"]=1.;}}
                    else if(op=="rank_gain")draft["sections"].at(sec)["pipes"].at(integer(k(3)))["gain"]=gainFromDb(number(k(4)));
                    else if(op=="quick_rank_gain") {
                        auto& gain=draft.at("sections").at(sec).at("pipes").at(integer(k(3))).at("gain");
                        const auto& action=k(4);
                        const auto previous=gain.get<double>();
                        if(action=="mute")gain=0.;
                        else if(action=="0" || (action=="3" && previous==0.))gain=1.;
                        else if(action=="3" || action=="-3")
                            gain=std::min(16., previous*std::pow(10., number(action)/20.));
                        else throw std::runtime_error("Invalid rank gain action");
                    }
                    else if(op=="section_gain")draft["sections"].at(sec)["gain"]=gainFromDb(number(k(3)));
                    else if(op=="master_gain")draft["master_gain"]=gainFromDb(number(k(3)));
                    else if(op=="undo_break") {if(removedSection.is_null())throw std::runtime_error("No removed section");auto& ss=draft["sections"];ss.push_back(removedSection);std::sort(ss.begin(),ss.end(),[](auto& x,auto& y){return x["start_midi"]<y["start_midi"];});}
                    else throw std::runtime_error("Unknown stop operation");
                    validateStop(draft);stop=std::move(draft);if(op=="undo_break")removedSection=Json();playback.stop();playbackWorkspace.clear();return "Stop updated";
                }
                if(c=="stop_key_gain") {double g=stop.at("sections").at(integer(k(1))).at("pipes").at(integer(k(2))).at("note_gains").at(integer(k(3)));return std::to_string(g>0?20*std::log10(g):-160);}
                if(c=="organ_operation") {
                    auto draft=organ;auto op=k(1);
                    if(op=="add_division")addDivision(draft,k(2));
                    else if(op=="remove_division")removeDivision(draft,k(2));
                    else if(op=="gain")draft["master_gain"]=gainFromDb(number(k(2)));
                    else if(op=="preset") {auto preset=read(fs::u8path(k(2)));auto& ac=draft["acoustics"];auto old=ac["room"];auto next=preset.at("acoustics").at("room");for(auto& z:ac["zones"])for(auto pair:{std::pair<const char*,const char*>{"x","width"},{"y","depth"},{"z","height"}})z[pair.first]=z[pair.first].get<double>()*next[pair.second].get<double>()/old[pair.second].get<double>();ac["room"]=next;ac["preset"]=preset.at("acoustics").at("preset");}
                    else if(op=="couplers") {Json pairs=Json::array();if(a.size()%2)throw std::runtime_error("Expected division pairs");for(size_t i=2;i<a.size();i+=2)pairs.push_back({k(i),k(i+1)});setCouplers(draft,pairs);}
                    else if(op=="custom_positions") {auto& z=draft["acoustics"]["zones"].at(integer(k(2)));if(z["pipe_positions"].empty())z["pipe_positions"]=std::vector<double>(128,0.);z["pipe_layout"]="Custom";}
                    else if(op=="reservoir_add") {auto& w=draft.at("wind_supply");if(w["reservoirs"].size()>=draft["compasses"].size())throw std::runtime_error("Maximum reservoirs reached");auto r=w["reservoirs"].at(0);w["reservoirs"].push_back(r);}
                    else if(op=="bellows_toggle") {auto& rs=draft.at("wind_supply").at("reservoirs");bool any=false;for(auto& r:rs)any=any||r.contains("bellows");for(auto& r:rs){if(any)r.erase("bellows");else r["bellows"]={{"volume_l",3000.},{"plate_area_m2",2.5},{"damping",.2},{"trunk_length_m",1.5},{"trunk_diameter_cm",40.},{"chest_volume_l",1000.}};}}
                    else throw std::runtime_error("Unknown organ operation");
                    engine(draft);organ=std::move(draft);playback.stop();playbackWorkspace.clear();return "Organ updated";
                }
                if(c=="coupler_rows") {auto& o=k(1)=="midi"?project.at("organ"):organ;std::vector<std::string> rows;auto& cs=o.at("compasses");for(auto i=cs.begin();i!=cs.end();++i)for(auto j=cs.begin();j!=cs.end();++j)if(i!=j){Json pair={i.key(),j.key()};bool on=std::find(o.at("couplers").begin(),o.at("couplers").end(),pair)!=o.at("couplers").end();rows.push_back(list({i.key(),j.key(),on?"1":"0"}));}return list(rows);}
                if(c=="midi_note_rows") {std::vector<std::string> rows;for(auto& n:project.at("score").at("notes"))rows.push_back(list({str(n[0]),str(n[1]),str(n[2]),str(n[3]),str(n[4]),str(n[5])}));return list(rows);}
                if(c=="midi_ppq")return str(project.at("score").at("ppq"));
                if(c=="midi_tracks") {std::vector<std::string> out;for(auto& t:project.at("score").at("tracks"))out.push_back(str(t));return list(out);}
                if(c=="midi_events") {std::vector<std::string> out;auto& score=project.at("score");std::map<int,std::vector<std::string>> events;for(auto it=score["tempo_map"].begin();it!=score["tempo_map"].end();++it)events[integer(it.key())].push_back("Tempo "+std::to_string(60000000./it.value().get<double>())+" BPM");for(auto it=score["meter_map"].begin();it!=score["meter_map"].end();++it)events[integer(it.key())].push_back("Meter "+str(it.value()));for(auto it=score["automation"].begin();it!=score["automation"].end();++it)events[integer(it.key())].push_back("Registration / couplers / tremulant");for(auto& e:events)for(auto& name:e.second)out.push_back(list({std::to_string(e.first),name}));return list(out);}
                if(c=="midi_automation_rows") {
                    auto state=automationAt(project,integer(k(1)));auto& o=project.at("organ");std::vector<std::string> stops,cp,tr;
                    int n=0;for(auto& e:o.at("stops")){bool on=std::find(state["stops"].begin(),state["stops"].end(),Json(n))!=state["stops"].end();stops.push_back(list({std::to_string(n++),str(e["stop"]["division_id"]),str(e["stop"]["name"]),on?"1":"0"}));}
                    for(auto i=o["compasses"].begin();i!=o["compasses"].end();++i){auto t=state["trem"].value(i.key(),Json::array({5.,0.}));tr.push_back(list({i.key(),str(t[0]),str(t[1])}));for(auto j=o["compasses"].begin();j!=o["compasses"].end();++j)if(i!=j){Json pair={i.key(),j.key()};bool on=std::find(state["couplers"].begin(),state["couplers"].end(),pair)!=state["couplers"].end();cp.push_back(list({i.key(),j.key(),on?"1":"0"}));}}
                    return list({list(stops),list(cp),list(tr)});
                }
                if(c=="midi_edit") {
                    if(job.joinable())throw std::runtime_error("Finish the current job first");auto op=k(1);auto draft=project;
                    if(op=="note") {Json n=Json::array();for(size_t i=3;i<a.size();++i)n.push_back(integer(k(i)));editScoreNote(draft,integer(k(2)),n);}
                    else if(op=="delete_note")eraseScoreNote(draft,integer(k(2)));
                    else if(op=="tempo")setTempo(draft,integer(k(2)),number(k(3)));
                    else if(op=="delete_event")eraseScoreEvent(draft,integer(k(2)));
                    else if(op=="automation") {Json state={{"stops",Json::array()},{"couplers",Json::array()},{"trem",Json::object()}};for(size_t i=3;i<a.size();){auto t=k(i++);if(t=="stop")state["stops"].push_back(integer(k(i++)));else if(t=="coupler"){auto x=k(i++);auto y=k(i++);state["couplers"].push_back({x,y});}else if(t=="trem"){auto d=k(i++);auto r=number(k(i++));auto dep=number(k(i++));state["trem"][d]={r,dep};}else throw std::runtime_error("Invalid automation field");}setAutomation(draft,integer(k(2)),state);}
                    else if(op=="registration") {auto& enabled=draft["organ"]["stops"].at(integer(k(2)))["enabled"];enabled=!enabled.get<bool>();}
                    else if(op=="couplers") {Json pairs=Json::array();for(size_t i=2;i<a.size();i+=2)pairs.push_back({k(i),k(i+1)});setCouplers(draft["organ"],pairs);}
                    else if(op=="undo") {if(scoreHistory.empty())throw std::runtime_error("Nothing to undo");draft["score"]=scoreHistory.back().first;draft["routes"]=scoreHistory.back().second;validateProject(draft);scoreHistory.pop_back();project=std::move(draft);return "Undo";}
                    else throw std::runtime_error("Unknown score operation");
                    validateProject(draft);
                    if (op != "registration" && op != "couplers") checkpoint();
                    project = std::move(draft);
                    if (op == "registration") {
                        const int index = integer(k(2));
                        const bool enabled = project.at("organ").at("stops").at(index).at("enabled");
                        if (playbackWorkspace == "midi") playback.stopEnabled(index, enabled);
                        return "MIDI registration updated";
                    }
                    return "Score updated";
                }
                if(c=="midi_registration") {std::vector<std::string> rows;for(auto& e:project.at("organ").at("stops"))rows.push_back(list({e.at("enabled")==true?"On":"Off",str(e.at("stop").at("division_id")),str(e.at("stop").at("name"))}));return list(rows);}
                if(c=="render_progress")return std::to_string(renderProgress.load());
                if(c=="audio_monitor") {
                    const bool analyze=a.size()>1&&k(1)=="waveform";
                    if(!playback.monitor(monitorFrame))return "";
                    if(!analyze)return list({sampleText(monitorFrame.peak)});
                    double measured=scopePitch(monitorFrame);
                    auto window=scopeWindow(monitorFrame,measured);
                    std::vector<std::string> dry,left,right,positions;
                    if(window.span>0)for(int i=int(std::ceil(window.start));i<=int(std::floor(window.start+window.span))&&i<int(monitorFrame.count);++i){
                        positions.push_back(std::to_string((i-window.start)/window.span));
                        dry.push_back(sampleText(monitorFrame.dry[i]));left.push_back(sampleText(monitorFrame.left[i]));right.push_back(sampleText(monitorFrame.right[i]));
                    }
                    return list({sampleText(monitorFrame.peak),list(left),list(right),list(dry),list(positions),
                        std::to_string(1000*window.span/48000),window.locked?"1":"0",std::to_string(measured),std::to_string(monitorFrame.target),monitorFrame.hasDry?"1":"0",monitorFrame.settled?"1":"0"});
                }
                if(c=="audio_wet") {playback.wet(number(k(1)),integer(k(2))!=0);return "Preview wet updated";}
                if(c=="voice_catalogue") {
                    std::vector<fs::path> paths;for(auto& file:fs::directory_iterator(fs::u8path(k(1))))if(file.is_regular_file()&&file.path().extension()==".organ")paths.push_back(file.path());std::sort(paths.begin(),paths.end());
                    std::vector<std::string> rows;for(auto& path:paths){auto v=read(path);rows.push_back(list({str(v.at("type")),str(v.at("register")),str(v.at("frequency_multiplier")),path.u8string()}));}return list(rows);
                }
                if(c=="voice_termination") {auto draft=voice;if(draft.at("type")!="flue")throw std::runtime_error("Only flue pipes have a termination");auto& names=draft.at("parameters");auto i=std::find(names.begin(),names.end(),"closed")-names.begin();auto n=integer(k(1));auto value=draft["values"].at(n).at(i);for(auto& row:draft["values"])row[i]=value;validateVoice(draft);voice=std::move(draft);playback.stop();playbackWorkspace.clear();return "Termination applied; retuning recommended";}
                if(c=="voice_diagnostics")return voiceDiagnostics(voice,integer(k(1)));
                if(c=="voice_target")return std::to_string(frequency(voice,integer(k(1))));
                if(c=="stop_mapping") {int note=integer(k(1));if(note<0||note>127)throw std::runtime_error("Invalid MIDI note");auto& sections=stop.at("sections");int sec=0;for(int i=0;i<int(sections.size());++i)if(sections[i]["start_midi"].get<int>()<=note)sec=i;std::vector<std::string> rows;for(auto& r:sections[sec]["pipes"])for(auto& entry:stop["voices"])if(entry["id"]==r["voice_id"]){auto& v=entry["voice"];double nominal=frequency(v,note);double f=nominal*std::exp2(r["detune_cents"].get<double>()/1200.);auto& names=v["parameters"];auto idx=std::find(names.begin(),names.end(),"outputLevel")-names.begin();double g=r["gain"].get<double>()*r["note_gains"][note].get<double>()*sections[sec]["gain"].get<double>()*stop["master_gain"].get<double>()*v["values"][note][idx].get<double>();rows.push_back(list({str(v["register"]),std::to_string(f),std::to_string(g>0?20*std::log10(g):-160),(f<20||nominal<20)?"Below 20 Hz":(f>=21600||nominal>=21600)?"Nyquist guard":"Playable"}));}return list({std::to_string(sec),list(rows)});}
                if(c=="dirty")return doc(k(1))==saved.at(k(1))?"0":"1";
                if(c=="import_voices") {auto draft=stop;for(size_t i=1;i<a.size();++i){auto path=fs::u8path(k(i));importVoice(draft,read(path),path.filename().u8string());}validateStop(draft);stop=std::move(draft);return "Voices imported";}
                if(c=="import_stops") {auto draft=organ;for(size_t i=2;i<a.size();++i){auto imported=read(fs::u8path(k(i)));std::string division=k(1);if(division.empty()){division=imported.value("division_id",std::string());if(!draft.at("compasses").contains(division))division=draft.at("compasses").begin().key();}addStop(draft,std::move(imported),division,false);}engine(draft);organ=std::move(draft);return "Stops imported";}
                if(c=="open") {
                    auto j=read(fs::u8path(k(2)));
                    validate(k(1), j);
                    // The Organ workspace always opens with every stop off.
                    if(k(1)=="organ")for(auto& entry:j.at("stops"))entry["enabled"]=false;
                    playback.stop();playbackWorkspace.clear();
                    doc(k(1))=std::move(j);
                    saved[k(1)]=doc(k(1));
                    if(k(1)=="voice")voiceBaseline=voice;
                    if(k(1)=="midi")scoreHistory.clear();
                    if(k(1)=="stop")removedSection=Json();
                    return "Loaded";
                }
                if(c=="save") {
                    auto& j=doc(k(1));
                    validate(k(1), j);
                    write(fs::u8path(k(2)), j);
                    saved[k(1)]=j;
                    return "Saved";
                }
                if(c=="new") {
                    playback.stop();playbackWorkspace.clear();
                    if(k(1)=="stop"){stop=newStop("New stop");removedSection=Json();}
                    else if(k(1)=="organ")organ=newOrgan();
                    else if(k(1)=="voice") {
                        auto v=a.size()>2 ? read(fs::u8path(k(2))) : newVoice();
                        validateVoice(v);
                        voice=std::move(v);voiceBaseline=voice;
                    }
                    saved[k(1)]=doc(k(1));
                    return "New document";
                }
                if(c=="json") {
                    auto& d=doc(k(1));
                    if(a.size()==3)return d.at(k(2)).dump(2);
                    return d.dump(2);
                }
                if(c=="apply") {
                    auto j=Json::parse(k(3));
                    auto d=doc(k(1));
                    if(k(2)=="all")d=j;
                    else d[k(2)]=j;
                    validate(k(1), d);
                    playback.stop();playbackWorkspace.clear();
                    doc(k(1))=std::move(d);
                    if(k(1)=="stop")removedSection=Json();
                    if(k(1)=="midi")scoreHistory.clear();
                    return "Applied";
                }
                if(c=="voice_rows") {
                    int n=integer(k(1));
                    std::vector<std::string> rows;
                    auto& names=voice.at("parameters");
                    auto& v=voice.at("values").at(n);
                    for(size_t i=0; i<names.size(); i++)rows.push_back(list({str(names[i]), str(v[i])}));
                    return list(rows);
                }
                if(c=="voice_edit") {
                    editVoice(voice, integer(k(1)), k(2), number(k(3)));
                    playback.stop();playbackWorkspace.clear();
                    return "Updated";
                }
                if(c=="voice_name")return str(voice["register"])+" | "+str(voice["type"])+" | ratio "+str(voice["frequency_multiplier"]);
                if(c=="voice_analyze") {
                    auto m=analyzeVoice(voice, integer(k(1)));
                    std::vector<std::string> wave, harmonics;
                    for(double x:m.waveform)wave.push_back(std::to_string(x));
                    for(double x:m.harmonics)harmonics.push_back(std::to_string(x));
                    return list({std::to_string(m.targetHz), std::to_string(m.measuredHz), std::to_string(m.cents), list(wave), list(harmonics)});
                }
                if(c=="voice_tune") {
                    double error=0;
                    if(!calibrateNote(voice, integer(k(1)), error))throw std::runtime_error("Calibration not verified; original offset retained");
                    playback.stop();playbackWorkspace.clear();
                    return "Verified offset | "+std::to_string(error)+" cents";
                }
                if(c=="voice_propagate") {
                    propagateVoice(voice, integer(k(1)), number(k(2)));
                    playback.stop();playbackWorkspace.clear();
                    return "Voicing propagated; retune before use";
                }

                // Presentation rows for the editors (EditorLabels.h): Python Studio labels and dB text.
                if(c=="voice_layout") {
                    const bool flue=voice.at("type")=="flue";
                    const auto& names=voice.at("parameters");
                    std::vector<std::string> groups;
                    for(const auto& group:voiceParameterGroups(str(voice.at("type")))) {
                        std::vector<std::string> rows;
                        for(const auto& p:group.parameters) {
                            auto i=size_t(std::find(names.begin(),names.end(),p.name)-names.begin());
                            if(i>=names.size())continue;
                            const auto bound=flue?organ::schema::flue[i]:organ::schema::reed[i];
                            rows.push_back(list({p.name,p.label,Json(bound.lo).dump(),Json(bound.hi).dump(),sampleText(p.step)}));
                        }
                        groups.push_back(list({group.heading,list(rows)}));
                    }
                    return list(groups);
                }
                if(c=="voice_footages") {std::vector<std::string> rows;for(const auto& [name,ratio]:footages())rows.push_back(list({name,sampleText(ratio)}));return list(rows);}
                if(c=="voice_range") {
                    int first=-1,last=-1;
                    for(int n=0;n<128;++n){double f=frequency(voice,n);if(f>=20&&f<21600){if(first<0)first=n;last=n;}}
                    if(first<0)return "No playable note";
                    const std::string dash="\xE2\x80\x93";
                    return "MIDI "+std::to_string(first)+dash+std::to_string(last)+" | "+noteName(first)+dash+noteName(last)+" | 20"+dash+"<21600 Hz";
                }
                if(c=="voice_target_text") {
                    int n=integer(k(1));char text[96];
                    std::snprintf(text,sizeof text,"%s | MIDI %d | %.5f Hz (\xC3\x97%.5g)",noteName(n).c_str(),n,frequency(voice,n),voice.at("frequency_multiplier").get<double>());
                    return text;
                }
                if(c=="stop_library") {
                    std::vector<std::string> out;
                    for(auto& v:stop["voices"])out.push_back(list({str(v["id"]),libraryVoiceName(v),str(v["voice"]["type"]),footageText(v["voice"]["frequency_multiplier"].get<double>())}));
                    return list(out);
                }
                if(c=="stop_section_labels")return list(sectionLabels(stop));
                if(c=="stop_undo_available") {
                    if(removedSection.is_null())return "0";
                    for(auto& section:stop.at("sections"))if(section.at("start_midi")==removedSection.at("start_midi"))return "0";
                    return "1";
                }
                if(c=="stop_levels") {
                    // Master, section, and for a rank its gain and key trim at a note, in dB text.
                    int sec=integer(k(1));
                    const auto& section=stop.at("sections").at(sec);
                    std::vector<std::string> out{dbText(stop.at("master_gain")),dbText(section.at("gain"))};
                    if(a.size()>3) {const auto& rank=section.at("pipes").at(integer(k(2)));out.push_back(dbText(rank.at("gain")));out.push_back(dbText(rank.at("note_gains").at(integer(k(3)))));}
                    return list(out);
                }
                if(c=="stop_set_levels") {
                    // stop_set_levels section rank note master section rank key: blank values keep the gain.
                    auto draft=stop;int sec=integer(k(1));
                    auto set=[&](Json& target,const std::string& text){if(!text.empty())target=gainFromDb(dbValue(text));};
                    set(draft["master_gain"],k(4));
                    set(draft.at("sections").at(sec)["gain"],k(5));
                    if(k(2)!="-1") {auto& rank=draft.at("sections").at(sec).at("pipes").at(integer(k(2)));set(rank["gain"],k(6));set(rank["note_gains"].at(integer(k(3))),k(7));}
                    validateStop(draft);
                    if(draft!=stop){stop=std::move(draft);playback.stop();playbackWorkspace.clear();return "Volumes updated";}
                    return "";
                }
                if(c=="stop_rank_rows") {
                    int sec=integer(k(1)),note=integer(k(2));
                    if(note<0||note>127)throw std::runtime_error("Invalid MIDI note");
                    std::vector<std::string> out;
                    for(auto& r:stop.at("sections").at(sec).at("pipes"))for(auto& entry:stop["voices"])if(entry["id"]==r["voice_id"]) {
                        const auto& v=entry["voice"];
                        double cents=r["detune_cents"].get<double>(),nominal=frequency(v,note),f=nominal*std::exp2(cents/1200.);
                        char hz[32],detune[32];
                        std::snprintf(hz,sizeof hz,"%.2f",f);std::snprintf(detune,sizeof detune,"%+.2f",cents);
                        std::string status=(nominal<20||f<20)?"Below 20 Hz":(nominal>=21600||f>=21600)?"Nyquist guard":hz;
                        auto db=[](double g){if(g<=0)return std::string("-inf");char t[32];std::snprintf(t,sizeof t,"%.1f",20*std::log10(g));return std::string(t);};
                        out.push_back(list({libraryVoiceName(entry),footageText(v["frequency_multiplier"].get<double>()),detune,db(r["gain"].get<double>()),db(r["note_gains"].at(note).get<double>()),status}));
                    }
                    return list(out);
                }
                if(c=="stop_set_detune") {
                    auto draft=stop;double cents=number(k(3));
                    if(cents<-50||cents>50)throw std::runtime_error("Pitch offset: -50 to +50 cents");
                    draft.at("sections").at(integer(k(1))).at("pipes").at(integer(k(2)))["detune_cents"]=cents;
                    validateStop(draft);stop=std::move(draft);playback.stop();playbackWorkspace.clear();return "Fine tuning updated";
                }
                if(c=="stop_set_division") {auto draft=stop;draft["division_id"]=k(1);validateStop(draft);stop=std::move(draft);playback.stop();playbackWorkspace.clear();return "Division updated";}
                if(c=="stop_set_name") {auto draft=stop;draft["name"]=k(1);validateStop(draft);if(draft!=stop)stop=std::move(draft);return "";}
                if(c=="organ_summary") {
                    const auto& ac=organ.at("acoustics");
                    const std::string dot="  \xE2\x80\xA2  ";
                    return str(ac.value("preset",Json("Custom room")))+dot+std::to_string(ac.at("zones").size())+" configured zones"+dot+
                        std::to_string(organ.at("stops").size())+" stops"+dot+std::to_string(organ.value("couplers",Json::array()).size())+" couplers";
                }
                if(c=="organ_master")return dbText(organ.at("master_gain"));
                if(c=="organ_set_master") {auto draft=organ;draft["master_gain"]=gainFromDb(dbValue(k(1)));engine(draft);if(draft!=organ){organ=std::move(draft);playback.stop();playbackWorkspace.clear();return "Organ master updated";}return "";}
                if(c=="organ_set_name") {auto draft=organ;draft["name"]=k(1);if(draft!=organ){engine(draft);organ=std::move(draft);}return "";}
                if(c=="stop_voices") {
                    std::vector<std::string> out;
                    for(auto& v:stop["voices"])out.push_back(list({str(v["id"]), str(v["voice"]["register"]), str(v["voice"]["frequency_multiplier"])}));
                    return list(out);
                }
                if(c=="stop_sections") {
                    std::vector<std::string> out;
                    for(auto& sec:stop["sections"])out.push_back(list({str(sec["start_midi"]), str(sec["gain"]), std::to_string(sec["pipes"].size())}));
                    return list(out);
                }
                if(c=="stop_ranks") {
                    std::vector<std::string> out;
                    for(auto& p:stop["sections"].at(integer(k(1)))["pipes"])out.push_back(list({str(p["voice_id"]), str(p["gain"]), str(p["detune_cents"])}));
                    return list(out);
                }
                if(c=="import_voice") {
                    auto v=read(fs::u8path(k(1)));
                    importVoice(stop, v, fs::u8path(k(1)).filename().u8string());
                    return "Imported";
                }
                if(c=="send_voice") {
                    importVoice(stop, voice, "");
                    return "Voice copied";
                }
                if(c=="edit_library_voice") {
                    for(auto& v:stop["voices"])if(v["id"]==k(1)) {
                        voice=v["voice"];voiceBaseline=voice;saved["voice"]=voice;
                        return "Voice copied for editing";
                    }
                    throw std::runtime_error("Unknown voice");
                }
                if(c=="replace_library_voice") {
                    for(auto& v:stop["voices"])if(v["id"]==k(1)) {
                        validateVoice(voice);
                        v["voice"]=voice;
                        return "Voice updated";
                    }
                    throw std::runtime_error("Unknown voice");
                }
                if(c=="add_section") {
                    addSection(stop, integer(k(1)));
                    return "Section added";
                }
                if(c=="add_rank") {
                    addRank(stop, integer(k(1)), k(2), number(k(3)), number(k(4)));
                    return "Rank added";
                }
                if(c=="rank_edit") {
                    auto draft=stop;
                    auto& rank=draft.at("sections").at(integer(k(1))).at("pipes").at(integer(k(2)));
                    rank["gain"]=number(k(3));
                    rank["detune_cents"]=number(k(4));
                    validateStop(draft);
                    stop=std::move(draft);
                    return "Rank updated";
                }
                if(c=="remove_section") {
                    auto draft=stop;
                    auto& sections=draft.at("sections");
                    int i=integer(k(1));
                    sections.at(i);
                    if(sections[i]["start_midi"]==0)throw std::runtime_error("Cannot remove initial section");
                    removedSection=sections.at(i);
                    sections.erase(sections.begin()+i);
                    validateStop(draft);
                    stop=std::move(draft);
                    return "Section removed";
                }
                if(c=="remove_rank") {
                    auto& p=stop["sections"].at(integer(k(1)))["pipes"];
                    int i=integer(k(2));
                    p.at(i);
                    p.erase(p.begin()+i);
                    return "Rank removed";
                }
                if(c=="organ_rows") {
                    std::vector<std::string> out;
                    for(auto& e:organ["stops"])out.push_back(list({e["enabled"].get<bool>()?"Yes":"No", str(e["stop"]["name"]), str(e["stop"]["division_id"]), dbText(e["stop"]["master_gain"])}));
                    return list(out);
                }
                if(c=="organ_divisions") {
                    std::vector<std::string> out;
                    for(auto i=organ["compasses"].begin(); i!=organ["compasses"].end(); ++i)out.push_back(i.key());
                    return list(out);
                }
                if(c=="organ_template") {
                    auto draft=read(fs::u8path(k(1)));
                    engine(draft);
                    organ=emptyOrgan(draft);saved["organ"]=organ;
                    playback.stop();playbackWorkspace.clear();
                    return "New organ from template";
                }
                if(c=="assign_stop") {
                    if(!organ.at("compasses").contains(k(2)))throw std::runtime_error("Unknown division");
                    organ["stops"].at(integer(k(1)))["stop"]["division_id"]=k(2);
                    return "Division assigned";
                }
                if(c=="wind_init") {
                    if(!organ.contains("wind_supply")||organ["wind_supply"].is_null()) {
                        Json mapping=Json::object();
                        for(auto it=organ["compasses"].begin(); it!=organ["compasses"].end(); ++it)mapping[it.key()]=0;
                        organ["wind_supply"]={{"enabled", false}, {"division_reservoirs", mapping}, {"reservoirs", Json::array({{{"nominal_pa", 750.}, {"capacity_cm2", 40.}, {"droop", .04}, {"recovery_seconds", .18}}})}};
                    }
                    return "Wind settings available";
                }
                if(c=="import_stop") {
                    addStop(organ, read(fs::u8path(k(1))), k(2), false);
                    return "Stop added";
                }
                if(c=="send_stop") {
                    addStop(organ, stop, k(1), false);
                    return "Stop copied";
                }
                if(c=="edit_stop") {
                    stop=organ["stops"].at(integer(k(1)))["stop"];removedSection=Json();saved["stop"]=stop;
                    return "Stop copied for editing";
                }
                if(c=="replace_stop") {
                    auto& s=organ["stops"].at(integer(k(1)))["stop"];
                    auto d=s["division_id"];
                    validateStop(stop);
                    s=stop;
                    s["division_id"]=d;
                    return "Stop updated";
                }
                if(c=="toggle_stop") {
                    auto& e=organ["stops"].at(integer(k(1)))["enabled"];
                    bool enabled=!e.get<bool>();
                    if(playbackWorkspace=="organ")playback.stopEnabled(integer(k(1)),enabled);
                    e=enabled;
                    return "Registration updated";
                }
                if(c=="remove_stop") {
                    auto& s=organ["stops"];
                    int i=integer(k(1));
                    s.at(i);
                    s.erase(s.begin()+i);
                    return "Stop removed";
                }
                if(c=="prepare") {
                    int workers=integer(k(2));
                    if(workers<1||workers>32)throw std::runtime_error("Threads must be 1–32");
                    const bool midiKeyboard = k(1) == "midi";
                    if (midiKeyboard && midiPlaying)
                        throw std::runtime_error("Stop MIDI playback before playing the keyboard");
                    auto e=engine(audition(k(1)), workers);
                    // The MIDI project's Auto setting keeps the instrument's room mix.
                    if (midiKeyboard) {
                        if (!project.is_null()) {
                            const auto wet = str(project.at("settings").value("wet_db", Json("auto")));
                            if (wet != "auto") e->setWetDb(number(wet));
                        }
                    } else {
                        e->setWetDb(number(k(3)));
                    }
                    if(a.size()>7)e->setReverbBypass(integer(k(7))!=0);
                    if(!e->setTuning(number(k(5)), integer(k(6))))throw std::runtime_error("Invalid tuning");
                    previewA4=number(k(5));previewTemperament=integer(k(6));
                    playback.start(std::move(e), number(k(4)));
                    playbackWorkspace=k(1);
                    return list(playback.divisions());
                }
                if(c=="note") {
                    const int note=integer(k(2));const bool on=integer(k(3))!=0;
                    double target=0,settle=.65;
                    if(playbackWorkspace=="voice"&&note>=0&&note<128){
                        target=frequency(voice,note)*::organ::pitchRatio(previewA4,previewTemperament,note%12);
                        auto& names=voice.at("parameters");auto& row=voice.at("values").at(note);
                        auto param=[&](const char* key){auto it=std::find(names.begin(),names.end(),key);return it==names.end()?0.:row.at(it-names.begin()).get<double>();};
                        if(voice.at("type")=="reed")settle=std::max(.65,5*param("windAttack"));
                        else {const double period=1000/target;settle=std::max({.65,std::clamp(2*period,3.,30.)*.001*param("windAttack")+std::clamp(3*period,5.,60.)*.001*param("windDecay")+.35,std::clamp(1.5*period,2.,20.)*.001*param("chiffAttack")+param("chiffDecay")+.35});}
                    }
                    playback.note(integer(k(1)),note,on,target,settle);
                    return "";
                }
                if(c=="alloff") {
                    playback.allOff();
                    return "";
                }
                if(c=="stop_audio") {
                    stopMidi();
                    playback.stop();playbackWorkspace.clear();
                    return "Audio stopped";
                }
                if(c=="midi_load") {
                    project=newProject(organ, readMidi(fs::u8path(k(1))));scoreHistory.clear();
                    return "MIDI loaded";
                }
                if(c=="midi_organ") {
                    if(project.is_null())throw std::runtime_error("Load MIDI first");
                    auto score=project.at("score");score["automation"]=Json::object();
                    project=newProject(organ,score);scoreHistory.clear();
                    return "Instrument copied; routes reset";
                }
                if(c=="midi_routes") {
                    std::vector<std::string> rows;
                    for(auto& route:project.at("routes"))rows.push_back(list({str(route[0]), str(route[1]), str(route[2])}));
                    return list(rows);
                }
                if(c=="midi_divisions") {
                    std::vector<std::string> names{"Muted"};
                    auto& compasses=project.at("organ").at("compasses");
                    for(auto it=compasses.begin(); it!=compasses.end(); ++it)names.push_back(it.key());
                    return list(names);
                }
                if(c=="midi_route" || c=="midi_route_group") {
                    const bool group = c=="midi_route_group";
                    const std::string mode = group ? k(1) : "";
                    if (group && mode!="track" && mode!="channel")
                        throw std::runtime_error("Unknown route group");
                    const auto index = integer(k(group ? 2 : 1));
                    const auto& destination = k(group ? 3 : 2);
                    if (destination!="Muted" &&
                        !project.at("organ").at("compasses").contains(destination))
                        throw std::runtime_error("Unknown division");
                    auto routes = project.at("routes");
                    const auto match = routes.at(index);
                    const Json division = destination=="Muted" ? Json(nullptr) : Json(destination);
                    if (group) {
                        const int column = mode=="track" ? 0 : 1;
                        for (auto& route : routes)
                            if (route[column]==match[column]) route[2]=division;
                    } else {
                        routes.at(index)[2]=division;
                    }
                    if (routes!=project.at("routes")) {
                        checkpoint();
                        project.at("routes")=std::move(routes);
                    }
                    return group ? "Routes updated" : "Route assigned";
                }

                if(c=="midi_wet") {
                    if(project.is_null())return "";
                    auto& settings=project.at("settings");
                    if(a.size()>1)setMidiWet(k(1));
                    return settings.contains("wet_db")?str(settings.at("wet_db")):"auto";
                }
                if(c=="midi_settings") {
                    std::vector<std::string> rows;
                    auto& settings=project.at("settings");
                    for(auto it=settings.begin(); it!=settings.end(); ++it)rows.push_back(list({it.key(), str(it.value())}));
                    return list(rows);
                }
                if(c=="midi_setting") {
                    auto& settings=project.at("settings");
                    if(!settings.contains(k(1)))throw std::runtime_error("Unknown setting");
                    if(k(1)=="wet_db")setMidiWet(k(2));
                    else if(k(1)=="normalize") {
                        if(k(2)!="true"&&k(2)!="false")throw std::runtime_error("Expected true or false");
                        settings[k(1)]=k(2)=="true";
                    }
                    else settings[k(1)]=k(2);
                    return "Setting updated";
                }
                if(c=="midi_notes") {
                    if(project.is_null())return "";
                    std::vector<std::string> out;
                    auto& notes=project["score"]["notes"];
                    size_t limit=std::min<size_t>(notes.size(), 20000);
                    for(size_t i=0; i<limit; i++) {
                        auto& n=notes[i];
                        out.push_back(list({str(n[2]), str(n[3]), str(n[4]), str(n[0])}));
                    }
                    return list(out);
                }
                if(c=="midi_info") {
                    if(project.is_null())return "No MIDI loaded";
                    return std::to_string(project["score"]["notes"].size())+" notes | "+std::to_string(project["score"]["tracks"].size())+" tracks";
                }
                if(c=="export") {
                    renderJob(false, fs::u8path(k(1)));
                    return "Rendering";
                }
                if(c=="audio_gain") {
                    const auto db = number(k(2));
                    if (db < -80 || db > 24) throw std::runtime_error("Volume must be -80 to 24 dB");
                    if ((midiPlaying && k(1) == "midi") || playbackWorkspace == k(1))
                        playback.gain(db);
                    return "";
                }
                if(c=="midi_playing")return midiPlaying?"1":"0";
                if(c=="midi_paused")return midiPlaying && playback.midiPaused() ? "1" : "0";
                if(c=="midi_pause_resume") {
                    if (!midiPlaying) return "";
                    const bool pause = !playback.midiPaused();
                    playback.midiPause(pause);
                    return pause ? "Playback paused" : "MIDI playing";
                }
                if(c=="midi_play_stop") {
                    if(midiPlaying) {
                        stopMidi();
                        return "Playback stopped";
                    }
                    if (midiJob && done) {
                        job.join();
                        midiJob=false;
                    }
                    const double db = a.size() > 1 ? number(k(1)) : 0.;
                    if (db < -80 || db > 24) throw std::runtime_error("Volume must be -80 to 24 dB");
                    renderJob(true, {}, db);
                    return "MIDI playing";
                }
                if(c=="cancel") {
                    if (midiPlaying) {
                        stopMidi();
                        return "Playback stopped";
                    }
                    cancel=true;
                    return "Cancellation requested";
                }
                if(c=="poll") {
                    if (midiJob) {
                        if (midiPlaying && playback.midiActive()) return "";
                        if (!done) {
                            if (midiPlaying) stopMidi();
                            return "";
                        }
                        job.join();
                        const bool stopped=cancel.load();
                        playback.stop();
                        midiJob=midiPlaying=false;
                        return stopped?"Playback stopped":jobResult;
                    }
                    if(!done)return calibrationJob?"Calibrating bank: "+std::to_string(calibrationProgress.load())+" / 128":"Rendering: "+std::to_string(renderProgress.load())+"%";
                    if(job.joinable()) {
                        job.join();
                        if(calibrationJob) {
                            calibrationPending=!cancel.load()&&jobResult=="Calibration completed";
                            if(!calibrationPending) { calibrationJob=false; calibration=BankCalibration{}; calibrationSource=Json(); if(cancel.load())jobResult="Calibration cancelled"; }
                            return jobResult;
                        }
                        return jobResult;
                    }
                    return "";
                }
                throw std::runtime_error("Unknown command: "+c);
            }
        };
        int dispatch(ClientData data, Tcl_Interp* t, int argc, const char* argv[]) {
            try {
                if(argc<2)throw std::runtime_error("Missing command");
                std::vector<std::string> args;
                for(int i=1; i<argc; i++)args.emplace_back(argv[i]);
                auto r=static_cast<Studio*>(data)->command(args);
                Tcl_SetObjResult(t, Tcl_NewStringObj(r.data(), int(r.size())));
                return TCL_OK;
            } catch(std::exception& e) {
                Tcl_SetObjResult(t, Tcl_NewStringObj(e.what(), -1));
                return TCL_ERROR;
            }
        }
    }
}
int main(int argc, char** argv) {
    try {
        using namespace studio;
        const auto executable = fs::absolute(fs::u8path(argv[0])).lexically_normal();
        const bool smoke = argc > 1 && std::string(argv[argc - 1]) == "--smoke";
        const bool hasFolder = argc > (smoke ? 2 : 1);
        // Without a folder argument, the file dialogs start in the examples the installer
        // places beside the executable.
        const auto installedExamples = executable.parent_path() / "examples";
        const auto examples = hasFolder ? fs::absolute(fs::u8path(argv[1]))
                              : !smoke && fs::is_directory(installedExamples) ? installedExamples
                                                                              : fs::path{};
        Studio app(smoke ? examples : fs::path{});
        Tcl_FindExecutable(executable.u8string().c_str());
        auto* t=Tcl_CreateInterp();
        const auto libraries = executable.parent_path() / "lib";
        const auto tclLibrary = libraries / "tcl8.6";
        const auto tkLibrary = libraries / "tk8.6";
        if (fs::is_regular_file(tclLibrary / "init.tcl"))
            Tcl_SetVar(t, "tcl_library", tclLibrary.generic_u8string().c_str(), TCL_GLOBAL_ONLY);
        if (fs::is_regular_file(tkLibrary / "tk.tcl"))
            Tcl_SetVar(t, "tk_library", tkLibrary.generic_u8string().c_str(), TCL_GLOBAL_ONLY);
        if(Tcl_Init(t)!=TCL_OK||Tk_Init(t)!=TCL_OK) {
            std::string e=Tcl_GetStringResult(t);
            Tcl_DeleteInterp(t);
            throw std::runtime_error(e);
        }
        Tcl_CreateCommand(t, "studio", dispatch, &app, nullptr);
        Tcl_SetVar(t, "examples", examples.u8string().c_str(), TCL_GLOBAL_ONLY);
        if (smoke) Tcl_SetVar(t, "smoke", hasFolder ? "fixtures" : "blank", TCL_GLOBAL_ONLY);
        auto script=executable.parent_path()/"studio.tcl";
        // The scripts are UTF-8; Tcl_EvalFile would read them in the system code page.
        const auto path=script.u8string();
        const char* words[]={"source","-encoding","utf-8",path.c_str()};
        char* sourceScript=Tcl_Merge(4, words);
        const int loaded=Tcl_Eval(t, sourceScript);
        Tcl_Free(sourceScript);
        if(loaded!=TCL_OK) {
            std::string e=Tcl_GetStringResult(t);
            Tcl_DeleteInterp(t);
            throw std::runtime_error(e);
        }
        Tk_MainLoop();
        Tcl_DeleteInterp(t);
        return 0;
    } catch(std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
