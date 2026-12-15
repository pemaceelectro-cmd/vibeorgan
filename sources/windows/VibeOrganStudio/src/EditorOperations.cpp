#include "EditorOperations.h"
#include "Midi.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <map>
#include <cctype>
namespace studio {
namespace {
void require(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
Json& ranks(Json& s,int section){return s.at("sections").at(section).at("pipes");}
void scalarWalk(const Json& j,const std::string& p,Json& rows){
    if(j.is_structured()){
        for(auto it=j.begin();it!=j.end();++it){
            std::string key=j.is_array()?std::to_string(it-j.begin()):it.key();
            std::string escaped; for(char c:key) escaped+=c=='~'?"~0":c=='/'?"~1":std::string(1,c);
            scalarWalk(*it,p+"/"+escaped,rows);
        }
    }else if(!j.is_null()) rows.push_back({p,j.is_string()?"text":j.is_boolean()?"boolean":j.is_number_integer()?"integer":"number",j});
}
void validTick(long long tick){require(tick>=0&&tick<=2147483647LL,"Tick outside supported range");}
void ensureRoute(Json& p,const Json& note){
    for(auto& r:p.at("routes")) if(r[0]==note[0]&&r[1]==note[1])return;
    p["routes"].push_back({note[0],note[1],nullptr});
}
void checkPairs(const Json& organ,const Json& pairs){
    require(pairs.is_array(),"Expected coupler pairs"); std::set<std::pair<std::string,std::string>> seen;
    for(auto& p:pairs){require(p.is_array()&&p.size()==2,"Invalid coupler pair"); std::string a=p[0],b=p[1];
        require(a!=b&&organ.at("compasses").contains(a)&&organ.at("compasses").contains(b)&&seen.emplace(a,b).second,"Invalid or duplicate coupler");}
}
}
double gainFromDb(double db){require(std::isfinite(db)&&db>=-160&&db<=20*std::log10(16.),"Gain outside range");return db<=-160?0:std::pow(10.,db/20.);}
void removeLibraryVoice(Json& s,const std::string& id){
    for(auto& sec:s.at("sections"))for(auto& r:sec.at("pipes"))require(r.at("voice_id")!=id,"Remove ranks using this voice first");
    auto& vs=s.at("voices"); auto i=std::find_if(vs.begin(),vs.end(),[&](const Json& v){return v.at("id")==id;});require(i!=vs.end(),"Unknown voice");vs.erase(i);
}
void editRankGain(Json& s,int sec,int rank,int note,double db){require(note>=0&&note<128,"Invalid MIDI note");ranks(s,sec).at(rank).at("note_gains").at(note)=gainFromDb(db);}
void decayRank(Json& s,int sec,int rank,int note,double db,int span){
    require(note>=0&&note<128&&std::isfinite(db)&&db>=0&&db<=120&&(span==6||span==12),"Invalid decay");
    auto& sections=s.at("sections"); int start=sections.at(sec).at("start_midi"), end=sec+1<int(sections.size())?sections.at(sec+1).at("start_midi").get<int>():128;
    require(note>=start&&note<end,"Note outside selected section");auto& curve=ranks(s,sec).at(rank).at("note_gains");
    for(int n=note;n<end;++n)curve[n]=curve[n].get<double>()*std::pow(10.,-db*std::min(n-note,span)/240.);
}
void spreadUnisons(Json& s,int sec,int rank,double spacing){
    require(std::isfinite(spacing)&&spacing>=0,"Invalid spacing");auto& rs=ranks(s,sec);
    auto ratio=[&](const Json& r){for(auto& v:s.at("voices"))if(v.at("id")==r.at("voice_id"))return v.at("voice").at("frequency_multiplier").get<double>();throw std::runtime_error("Unknown voice");};
    double f=ratio(rs.at(rank));std::vector<size_t> ids;for(size_t i=0;i<rs.size();++i)if(std::abs(ratio(rs[i])-f)<1e-9)ids.push_back(i);
    require(ids.size()>=2&&spacing*(ids.size()-1)<=100,"Invalid unison spread");for(size_t i=0;i<ids.size();++i)rs[ids[i]]["detune_cents"]=(double(i)-(ids.size()-1)/2.)*spacing;
}
void moveRank(Json& s,int sec,int rank,int direction){auto& rs=ranks(s,sec);require(direction==1||direction==-1,"Invalid direction");require(rank>=0&&rank<int(rs.size())&&rank+direction>=0&&rank+direction<int(rs.size()),"Rank already at edge");std::swap(rs[rank],rs[rank+direction]);}
void addDivision(Json& o,const std::string& id){
    require(!id.empty()&&id.size()<=40&&std::all_of(id.begin(),id.end(),[](unsigned char c){return std::isalnum(c)||c=='_';}),"Invalid division ID");
    auto& cs=o.at("compasses");require(!cs.contains(id)&&cs.size()<organ::maxDivisions,"Duplicate division or maximum five divisions");
    auto& zones=o.at("acoustics").at("zones");Json left=zones.at(0),right=zones.at(1);auto& room=o.at("acoustics").at("room");
    left["id"]=id+"_c";right["id"]=id+"_cs";left["name"]=id+" / C";right["name"]=id+" / C-sharp";
    left["x"]=room.at("width").get<double>()*.42;right["x"]=room.at("width").get<double>()*.58;
    zones.push_back(left);zones.push_back(right);cs[id]=id=="pedal"?Json::array({36,67}):Json::array({36,96});
    if(o.contains("wind_supply")&&!o["wind_supply"].is_null())o["wind_supply"]["division_reservoirs"][id]=0;
}
void removeDivision(Json& o,const std::string& id){
    auto& cs=o.at("compasses");require(cs.contains(id)&&cs.size()>1,"Cannot remove division");
    for(auto& e:o.at("stops"))require(e.at("stop").at("division_id")!=id,"Reassign or remove stops first");
    auto& z=o.at("acoustics").at("zones");for(auto i=z.begin();i!=z.end();)if((*i)["id"]==id+"_c"||(*i)["id"]==id+"_cs")i=z.erase(i);else ++i;
    auto& pairs=o.at("couplers");for(auto i=pairs.begin();i!=pairs.end();)if((*i)[0]==id||(*i)[1]==id)i=pairs.erase(i);else ++i;
    cs.erase(id);
    if(o.contains("wind_supply")&&!o["wind_supply"].is_null()){
        auto& w=o["wind_supply"];auto& mapping=w["division_reservoirs"];mapping.erase(id);auto old=w["reservoirs"];Json next=Json::array();std::map<int,int> remap;
        for(auto& v:mapping){int i=v;if(!remap.count(i)){remap[i]=int(next.size());next.push_back(old.at(i));}v=remap.at(i);}w["reservoirs"]=next;
    }
}
void setCouplers(Json& o,const Json& p){checkPairs(o,p);o["couplers"]=p;}
void editScoreNote(Json& p,int index,const Json& note){
    require(note.is_array()&&note.size()==6,"Expected track, channel, pitch, start, end, velocity");for(auto& v:note)require(v.is_number_integer(),"Expected integer note values");validTick(note[3]);validTick(note[4]);
    auto& n=p.at("score").at("notes");if(index==-1)n.push_back(note);else n.at(index)=note;ensureRoute(p,note);validateProject(p);
}
void eraseScoreNote(Json& p,int index){auto& n=p.at("score").at("notes");n.at(index);n.erase(n.begin()+index);}
void setTempo(Json& p,long long tick,double bpm){validTick(tick);require(std::isfinite(bpm)&&bpm>=10&&bpm<=600,"Tempo must be 10–600 BPM");p["score"]["tempo_map"][std::to_string(tick)]=std::llround(60000000./bpm);}
Json automationAt(const Json& p,long long tick){validTick(tick);const auto& o=p.at("organ");Json state={{"stops",Json::array()},{"couplers",o.at("couplers")},{"trem",Json::object()}};int i=0;for(auto& e:o.at("stops")){if(e.at("enabled")==true)state["stops"].push_back(i);++i;}for(auto it=o.at("compasses").begin();it!=o.at("compasses").end();++it)state["trem"][it.key()]={5.,0.};
    std::map<long long,Json> events;for(auto it=p.at("score").at("automation").begin();it!=p.at("score").at("automation").end();++it)events[std::stoll(it.key())]=it.value();for(auto& e:events)if(e.first<=tick)for(auto it=e.second.begin();it!=e.second.end();++it)state[it.key()]=it.value();return state;
}
void setAutomation(Json& p,long long tick,const Json& state){validTick(tick);const auto& o=p.at("organ");checkPairs(o,state.at("couplers"));require(state.at("stops").is_array()&&state.at("trem").is_object(),"Invalid automation");std::set<int> seen;for(auto& s:state.at("stops")){require(s.is_number_integer(),"Invalid stop");int i=s;require(i>=0&&i<int(o.at("stops").size())&&seen.insert(i).second,"Invalid stop");}for(auto it=state.at("trem").begin();it!=state.at("trem").end();++it){require(o.at("compasses").contains(it.key())&&it.value().is_array()&&it.value().size()==2,"Invalid tremulant");double rate=it.value()[0],depth=it.value()[1];require(std::isfinite(rate)&&std::isfinite(depth)&&rate>=.1&&rate<=12&&depth>=0&&depth<=.5,"Invalid tremulant rate or depth");}p["score"]["automation"][std::to_string(tick)]=state;}
void eraseScoreEvent(Json& p,long long tick){validTick(tick);auto key=std::to_string(tick);p["score"]["automation"].erase(key);if(tick)p["score"]["tempo_map"].erase(key);}
void setScalar(Json& j,const std::string& path,const std::string& value){auto& old=j.at(Json::json_pointer(path));require(!old.is_structured()&&!old.is_null(),"Select a scalar field");if(old.is_string()){old=value;return;}if(old.is_boolean()){require(value=="true"||value=="false","Expected true or false");old=value=="true";return;}auto next=Json::parse(value);require(next.is_number()&&std::isfinite(next.get<double>()),"Expected number of matching type");old=next;}
Json scalarFields(const Json& j,const std::string& path){Json rows=Json::array();scalarWalk(j.at(Json::json_pointer(path)),path,rows);return rows;}
}
