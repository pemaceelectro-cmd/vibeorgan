#pragma once
// Presentation shared by the Tcl/Tk and Qt editors: the labels, groups and units of the
// Python Studio (python/parameter_layout.py, flue_dsp.py, organ_reed_numba.py) and the
// display text of footages, notes and gains. Documents keep their linear values.
#include "Documents.h"
#include <string>
#include <vector>
namespace studio {
struct ParameterLabel {
    std::string name;
    std::string label;
    double step;
};
struct ParameterGroup {
    std::string heading;
    std::vector<ParameterLabel> parameters;
};
// Editing order of the voice parameters of one model ("flue" or "reed"), without "closed".
const std::vector<ParameterGroup>& voiceParameterGroups(const std::string& kind);
// "C4" for MIDI 60.
std::string noteName(int midi);
// "16' / x0.5" for a known footage, else "x1.25".
std::string footageText(double ratio);
// The known footages, longest first: {"32'", 0.25}, {"16'", 0.5}...
const std::vector<std::pair<std::string, double>>& footages();
// Gain to decibels as the Python Studio prints it: "-inf" for silence, else up to 12 digits.
std::string dbText(double gain);
// Decibels from the text of a gain field: "-inf" or a number; -160 dB and below mean silence.
double dbValue(const std::string& text);
// The library name of a stop voice: its source file without ".voice.organ", else its register.
std::string libraryVoiceName(const Json& entry);
// "0 — C-1 to G9 (1 pipes)" for each section of a stop, in key order.
std::vector<std::string> sectionLabels(const Json& stop);
// The last key of the section starting at `start`.
int sectionEnd(const Json& stop, int start);
}
