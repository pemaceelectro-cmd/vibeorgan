#include "Console/OrganConsole.h"
#include "MIDI/MidiControls.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
using namespace vpo;

void require(bool condition, const char *description) {
    if (!condition)
        throw std::runtime_error(description);
}

template <typename Items, typename Predicate>
const auto &find(const Items &items, Predicate matches) {
    const auto item = std::find_if(items.begin(), items.end(), matches);
    require(item != items.end(), "Missing fixture control");
    return *item;
}

void testModels() {
    CombinationMemory memory(2);
    Registration on, off;
    on.stops["stop"] = true;
    off.stops["stop"] = false;
    require(memory.store(0, "piston", on) && memory.store(1, "piston", off),
            "Create two independent bank slots");
    require(!memory.store(2, "piston", on) && !memory.find(2, "piston") && !memory.select(2),
            "Reject invalid bank access");
    require(memory.select(1) && memory.activeBank() == 1 &&
                memory.find(0, "piston")->stops.at("stop") &&
                !memory.find(1, "piston")->stops.at("stop"),
            "Selecting a bank must preserve both slots");
    require(!CombinationSequencer::step({}, {}, true) &&
                CombinationSequencer::step({"first", "third"}, "third", true) == "first" &&
                CombinationSequencer::step({"first", "third"}, {}, false) == "third",
            "Sequencer boundaries");
    CrescendoSequence crescendo;
    crescendo.steps = {{{"stop"}, {}}, {{}, {}, {"stop"}, {}}};
    require(crescendo.level(0.499) == 0 && crescendo.level(0.5) == 1 && crescendo.level(1) == 2 &&
                crescendo.level(std::numeric_limits<double>::quiet_NaN()) == 0,
            "Crescendo level boundaries");
    crescendo.apply(off, 0.5);
    require(off.stops.at("stop"), "First level adds a stop");
    crescendo.apply(off, 1);
    require(!off.stops.at("stop"), "Next level removes the stop again");
}

void testConsole(const organ::Engine &engine, const organ::StopRanks &ranks) {
    const OrganConsole reference(engine, ranks);
    const auto &definition = reference.definition();
    const auto &great =
        find(definition.stops, [](const auto &s) { return s.divisionId == "great"; }).id;
    const auto &swell =
        find(definition.stops, [](const auto &s) { return s.divisionId == "swell"; }).id;
    const auto &coupler = find(definition.couplers, [](const auto &c) {
                              return c.playedDivisionId == "great" &&
                                     c.soundingDivisionId == "swell" && c.semitones == 0;
                          }).id;
    const auto &other = find(definition.couplers, [](const auto &c) {
                            return c.playedDivisionId == "swell" &&
                                   c.soundingDivisionId == "great" && c.semitones == 0;
                        }).id;
    const auto &trem =
        find(definition.tremulants, [](const auto &t) { return t.divisionId == "great"; }).id;
    const auto &expression = definition.expressionPedals.at(0).id;

    ConsoleOptions options;
    options.bankCount = 2;
    options.pistonCount = 3;
    options.divisionPistonCount = 2;
    options.reversiblePistons = {{"great-stop", ReversibleControl::Stop, great},
                                 {"swell-to-great", ReversibleControl::Coupler, other},
                                 {"great-trem", ReversibleControl::Tremulant, trem, 0.15}};
    OrganConsole console(engine, ranks, options);
    const auto &state = console.state();
    const auto divisional = find(console.definition().pistons, [](const auto &piston) {
                                return piston.divisionId == "great";
                            }).id;
    require(console.definition().pistons.size() == 3 + 2 * definition.manuals.size() &&
                console.definition().combinationBanks.size() == 2,
            "Configured combination and bank counts");
    unsigned publications = 0;
    console.setObserver([&] { ++publications; });
    const auto apply = [&](const ConsoleCommand &command) {
        const auto before = publications;
        require(console.apply(command) && publications == before + 1,
                "A successful command should publish one complete state");
    };

    apply(GeneralCancel{});
    apply(SetKey{"great", 53, true});
    apply(SetExpression{expression, 0.4});
    apply(SetStop{great, true});
    apply(SetCoupler{coupler, true});
    apply(SetTremulant{trem, {6, 0.2}});
    apply(CapturePiston{"piston/1"});
    apply(CapturePiston{divisional});

    apply(ArmCombinationSet{true});
    apply(SelectCombinationBank{1});
    require(state.setArmed, "Bank selection preserves the pending Set command");
    apply(SetStop{great, false});
    apply(SetStop{swell, true});
    apply(PressPiston{"piston/1"});
    require(!state.setArmed && !state.activePiston, "Set captures once without recalling");
    apply(SelectCombinationBank{0});
    apply(PressPiston{"piston/1"});
    require(state.registration.stops.at(great) && !state.registration.stops.at(swell) &&
                state.registration.couplers.at(coupler) && state.activePiston == "piston/1",
            "Recall the first bank while a key is held");
    require(state.heldKeys.at("great").test(53) && state.expression.at(expression) == 0.4,
            "Combination recall preserves keys and expression");
    apply(SelectCombinationBank{1});
    require(!state.activePiston && state.registration.stops.at(great),
            "Changing banks does not recall a registration");
    apply(PressPiston{"piston/1"});
    require(!state.registration.stops.at(great) && state.registration.stops.at(swell),
            "The same piston recalls a different registration in bank two");
    require(!console.apply(RecallPiston{divisional}), "Divisional memory also belongs to its bank");
    require(!console.apply(SelectCombinationBank{2}), "Reject invalid bank changes");

    apply(SelectCombinationBank{0});
    apply(RecallPiston{"piston/1"});
    Registration foreign;
    foreign.stops["absent stop"] = true;
    foreign.couplers["absent coupler"] = true;
    foreign.tremulants[trem] = {600, 0.5};
    apply(StoreCombination{0, "piston/2", foreign});
    require(!console.apply(RecallPiston{"piston/2"}) && state.activePiston == "piston/1",
            "Ignore an incompatible combination with no applicable values");
    foreign.stops[great] = false;
    apply(StoreCombination{0, "piston/3", foreign});
    apply(NavigateRegistration{true});
    require(state.activePiston == "piston/3" && !state.registration.stops.at(great) &&
                state.registration.couplers.at(coupler) &&
                state.registration.tremulants.at(trem).depth == 0.2 &&
                !state.registration.stops.count("absent stop") &&
                !state.registration.couplers.count("absent coupler"),
            "Sequencer skips incompatible slots and merges stable IDs");
    apply(NavigateRegistration{true});
    require(state.activePiston == "piston/1", "Sequence wraps forward");
    apply(NavigateRegistration{false});
    require(state.activePiston == "piston/3", "Sequence wraps backward");

    apply(SetStop{swell, true});
    apply(SetCoupler{coupler, false});
    apply(SetCoupler{other, true});
    apply(SetTremulant{trem, {8, 0.3}});
    apply(RecallPiston{divisional});
    require(state.registration.stops.at(great) && state.registration.stops.at(swell) &&
                state.registration.couplers.at(coupler) && state.registration.couplers.at(other) &&
                state.registration.tremulants.at(trem).rateHz == 6 &&
                console.pistonActive(divisional) == true && state.activePiston == "piston/3",
            "Division recall preserves other divisions and the general sequence cursor");

    apply(PressReversiblePiston{"great-stop"});
    require(console.reversibleActive("great-stop") == false, "Reversible stop switches off");
    apply(PressReversiblePiston{"great-stop"});
    apply(PressReversiblePiston{"swell-to-great"});
    apply(PressReversiblePiston{"great-trem"});
    apply(PressReversiblePiston{"great-trem"});
    require(console.reversibleActive("great-stop") == true &&
                console.reversibleActive("swell-to-great") == false &&
                state.registration.tremulants.at(trem).rateHz == 6 &&
                state.registration.tremulants.at(trem).depth == 0.15,
            "Reversibles use the current target state and configured tremulant depth");

    apply(SetStop{swell, false});
    apply(ConfigureCrescendo{
        {{{swell}, {other}, {great}, {coupler}}, {{great}, {coupler}, {swell}, {other}}}});
    const auto &pedal = console.definition().crescendo.id;
    apply(SetCrescendo{pedal, 0.5});
    auto effective = console.effectiveRegistration();
    require(!effective.stops.at(great) && effective.stops.at(swell) &&
                !effective.couplers.at(coupler) && effective.couplers.at(other),
            "A crescendo level can add and remove stops and couplers");
    apply(SetCrescendo{pedal, 1});
    effective = console.effectiveRegistration();
    require(effective.stops.at(great) && !effective.stops.at(swell) &&
                effective.couplers.at(coupler) && !effective.couplers.at(other),
            "Later crescendo changes override earlier levels");
    require(!console.apply(ConfigureCrescendo{{{{great}, {}, {great}, {}}}}),
            "Reject contradictory crescendo changes");
    apply(SetStop{great, false});
    apply(SetCoupler{other, true});
    apply(SetCrescendo{pedal, 0});
    effective = console.effectiveRegistration();
    require(!effective.stops.at(great) && !effective.stops.at(swell) &&
                effective.couplers.at(coupler) && effective.couplers.at(other),
            "Returning to zero restores edits made to the manual registration");
    // Program levels from drawn registrations: level 1 = great, level 2 = swell only.
    apply(SetCrescendo{pedal, 0});
    apply(ConfigureCrescendo{});
    apply(SetStop{great, true});
    apply(SetStop{swell, false});
    apply(SetCoupler{coupler, false});
    apply(SetCoupler{other, false});
    apply(ProgramCrescendoLevel{0});
    apply(SetStop{great, false});
    apply(SetStop{swell, true});
    apply(ProgramCrescendoLevel{1});
    require(!console.apply(ProgramCrescendoLevel{3}), "Reject a crescendo level beyond the end");
    apply(SetStop{swell, false});
    apply(SetCrescendo{pedal, 0.5});
    effective = console.effectiveRegistration();
    require(effective.stops.at(great) && !effective.stops.at(swell),
            "A programmed level draws its captured registration");
    apply(SetCrescendo{pedal, 1});
    effective = console.effectiveRegistration();
    require(!effective.stops.at(great) && effective.stops.at(swell),
            "A later programmed level replaces the earlier levels' stops");
    apply(ProgramCrescendoLevel{0, true});
    require(console.definition().crescendo.steps.size() == 1, "Remove a crescendo level");
    require(!console.apply(ProgramCrescendoLevel{1, true}), "Reject removing a missing level");
    apply(SetCrescendo{pedal, 1});
    apply(GeneralCancel{});
    require(console.generalCancelled() && !state.activePiston &&
                !console.pistonActive(divisional).value() && state.heldKeys.at("great").test(53) &&
                state.expression.at(expression) == 0.4 && state.combinations.find(0, "piston/1"),
            "General Cancel clears the registration and overlay without deleting memory or keys");
}

void testMidi(const organ::Engine &engine, const organ::StopRanks &ranks) {
    using namespace std::chrono_literals;
    const OrganConsole reference(engine, ranks);
    const auto stop = reference.definition().stops.at(0).id;
    const auto division = reference.definition().stops.at(0).divisionId;
    ConsoleOptions options;
    options.bankCount = 2;
    options.reversiblePistons = {{"switch-stop", ReversibleControl::Stop, stop}};
    OrganConsole console(engine, ranks, options);
    SimulatedMidiBackend backend;
    backend.connect("desk");
    backend.connectOutput("panel");
    MidiClock::time_point now{};
    MidiControls midi(backend, MidiRouter({}), console, {1ms, 0ms}, [&] { return now; });
    const auto divisional = find(console.definition().pistons, [&](const auto &piston) {
                                return piston.divisionId == division;
                            }).id;
    midi.poll();

    const auto send = [&](std::uint8_t status, std::uint8_t data, std::uint8_t value = 0) {
        MidiPacket message;
        message.bytes[0] = status;
        message.bytes[1] = data;
        message.bytes[2] = value;
        message.size = status == 0xc0 ? 2 : 3;
        require(backend.send("desk", message), "Send simulated MIDI");
        midi.poll();
    };
    const auto learn = [&](MidiControlTarget target, std::uint8_t program) {
        require(midi.learn().arm({target, MidiLearnMode::Activation}), "Arm command MIDI Learn");
        send(0xc0, program);
        require(midi.learn().resolve(MidiLearnDecision::Keep).has_value(), "Learn command");
    };
    const MidiControlTarget set{MidiControlKind::CombinationSet, {}};
    const MidiControlTarget bank{MidiControlKind::CombinationBank, "bank/2"};
    const MidiControlTarget cancel{MidiControlKind::GeneralCancel, {}};
    const MidiControlTarget piston{MidiControlKind::Piston, divisional};
    const MidiControlTarget reversible{MidiControlKind::ReversiblePiston, "switch-stop"};
    learn(set, 1);
    learn(bank, 2);
    learn(cancel, 3);
    learn(piston, 4);
    MidiLearnRequest exact{reversible, MidiLearnMode::Activation};
    exact.value = 127;
    require(midi.learn().arm(exact), "Arm exact reversible controller");
    send(0xb0, 20, 127);
    require(midi.learn().resolve(MidiLearnDecision::Keep).has_value(),
            "Learn reversible controller");

    const auto addLight = [&](MidiControlTarget target, std::uint8_t light) {
        midi.feedback().addMapping(
            {"panel", {}, [&, target, light] {
                 return MidiBytes{
                     0xb0, light,
                     static_cast<std::uint8_t>(readMidiControl(console, target).value() * 127)};
             }});
    };
    addLight(set, 30);
    addLight(bank, 31);
    addLight(cancel, 32);
    addLight(piston, 33);
    addLight(reversible, 34);
    const auto expectLight = [&](std::uint8_t light, bool on) {
        for (int i = 0; i < 6; ++i) {
            now += 1ms;
            midi.poll();
        }
        const auto messages = backend.takeOutput("panel");
        require(std::find(messages.begin(), messages.end(),
                          MidiBytes{0xb0, light, static_cast<std::uint8_t>(on ? 127 : 0)}) !=
                    messages.end(),
                "Expected a matching simulated feedback frame");
    };

    send(0xc0, 2);
    require(console.state().combinations.activeBank() == 1, "MIDI selects a bank");
    expectLight(31, true);
    send(0xc0, 3);
    require(console.generalCancelled(), "MIDI General Cancel");
    expectLight(32, true);
    send(0xc0, 1);
    require(console.state().setArmed, "MIDI Set arms capture");
    expectLight(30, true);
    send(0xb0, 20, 127);
    send(0xb0, 20, 127);
    require(console.state().registration.stops.at(stop), "Repeated MIDI value reversed twice");
    expectLight(34, true);
    send(0xc0, 4);
    require(!console.state().setArmed && console.state().combinations.find(1, divisional),
            "MIDI piston captures the divisional slot in the active bank");
    expectLight(30, false);
    send(0xc0, 3);
    send(0xc0, 4);
    require(console.state().registration.stops.at(stop) && console.pistonActive(divisional) == true,
            "MIDI piston recalls the captured division");
    expectLight(33, true);
}
}

int main(int argc, char **argv) {
    try {
        require(argc == 2, "Expected the Le Havre fixture");
        testModels();
        organ::StopRanks ranks;
        std::istringstream bank(organ::compileDocument(argv[1], 48000, ranks), std::ios::binary);
        auto engine = organ::Engine::load(bank);
        testConsole(*engine, ranks);
        testMidi(*engine, ranks);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
