// Engine lifetime and validated native-bank loading.
#include "OrganEngineState.h"

namespace organ {

Engine::Engine(std::unique_ptr<Impl> a) : p(std::move(a)) {}
Engine::~Engine() = default;
Engine::Engine(Engine &&) noexcept = default;
std::unique_ptr<Engine> Engine::load(std::istream &stream) {
    stream.imbue(std::locale::classic());
    Reader r{stream};
    const auto version = r.word();
    // Version 5 starts with the wind-model flag and adds per-pipe character.
    const bool character = version == "ORGAN_NATIVE_5";
    const bool windModel = version == "ORGAN_NATIVE_4" || (character && r.integer(0, 1) != 0);
    const bool spatial = character || windModel || version == "ORGAN_NATIVE_3";
    if (!spatial && version != "ORGAN_NATIVE_2" && version != "ORGAN_NATIVE_1")
        r.fail();
    auto p = std::make_unique<Impl>();
    p->sr = r.integer(48000, 48000);
    // Legacy reference banks at the calibrated rate remain usable. Old
    // host-rate-specific banks must be reloaded from the original JSON.
    const int outputRate = version != "ORGAN_NATIVE_1" ? r.integer(44100, 192000) : 48000;
    if (!p->output.configure(outputRate))
        r.fail();
    int nd = r.integer(1, 4), nz = r.integer(2, 8), ns = r.integer(0, 64), np = r.integer(1, 64);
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
    p->wetDb =
        p->rooms[0].parameters[RoomParam::Wet] <= 0
            ? -80
            : bound(20 * std::log10(std::tan(p->rooms[0].parameters[RoomParam::Wet] * pi / 2)), -80,
                    24);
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
                v.read(r, p->sr, nz, spatial, windModel, character);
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
    if (r.word() != "END")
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
