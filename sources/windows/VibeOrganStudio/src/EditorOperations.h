#pragma once
#include "Documents.h"
namespace studio {
void removeLibraryVoice(Json&, const std::string&);
void editRankGain(Json&, int, int, int, double);
void decayRank(Json&, int, int, int, double, int);
void spreadUnisons(Json&, int, int, double);
void moveRank(Json&, int, int, int);
void addDivision(Json&, const std::string&);
void removeDivision(Json&, const std::string&);
void setCouplers(Json&, const Json&);
void editScoreNote(Json&, int, const Json&);
void eraseScoreNote(Json&, int);
void setTempo(Json&, long long, double);
void setAutomation(Json&, long long, const Json&);
Json automationAt(const Json&, long long);
void eraseScoreEvent(Json&, long long);
void setScalar(Json&, const std::string&, const std::string&);
Json scalarFields(const Json&, const std::string& path="");
double gainFromDb(double);
}
