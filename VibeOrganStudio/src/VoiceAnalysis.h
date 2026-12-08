#pragma once
#include "Documents.h"
#include <functional>
namespace studio {
struct VoiceAnalysis {
    double targetHz=0, measuredHz=0, cents=0;
    std::vector<double> waveform;
    std::vector<double> harmonics;
};
std::string voiceDiagnostics(const Json& voice, int note);
double estimateMonitorPitch(std::vector<double> signal, double target);
VoiceAnalysis analyzeVoice(const Json& voice, int note, unsigned seed=42);
// Conservative single-note calibration; only commits a verified tuning offset.
using CancelCheck = std::function<bool()>;
bool calibrateNote(Json& voice, int note, double& error, const CancelCheck& cancel={});
struct BankCalibration { Json voice; Json results; int verified=0, failed=0, excluded=0, estimated=0, untested=0; };
BankCalibration calibrateBank(const Json& voice, const CancelCheck& cancel={}, const std::function<void(int)>& progress={}, const std::string& mode="full");
void propagateVoice(Json& voice, int note, double decayDbPerOctave);
}
