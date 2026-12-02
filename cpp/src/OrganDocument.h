#pragma once
#include <filesystem>
#include <string>
namespace organ {
// Prepare coefficients off the audio thread from the canonical JSON document.
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency);
std::string compileDocument(const std::filesystem::path &path, int rate);
}
