#pragma once
#include "Documents.h"
#include <atomic>
#include <functional>
namespace studio {
Json readMidi(const fs::path&);
Json newProject(const Json& organ,const Json& score);
void validateProject(const Json&);
using RenderProgress=std::function<void(double)>;
using Sink=std::function<void(const float*,const float*,int)>;
void renderMidi(const Json&,const Sink&,bool useStartSetting=false,const std::function<bool()>& cancel={},const RenderProgress& progress={},const std::atomic<double>* liveWet=nullptr);
void exportWav(const fs::path&,const Json&,const std::function<bool()>& cancel={},const RenderProgress& progress={});
}
