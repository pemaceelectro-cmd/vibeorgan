#include "Application/SleepInhibitor.h"
#include "Application/TimerResolution.h"
#include "Application/VpoSession.h"
#include "Audio/VpoAudioHost.h"
#include "Configuration/SessionSerializer.h"
#include "OutputRateConverter.h"

#include <algorithm>
#include "Engine/VpoEngineBridge.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace {
using Arguments = std::vector<std::filesystem::path>;
static_assert(std::atomic<bool>::is_always_lock_free, "Signal flag must be lock-free");
std::atomic<bool> interrupted{false};

void stopOnInterrupt(int) {
    interrupted.store(true, std::memory_order_relaxed);
}

// While playing, the terminal delivers single keys without Enter and without echo. The
// previous mode comes back when playback ends, including after an exception.
class RawTerminal {
public:
    RawTerminal() {
        if (!::isatty(STDIN_FILENO) || ::tcgetattr(STDIN_FILENO, &saved_) != 0)
            return;
        termios raw = saved_;
        raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        active_ = ::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
    }
    ~RawTerminal() {
        if (active_)
            ::tcsetattr(STDIN_FILENO, TCSANOW, &saved_);
    }
    RawTerminal(const RawTerminal &) = delete;
    RawTerminal &operator=(const RawTerminal &) = delete;

private:
    termios saved_{};
    bool active_ = false;
};

char terminalKey() {
    pollfd input{STDIN_FILENO, POLLIN, 0};
    char key = 0;
    if (::poll(&input, 1, 0) > 0 && (input.revents & POLLIN))
        return ::read(STDIN_FILENO, &key, 1) == 1 ? key : 0;
    return 0;
}

void help() {
    std::cout << "VibeOrgan VPO (Virtual Pipe Organ)\n"
                 "Usage: VibeOrganVPO [<instrument.organ.json> | <session.vpo.json>]\n"
                 "       VibeOrganVPO --resume [session.vpo.json]\n"
                 "       VibeOrganVPO --export-console FILE | --export-registrations FILE\n"
                 "       VibeOrganVPO --list-audio | --list-midi\n"
                 "       VibeOrganVPO --play <instrument.organ.json> [options]\n"
                 "  --session FILE    Read and autosave the session in this file\n"
                 "  --profile FILE    Load a hardware console profile\n"
                 "  --registrations FILE  Load a registration bank file\n"
                 "  --device ID       PortAudio output device (default: system)\n"
                 "  --driver ID       PortAudio host API (default: system)\n"
                 "  --rate HZ         44100, 48000, 88200, 96000, 176400 or 192000\n"
                 "  --buffer FRAMES   Buffer size (default: 256, automatic: 0)\n"
                 "  --outputs L R     One-based stereo output channels (default: 1 2)\n"
                 "  --gain-db DB      Master volume (default: 0 dB)\n"
                 "  --wet-db DB       Wet/dry (-80 to +24 dB, default: instrument)\n"
                 "  --keep-awake on|off  Prevent sleep and keep the display on while\n"
                 "                    playing, through systemd-logind and the desktop\n"
                 "                    screen saver (default: off)\n"
                 "  --midi ID         MIDI input endpoint (default: all inputs)\n"
                 "  --a4 HZ           Optional reference pitch override (392 to 470 Hz)\n"
                 "  --temperament ID  0 Equal, 1 Quarter-comma meantone, 2 Werckmeister III,\n"
                 "                    3 Vallotti, 4 Pythagorean, 5 Fifth-comma meantone,\n"
                 "                    6 Sixth-comma meantone, 7 Kirnberger III, 8 Kellner,\n"
                 "                    9 Young II, 10 Lehman Bach\n"
                 "Playback: P for panic, Q or Ctrl+C to quit.\n";
}

void describe(const std::filesystem::path &path) {
    const vpo::VpoSession session(path);
    const auto &engine = session.engine();
    const auto &console = session.console().definition();
    std::cout << "Instrument: " << engine.name() << '\n'
              << "Divisions: " << console.manuals.size() << '\n'
              << "Stops: " << console.stops.size() << '\n'
              << "Acoustic zones: " << engine.zoneCount() << '\n'
              << "Sample rate: " << engine.sampleRate() << " Hz\n";
}

struct Overrides {
    std::optional<int> device;
    std::optional<int> driver;
    bool profile = false;
};

Overrides playOptions(const Arguments &args, vpo::VpoSettings &settings) {
    Overrides options;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const auto &option = args[i];
        const auto value = [&] {
            if (++i >= args.size())
                throw std::invalid_argument("Missing value for " + option.string());
            return args[i].u8string();
        };
        const auto integer = [&] {
            const auto text = value();
            std::size_t end;
            const auto result = std::stoi(text, &end);
            if (end != text.size())
                throw std::invalid_argument("Invalid integer for " + option.string());
            return result;
        };
        const auto real = [&] {
            const auto text = value();
            std::size_t end;
            const auto result = std::stod(text, &end);
            if (end != text.size())
                throw std::invalid_argument("Invalid number for " + option.string());
            return result;
        };
        if (option == "--session") {
            (void)value();
        } else if (option == "--profile") {
            settings.profile =
                vpo::SessionSerializer::loadProfile(std::filesystem::u8path(value()));
            options.profile = true;
        } else if (option == "--registrations") {
            settings.registrations =
                vpo::SessionSerializer::loadRegistrations(std::filesystem::u8path(value()));
            settings.console.bankCount = settings.registrations.memory.bankCount();
        } else if (option == "--device")
            options.device = integer();
        else if (option == "--driver")
            options.driver = integer();
        else if (option == "--rate")
            settings.audio.format.sampleRate = integer();
        else if (option == "--buffer") {
            const auto frames = integer();
            if (frames < 0)
                throw std::invalid_argument("Buffer size cannot be negative");
            settings.audio.format.bufferFrames = static_cast<unsigned long>(frames);
        } else if (option == "--outputs") {
            const auto left = integer();
            const auto right = integer();
            if (left < 1 || right < 1)
                throw std::invalid_argument("Output channels are one-based");
            settings.audio.format.left = left - 1;
            settings.audio.format.right = right - 1;
        } else if (option == "--gain-db")
            settings.gainDb = real();
        else if (option == "--wet-db")
            settings.wetDb = real();
        else if (option == "--keep-awake") {
            const auto text = value();
            if (text != "on" && text != "off")
                throw std::invalid_argument("--keep-awake expects on or off");
            settings.keepAwake = text == "on";
        }
        else if (option == "--midi")
            settings.midiInput = value();
        else if (option == "--a4" || option == "--temperament") {
            if (!settings.tuning)
                settings.tuning.emplace();
            if (option == "--a4")
                settings.tuning->a4 = real();
            else
                settings.tuning->temperament = integer();
        } else
            throw std::invalid_argument("Unknown playback option " + option.string());
    }
    return options;
}

vpo::ResolvedAudioSettings chooseAudio(vpo::AudioSettings &settings, const Overrides &overrides,
                                       const vpo::VpoAudioHost &audio) {
    const auto devices = audio.devices();
    if (!overrides.device && !overrides.driver) {
        auto result = vpo::resolveAudioSettings(settings, devices);
        if (result.fallback) {
            std::cerr
                << "Saved audio output unavailable. Using the system default stereo output.\n";
            if (const auto rate = audio.defaultRate(); organ::OutputRateConverter::supported(rate))
                result.format.sampleRate = rate;
        }
        return result;
    }

    vpo::VpoAudioSelection selection{overrides.device.value_or(-1), overrides.driver.value_or(-1)};
    if (selection.device < -1 || selection.driver < -1)
        throw std::invalid_argument("Invalid audio device or driver index");
    settings.device.reset();
    settings.driver.reset();
    if (selection.device >= 0) {
        const auto device = std::find_if(devices.begin(), devices.end(), [&](const auto &item) {
            return item.index == selection.device;
        });
        if (device == devices.end() ||
            (selection.driver >= 0 && device->driver != selection.driver))
            throw std::invalid_argument("Unknown audio output for the selected driver");
        settings.device = device->name;
        settings.driver = device->driverName;
    } else if (selection.driver >= 0) {
        const auto device = std::find_if(devices.begin(), devices.end(), [&](const auto &item) {
            return item.driver == selection.driver;
        });
        if (device == devices.end())
            throw std::invalid_argument("Unknown audio driver");
        settings.driver = device->driverName;
    }
    return {settings.format, selection, false};
}

void play(vpo::VpoSettings settings, const std::filesystem::path &destination,
          const Overrides &overrides = {}) {
    using namespace std::chrono_literals;
    auto midi = vpo::makeSystemMidiBackend();
    // Declare the host after the bridge owner so the stream closes first on any exit.
    std::unique_ptr<vpo::VpoEngineBridge> engine;
    vpo::VpoAudioHost audio;
    const auto resolved = chooseAudio(settings.audio, overrides, audio);
    engine = std::make_unique<vpo::VpoEngineBridge>(*midi, resolved.format);
    auto &bridge = *engine;
    bridge.setGainDb(settings.gainDb);
    if (settings.wetDb)
        bridge.setWetDb(*settings.wetDb);
    auto prepared = bridge.prepare(settings.organ, settings.tuning, settings.acoustics);
    try {
        bridge.install(std::move(prepared), {}, settings.console, false);
    } catch (const std::invalid_argument &error) {
        std::cerr << "Console settings could not be applied: " << error.what()
                  << ". Using default organ controls.\n";
        vpo::ConsoleOptions defaults;
        defaults.bankCount = settings.console.bankCount;
        defaults.pistonCount = settings.console.pistonCount;
        defaults.divisionPistonCount = settings.console.divisionPistonCount;
        defaults.transpose = settings.console.transpose;
        settings.console = std::move(defaults);
        bridge.install(bridge.prepare(settings.organ, settings.tuning, settings.acoustics), {}, settings.console,
                       false);
    }
    bridge.console().restoreRegistration(settings.registrations);
    if (overrides.profile)
        vpo::assignProfileKeyboards(settings, bridge.console().definition());
    vpo::SessionBindings bindings(settings, bridge.console(), bridge.midi(), *midi);
    for (const auto &warning : bindings.warnings())
        std::cerr << warning << '\n';

    vpo::SessionAutosave autosave(destination);
    bool saveFailed = false;
    const auto save = [&] {
        try {
            bindings.capture(settings, bridge.console(), bridge.midi());
            autosave.saveIfChanged(settings);
            saveFailed = false;
        } catch (const std::exception &error) {
            if (!saveFailed)
                std::cerr << "Cannot autosave session: " << error.what() << '\n';
            saveFailed = true;
        }
    };
    std::signal(SIGINT, stopOnInterrupt);
    std::signal(SIGTERM, stopOnInterrupt);
    audio.start(bridge, resolved.selection);
    vpo::SleepInhibitor sleepInhibitor;
    if (settings.keepAwake && !vpo::SleepInhibitor::permitted()) {
        settings.keepAwake = false;
        std::cerr << vpo::SleepInhibitor::deniedMessage << '\n';
    }
    if (settings.keepAwake)
        sleepInhibitor.acquire();
    save();
    std::cout << "Listening for MIDI. P for panic, Q or Ctrl+C to quit.\n" << std::flush;
    auto nextStatus = std::chrono::steady_clock::now();
    auto nextSave = nextStatus + 1s;
    const vpo::ScopedTimerResolution timerResolution;
    const RawTerminal terminal;
    while (!interrupted.load(std::memory_order_relaxed)) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= nextStatus) {
            if (!audio.active())
                throw std::runtime_error("The audio stream stopped");
            nextStatus = now + 100ms;
        }
        const auto key = terminalKey();
        if (key == 'q' || key == 'Q')
            break;
        if (key == 'p' || key == 'P')
            bridge.panic();
        bridge.poll();
        if (now >= nextSave) {
            save();
            nextSave = now + 1s;
        }
        std::this_thread::sleep_for(1ms);
    }
    audio.stop();
    save();
}

std::filesystem::path playSessionPath(const Arguments &args) {
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--session" && i + 1 < args.size())
            return args[i + 1];
        i += args[i] == "--outputs" ? 2 : 1;
    }
    return vpo::SessionSerializer::lastSessionPath();
}

vpo::VpoSettings lastSettings(const std::filesystem::path &path) {
    try {
        if (std::filesystem::exists(path))
            return vpo::SessionSerializer::loadSession(path);
    } catch (const std::exception &error) {
        std::cerr << "Cannot restore preferences: " << error.what() << '\n';
    }
    return {};
}

void resume(const std::filesystem::path &source, const std::filesystem::path &destination,
            bool explicitlyRequested) {
    if (!std::filesystem::exists(source) && !explicitlyRequested) {
        help();
        return;
    }
    vpo::VpoSettings settings;
    try {
        settings = vpo::SessionSerializer::loadSession(source);
    } catch (const std::exception &error) {
        if (explicitlyRequested)
            throw;
        std::cerr << "Cannot restore the last session: " << error.what() << '\n';
        help();
        return;
    }
    if (settings.organ.empty() || !std::filesystem::is_regular_file(settings.organ)) {
        std::cerr << "Saved organ unavailable: " << settings.organ.u8string()
                  << "\nChoose an instrument with --play.\n";
        return;
    }
    play(std::move(settings), destination);
}

bool sessionFile(const std::filesystem::path &path) {
    const auto name = path.filename().u8string();
    return name.size() >= 9 && name.substr(name.size() - 9) == ".vpo.json";
}

int run(const Arguments &args) {
    try {
        if (args.empty() || (args.size() == 1 && args[0] == "--resume")) {
            const auto path = vpo::SessionSerializer::lastSessionPath();
            resume(path, path, false);
        } else if (args.size() == 1 && args[0] == "--help") {
            help();
        } else if (args.size() == 2 && args[0] == "--resume") {
            resume(args[1], args[1], true);
        } else if (args.size() == 1 && sessionFile(args[0])) {
            resume(args[0], vpo::SessionSerializer::lastSessionPath(), true);
        } else if (args.size() == 2 &&
                   (args[0] == "--export-console" || args[0] == "--export-registrations")) {
            const auto settings =
                vpo::SessionSerializer::loadSession(vpo::SessionSerializer::lastSessionPath());
            if (args[0] == "--export-console")
                vpo::SessionSerializer::saveProfile(args[1], settings.profile);
            else
                vpo::SessionSerializer::saveRegistrations(args[1], settings.registrations);
        } else if (args.size() == 1 && args[0] == "--list-audio") {
            const vpo::VpoAudioHost audio;
            for (const auto &device : audio.devices())
                std::cout << device.index << "  " << device.name << "  [driver " << device.driver
                          << "  " << device.driverName << ", " << device.channels << " channels, "
                          << device.defaultRate << " Hz]\n";
        } else if (args.size() == 1 && args[0] == "--list-midi") {
            auto backend = vpo::makeSystemMidiBackend();
            for (const auto &endpoint : backend->endpoints())
                std::cout << "Input  " << endpoint.id << "  " << endpoint.name << '\n';
            for (const auto &endpoint : backend->outputEndpoints())
                std::cout << "Output " << endpoint.id << "  " << endpoint.name << '\n';
        } else if (args.size() >= 2 && args[0] == "--play") {
            const auto destination = playSessionPath(args);
            auto settings = lastSettings(destination);
            const auto organ = std::filesystem::absolute(args[1]).lexically_normal();
            std::error_code error;
            const bool sameOrgan = organ == settings.organ ||
                                   std::filesystem::equivalent(organ, settings.organ, error);
            if (!sameOrgan) {
                settings.mapping = {};
                settings.console = {};
                settings.registrations = {};
                settings.tuning.reset();
                settings.acoustics = {};
            }
            settings.organ = organ;
            auto overrides = playOptions(args, settings);
            overrides.profile |= !sameOrgan && !settings.profile.keyboards.empty();
            play(std::move(settings), destination, overrides);
        } else if (args.size() == 1 && args[0] != "--play") {
            describe(args[0]);
        } else {
            help();
            return 2;
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "VibeOrgan VPO: " << error.what() << '\n';
        return 1;
    }
}
}

int main(int argc, char **argv) {
    return run(Arguments(argv + 1, argv + argc));
}
