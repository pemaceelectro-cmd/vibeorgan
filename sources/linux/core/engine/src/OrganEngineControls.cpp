// Registration, MIDI ownership, tuning, and acoustic controls.
#include "OrganEngineState.h"

namespace organ {

void Engine::Impl::configureAlignment() noexcept {
    for (int k = 0; k < 12; ++k) {
        auto &a = alignments[k];
        a.clear();
        const int fir = pitchEnabled ? int(std::lround((PitchResampler::taps / 2.) / pitchBuses[k].speed())) : 0;
        a.delay = std::clamp(alignment - fir, 0, alignment);
    }
}

void Engine::Impl::updateLoad(const Pipe &pipe, bool on) noexcept {
    if (!dynamicWind) return;
    const int reservoir = reservoirFor[pipe.division];
    flowLoad[reservoir] = std::max(0., flowLoad[reservoir] + (on ? pipe.aperture : -pipe.aperture));
    reservoirs[reservoir].load = flowLoad[reservoir];
    for (auto &group : pitchReservoirs) group[reservoir].load = flowLoad[reservoir];
}

void Engine::Impl::resetWind() noexcept {
    flowLoad.fill(0.);
    for (auto &w : reservoirs) w.reset();
    for (auto &group : pitchReservoirs) for (auto &w : group) w.reset();
}

void Engine::Impl::updatePan(Pipe &pipe, int frames) const noexcept {
    const auto &placement = placements[pipe.zone];
    if (pipe.panLayout != placement.layout) {
        const auto &compass = divs[pipe.division];
        pipe.panLayout = placement.layout;
        pipe.layoutAngle = placement.angle(pipe.note, compass.low, compass.high, pipe.rank);
    }
    pipe.setPan(pipe.layoutAngle * placement.width * stereoWidth / 10000, *panTable, frames);
}

void Engine::Impl::updateActivePan(int zone) noexcept {
    spatial = stereoWidth != 0 && std::any_of(placements.begin(), placements.end(),
        [](const auto &placement) {
            return placement.width != 0 && placement.layout != PipeLayout::Centered;
        });
    for (int id : active) {
        auto &pipe = pipes[id];
        if (zone >= 0 && pipe.zone != zone)
            continue;
        const double speed = pitchEnabled
                                 ? pitchBuses[temperament == 0 ? 0 : pipe.note % 12].speed()
                                 : 1.;
        updatePan(pipe, int(.025 * sr * speed));
    }
}

void Engine::Impl::updateNote(int n) noexcept {
    bool sounding[maxDivisions]{};
    // Refresh only the affected pitch; GUI snapshots no longer scan all MIDI channels every block.
    for (int d = 0; d < int(divs.size()); ++d) {
        bool down = directHeld[d][n] != 0;
        for (int c = 0; c < 16 && !down; ++c)
            down = routes[c] == d && held[c][n] != 0;
        const auto bit = std::uint64_t(1) << (n % 64);
        auto &word = keyMasks[d][n / 64];
        if (down && n >= divs[d].low && n <= divs[d].high)
            word |= bit;
        else
            word &= ~bit;
    }
    for (int c = 0; c < 16; ++c) {
        int d = routes[c];
        if (!held[c][n] || d < 0 || n < divs[d].low || n > divs[d].high)
            continue;
        for (int s = 0; s < int(divs.size()); ++s)
            if (couplers[d][s] && n >= divs[s].low && n <= divs[s].high)
                sounding[s] = true;
    }
    for (int d = 0; d < int(divs.size()) && d < maxDivisions; ++d) {
        if (!directHeld[d][n] || n < divs[d].low || n > divs[d].high)
            continue;
        for (int s = 0; s < int(divs.size()); ++s)
            if (couplers[d][s] && n >= divs[s].low && n <= divs[s].high)
                sounding[s] = true;
    }
    for (int id : byNote[n]) {
        auto &v = pipes[id];
        bool want = stops[v.stop].enabled && sounding[v.division];
        if (want && !v.gate) {
            if (!v.listed || !v.tail)
                v.reset();
            v.gate = true;
            updateLoad(v, true);
            v.tail = 0;
            if (!v.listed) {
                updatePan(v, 0);
                v.listed = true;
                active.push_back(id);
            }
        } else if (!want && v.gate) {
            updateLoad(v, false);
            v.beginRelease();
        }
    }
}

void Engine::Impl::updateAll() noexcept {
    for (int n = 0; n < 128; ++n)
        updateNote(n);
}

int Engine::sampleRate() const noexcept {
    return p->output.rate();
}
int Engine::outputLatency() const noexcept {
    if (p->fixedLatency) return fixedOutputLatency(p->output.rate());
    double delay = 0.;
    if (p->pitchEnabled)
        for (int k = 0; k < (p->temperament == 0 ? 1 : 12); ++k)
            delay = std::max(delay, (PitchResampler::taps / 2.) / p->pitchBuses[k].speed());
    return p->output.latency() + int(std::lround(delay * p->output.rate() / p->sr));
}
int Engine::fixedOutputLatency(int rate) noexcept {
    if (!OutputRateConverter::supported(rate)) return 0;
    const int internal = Impl::alignment + (rate == 48000 ? 0 : OutputRateConverter::sourceDelay);
    return (internal * rate + 24000) / 48000;
}
void Engine::enableFixedLatency(bool enabled) noexcept {
    p->fixedLatency = enabled;
    p->configureAlignment();
}
void Engine::prepareWorkers(int total) {
    total = std::clamp(total, 1, Impl::maxWorkers);
    p->workers = total > 1 ? std::make_unique<RenderWorkers>(total) : nullptr;
}
int Engine::workerCount() const noexcept { return p->workers ? p->workers->size() : 1; }
void Engine::setSafetyClip(bool enabled) noexcept { p->safetyClip = enabled; }
void Engine::setReverbBypass(bool enabled) noexcept {
    if (p->reverbBypass == enabled) return;
    p->reverbBypass = enabled;
    const double requested = std::isfinite(p->lastWet) ? p->lastWet : p->wetDb;
    p->lastWet = std::numeric_limits<double>::quiet_NaN();
    setWetDb(requested);
}
// The SDN fits its absorption to the room's eight RT60 bands and applies the
// room's eight band gains at its output, as the FDN does per band. A version 6
// bank adds the document's all-pass, air and placement options.
sdn::SdnSettings Engine::Impl::sdnSettings(sdn::SdnPreset preset) const {
    const auto &room = rooms.front().parameters;
    auto settings = sdn::sdnPresetSettings(preset, sr);
    for (int band = 0; band < sdn::sdnBandCount; ++band) {
        settings.decayFit.rt60[band] = room[RoomParam::RT60Start + band];
        settings.outputBandGains[band] = std::clamp(room[RoomParam::BandGainStart + band], 0., 4.);
    }
    if (!acoustic.present)
        return settings;
    const auto &a = acoustic;
    if (a.lineAllpass >= 0) {
        settings.diffusion.enabled = a.lineAllpass > 0;
        if (a.lineAllpass > 0)
            settings.diffusion.allpassGain = a.lineAllpass;
    }
    auto &diffusers = settings.outputDiffusion;
    if (a.outputStages >= 0)
        diffusers.stages = int(a.outputStages);
    if (a.outputGain >= 0)
        diffusers.gain = a.outputGain;
    if (a.outputScale >= 0)
        diffusers.delayScale = std::max(.25, a.outputScale);
    diffusers.enabled = diffusers.stages > 0 && diffusers.gain > 0;
    settings.atmosphere.temperatureCelsius = a.temperature;
    settings.atmosphere.relativeHumidityPercent = a.humidity;
    if (a.decay == 0) {
        // The space's own decay (Eyring with this air) and the calibrated level
        // of its character relative to the Neutral variant of its family, so
        // that the late level stays matched to the shared FDN on average.
        const auto volumes = sdn::sdnPresetVolumeRt60(preset, settings.atmosphere);
        settings.decayFit.rt60 = volumes.front();
        settings.decayFit.volumeRatio = sdn::sdnVolumeRatios(volumes);
        const auto &scale = sdn::sdnPresetDefinition(preset).calibration.rt60Scale;
        for (int band = 0; band < sdn::sdnBandCount; ++band)
            settings.decayFit.rt60[band] =
                std::clamp(settings.decayFit.rt60[band] * scale[band], .05, 30.);
        const auto neutral =
            sdn::sdnPresetOf(sdn::sdnFamilyOf(preset), sdn::SdnCharacter::Neutral);
        const double trim = std::pow(
            10., (sdn::sdnPresetDefinition(preset).calibration.outputGainDb -
                  sdn::sdnPresetDefinition(neutral).calibration.outputGainDb) / 20);
        for (auto &bandGain : settings.outputBandGains)
            bandGain = std::clamp(bandGain * trim, 0., 4.);
    }
    // The image sources render the direct sound and first-order reflections.
    settings.excludeFirstOrder = true;
    return settings;
}

bool Engine::Impl::buildSdn(sdn::SdnPreset preset, std::unique_ptr<sdn::SdnNetwork> &network,
                            std::string &error) const {
    if (rooms.empty()) {
        error = "no acoustic zone";
        return false;
    }
    network = std::make_unique<sdn::SdnNetwork>();
    const auto settings = sdnSettings(preset);
    if (!acoustic.present)
        return sdn::prepareSdnPreset(preset, settings, *network, error);
    // Two spatial buses per zone, left and right of the case along the
    // microphone pair axis, so the pipe stereo spread excites different nodes.
    const auto &a = acoustic;
    sdn::SdnRoomPlacement placement;
    placement.size = a.size;
    // With the space's own decay, the network keeps the space's size: room
    // positions map proportionally into its main volume.
    const bool ownSize = a.decay == 0;
    if (ownSize)
        placement.size = sdn::sdnPresetSize(preset);
    const auto place = [&](const sdn::Vec3 &p) {
        if (!ownSize)
            return p;
        return sdn::sdnPresetMainVolumePoint(
            preset, {p.x / a.size.x, p.y / a.size.y, p.z / a.size.z});
    };
    double ax = a.microphone[1].x - a.microphone[0].x, ay = a.microphone[1].y - a.microphone[0].y;
    const double length = std::hypot(ax, ay);
    if (length < 1e-6) {
        ax = 1;
        ay = 0;
    } else {
        ax /= length;
        ay /= length;
    }
    const double halfWidth = std::min(1., .1 * std::min(a.size.x, a.size.y));
    for (const auto &zone : a.zones)
        for (int side : {-1, 1})
            placement.sources.push_back(
                place({std::clamp(zone.x + side * halfWidth * ax, .05, a.size.x - .05),
                       std::clamp(zone.y + side * halfWidth * ay, .05, a.size.y - .05), zone.z}));
    for (int ear = 0; ear < 2; ++ear) {
        placement.listener[ear] = place(a.microphone[ear]);
        placement.microphone[ear] = a.pattern[ear];
    }
    return sdn::prepareSdnInRoom(preset, placement, settings, *network, error);
}

bool Engine::selectLateReverb(LateReverbModel model, sdn::SdnPreset preset) {
    if (model == LateReverbModel::SharedFdn) {
        p->requestedLate.store(0);
        p->lateModel = model;
        p->sdnInputMix = 0.;
        p->secondOrder = 1.;
        return true;
    }
    if (model != LateReverbModel::ScatteringDelayNetwork)
        return false;
    std::unique_ptr<sdn::SdnNetwork> network;
    std::string error;
    if (!p->buildSdn(preset, network, error))
        return false;
    p->acoustic.space = int(preset);
    p->sdnLive.store(nullptr);
    p->sdn = nullptr;
    p->sdnNetwork = std::move(network);
    p->sdnZoneBuses = p->acoustic.present;
    p->sdnTailSamples = std::uint64_t(std::ceil(p->sdnNetwork->tailSeconds() * p->sr));
    p->sdnRemaining = 0;
    p->sdnLive.store(p->sdnNetwork.get(), std::memory_order_release);
    p->requestedLate.store(1);
    p->syncLate();
    p->sdnInputMix = 1.;
    p->secondOrder = p->sdnZoneBuses ? 0. : 1.;
    return true;
}

bool Engine::prepareLateReverb(std::string *error) {
    if (p->sdnLive.load(std::memory_order_acquire))
        return true;
    std::unique_ptr<sdn::SdnNetwork> network;
    std::string message;
    if (!p->buildSdn(sdn::SdnPreset(p->acoustic.space), network, message)) {
        if (error)
            *error = message;
        return false;
    }
    // The audio thread reads only sdnLive; these fields are set before the release store.
    p->sdnZoneBuses = p->acoustic.present;
    p->sdnTailSamples = std::uint64_t(std::ceil(network->tailSeconds() * p->sr));
    p->sdnNetwork = std::move(network);
    p->sdnLive.store(p->sdnNetwork.get(), std::memory_order_release);
    return true;
}

bool Engine::lateReverbPrepared() const noexcept {
    return p->sdnLive.load(std::memory_order_acquire) != nullptr;
}

void Engine::setLateReverbModel(LateReverbModel model) noexcept {
    p->requestedLate.store(model == LateReverbModel::ScatteringDelayNetwork ? 1 : 0,
                           std::memory_order_relaxed);
}

LateReverbModel Engine::lateReverbModel() const noexcept {
    return p->requestedLate.load(std::memory_order_relaxed) == 1
               ? LateReverbModel::ScatteringDelayNetwork
               : LateReverbModel::SharedFdn;
}

LateReverbModel Engine::defaultLateReverbModel() const noexcept {
    return LateReverbModel::ScatteringDelayNetwork;
}

void Engine::setAcousticBalanceDb(double directDb, double earlyDb, double lateDb) noexcept {
    const double values[3] = {directDb, earlyDb, lateDb};
    for (int i = 0; i < 3; ++i)
        if (std::isfinite(values[i]))
            p->balanceTarget[i].store(values[i] <= -80 ? 0. : std::pow(10., bound(values[i], -80, 12) / 20),
                                      std::memory_order_relaxed);
}
double Engine::windPressure(int division) const noexcept {
    if (division < 0 || division >= int(p->divs.size()) || !p->dynamicWind) return 1.;
    return p->reservoirs[p->reservoirFor[division]].pressure;
}
bool Engine::setOutputRate(int rate) noexcept {
    return p->output.configure(rate);
}
const std::string &Engine::name() const noexcept {
    return p->name;
}
const std::vector<Division> &Engine::divisions() const noexcept {
    return p->divs;
}
const std::vector<StopInfo> &Engine::stops() const noexcept {
    return p->stops;
}
bool Engine::coupled(int a, int b) const noexcept {
    return a >= 0 && b >= 0 && a < int(p->divs.size()) && b < int(p->divs.size()) &&
           p->couplers[a][b];
}
int Engine::route(int c) const noexcept {
    return c >= 0 && c < 16 ? p->routes[c] : -1;
}
double Engine::defaultWetDb() const noexcept {
    return p->wetDb;
}
double Engine::tremRate(int d) const noexcept {
    return d >= 0 && d < maxDivisions ? p->trem[d].targetRate : 5;
}
double Engine::tremDepth(int d) const noexcept {
    return d >= 0 && d < maxDivisions ? p->trem[d].targetDepth : 0;
}
void Engine::noteOn(int c, int n) noexcept {
    if (c < 0 || c >= 16 || n < 0 || n > 127)
        return;
    auto &held = p->held[c][n];
    if (held < 65535 && ++held == 1)
        p->updateNote(n);
}
void Engine::noteOff(int c, int n) noexcept {
    if (c < 0 || c >= 16 || n < 0 || n > 127)
        return;
    auto &held = p->held[c][n];
    if (held && --held == 0)
        p->updateNote(n);
}

void Engine::noteOnDivision(int d, int n) noexcept {
    if (d < 0 || d >= int(p->divs.size()) || d >= maxDivisions || n < 0 || n > 127)
        return;
    auto &held = p->directHeld[d][n];
    if (held < 65535 && ++held == 1)
        p->updateNote(n);
}
void Engine::noteOffDivision(int d, int n) noexcept {
    if (d < 0 || d >= int(p->divs.size()) || d >= maxDivisions || n < 0 || n > 127)
        return;
    auto &held = p->directHeld[d][n];
    if (held && --held == 0)
        p->updateNote(n);
}
void Engine::allOff(int c) noexcept {
    if (c >= 0 && c < 16)
        std::fill_n(p->held[c], 128, 0);
    else if (c == -1) {
        for (auto &a : p->held)
            std::fill_n(a, 128, 0);
        for (auto &a : p->directHeld)
            std::fill_n(a, 128, 0);
    }
    p->updateAll();
}
void Engine::reset() noexcept {
    p->output.reset();
    p->configureAlignment();
    p->resetWind();
    for (auto &bus : p->pitchBuses)
        bus.reset(bus.speed());
    for (auto &group : p->pitchTrem)
        for (auto &t : group)
            t.reset();
    p->keyMasks = {};
    for (auto &a : p->held)
        std::fill_n(a, 128, 0);
    for (auto &a : p->directHeld)
        std::fill_n(a, 128, 0);
    for (int i : p->active) {
        auto &v = p->pipes[i];
        v.gate = v.listed = false;
        v.tail = 0;
        v.reset();
    }
    p->active.clear();
    for (auto &r : p->rooms)
        r.reset();
    if (auto *network = p->sdnLive.load(std::memory_order_acquire))
        network->reset();
    p->sdnRemaining = 0;
    for (auto &t : p->trem)
        t.reset();
}
void Engine::setDirectRegistration(const KeyMasks &keys, const StopMask &stops) noexcept {
    bool stopsChanged = false;
    for (std::size_t i = 0; i < p->stops.size(); ++i) {
        stopsChanged |= p->stops[i].enabled != stops[i];
        p->stops[i].enabled = stops[i];
    }
    std::bitset<128> changed;
    for (std::size_t d = 0; d < p->divs.size(); ++d) {
        for (int n = 0; n < 128; ++n) {
            const auto down = static_cast<std::uint16_t>((keys[d][n / 64] >> (n % 64)) & 1);
            if (p->directHeld[d][n] != down) {
                p->directHeld[d][n] = down;
                changed.set(n);
            }
        }
    }
    if (stopsChanged)
        p->updateAll();
    else
        for (int n = 0; n < 128; ++n)
            if (changed[n])
                p->updateNote(n);
}

void Engine::setDivisionExpression(int division, double position) noexcept {
    if (division < 0 || division >= int(p->divs.size()) || !std::isfinite(position))
        return;
    auto &expression = p->expression[division];
    constexpr double closedDb = -24.;
    expression.target = std::pow(10., closedDb * (1. - std::clamp(position, 0., 1.)) / 20.);
    p->expressionActive |= expression.target != 1. || expression.gain != 1.;
}

void Engine::setStop(int s, bool e) noexcept {
    if (s < 0 || s >= int(p->stops.size()))
        return;
    if (p->stops[s].enabled != e) {
        p->stops[s].enabled = e;
        p->updateAll();
    }
}
void Engine::setCoupler(int a, int b, bool e) noexcept {
    if (a < 0 || b < 0 || a == b || a >= int(p->divs.size()) || b >= int(p->divs.size()))
        return;
    if (p->couplers[a][b] != e) {
        p->couplers[a][b] = e;
        p->updateAll();
    }
}
void Engine::setRoute(int c, int d) noexcept {
    if (c < 0 || c >= 16 || d < -1 || d >= int(p->divs.size()))
        return;
    if (p->routes[c] != d) {
        p->routes[c] = d;
        p->updateAll();
    }
}
void Engine::setTremulant(int d, double rate, double depth) noexcept {
    if (d < 0 || d >= int(p->divs.size()) || !std::isfinite(rate) || !std::isfinite(depth))
        return;
    p->trem[d].targetRate = bound(rate, .1, 12);
    p->trem[d].targetDepth = bound(depth, 0, .5);
    for (auto &group : p->pitchTrem) {
        group[d].targetRate = p->trem[d].targetRate;
        group[d].targetDepth = p->trem[d].targetDepth;
    }
}
bool Engine::setTuning(double a4, int temperament) noexcept {
    if (!std::isfinite(a4) || a4 < 392 || a4 > 470 || temperament < 0 ||
        temperament >= temperamentCount)
        return false;
    if (p->a4 == a4 && p->temperament == temperament)
        return true;
    if (!p->active.empty())
        return false;
    if (p->pitchEnabled)
        for (const auto &bus : p->pitchBuses)
            if (bus.hasTail())
                return false;
    if (p->fixedLatency)
        for (const auto &a : p->alignments) if (a.remaining) return false;
    p->a4 = a4;
    p->temperament = temperament;
    p->pitchEnabled = a4 != 440 || temperament != 0;
    for (int k = 0; k < 12; ++k) {
        p->pitchBuses[k].reset(pitchRatio(a4, temperament, k));
        for (int d = 0; d < maxDivisions; ++d) {
            p->pitchTrem[k][d] = p->trem[d];
            p->pitchReservoirs[k][d] = p->reservoirs[d];
            p->pitchReservoirs[k][d].prepare(p->sr * p->pitchBuses[k].speed());
        }
    }
    p->configureAlignment();
    return true;
}
double Engine::defaultStereoWidth() const noexcept {
    return p->defaultWidth;
}
void Engine::setStereoWidth(double percent) noexcept {
    if (!std::isfinite(percent))
        return;
    percent = bound(percent, 0, 100);
    if (p->stereoWidth == percent)
        return;
    p->stereoWidth = percent;
    p->updateActivePan();
}
int Engine::zoneCount() const noexcept {
    return static_cast<int>(p->rooms.size());
}
const std::string &Engine::zoneName(int zone) const noexcept {
    return p->rooms[zone].name;
}
double Engine::zoneStereoWidth(int zone) const noexcept {
    return p->placements[zone].width;
}
PipeLayout Engine::zonePipeLayout(int zone) const noexcept {
    return p->placements[zone].layout;
}
void Engine::setZoneStereo(int zone, double percent, PipeLayout layout) noexcept {
    if (zone < 0 || zone >= zoneCount() || !std::isfinite(percent) ||
        static_cast<unsigned>(layout) >= pipeLayoutNames.size())
        return;
    auto &placement = p->placements[zone];
    percent = bound(percent, 0, 100);
    if (placement.layout == layout && placement.width == percent)
        return;
    placement.layout = layout;
    placement.width = percent;
    p->updateActivePan(zone);
}
void Engine::setWetDb(double db) noexcept {
    if (!std::isfinite(db) || p->lastWet == db)
        return;
    p->lastWet = db;
    const double w = wetFromDb(db);
    for (auto &r : p->rooms)
        r.targetWet = p->reverbBypass ? 0. : w;
}
void Engine::setGainDb(double db) noexcept {
    if (std::isfinite(db) && p->lastGain != db) {
        p->lastGain = db;
        p->targetGain = db <= -80 ? 0 : std::pow(10., bound(db, -80, 24) / 20);
    }
}
int Engine::activePipes() const noexcept {
    return int(p->active.size());
}
int Engine::releasingPipes() const noexcept {
    return static_cast<int>(std::count_if(p->active.begin(), p->active.end(),
                                          [&](int id) { return !p->pipes[id].gate; }));
}
Engine::KeyMasks Engine::heldKeys() const noexcept {
    return p->keyMasks;
}

} // namespace organ
