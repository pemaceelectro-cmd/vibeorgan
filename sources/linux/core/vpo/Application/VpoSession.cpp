#include "Application/VpoSession.h"

#include <sstream>
#include <utility>

namespace vpo {
MidiRouter VpoSession::makeMidiRouter() {
    return makeConsoleRouter(console_);
}

MidiRouter VpoSession::makeConsoleRouter(OrganConsole &console) {
    return MidiRouter([&console](const std::string &division, int note, bool down) {
        console.apply(SetKey{division, note, down, KeySource::Midi});
    });
}

VpoSession::PreparedInstrument VpoSession::load(const std::filesystem::path &path,
                 const organ::AcousticOverrides &acoustics) {
    constexpr int sampleRate = 48000;
    organ::StopRanks ranks;
    std::istringstream bank(organ::compileDocument(path, sampleRate, ranks, acoustics), std::ios::binary);
    return {organ::Engine::load(bank), std::move(ranks)};
}

VpoSession::VpoSession(const std::filesystem::path &path, ConsoleOptions options)
    : VpoSession(load(path), std::move(options)) {}

VpoSession::VpoSession(PreparedInstrument instrument, ConsoleOptions options)
    : engine_(std::move(instrument.engine)),
      console_(*engine_, std::move(instrument.ranks), std::move(options)) {}
}
