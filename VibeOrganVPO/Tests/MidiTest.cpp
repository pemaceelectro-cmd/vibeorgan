#include "Application/TimerResolution.h"
#include "Application/VpoSession.h"
#include "MIDI/MidiInput.h"
#include "MIDI/MidiLearn.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace {
using namespace vpo;

void check(bool condition, const char *description) {
    if (!condition)
        throw std::runtime_error(description);
}

MidiPacket packet(std::initializer_list<std::uint8_t> bytes, bool longData = false) {
    MidiPacket result;
    result.size = bytes.size();
    result.longData = longData;
    std::copy(bytes.begin(), bytes.end(), result.bytes.begin());
    return result;
}

void testConcurrentQueue() {
    MidiCommandQueue queue;
    const auto produce = [&](std::uint8_t channel) {
        for (int i = 0; i < 128; ++i)
            queue.push(packet(
                {static_cast<std::uint8_t>(0xb0 | channel), 10, static_cast<std::uint8_t>(i)}));
    };
    std::thread first(produce, 0);
    std::thread second(produce, 1);
    first.join();
    second.join();

    int expected[2]{};
    MidiPacket message;
    for (int i = 0; i < 256; ++i) {
        check(queue.pop(message) == MidiCommandQueue::Result::Packet, "concurrent queue packet");
        const int channel = message.bytes[0] & 15;
        check(channel < 2 && message.bytes[2] == expected[channel]++, "producer FIFO order");
    }
    check(queue.pop(message) == MidiCommandQueue::Result::Empty, "concurrent queue drained");
}

void testKeys(const char *instrument) {
    VpoSession session(instrument);
    const auto &division = session.console().definition().manuals.front().division;
    const auto &held = session.console().state().heldKeys.at(division.name);
    const int source = division.low + 1;
    const auto pitch = static_cast<std::uint8_t>(source);
    auto router = session.makeMidiRouter();
    router.addManual({division.name, "first", 0, source, source, -1});
    router.addManual({division.name, "second", 1, source, source, -1});
    SimulatedMidiBackend backend;
    MidiDeviceManager manager(backend, router);
    backend.connect("first");
    backend.connect("second");
    manager.poll();
    const auto send = [&](const char *id, MidiPacket data) {
        check(backend.send(id, data), "send key");
        manager.poll();
    };
    send("first", packet({0x91, pitch, 100}));
    check(!held.any(), "manual channel filter");
    send("first", packet({0x90, static_cast<std::uint8_t>(pitch + 1), 100}));
    check(!held.any(), "manual compass filter");
    send("first", packet({0x90, pitch, 100}));
    send("first", packet({0x90, pitch, 89}));
    send("second", packet({0x91, pitch, 100}));
    check(held.test(division.low), "transpose");
    check(router.state().active("first", 0, pitch), "source note state");
    send("first", packet({0xb0, 121, 0}));
    check(router.state().active("first", 0, pitch), "controller reset preserves keys");
    send("first", packet({0xb0, 123, 0}));
    check(!router.state().active("first", 0, pitch) && held.any(), "scoped all notes off");
    send("second", packet({0x91, pitch, 0}));
    check(!held.any(), "velocity zero releases final owner");

    send("first", packet({0x90, pitch, 100}));
    send("first", packet({0x80, pitch, 30}));
    check(!held.any(), "explicit note off");
    send("first", packet({0x90, pitch, 100}));
    send("first", packet({0xb0, 120, 0}));
    check(!held.any(), "all sound off");

    send("first", packet({0x90, pitch, 100}));
    backend.disconnect("first");
    backend.connect("first");
    manager.poll();
    check(!held.any(), "same-ID reconnect clears stale keys");
    send("first", packet({0x90, pitch, 100}));
    send("second", packet({0x91, pitch, 100}));
    for (int i = 0; i < 256; ++i)
        check(backend.send("first", packet({0xb0, 10, 64})), "queue capacity");
    check(!backend.send("first", packet({0x80, pitch, 0})), "overflow loses note off");
    manager.poll();
    check(!router.state().active("first", 0, pitch) && held.any(), "scoped overflow recovery");
    check(manager.inputLosses() == 1, "count the lost input batch");
    backend.disconnect("second");
    manager.poll();
    check(!held.any(), "disconnect releases final owner");
    send("first", packet({0x90, pitch, 100}));
    send("first", packet({0x80, pitch, 0}));
    check(!held.any(), "queue accepts new notes after recovery");
}

void testMappings() {
    MidiRouter router({});
    SimulatedMidiBackend backend;
    double outputs[20]{};
    unsigned writes[20]{};
    MidiDeviceManager manager(backend, router);
    backend.connect("port");
    backend.connect("other");
    manager.poll();
    const auto add = [&](int index, MidiType type, int number, MidiMode mode) {
        MidiMapping mapping;
        mapping.device = "port";
        mapping.channel = 2;
        mapping.type = type;
        mapping.number = number;
        mapping.mode = mode;
        mapping.read = [&, index] { return outputs[index]; };
        mapping.write = [&, index](double value) {
            outputs[index] = value;
            ++writes[index];
        };
        return mapping;
    };
    const auto bind = [&](int index, MidiType type, int number, MidiMode mode) {
        router.addMapping(add(index, type, number, mode));
    };
    const auto send = [&](MidiPacket data) {
        check(backend.send("port", data), "send mapping packet");
        manager.poll();
    };

    bind(0, MidiType::NoteOn, 10, MidiMode::Momentary);
    bind(1, MidiType::ControlChange, 10, MidiMode::Toggle);
    bind(2, MidiType::ControlChange, 11, MidiMode::ExplicitOnOff);
    bind(3, MidiType::PitchBend, -1, MidiMode::Continuous);
    bind(4, MidiType::ProgramChange, 0, MidiMode::Increment);
    bind(5, MidiType::ProgramChange, 1, MidiMode::Decrement);
    auto range = add(6, MidiType::ControlChange, 12, MidiMode::ValueRange);
    range.minimum = 10;
    range.maximum = 30;
    range.edge = MidiEdge::Falling;
    router.addMapping(range);
    bind(7, MidiType::NoteOn, 11, MidiMode::PressOnly);
    auto release = add(8, MidiType::NoteOff, 11, MidiMode::ReleaseOnly);
    release.value = 25;
    release.edge = MidiEdge::Falling;
    router.addMapping(release);
    bind(9, MidiType::ChannelPressure, -1, MidiMode::Continuous);
    bind(10, MidiType::PolyPressure, 11, MidiMode::Continuous);
    bind(11, MidiType::BankSelect, -1, MidiMode::Continuous);
    bind(12, MidiType::Rpn, 1, MidiMode::Continuous);
    bind(13, MidiType::Nrpn, 130, MidiMode::Continuous);
    auto sysex = add(14, MidiType::SysEx, -1, MidiMode::Continuous);
    sysex.channel.reset();
    sysex.sysex = {0xf0, 0x7d, 0, 0xf7};
    sysex.sysexValueByte = 2;
    router.addMapping(sysex);
    bind(15, MidiType::ResetAllControllers, 121, MidiMode::PressOnly);
    bind(16, MidiType::Nrpn, 130, MidiMode::Decrement);

    send(packet({0x92, 10, 100}));
    check(outputs[0] == 1, "momentary on");
    send(packet({0x82, 10, 25}));
    check(outputs[0] == 0, "momentary off with nonzero release velocity");
    check(backend.send("other", packet({0xb2, 10, 127})), "other device");
    send(packet({0xb1, 10, 127}));
    check(writes[1] == 0, "device and channel filters");
    send(packet({0xb2, 10, 127}));
    send(packet({0xb2, 10, 120}));
    check(outputs[1] == 1 && writes[1] == 1, "toggle once per press");
    send(packet({0xb2, 10, 0}));
    send(packet({0xb2, 10, 127}));
    check(outputs[1] == 0, "toggle off");
    send(packet({0xb2, 11, 127}));
    check(outputs[2] == 1, "explicit on");
    send(packet({0xb2, 11, 0}));
    check(outputs[2] == 0, "explicit off");
    send(packet({0xe2, 0, 64}));
    check(outputs[3] == 8192.0 / 16383, "14-bit pitch bend");
    outputs[5] = 0.5;
    send(packet({0xc2, 0}));
    send(packet({0xc2, 1}));
    check(outputs[4] > 0 && outputs[5] < 0.5, "program zero and increment/decrement");
    send(packet({0xb2, 12, 40}));
    send(packet({0xb2, 12, 20}));
    send(packet({0xb2, 12, 21}));
    check(outputs[6] == 0.5 && writes[6] == 1, "falling value range");
    send(packet({0x92, 11, 100}));
    send(packet({0x82, 11, 24}));
    send(packet({0x92, 11, 100}));
    send(packet({0x82, 11, 25}));
    check(writes[7] == 2 && writes[8] == 1, "press/release and exact release velocity");
    send(packet({0xd2, 64}));
    send(packet({0xa2, 11, 32}));
    check(outputs[9] == 64.0 / 127 && outputs[10] == 32.0 / 127, "channel/key pressure");
    send(packet({0xb2, 0, 3}));
    send(packet({0xb2, 32, 4}));
    check(outputs[11] == 388.0 / 16383, "bank combine");
    send(packet({0xb2, 101, 0}));
    send(packet({0xb2, 100, 1}));
    send(packet({0xb2, 6, 2}));
    send(packet({0xb2, 38, 3}));
    check(outputs[12] == 259.0 / 16383, "RPN combine");
    send(packet({0xb2, 101, 0}));
    send(packet({0xb2, 100, 1}));
    send(packet({0xb2, 38, 4}));
    check(outputs[12] == 260.0 / 16383, "repeated RPN selection preserves data MSB");
    send(packet({0xb2, 99, 1}));
    send(packet({0xb2, 98, 2}));
    send(packet({0xb2, 6, 4}));
    check(outputs[13] == 512.0 / 16383, "NRPN combine");
    outputs[16] = 0.5;
    writes[16] = 0;
    send(packet({0xb2, 96, 0}));
    send(packet({0xb2, 97, 0}));
    check(writes[16] == 1 && outputs[16] < 0.5 && writes[13] == 1, "relative NRPN");
    send(packet({0xb2, 121, 0}));
    send(packet({0xb2, 6, 10}));
    check(writes[15] == 1 && writes[13] == 1, "clear parameter selection on reset");
    send(packet({0xf0, 0x7e, 21, 0xf7}, true));
    check(writes[14] == 0, "reject different SysEx pattern");
    send(packet({0xf0, 0x7d}, true));
    send(packet({0xf8, 63, 0xf7}, true));
    check(outputs[14] == 63.0 / 127 && writes[14] == 1, "reassemble fragmented SysEx");
}

void testLearn(const char *instrument) {
    VpoSession session(instrument);
    SimulatedMidiBackend backend;
    backend.connect("desk");
    auto controls = session.makeMidiControls(backend);
    auto &learn = controls.learn();
    controls.poll();

    const auto &definition = session.console().definition();
    const auto &state = session.console().state();
    const auto &manual = *std::find_if(definition.manuals.begin(), definition.manuals.end(),
                                       [](const auto &item) { return !item.pedalboard; });
    const auto &pedal = *std::find_if(definition.manuals.begin(), definition.manuals.end(),
                                      [](const auto &item) { return item.pedalboard; });
    const auto send = [&](std::initializer_list<std::uint8_t> bytes) {
        check(backend.send("desk", packet(bytes)), "inject learn message");
        controls.poll();
    };
    const auto capture = [&](MidiLearnRequest request, std::initializer_list<std::uint8_t> bytes,
                             MidiLearnDecision decision = MidiLearnDecision::Keep) {
        check(learn.arm(request), "arm MIDI learn");
        send(bytes);
        check(bool(learn.proposal()), "capture MIDI learn proposal");
        return learn.resolve(decision);
    };
    const auto pitch = static_cast<std::uint8_t>(manual.division.low);
    const auto pedalPitch = static_cast<std::uint8_t>(pedal.division.low);
    const MidiControlTarget manualTarget{MidiControlKind::Manual, manual.division.name};
    const MidiControlTarget pedalTarget{MidiControlKind::Pedalboard, pedal.division.name};
    const auto manualId = capture({manualTarget, MidiLearnMode::Keyboard}, {0x90, pitch, 100});
    check(manualId && state.heldKeys.at(manual.division.name).test(pitch), "learn first keyboard");
    send({0x90, pitch, 0});
    send({0x90, static_cast<std::uint8_t>(pitch + 1), 100});
    check(state.heldKeys.at(manual.division.name).test(pitch + 1), "learn the full keyboard");
    send({0x80, static_cast<std::uint8_t>(pitch + 1), 0});

    check(learn.arm({pedalTarget, MidiLearnMode::Keyboard}), "arm pedalboard learn");
    send({0x90, pedalPitch, 0});
    check(learn.armed(), "ignore zero-velocity note-on when learning a keyboard");
    send({0x90, pedalPitch, 100});
    check(learn.proposal() &&
              learn.proposal()->conflicts == std::vector<MidiRouter::BindingId>{*manualId},
          "detect an overlapping keyboard channel");
    learn.resolve(MidiLearnDecision::Cancel);
    check(!learn.proposal() && controls.router().hasBinding(*manualId) &&
              !state.heldKeys.at(pedal.division.name).any(),
          "cancel preserves prior binding");
    send({0x80, pedalPitch, 0});
    check(bool(capture({pedalTarget, MidiLearnMode::Keyboard}, {0x91, pedalPitch, 100})),
          "learn independent pedalboard");
    check(state.heldKeys.at(pedal.division.name).test(pedalPitch), "pedalboard note routed");
    send({0x91, pedalPitch, 0});
    check(!state.heldKeys.at(pedal.division.name).any(), "pedalboard release routed");

    const MidiControlTarget stop{MidiControlKind::Stop, definition.stops.at(0).id};
    const MidiControlTarget coupler{MidiControlKind::Coupler, definition.couplers.at(0).id};
    const auto oldId = controls.router().addManual({manual.division.name, "desk", 5});
    send({0x95, pitch, 100});
    const auto replacement = capture({manualTarget, MidiLearnMode::Keyboard, 0, 127, 1},
                                     {0x95, pitch, 100}, MidiLearnDecision::Replace);
    check(replacement && !controls.router().hasBinding(*manualId) &&
              !controls.router().hasBinding(oldId),
          "replace conflicts and prior target assignment");
    check(!state.heldKeys.at(manual.division.name).test(pitch) &&
              state.heldKeys.at(manual.division.name).test(pitch + 1),
          "reconcile held keys after edit");
    send({0x85, pitch, 0});

    const auto stopOn = capture({stop, MidiLearnMode::Activation}, {0xb2, 20, 127});
    check(bool(stopOn), "learn stop activation");
    check(learn.arm({stop, MidiLearnMode::Deactivation}), "arm learn stop deactivation");
    send({0xb2, 20, 127});
    check(learn.armed(), "skip activation when learning deactivation");
    send({0xb2, 20, 0});
    check(learn.proposal() && learn.proposal()->conflicts.empty(), "on and off do not conflict");
    learn.resolve(MidiLearnDecision::Keep);
    send({0xb2, 20, 127});
    check(state.registration.stops.at(stop.id), "learned stop activation");
    send({0xb2, 20, 0});
    check(!state.registration.stops.at(stop.id), "learned stop deactivation");

    check(learn.arm({coupler, MidiLearnMode::Activation}), "arm coupler learn");
    send({0xb2, 20, 127});
    check(learn.proposal() &&
              learn.proposal()->conflicts == std::vector<MidiRouter::BindingId>{*stopOn},
          "detect learned switch conflict");
    learn.resolve(MidiLearnDecision::Keep);
    session.apply(SetStop{stop.id, false});
    session.apply(SetCoupler{coupler.id, false});
    send({0xb2, 20, 127});
    check(state.registration.stops.at(stop.id) && state.registration.couplers.at(coupler.id),
          "keep both conflicting bindings");

    const MidiControlTarget tremulant{MidiControlKind::Tremulant, definition.tremulants.at(0).id};
    check(bool(capture({tremulant, MidiLearnMode::Toggle}, {0x93, 30, 100})),
          "learn tremulant toggle");
    const auto wasEnabled = readMidiControl(session.console(), tremulant);
    send({0x83, 30, 0});
    send({0x93, 30, 100});
    check(readMidiControl(session.console(), tremulant) != wasEnabled, "toggle tremulant");

    const MidiControlTarget expression{MidiControlKind::Expression,
                                       definition.expressionPedals.at(0).id};
    const MidiControlTarget crescendo{MidiControlKind::Crescendo, definition.crescendo.id};
    check(bool(capture({expression, MidiLearnMode::Continuous}, {0xb2, 21, 100})),
          "learn continuous expression");
    MidiLearnRequest sysex{crescendo, MidiLearnMode::Continuous};
    sysex.type = MidiType::SysEx;
    sysex.sysexValueByte = 2;
    check(learn.arm(sysex), "arm continuous SysEx learn");
    check(backend.send("desk", packet({0xf0, 0x7d, 12, 0xf7}, true)), "send SysEx sample");
    controls.poll();
    check(bool(learn.resolve(MidiLearnDecision::Keep)), "learn SysEx continuous value byte");
    send({0xb2, 21, 63});
    check(backend.send("desk", packet({0xf0, 0x7d, 96, 0xf7}, true)), "send crescendo value");
    controls.poll();
    check(state.expression.at(expression.id) == 63.0 / 127 && state.crescendo == 96.0 / 127,
          "expression and crescendo follow their separate signals");

    const MidiControlTarget piston{MidiControlKind::Piston, definition.pistons.at(0).id};
    const auto &second = definition.pistons.at(1).id;
    session.apply(SetStop{stop.id, false});
    session.apply(CapturePiston{piston.id});
    session.apply(SetStop{stop.id, true});
    session.apply(CapturePiston{second});
    check(bool(capture({piston, MidiLearnMode::Activation}, {0xc2, 1})), "learn piston");
    check(bool(capture({{MidiControlKind::NextRegistration, {}}, MidiLearnMode::Activation},
                       {0xc2, 2})),
          "learn next registration");
    check(bool(capture({{MidiControlKind::PreviousRegistration, {}}, MidiLearnMode::Activation},
                       {0xc2, 3})),
          "learn previous registration");
    send({0xc2, 1});
    check(state.activePiston == piston.id && !state.registration.stops.at(stop.id) &&
              readMidiControl(session.console(), piston) == 1,
          "recall and indicate piston");
    send({0xc2, 2});
    check(state.activePiston == second && state.registration.stops.at(stop.id),
          "next registration recalls captured state");
    send({0xc2, 2});
    check(state.activePiston == piston.id, "registration navigation wraps over captured slots");
    send({0xc2, 3});
    check(state.activePiston == second, "previous registration");
}

void testFeedback() {
    using namespace std::chrono_literals;
    SimulatedMidiBackend backend;
    MidiMonitor monitor(3);
    MidiRouter router({});
    MidiDeviceManager manager(backend, router);
    MidiClock::time_point now{};
    MidiFeedback feedback(backend, monitor, {5ms, 20ms}, [&] { return now; });
    manager.setInputFilter([&](const std::string &id, const MidiBytes &bytes) {
        return feedback.acceptInput(id, bytes);
    });
    backend.connect("controls");
    backend.connect("other");
    backend.connectOutput("panel");
    manager.poll();
    bool enabled = true;
    int display = 10;
    MidiMapping input;
    input.device = "controls";
    input.type = MidiType::ControlChange;
    input.number = 5;
    input.mode = MidiMode::Toggle;
    input.read = [&] { return enabled; };
    input.write = [&](double value) { enabled = value != 0; };
    router.addMapping(input);

    const auto lamp = [&] {
        return MidiBytes{0xb0, 5, static_cast<std::uint8_t>(enabled ? 127 : 0)};
    };
    const auto screen = [&] {
        return MidiBytes{0xf0, 0x7d, static_cast<std::uint8_t>(display), 0xf7};
    };
    feedback.addMapping({"panel", "controls", lamp});
    const auto screenReply = [](const MidiBytes &bytes) {
        auto reply = bytes;
        reply[1] = 0x7e;
        return reply;
    };
    feedback.addMapping({"panel", "controls", screen, screenReply});
    feedback.poll();
    feedback.poll();
    check(backend.takeOutput("panel") == std::vector<MidiBytes>{lamp()},
          "feedback starts with one frame within rate limit");
    check(backend.send("other", packet({0xb0, 5, 127})), "send unpaired input");
    check(backend.send("controls", packet({0xb0, 5, 127})), "send paired echo");
    manager.poll();
    check(enabled, "echo does not toggle the console back");
    check(monitor.history().size() == 3 && monitor.history()[1].echo && !monitor.history()[2].echo,
          "monitor distinguishes paired echo, independent input and output");
    check(formatMidiMonitorEntry(monitor.history()[1]) == "In controls B0 05 7F (echo)",
          "monitor formats a readable message");
    now += 5ms;
    feedback.poll();
    check(backend.takeOutput("panel") == std::vector<MidiBytes>{screen()},
          "display protocol is a configured SysEx frame");
    check(monitor.history().size() == 3 &&
              monitor.history().back().direction == MidiMonitorEntry::Direction::Output,
          "monitor evicts oldest entries");
    check(backend.send("controls", packet({0xf0, 0x7e}, true)), "send split SysEx echo");
    manager.poll();
    check(backend.send("controls", packet({0xf8, 10, 0xf7}, true)), "send remainder of echo");
    manager.poll();
    check(monitor.history().back().echo &&
              monitor.history()[monitor.history().size() - 2].bytes == MidiBytes{0xf8},
          "compare assembled SysEx against a configured reply and monitor interleaved timing");

    now += 5ms;
    feedback.poll();
    check(backend.takeOutput("panel").empty(), "unchanged states are suppressed");
    enabled = false;
    feedback.poll();
    check(backend.takeOutput("panel") == std::vector<MidiBytes>{lamp()},
          "differential sync updates only the changed lamp");
    display = 42;
    feedback.poll();
    display = 43;
    now += 5ms;
    feedback.poll();
    check(backend.takeOutput("panel") == std::vector<MidiBytes>{screen()},
          "feedback sends the latest display state");
    feedback.synchronize();
    now += 5ms;
    feedback.poll();
    auto complete = backend.takeOutput("panel");
    now += 5ms;
    feedback.poll();
    auto next = backend.takeOutput("panel");
    complete.insert(complete.end(), next.begin(), next.end());
    check(complete == std::vector<MidiBytes>{lamp(), screen()},
          "full sync resends unchanged state");

    now += 25ms;
    check(backend.send("controls", packet({0xb0, 5, 127})), "send after echo expiry");
    manager.poll();
    check(enabled && !monitor.history().back().echo, "later real input is routed");

    backend.disconnectOutput("panel");
    backend.connectOutput("panel");
    feedback.poll();
    complete = backend.takeOutput("panel");
    now += 5ms;
    feedback.poll();
    next = backend.takeOutput("panel");
    complete.insert(complete.end(), next.begin(), next.end());
    check(complete == std::vector<MidiBytes>{lamp(), screen()},
          "output replug triggers a full sync");
    monitor.clear();
    check(monitor.history().empty(), "clear monitor history");
}
}

// WinMM addresses are enumeration indices: removing one device renumbers the others.
class RenumberingBackend : public SimulatedMidiBackend {
public:
    std::vector<MidiEndpoint> endpoints() override {
        auto result = SimulatedMidiBackend::endpoints();
        for (auto &endpoint : result)
            endpoint.address += offset;
        return result;
    }
    unsigned offset = 0;
};

void testRenumberedEndpoint(const char *instrument) {
    VpoSession session(instrument);
    const auto &division = session.console().definition().manuals.front().division;
    const auto &held = session.console().state().heldKeys.at(division.name);
    const auto pitch = static_cast<std::uint8_t>(division.low);
    auto router = session.makeMidiRouter();
    router.addManual({division.name, "keys", 0});
    RenumberingBackend backend;
    MidiDeviceManager manager(backend, router);
    backend.connect("keys");
    manager.poll();
    check(backend.send("keys", packet({0x90, pitch, 100})), "send renumbered key");
    manager.poll();
    check(held.test(pitch), "renumbered device key");
    backend.offset = 1;
    manager.poll();
    check(held.test(pitch), "an address change alone must not release a connected device");
    check(backend.send("keys", packet({0x80, pitch, 0})), "renumbered device stays open");
    manager.poll();
    check(!held.any(), "renumbered device release");
}

void testLearnedOverlap() {
    MidiRule cc;
    cc.device = "panel";
    cc.channel = 0;
    cc.type = MidiType::ControlChange;
    cc.number = 20;
    auto otherNumber = cc;
    otherNumber.number = 21;
    auto anyDevice = cc;
    anyDevice.device.reset();
    auto upper = cc;
    upper.minimum = 64;
    auto lower = cc;
    lower.maximum = 63;
    check(midiInputsOverlap(cc, anyDevice), "an any-device rule overlaps a device rule");
    check(!midiInputsOverlap(cc, otherNumber), "different controller numbers do not overlap");
    check(!midiInputsOverlap(upper, lower), "disjoint value ranges do not overlap");
    const MidiManual keys{"great", "panel", 0, 36, 96};
    MidiRule noteRule;
    noteRule.device = "panel";
    noteRule.channel = 0;
    noteRule.type = MidiType::NoteOn;
    noteRule.number = 60;
    check(midiInputsOverlap(keys, noteRule), "a note rule inside a keyboard range overlaps");
    noteRule.number = 100;
    check(!midiInputsOverlap(keys, noteRule), "a note rule outside the keyboard range");
    check(describeMidiInput(cc) == "panel, channel 1, CC 20", "describe a controller");
    check(describeMidiInput(keys) == "panel, channel 1, notes 36-96", "describe a keyboard");
}

void testControlLoopTimer() {
#ifdef _WIN32
    using namespace std::chrono;
    const ScopedTimerResolution resolution;
    std::mutex mutex;
    std::condition_variable wake;
    constexpr int waits = 100;
    const auto start = steady_clock::now();
    for (int i = 0; i < waits; ++i) {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock, 1ms, [] { return false; });
    }
    const auto mean = duration<double, std::milli>(steady_clock::now() - start).count() / waits;
    std::cout << "Control loop 1 ms wait: mean " << mean << " ms\n";
    check(mean < 4, "the control loop must wake about every millisecond");
#endif
}

int main(int argc, char **argv) {
    try {
        check(argc <= 3, "expected at most two instrument fixture paths");
        testConcurrentQueue();
        testControlLoopTimer();
        testLearnedOverlap();
        if (argc >= 2) {
            testKeys(argv[1]);
            testRenumberedEndpoint(argv[1]);
        }
        if (argc == 3)
            testLearn(argv[2]);
        testMappings();
        testFeedback();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
