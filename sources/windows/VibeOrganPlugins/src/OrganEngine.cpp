// Engine lifetime and validated native-bank loading.
#include "OrganEngineState.h"
#include "OrganSchema.h"
#include "reverb/LegacySpaces.h"

namespace organ {

// Acoustic layout of versions 6 and later. The defaults serve older banks.
struct Engine::Impl::Acoustics {
    double width = 16, depth = 30, height = 12;
    double decayRatio = schema::defaultDecayRatio, coupledLevelDb = schema::defaultCoupledLevelDb;
    double temperature = 20, humidity = 50;
    struct Microphone {
        double x = 0, y = 0, z = 0, azimuth = 0, omni = 1, dipole = 0;
    } microphone[2];
    const reverb::LegacySpace *space = nullptr; // decay of a retired SDN space
};

void Engine::Impl::prepareLate(const Acoustics &a) {
    const auto &room = rooms.front().parameters;
    reverb::LateReverbSettings s;
    s.sampleRate = sr;
    for (int b = 0; b < reverb::bandCount; ++b) {
        s.rt60[b] = a.space ? a.space->rt60[b] : room[RoomParam::RT60Start + b];
        s.bandGains[b] = std::clamp(room[RoomParam::BandGainStart + b], 0., 4.);
    }
    // late_gain was calibrated on a network whose level fell with the room size
    // parameter; it keeps that meaning (docs/REVERB_IMPLEMENTATION.md).
    s.level = 1 / room[RoomParam::Size];
    s.meanFreePath = 2 * a.width * a.depth * a.height /
                     (a.width * a.depth + a.width * a.height + a.depth * a.height);
    s.decayRatio = a.decayRatio;
    s.coupledLevelDb = a.coupledLevelDb;
    s.atmosphere.temperatureCelsius = a.temperature;
    s.atmosphere.relativeHumidityPercent = a.humidity;
    // Coherence of two first-order microphones in a diffuse field: their patterns
    // set it at low frequencies, their spacing d ends it around c / (3.3 d).
    const auto &l = a.microphone[0], &r = a.microphone[1];
    const double turn = (l.azimuth - r.azimuth) * pi / 180;
    const auto power = [](const Acoustics::Microphone &m) {
        return m.omni * m.omni + m.dipole * m.dipole / 3;
    };
    s.coherence = (l.omni * r.omni + l.dipole * r.dipole * std::cos(turn) / 3) /
                  std::sqrt(std::max(1e-12, power(l) * power(r)));
    const double spacing =
        std::sqrt((l.x - r.x) * (l.x - r.x) + (l.y - r.y) * (l.y - r.y) + (l.z - r.z) * (l.z - r.z));
    s.coherenceFrequency = 104 / std::max(spacing, .004);
    // Lateral position of each zone: the time difference of its direct sound
    // between the microphones, relative to the largest one their spacing allows.
    const double largest = std::max(spacing, .05) * sr / reverb::speedOfSound(a.temperature);
    const auto arrival = [](const Room::Path &p) {
        const double gain = double(p.a) + p.b;
        return double(p.delay) + (gain != 0 ? p.b / gain : 0.);
    };
    for (const auto &zone : rooms)
        s.zonePans.push_back(
            std::clamp((arrival(zone.direct[1]) - arrival(zone.direct[0])) / largest, -1., 1.));
    s.width = room[RoomParam::Stereo];
    s.microphoneGain[0] = room[RoomParam::MicLeft];
    s.microphoneGain[1] = room[RoomParam::MicRight];
    late.prepare(s);
    for (int c = 0; c < 2; ++c)
        scatter[c].prepare(c, s.meanFreePath, sr);
    late.setCoupled(authoredNetwork == LateNetwork::Coupled);
}

void Engine::Impl::readAcoustics(Reader &r, bool chests) {
    Acoustics a;
    int space = 0, decay = 1;
    if (chests) {
        authoredNetwork = LateNetwork(r.integer(0, 1));
        for (const auto &b : schema::roomOptional) {
            const double value = r.real(b.lo, b.hi);
            if (b.name == std::string_view("direct_gain")) directGain = value;
            if (b.name == std::string_view("coupled_decay_ratio")) a.decayRatio = value;
            if (b.name == std::string_view("coupled_level_db")) a.coupledLevelDb = value;
            if (b.name == std::string_view("air_temperature")) a.temperature = value;
            if (b.name == std::string_view("air_humidity")) a.humidity = value;
        }
    } else { // trailer of the retired SDN, versions 6 and 7
        r.integer(0, 1);
        space = r.integer(0, reverb::legacySpaceCount - 1);
        decay = r.integer(0, 1);
        r.real(0, sr * .15 + 1);
        directGain = r.real(0, 4);
        for (int i = 0; i < 4; ++i)
            r.real(-1, 6); // all-passes
        a.temperature = r.real(-10, 40);
        a.humidity = r.real(10, 100);
    }
    a.width = r.real(2, 80);
    a.depth = r.real(2, 80);
    a.height = r.real(2, 35);
    for (auto &m : a.microphone) {
        m.x = r.real(0, a.width);
        m.y = r.real(0, a.depth);
        m.z = r.real(0, a.height);
        m.azimuth = r.real(-180, 180);
        m.omni = r.real(0, 1);
        m.dipole = r.real(0, 1);
    }
    const int nz = int(rooms.size());
    r.integer(nz, nz);
    if (chests) {
        for (auto &room : rooms)
            room.readReflections(r, sr);
    } else {
        for (int i = 0; i < 3 * nz; ++i)
            r.real(0, 80); // zone positions
        authoredNetwork = LateNetwork(schema::defaultLateNetwork(a.width, a.depth, a.height));
        if (decay == 0)
            a.space = &reverb::legacySpaces[space];
    }
    prepareLate(a);
}

Engine::Engine(std::unique_ptr<Impl> a) : p(std::move(a)) {}
Engine::~Engine() = default;
Engine::Engine(Engine &&) noexcept = default;
std::unique_ptr<Engine> Engine::load(std::istream &stream) {
    stream.imbue(std::locale::classic());
    Reader r{stream};
    const auto version = r.word();
    // Version 5 starts with the wind-model flag and adds per-pipe character.
    // Version 6 adds the acoustic layout trailer before END.
    // Version 7 adds the jet drive record of each pipe.
    // Version 8 replaces the trailer: late network and images of both ends of each zone.
    const bool chests = version == "ORGAN_NATIVE_8";
    const bool jetDrive = chests || version == "ORGAN_NATIVE_7";
    const bool layout = jetDrive || version == "ORGAN_NATIVE_6";
    const bool character = layout || version == "ORGAN_NATIVE_5";
    // Wind flag 2 (versions 5+) adds the bellows record of each reservoir.
    const int windFlag = version == "ORGAN_NATIVE_4" ? 1 : character ? r.integer(0, 2) : 0;
    const bool windModel = windFlag != 0, bellowsRecords = windFlag == 2;
    const bool spatial = character || windModel || version == "ORGAN_NATIVE_3";
    if (!spatial && version != "ORGAN_NATIVE_2" && version != "ORGAN_NATIVE_1")
        r.fail();
    auto p = std::make_unique<Impl>();
    for (auto &target : p->balanceTarget)
        target.store(1.);
    p->sr = r.integer(48000, 48000);
    // Legacy reference banks at the calibrated rate remain usable. Old
    // host-rate-specific banks must be reloaded from the original JSON.
    const int outputRate = version != "ORGAN_NATIVE_1" ? r.integer(44100, 192000) : 48000;
    if (!p->output.configure(outputRate))
        r.fail();
    int nd = r.integer(1, maxDivisions), nz = r.integer(2, maxZones), ns = r.integer(0, 64), np = r.integer(1, 64);
    if (nz != 2 * nd)
        r.fail();
    p->name = r.name();
    p->master = r.real(0, 16);
    if (spatial)
        p->defaultWidth = p->stereoWidth = r.real(0, 100);
    p->panTable = &PipePanTable::get();
    p->sm = 1 - std::exp(-1 / (.025 * p->sr));
    for (int i = 0; i < nd; ++i) {
        Division d;
        d.name = r.name();
        d.low = r.integer(0, 127);
        d.high = r.integer(d.low, 127);
        p->divs.push_back(d);
    }
    if (windModel) {
        p->reservoirCount = r.integer(0, nd);
        p->dynamicWind = p->reservoirCount > 0;
        p->resetWind();
        if (p->dynamicWind) {
            for (int i = 0; i < nd; ++i) p->reservoirFor[i] = r.integer(0, p->reservoirCount - 1);
            for (int i = 0; i < p->reservoirCount; ++i) {
                auto &w = p->reservoirs[i];
                w.nominalPa = r.real(100, 5000); w.capacity = r.real(.1, 10000);
                w.droop = r.real(0, .15); w.recovery = r.real(.01, 5);
                if (bellowsRecords && (w.physical = r.integer(0, 1) != 0)) {
                    auto &b = w.bellows;
                    b.volumeL = r.real(50, 20000); b.plateAreaM2 = r.real(.1, 10); b.damping = r.real(.02, 1);
                    b.trunkLengthM = r.real(.2, 30); b.trunkDiameterCm = r.real(3, 100); b.chestVolumeL = r.real(10, 5000);
                }
                w.prepare(p->sr);
            }
        }
    }
    for (int i = 0; i < nd; ++i)
        for (int j = 0; j < nd; ++j) {
            p->couplers[i][j] = r.integer(0, 1) != 0;
            if (i == j && !p->couplers[i][j])
                r.fail();
        }
    for (int i = 0; i < nz; ++i) {
        Room a;
        a.read(r, p->sr, nd, np, !chests);
        if (spatial) {
            auto &placement = p->placements[i];
            placement.width = r.real(0, 100);
            placement.layout = static_cast<PipeLayout>(r.integer(0, 5));
            for (double &x : placement.positions)
                x = r.real(-1, 1);
            for (double &x : placement.rankOffsets)
                x = r.real(-1, 1);
        }
        p->rooms.push_back(std::move(a));
    }
    p->updateActivePan();
    p->wet = p->targetWet = p->rooms[0].parameters[RoomParam::Wet];
    p->wetSmooth = 1 - std::exp(-1 / (.035 * p->sr));
    p->updateWetGains();
    p->wetDb = dbFromWet(p->wet);
    for (int s = 0; s < ns; ++s) {
        StopInfo st;
        st.name = r.name();
        st.division = r.integer(0, nd - 1);
        st.enabled = r.integer(0, 1) != 0;
        p->stops.push_back(st);
        for (int n = 0; n < 128; ++n) {
            int count = r.integer(0, 32);
            for (int i = 0; i < count; ++i) {
                if (p->pipes.size() >= 65536)
                    r.fail();
                Pipe v;
                v.stop = s;
                v.note = n;
                v.division = st.division;
                v.read(r, p->sr, nz, spatial, windModel, character, jetDrive);
                if (p->rooms[v.zone].division != st.division)
                    r.fail();
                p->updatePan(v, 0);
                v.rng = uint32_t(12345 + p->pipes.size() * 2654435761u);
                if (!v.rng)
                    v.rng = 1;
                v.seedWander();
                p->byNote[n].push_back(int(p->pipes.size()));
                p->pipes.push_back(std::move(v));
            }
        }
    }
    auto word = r.word();
    if (layout) {
        if (word != "ACOUSTICS")
            r.fail();
        p->readAcoustics(r, chests);
        word = r.word();
    } else {
        p->prepareLate({});
    }
    for (auto &room : p->rooms)
        room.prepare(r);
    if (word != "END")
        r.fail();
    std::string extra;
    if (stream >> extra)
        r.fail();
    // Reserve before publication: updateNote() must not grow the heap.
    p->active.reserve(p->pipes.size());
    std::array<int, 12> groupSizes{};
    for (const auto &pipe : p->pipes)
        ++groupSizes[pipe.note % 12];
    for (int k = 0; k < 12; ++k)
        p->pitchGroups[k].reserve(k == 0 ? p->pipes.size() : groupSizes[k]);
    for (int c = 0; c < 16; ++c)
        p->routes[c] = c < nd ? c : -1;
    return std::unique_ptr<Engine>(new Engine(std::move(p)));
}

} // namespace organ
