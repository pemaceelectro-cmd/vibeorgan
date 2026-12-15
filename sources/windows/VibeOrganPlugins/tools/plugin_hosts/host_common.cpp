#include "host_common.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>

namespace hosttest {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kStateMagic = 0x564f3033; // VibeOrgan SerializeState marker (nine parameters)

struct Stereo {
    std::vector<float> l, r;
    size_t size() const {
        return l.size();
    }
};

struct TimedNote {
    int64_t frame;
    int key;
    bool on;
};

std::vector<uint8_t> readFile(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

template <class T> void put(std::vector<uint8_t> &b, T v) {
    const auto *p = reinterpret_cast<const uint8_t *>(&v);
    b.insert(b.end(), p, p + sizeof(T));
}

// Same layout as VibeOrgan::SerializeState: bank, stop flags, routes, couplers and
// tremulants per division, zone stereo, then the nine plug-in parameters.
std::vector<uint8_t> makeState(std::vector<uint8_t> bank, bool bypassSuffix, std::string &info,
                               bool &usesSdn) {
    std::string text(bank.begin(), bank.end());
    for (size_t at; (at = text.find("\r\n")) != std::string::npos;)
        text.erase(at, 1);
    std::istringstream head(text.substr(0, text.find('\n')));
    std::string version;
    int sampleRate = 0, outputRate = 0, divisions = 0, zones = 0, stops = 0;
    head >> version;
    if (version == "ORGAN_NATIVE_5" || version == "ORGAN_NATIVE_6" || version == "ORGAN_NATIVE_7") {
        int windModel = 0; // Versions 5 to 7 write the wind-model flag after the version word.
        head >> windModel;
    }
    head >> sampleRate >> outputRate >> divisions >> zones >> stops;
    info = version + " stops=" + std::to_string(stops) + " divisions=" + std::to_string(divisions) +
           " zones=" + std::to_string(zones);
    usesSdn = text.rfind("\nACOUSTICS 1 ") != std::string::npos;
    info += usesSdn ? " late=SDN" : " late=FDN";
    std::vector<uint8_t> b;
    put<int32_t>(b, kStateMagic);
    put<int32_t>(b, int32_t(text.size()));
    b.insert(b.end(), text.begin(), text.end());
    for (int s = 0; s < stops; ++s)
        put<int32_t>(b, 1);
    for (int c = 0; c < 16; ++c)
        put<int32_t>(b, c < divisions ? c : -1);
    for (int d = 0; d < divisions; ++d) {
        for (int e = 0; e < divisions; ++e)
            put<int32_t>(b, d == e ? 1 : 0); // the plug-in stores each division as self-coupled
        put<double>(b, 5.0);
        put<double>(b, 0.0);
    }
    for (int z = 0; z < zones; ++z) {
        put<double>(b, 50.0);
        put<int32_t>(b, 0);
    }
    // Wet, Gain, A4, Temperament, Width, authored late engine, direct, early and late levels.
    for (double v : {-6.0, 0.0, 440.0, 0.0, 50.0, usesSdn ? 1.0 : 0.0, 0.0, 0.0, 0.0})
        put<double>(b, v);
    if (bypassSuffix)
        put<int32_t>(b, 0);
    return b;
}

Stereo render(PluginHost &host, double rate, int block, double seconds,
              std::vector<TimedNote> notes) {
    std::sort(notes.begin(), notes.end(),
              [](const TimedNote &a, const TimedNote &b) { return a.frame < b.frame; });
    const auto total = int64_t(std::llround(seconds * rate));
    Stereo out{std::vector<float>(size_t(total)), std::vector<float>(size_t(total))};
    std::vector<float> l(block), r(block);
    size_t next = 0;
    for (int64_t pos = 0; pos < total; pos += block) {
        const int n = int(std::min<int64_t>(block, total - pos));
        std::vector<NoteEvent> events;
        while (next < notes.size() && notes[next].frame < pos + n) {
            const auto &t = notes[next++];
            events.push_back({int(std::max<int64_t>(0, t.frame - pos)), t.key, t.on, 0});
        }
        std::fill(l.begin(), l.end(), 0.f);
        std::fill(r.begin(), r.end(), 0.f);
        host.process(events, l.data(), r.data(), n);
        std::copy_n(l.begin(), n, out.l.begin() + pos);
        std::copy_n(r.begin(), n, out.r.begin() + pos);
    }
    return out;
}

std::vector<TimedNote> chord(double rate, double on, double off, std::initializer_list<int> keys) {
    std::vector<TimedNote> v;
    for (int k : keys) {
        v.push_back({int64_t(on * rate), k, true});
        v.push_back({int64_t(off * rate), k, false});
    }
    return v;
}

double db(double x) {
    return x > 0 ? 20 * std::log10(x) : -200.;
}

double peak(const Stereo &s, size_t a = 0, size_t b = SIZE_MAX) {
    b = std::min(b, s.size());
    double p = 0;
    for (size_t i = a; i < b; ++i)
        p = std::max({p, double(std::fabs(s.l[i])), double(std::fabs(s.r[i]))});
    return p;
}

double rms(const Stereo &s, size_t a, size_t b) {
    b = std::min(b, s.size());
    double e = 0;
    for (size_t i = a; i < b; ++i)
        e += double(s.l[i]) * s.l[i] + double(s.r[i]) * s.r[i];
    return b > a ? std::sqrt(e / (2. * double(b - a))) : 0.;
}

bool finite(const Stereo &s) {
    for (size_t i = 0; i < s.size(); ++i)
        if (!std::isfinite(s.l[i]) || !std::isfinite(s.r[i]))
            return false;
    return true;
}

double maxDiff(const Stereo &a, const Stereo &b) {
    const size_t n = std::min(a.size(), b.size());
    double d = 0;
    for (size_t i = 0; i < n; ++i)
        d = std::max({d, double(std::fabs(a.l[i] - b.l[i])), double(std::fabs(a.r[i] - b.r[i]))});
    return d;
}

// Pitch-class energy from Goertzel filters on every equal-tempered note C2..C7.
std::string topPitchClasses(const Stereo &s, double rate, double from, double to, int count) {
    const size_t a = size_t(from * rate), b = std::min(s.size(), size_t(to * rate));
    std::vector<double> classes(12, 0.);
    for (int note = 36; note <= 96; ++note) {
        const double f = 440. * std::pow(2., (note - 69) / 12.);
        const double c = 2 * std::cos(2 * kPi * f / rate);
        double s1 = 0, s2 = 0;
        for (size_t i = a; i < b; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2 * kPi * double(i - a) / double(b - a));
            const double s0 = w * 0.5 * (s.l[i] + s.r[i]) + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        classes[note % 12] += s1 * s1 + s2 * s2 - c * s1 * s2;
    }
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    std::vector<int> order(12);
    for (int i = 0; i < 12; ++i)
        order[i] = i;
    std::sort(order.begin(), order.end(), [&](int x, int y) { return classes[x] > classes[y]; });
    std::string out;
    for (int i = 0; i < count; ++i)
        out += std::string(i ? " " : "") + names[order[i]];
    return out;
}

bool writeWav(const std::string &path, const Stereo &s, int rate) {
    std::ofstream f(path, std::ios::binary);
    if (!f)
        return false;
    const uint32_t data = uint32_t(s.size() * 2 * sizeof(float));
    auto w32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
    auto w16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
    f.write("RIFF", 4);
    w32(36 + data);
    f.write("WAVEfmt ", 8);
    w32(16);
    w16(3); // IEEE float
    w16(2);
    w32(uint32_t(rate));
    w32(uint32_t(rate) * 8);
    w16(8);
    w16(32);
    f.write("data", 4);
    w32(data);
    for (size_t i = 0; i < s.size(); ++i) {
        f.write(reinterpret_cast<const char *>(&s.l[i]), 4);
        f.write(reinterpret_cast<const char *>(&s.r[i]), 4);
    }
    return bool(f);
}

struct Report {
    int failures = 0;
    void line(const char *status, const std::string &name, const std::string &detail) {
        std::printf("[%-4s] %-34s %s\n", status, name.c_str(), detail.c_str());
        std::fflush(stdout);
        if (std::strcmp(status, "FAIL") == 0)
            ++failures;
    }
    void check(bool ok, const std::string &name, const std::string &detail) {
        line(ok ? "PASS" : "FAIL", name, detail);
    }
};

std::string fmt(const char *f, double a, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

} // namespace

int runTests(const HostOptions &o, const HostFactory &make) {
    Report rep;
    std::printf("== %s host: %s\n", o.format.c_str(), o.pluginPath.c_str());
    std::string bankInfo;
    const auto bank = readFile(o.bankPath);
    if (bank.empty()) {
        rep.line("FAIL", "read bank", o.bankPath);
        return 1;
    }
    bool usesSdn = false;
    const auto blob = makeState(bank, o.stateHasBypassSuffix, bankInfo, usesSdn);
    std::printf("   bank: %s (%zu bytes), state blob %zu bytes\n", bankInfo.c_str(), bank.size(),
                blob.size());
    auto fresh = [&](const char *what) -> std::unique_ptr<PluginHost> {
        std::string error;
        auto h = make(o.pluginPath, error);
        if (!h)
            rep.line("FAIL", what, "instantiate: " + error);
        return h;
    };
    const double sr = 48000;
    // Keep the 60 dB decay check and give long architectural spaces time to release.
    const double chordSeconds = usesSdn ? 20.0 : 8.0;
    const auto cMajor = chord(sr, 0.1, 2.1, {48, 52, 55, 60});

    // 1. Instantiation and default state.
    auto a = fresh("instantiate");
    if (!a)
        return 1;
    rep.line("PASS", "instantiate", a->describe());
    std::vector<uint8_t> defaults;
    const bool savedDefaults = a->saveState(defaults);
    rep.check(savedDefaults && !defaults.empty(), "default state save",
              std::to_string(defaults.size()) + " bytes");

    // 2. Without a bank the instrument is silent by design.
    {
        rep.check(a->start(sr, 512), "activate 48 kHz / 512", "");
        const auto s = render(*a, sr, 512, 1.0, chord(sr, 0.05, 0.9, {60, 64, 67}));
        rep.check(db(peak(s)) < -120, "silent without bank", fmt("peak %.1f dBFS", db(peak(s))));
        a->stop();
    }

    // 3. Restore the bank while inactive, then read it back.
    std::vector<uint8_t> saved;
    {
        rep.check(a->loadState(blob), "load bank state (inactive)", "");
        const bool ok = a->saveState(saved);
        rep.check(ok && saved.size() == blob.size(), "state round trip size",
                  std::to_string(saved.size()) + " vs " + std::to_string(blob.size()) + " bytes");
        std::string where = "identical";
        if (saved != blob) {
            size_t first = 0, count = 0;
            for (size_t i = 0; i < std::min(saved.size(), blob.size()); ++i)
                if (saved[i] != blob[i]) {
                    first = count ? first : i;
                    ++count;
                }
            where = "differ: " + std::to_string(count) + " byte(s), first at offset " +
                    std::to_string(first) + " of " + std::to_string(blob.size()) + " (" +
                    std::to_string(blob.size() - first) + " from end)";
            const auto file = o.outputDir + "/" + o.format + "_state_saved.bin";
            std::ofstream(file, std::ios::binary)
                .write(reinterpret_cast<const char *>(saved.data()), std::streamsize(saved.size()));
        }
        rep.check(saved == blob, "state round trip bytes", where);
    }

    // 4. Reference render: C major chord held 2 s, released, 8 s total.
    Stereo ref;
    {
        rep.check(a->start(sr, 512), "activate with bank", "");
        ref = render(*a, sr, 512, chordSeconds, cMajor);
        a->stop();
        const double p = db(peak(ref));
        const double sustain = db(rms(ref, size_t(1.0 * sr), size_t(2.0 * sr)));
        const double tail = db(rms(ref, size_t((chordSeconds - .5) * sr), size_t(chordSeconds * sr)));
        rep.check(finite(ref), "chord output finite", "");
        rep.check(p > -40 && p <= 0, "chord level",
                  fmt("peak %.2f dBFS, sustain RMS %.1f dB", p, sustain));
        rep.check(sustain - tail >= 60, "release decays",
                  fmt("tail RMS %.1f dB (%.1f dB below sustain)", tail, sustain - tail));
        const auto pcs = topPitchClasses(ref, sr, 1.0, 2.0, 3);
        const bool hasCEG = pcs.find('C') != std::string::npos &&
                            pcs.find('E') != std::string::npos &&
                            pcs.find('G') != std::string::npos;
        rep.check(hasCEG, "chord pitch classes", "top: " + pcs);
        const auto file = o.outputDir + "/" + o.format + "_chord_48k.wav";
        rep.line(writeWav(file, ref, int(sr)) ? "INFO" : "FAIL", "wrote", file);
    }

    // 5. Host block size must not change the audio (events stay sample accurate).
    for (int block : {64, 1000}) {
        auto h = fresh("block size");
        if (!h)
            continue;
        h->loadState(blob);
        h->start(sr, block);
        const auto s = render(*h, sr, block, chordSeconds, cMajor);
        h->stop();
        const double d = db(maxDiff(ref, s));
        rep.check(d < -90, "block " + std::to_string(block) + " vs 512",
                  fmt("max difference %.1f dBFS", d));
    }

    // 6. A second instance restored from the saved state renders the same audio.
    {
        auto h = fresh("second instance");
        if (h) {
            rep.check(h->loadState(saved), "load saved state (new instance)", "");
            h->start(sr, 512);
            const auto s = render(*h, sr, 512, chordSeconds, cMajor);
            h->stop();
            const double d = db(maxDiff(ref, s));
            rep.check(d < -90, "instance determinism", fmt("max difference %.1f dBFS", d));
        }
    }

    // 7. State restored while processing (how some hosts open sessions).
    std::unique_ptr<PluginHost> live = fresh("load while active");
    if (live) {
        live->start(sr, 512);
        render(*live, sr, 512, 0.2, {});
        rep.check(live->loadState(blob), "load bank state (active)", "");
        const auto s = render(*live, sr, 512, 2.0, chord(sr, 0.1, 1.5, {48, 52, 55, 60}));
        rep.check(db(peak(s)) > -40, "sound after active load", fmt("peak %.2f dBFS", db(peak(s))));

        // 8. A truncated state is rejected and the loaded organ keeps playing.
        std::vector<uint8_t> cut(blob.begin(), blob.begin() + long(blob.size() / 2));
        rep.check(!live->loadState(cut), "truncated state rejected", "");
        const auto after = render(*live, sr, 512, 2.0, chord(sr, 0.1, 1.5, {60, 64, 67}));
        rep.check(db(peak(after)) > -40, "organ kept after bad state",
                  fmt("peak %.2f dBFS", db(peak(after))));

        // 9. Dense cluster: 61 keys at once must stay finite.
        std::vector<TimedNote> cluster;
        for (int k = 36; k <= 96; ++k) {
            cluster.push_back({int64_t(0.05 * sr), k, true});
            cluster.push_back({int64_t(1.5 * sr), k, false});
        }
        const auto dense = render(*live, sr, 512, 2.0, cluster);
        rep.check(finite(dense), "61-key cluster finite", fmt("peak %.2f dBFS", db(peak(dense))));

        // 10. Deactivate with a note held; nothing may keep sounding after reactivation.
        render(*live, sr, 512, 0.5, {{0, 60, true}});
        live->stop();
        live->start(sr, 512);
        const auto restart = render(*live, sr, 512, 6.0, {});
        const double end = db(rms(restart, size_t(5.5 * sr), size_t(6.0 * sr)));
        rep.check(end < -80, "no stuck note after restart", fmt("last 0.5 s RMS %.1f dB", end));
        live->stop();
    }

    // 11. Other sample rates: A4 must still read as A.
    for (double rate : {44100., 96000.}) {
        auto h = fresh("sample rate");
        if (!h)
            continue;
        h->loadState(blob);
        h->start(rate, 512);
        const auto s = render(*h, rate, 512, 2.0, chord(rate, 0.05, 1.8, {69}));
        h->stop();
        const auto pcs = topPitchClasses(s, rate, 0.5, 1.5, 2);
        const std::string name = "A4 at " + std::to_string(int(rate)) + " Hz";
        rep.check(finite(s) && db(peak(s)) > -50 && pcs.rfind("A", 0) == 0 && pcs[1] == ' ', name,
                  fmt("peak %.2f dBFS", db(peak(s))) + ", top: " + pcs);
    }

    std::printf("== %s: %d failure(s)\n\n", o.format.c_str(), rep.failures);
    return rep.failures ? 1 : 0;
}

int mainWith(int argc, char **argv, const char *format, bool bypassSuffix,
             const HostFactory &make) {
    if (argc != 4) {
        std::fprintf(stderr,
                     "usage: %s <plugin> <compiled.bank> <output dir>\n"
                     "       %s <plugin> --dump-state <file>   (write the default state)\n",
                     argv[0], argv[0]);
        return 2;
    }
    if (std::strcmp(argv[2], "--load-state") == 0) {
        std::string error;
        auto h = make(argv[1], error);
        if (!h)
            return std::fprintf(stderr, "cannot instantiate: %s\n", error.c_str()), 1;
        const bool ok = h->loadState(readFile(argv[3]));
        std::printf("load %s\n%s", ok ? "accepted" : "rejected", h->parameters().c_str());
        return ok ? 0 : 1;
    }
    if (std::strcmp(argv[2], "--dump-state") == 0) {
        std::string error;
        auto h = make(argv[1], error);
        std::vector<uint8_t> state;
        if (!h || !h->saveState(state)) {
            std::fprintf(stderr, "cannot save state: %s\n", error.c_str());
            return 1;
        }
        std::ofstream(argv[3], std::ios::binary)
            .write(reinterpret_cast<const char *>(state.data()), std::streamsize(state.size()));
        std::printf("%s: %zu bytes\n", h->describe().c_str(), state.size());
        std::printf("%s", h->parameters().c_str());
        return 0;
    }
    HostOptions o{format, argv[1], argv[2], argv[3], bypassSuffix};
    return runTests(o, make);
}

} // namespace hosttest
