// Engine lifetime and validated native-bank loading.
#include "OrganEngineState.h"
#include "OrganSchema.h"

namespace organ {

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
    const bool jetDrive = version == "ORGAN_NATIVE_7";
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
                for (auto &group : p->pitchReservoirs) group[i] = w;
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
        a.read(r, p->sr, nd, np, i == 0);
        if (spatial) {
            auto &placement = p->placements[i];
            placement.width = r.real(0, 100);
            placement.layout = static_cast<PipeLayout>(r.integer(0, 5));
            for (double &x : placement.positions)
                x = r.real(-1, 1);
            for (double &x : placement.rankOffsets)
                x = r.real(-1, 1);
        }
        r.allocate(a.hist.size() * sizeof(double));
        a.rightHist.resize(a.hist.size());
        p->rooms.push_back(std::move(a));
    }
    p->updateActivePan();
    p->wetDb = dbFromWet(p->rooms[0].parameters[RoomParam::Wet]);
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
        auto &a = p->acoustic;
        a.present = true;
        a.model = r.integer(0, 1);
        a.space = r.integer(0, sdn::sdnPresetCount - 1);
        a.decay = r.integer(0, 1);
        a.extraPredelay = r.real(0, p->sr * .15 + 1);
        double *options[] = {&a.directGain,  &a.lineAllpass, &a.outputStages, &a.outputGain,
                             &a.outputScale, &a.temperature, &a.humidity};
        int option = 0;
        for (const auto &b : schema::roomOptional)
            *options[option++] = r.real(b.lo, b.hi);
        a.size = {r.real(2, 80), r.real(2, 80), r.real(2, 35)};
        for (int ear = 0; ear < 2; ++ear) {
            a.microphone[ear] = {r.real(0, a.size.x), r.real(0, a.size.y), r.real(0, a.size.z)};
            a.pattern[ear].azimuthDegrees = r.real(-180, 180);
            a.pattern[ear].omni = r.real(0, 1);
            a.pattern[ear].dipole = r.real(0, 1);
        }
        if (r.integer(nz, nz) != nz)
            r.fail();
        for (int z = 0; z < nz; ++z)
            a.zones.push_back({r.real(0, a.size.x), r.real(0, a.size.y), r.real(0, a.size.z)});
        for (auto &room : p->rooms)
            room.sdnPredelay = Room::preparePath(std::max(1., a.extraPredelay));
        a.model = 1; // the retired FDN value of older banks selects the SDN too
        p->requestedLate.store(1);
        word = r.word();
    }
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
    std::unique_ptr<Engine> engine(new Engine(std::move(p)));
    // The SDN is the late engine of every instrument; it is built before
    // publication. A bank without the version 6 trailer uses the preset's own
    // geometry with the room's RT60 bands.
    engine->p->acoustic.model = 1;
    engine->p->requestedLate.store(1);
    {
        std::string error;
        if (!engine->prepareLateReverb(&error))
            throw std::runtime_error("Architectural SDN: " + error);
        engine->p->sdnInputMix = 1.;
        engine->p->secondOrder = 0.;
    }
    return engine;
}

} // namespace organ
