#pragma once
#include "OrganEngine.h"
#include <array>
#include <atomic>
#include <memory>
namespace organ {
// UI writes desired values; only the audio thread mutates a live engine.
// A console instance belongs to a single instrument, never reused on load.
class ConsoleControls {
public:
    const std::string instrument;
    const int rate;
    const std::vector<Division> divisions;
    const std::vector<StopInfo> stops;
    std::vector<std::string> zoneNames;
    std::array<std::atomic<double>, maxZones> zoneWidth{};
    std::array<std::atomic<int>, maxZones> zoneLayout{};
    std::array<std::atomic<int>, maxStops> enabled{};
    std::array<std::atomic<int>, 16> routes{};
    std::array<std::array<std::atomic<int>, maxDivisions>, maxDivisions> couplers{};
    std::array<std::atomic<double>, maxDivisions> tremRate{}, tremDepth{};
    std::atomic<int> key{-1};
    // division*128+note, or -1
    std::atomic<bool> panic{false};
    std::array<std::array<std::atomic<std::uint64_t>, 2>, maxDivisions> held{};
    std::atomic<unsigned> keyRevision{0};
    bool isHeld(int d, int n) const noexcept {
        return d >= 0 && d < maxDivisions && n >= 0 && n < 128 &&
               ((held[d][n / 64].load() >> (n % 64)) & 1u);
    }
    // Called only by the engine owner, never by the GUI.
    void publishKeys(const Engine &e) noexcept {
        auto masks = e.heldKeys();
        bool changed = false;
        for (int d = 0; d < maxDivisions; ++d)
            for (int w = 0; w < 2; ++w) {
                if (held[d][w].load() != masks[d][w]) {
                    held[d][w].store(masks[d][w]);
                    changed = true;
                }
            }
        if (changed)
            keyRevision.fetch_add(1);
    }
    explicit ConsoleControls(const Engine &e)
        : instrument(e.name()), rate(e.sampleRate()), divisions(e.divisions()), stops(e.stops()) {
        for (int z = 0; z < e.zoneCount(); ++z) {
            zoneNames.push_back(e.zoneName(z));
            zoneWidth[z] = e.zoneStereoWidth(z);
            zoneLayout[z] = int(e.zonePipeLayout(z));
        }
        for (size_t s = 0; s < enabled.size(); ++s)
            enabled[s] = s < stops.size() && stops[s].enabled;
        for (int c = 0; c < 16; ++c)
            routes[c] = e.route(c);
        for (auto &d : held)
            for (auto &w : d)
                w.store(0);
        for (int d = 0; d < maxDivisions; ++d) {
            tremRate[d] = e.tremRate(d);
            tremDepth[d] = e.tremDepth(d);
            for (int s = 0; s < maxDivisions; ++s)
                couplers[d][s] = e.coupled(d, s);
        }
    }
    void release() noexcept {
        key.store(-1);
    }
    void requestPanic() noexcept {
        release();
        panic.store(true);
    }
    void apply(Engine &e, int &appliedKey) noexcept {
        if (panic.exchange(false)) {
            e.reset();
            appliedKey = -1;
        }
        for (size_t s = 0; s < stops.size(); ++s) {
            bool v = enabled[s].load() != 0;
            if (e.stops()[s].enabled != v)
                e.setStop(int(s), v);
        }
        for (int c = 0; c < 16; ++c) {
            int v = routes[c].load();
            if (e.route(c) != v)
                e.setRoute(c, v);
        }
        for (int d = 0; d < int(divisions.size()); ++d) {
            for (int s = 0; s < int(divisions.size()); ++s) {
                bool v = couplers[d][s].load() != 0;
                if (e.coupled(d, s) != v)
                    e.setCoupler(d, s, v);
            }
            double r = tremRate[d].load(), a = tremDepth[d].load();
            if (e.tremRate(d) != r || e.tremDepth(d) != a)
                e.setTremulant(d, r, a);
        }
        for (int z = 0; z < int(zoneNames.size()); ++z)
            e.setZoneStereo(z, zoneWidth[z].load(), static_cast<PipeLayout>(zoneLayout[z].load()));
        int next = key.load();
        if (next != appliedKey) {
            if (appliedKey >= 0)
                e.noteOffDivision(appliedKey / 128, appliedKey % 128);
            if (next >= 0)
                e.noteOnDivision(next / 128, next % 128);
            appliedKey = next;
        }
    }
};
}
